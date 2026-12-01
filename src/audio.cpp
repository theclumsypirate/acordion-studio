#include "audio.h"
#include <QDir>
#include <QFile>
#include <QDataStream>
#include <QtEndian>
#include <portaudio.h>
#include <cmath>
#include <algorithm>

static AudioEngine *g_engine = nullptr;

static int paCallback(const void *, void *out, unsigned long frames,
                      const PaStreamCallbackTimeInfo *, PaStreamCallbackFlags, void *) {
    if (g_engine) g_engine->process((float *)out, (int)frames, 44100);
    return paContinue;
}

static int noteToMidi(const QString &n) {
    if (n.size() < 2) return -1;
    int idx = 0;
    QString base = n.mid(0, 1);
    idx = 1;
    if (idx < n.size() && n[idx] == QChar('s')) { base += QChar('#'); idx++; }
    int pc = 0;
    if (base == "C") pc = 0; else if (base == "C#" || base == "Db") pc = 1;
    else if (base == "D") pc = 2; else if (base == "D#" || base == "Eb") pc = 3;
    else if (base == "E") pc = 4; else if (base == "F") pc = 5;
    else if (base == "F#" || base == "Gb") pc = 6; else if (base == "G") pc = 7;
    else if (base == "G#" || base == "Ab") pc = 8; else if (base == "A") pc = 9;
    else if (base == "A#" || base == "Bb") pc = 10; else if (base == "B") pc = 11;
    else return -1;
    int octave = n.mid(idx).toInt();
    return 12 * (octave + 1) + pc;
}

static bool readWav(const QString &path, std::vector<float> &out, int *rate) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QByteArray d = f.readAll();
    if (d.size() < 44 || !d.startsWith("RIFF")) return false;
    const char *p = d.constData();
    int pos = 12;
    int channels = 1, bits = 16, sampleRate = 44100;
    QByteArray pcm;
    while (pos + 8 <= d.size()) {
        QString id = QString::fromLatin1(p + pos, 4);
        quint32 len = qFromLittleEndian<quint32>((const uchar *)p + pos + 4);
        int dataPos = pos + 8;
        if (id == "fmt ") {
            const uchar *q = (const uchar *)p + dataPos;
            channels = qFromLittleEndian<quint16>(q + 2);
            sampleRate = qFromLittleEndian<quint32>(q + 4);
            bits = qFromLittleEndian<quint16>(q + 14);
        } else if (id == "data") {
            pcm = QByteArray(p + dataPos, len);
        }
        pos = dataPos + len + (len % 2);
    }
    if (pcm.isEmpty() || bits != 16) return false;
    int frames = pcm.size() / (2 * channels);
    out.resize(frames);
    const uchar *q = (const uchar *)pcm.constData();
    for (int i = 0; i < frames; ++i) {
        float sum = 0;
        for (int c = 0; c < channels; ++c) {
            qint16 v = qFromLittleEndian<qint16>(q + (i * channels + c) * 2);
            sum += v;
        }
        out[i] = sum / (32768.f * channels);
    }
    *rate = sampleRate;
    return true;
}

AudioEngine::~AudioEngine() { stopLive(); }

bool AudioEngine::loadSamples(const QString &dir, QString *error) {
    m_samples.clear();
    QDir d(dir);
    for (const QFileInfo &fi : d.entryInfoList({"*.wav"}, QDir::Files, QDir::Name)) {
        Sample s;
        s.name = fi.completeBaseName();
        s.midi = noteToMidi(s.name);
        int rate = 0;
        if (!readWav(fi.absoluteFilePath(), s.data, &rate) || s.data.empty()) continue;
        // resample to 44100 if needed (linear)
        if (rate != 44100 && rate > 0) {
            std::vector<float> rs;
            double n = (double)s.data.size() * 44100.0 / rate;
            rs.resize((size_t)n);
            for (size_t i = 0; i < rs.size(); ++i) {
                double src = (double)i * rate / 44100.0;
                size_t a = (size_t)src;
                if (a + 1 >= s.data.size()) a = s.data.size() - 2;
                double f = src - a;
                rs[i] = (float)(s.data[a] * (1 - f) + s.data[a + 1] * f);
            }
            s.data.swap(rs);
        }
        m_samples.append(s);
    }
    if (error && m_samples.isEmpty()) *error = "No WAV samples found in " + dir;
    return !m_samples.isEmpty();
}

bool AudioEngine::startLive() {
    if (m_stream) return true;
    PaError err = Pa_Initialize();
    if (err != paNoError) return false;
    g_engine = this;
    err = Pa_OpenDefaultStream(&m_stream, 0, 1, paFloat32, 44100, 256, paCallback, nullptr);
    if (err != paNoError) { Pa_Terminate(); m_stream = nullptr; return false; }
    err = Pa_StartStream(m_stream);
    return err == paNoError;
}

void AudioEngine::stopLive() {
    if (m_stream) {
        Pa_StopStream(m_stream);
        Pa_CloseStream(m_stream);
        m_stream = nullptr;
        g_engine = nullptr;
        Pa_Terminate();
    }
}

void AudioEngine::noteOn(const QString &note, float velocity) {
    int midi = noteToMidi(note);
    if (midi < 0 || m_samples.isEmpty()) return;
    int best = 0, bestDist = 100000;
    for (int i = 0; i < m_samples.size(); ++i) {
        int d = std::abs(m_samples[i].midi - midi);
        if (d < bestDist) { bestDist = d; best = i; }
    }
    Voice v;
    v.sample = best;
    v.rate = std::pow(2.0, (midi - m_samples[best].midi) / 12.0);
    v.velocity = velocity;
    v.on = true;
    v.note = note;
    m_voices.append(v);
    if (m_voices.size() > 48) m_voices.removeFirst();
    m_active.insert(note, m_voices.size() - 1);
}

void AudioEngine::noteOff(const QString &note) {
    auto it = m_active.find(note);
    if (it == m_active.end()) return;
    int i = it.value();
    if (i >= 0 && i < m_voices.size()) {
        m_voices[i].released = true;
        m_voices[i].releasePos = m_voices[i].pos;
    }
    m_active.remove(note);
}

void AudioEngine::allOff() {
    for (Voice &v : m_voices) if (v.on) { v.released = true; v.releasePos = v.pos; }
    m_active.clear();
}

void AudioEngine::process(float *out, int frames, int sampleRate) {
    for (int i = 0; i < frames; ++i) out[i] = 0.f;
    for (int vi = 0; vi < m_voices.size(); ++vi) {
        Voice &v = m_voices[vi];
        if (!v.on) continue;
        const Sample &s = m_samples[v.sample];
        double step = v.rate * 44100.0 / (double)sampleRate;
        for (int i = 0; i < frames; ++i) {
            if (v.pos >= (double)s.data.size() - 2) { v.on = false; break; }
            size_t a = (size_t)v.pos;
            double f = v.pos - a;
            float val = (float)(s.data[a] * (1 - f) + s.data[a + 1] * f);
            double age = (double)i / sampleRate;
            float env;
            if (v.released) {
                double relAge = (double)i / sampleRate;
                env = std::max(0.f, (float)(1.0 - relAge / 0.18));
                if (env <= 0) { v.on = false; break; }
            } else {
                env = age < 0.008f ? (float)(age / 0.008f)
                    : (age < 0.09f ? (float)(1.0 - 0.25 * (age - 0.008) / 0.082) : 0.75f);
            }
            out[i] += val * env * v.velocity * 0.32f;
            v.pos += step;
        }
    }
    // remove finished voices
    QVector<Voice> keep;
    for (const Voice &v : m_voices) if (v.on) keep.append(v);
    m_voices.swap(keep);
    for (int i = 0; i < keep.size(); ++i) {
        auto it = m_active.find(keep[i].note);
        if (it != m_active.end()) it.value() = i;
    }
}

bool AudioEngine::renderWav(const QString &path, int sampleRate, double seconds) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    int frames = (int)(seconds * sampleRate);
    QByteArray header;
    QDataStream ds(&header, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::LittleEndian);
    ds.writeRawData("RIFF", 4); ds << (quint32)(36 + frames * 2);
    ds.writeRawData("WAVE", 4); ds.writeRawData("fmt ", 4);
    ds << (quint32)16 << (quint16)1 << (quint16)1 << (quint32)sampleRate
       << (quint32)(sampleRate * 2) << (quint16)2 << (quint16)16;
    ds.writeRawData("data", 4); ds << (quint32)(frames * 2);
    f.write(header);
    const int block = 4096;
    QVector<float> buf(block);
    for (int done = 0; done < frames; done += block) {
        int n = std::min(block, frames - done);
        process(buf.data(), n, sampleRate);
        QByteArray pcm;
        for (int i = 0; i < n; ++i) {
            float v = std::clamp(buf[i], -1.f, 1.f);
            qint16 s = (qint16)(v * 32767);
            pcm.append((const char *)&s, 2);
        }
        f.write(pcm);
    }
    return true;
}
