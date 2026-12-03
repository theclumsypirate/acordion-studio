#include "audio.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDataStream>
#include <QSet>
#include <QtEndian>
#include <portaudio.h>
#include <dlfcn.h>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

namespace {

// FluidSynth and PortAudio probe every audio backend while they start and drop
// the resulting ALSA/JACK/GLib chatter on stderr.  Those lines are probing
// notices, not failures, so they are muted around those calls; real errors
// still come back as return codes and reach the status badge.
class MutedStderr {
public:
    MutedStderr() {
        fflush(stderr);
        m_saved = dup(STDERR_FILENO);
        const int sink = open("/dev/null", O_WRONLY);
        if (sink >= 0) {
            dup2(sink, STDERR_FILENO);
            close(sink);
        }
    }
    ~MutedStderr() {
        if (m_saved < 0) return;
        fflush(stderr);
        dup2(m_saved, STDERR_FILENO);
        close(m_saved);
    }
    MutedStderr(const MutedStderr &) = delete;
    MutedStderr &operator=(const MutedStderr &) = delete;
private:
    int m_saved = -1;
};

// PortAudio is initialized once and kept alive: every Pa_Initialize/Terminate
// cycle re-probes all devices and prints the ALSA and JACK warnings again.
bool s_portAudioReady = false;

}  // namespace

// Minimal FluidSynth binding: the dev headers are not installed on this box,
// so every entry point is resolved from the runtime library at startup.
struct FluidApi {
    void *lib = nullptr;
    void *(*new_fluid_settings)() = nullptr;
    void (*delete_fluid_settings)(void *) = nullptr;
    int (*setnum)(void *, const char *, double) = nullptr;
    int (*setint)(void *, const char *, int) = nullptr;
    void *(*new_fluid_synth)(void *) = nullptr;
    int (*delete_fluid_synth)(void *) = nullptr;
    int (*sfload)(void *, const char *, int) = nullptr;
    int (*program_select)(void *, int, unsigned int, unsigned int, unsigned int) = nullptr;
    int (*noteon)(void *, int, int, int) = nullptr;
    int (*noteoff)(void *, int, int) = nullptr;
    int (*all_sounds_off)(void *, int) = nullptr;
    int (*write_float)(void *, int, void *, int, int, void *, int, int) = nullptr;
    int (*set_gain)(void *, float) = nullptr;
    int (*set_gen)(void *, int, int, float) = nullptr;
    void *(*get_sfont_by_id)(void *, int) = nullptr;
    void (*sf_iteration_start)(void *) = nullptr;
    void *(*sf_iteration_next)(void *) = nullptr;
    const char *(*preset_name)(void *) = nullptr;
    int (*preset_banknum)(void *) = nullptr;
    int (*preset_num)(void *) = nullptr;
};

static AudioEngine *g_engine = nullptr;

static int paCallback(const void *, void *out, unsigned long frames,
                      const PaStreamCallbackTimeInfo *, PaStreamCallbackFlags, void *) {
    if (g_engine) g_engine->process((float *)out, (int)frames, 44100);
    return paContinue;
}

// Stradella 120 wheel: the SoundFont stores its sample rows in this order
// (Bbb, Fb, Cb, Gb, Db, Ab, Eb, Bb, F, C, G, D, A, E, B, F#, C#, G#, D#, A#).
// pitch class -> index inside a 20-button row
static int wheelIndex(int pc) {
    static const int tbl[12] = {9, 4, 11, 6, 1, 8, 3, 10, 5, 0, 7, 2};
    return tbl[((pc % 12) + 12) % 12];
}

// The treble keyboard on screen is the real 41-key range F3..A6 (MIDI 53..93).
// The SoundFont stores those samples one octave lower (zones 41..81), so every
// physical key plays zone (note - 12) and channel 0 is tuned up one octave in
// init(); the pitch that comes out is exactly the note under the finger.
// Notes outside the keyboard are folded by octaves so a key always lights up.
static int melodyKeyFor(int midi) {
    while (midi < 53) midi += 12;
    while (midi > 93) midi -= 12;
    return midi - 12;
}

static int bassKeyFor(const QString &kind, const QString &root) {
    int pc = Theory::noteToMidi(root);
    if (pc < 0) return -1;
    int start = 48;                       // major chord row
    if (kind == "bass") start = 28;       // single bass notes
    else if (kind == "cb") start = 8;     // counterbass (major third above the root)
    else if (kind == "min" || kind == "min7") start = 68;
    else if (kind == "7" || kind == "dom7") start = 88;
    else if (kind == "dim" || kind == "dim7") start = 108;
    return start + wheelIndex(pc % 12);
}

static QString classifyBassNotes(const QStringList &notes) {
    if (notes.size() < 2) return "bass";
    int root = Theory::noteToMidi(notes.first());
    if (root < 0) return "bass";
    QSet<int> rel;
    for (const QString &n : notes) {
        int m = Theory::noteToMidi(n);
        if (m >= 0) rel.insert(((m - root) % 12 + 12) % 12);
    }
    if (rel.contains(10) && rel.contains(3)) return "min7";
    if (rel.contains(10)) return "7";
    if (rel.contains(6)) return "dim";
    if (rel.contains(3)) return "min";
    return "maj";
}

struct SchedEvent { long long frame; int chan; int key; int vel; bool on; };

bool trimWavFile(const QString &path, double startSeconds, double seconds) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray all = f.readAll();
    f.close();
    if (all.size() < 44 || all.left(4) != "RIFF" || all.mid(8, 4) != "WAVE") return false;
    int channels = 2;
    int rate = 44100;
    int bits = 16;
    qint64 dataOffset = -1;
    qint64 dataBytes = 0;
    for (int pos = 12; pos + 8 <= all.size();) {
        const QByteArray id = all.mid(pos, 4);
        QDataStream sizeStream(all.mid(pos + 4, 4));
        sizeStream.setByteOrder(QDataStream::LittleEndian);
        quint32 size = 0;
        sizeStream >> size;
        const int body = pos + 8;
        if (id == "fmt " && body + 16 <= all.size()) {
            QDataStream fmt(all.mid(body, 16));
            fmt.setByteOrder(QDataStream::LittleEndian);
            quint16 format = 0, block = 0, sampleBits = 0;
            quint32 sampleRate = 0, byteRate = 0;
            quint16 channelCount = 0;
            fmt >> format >> channelCount >> sampleRate >> byteRate >> block >> sampleBits;
            channels = channelCount;
            rate = int(sampleRate);
            bits = sampleBits;
        } else if (id == "data") {
            dataOffset = body;
            dataBytes = qMin<qint64>(size, all.size() - body);
            break;
        }
        pos = body + int(size) + (int(size) & 1);
    }
    if (dataOffset < 0 || channels <= 0 || bits <= 0) return false;
    const int frameBytes = channels * bits / 8;
    if (frameBytes <= 0) return false;
    const qint64 totalFrames = dataBytes / frameBytes;
    const qint64 first = qBound<qint64>(0, (qint64)(qMax(0.0, startSeconds) * rate), totalFrames);
    qint64 frames = seconds <= 0.0 ? totalFrames - first : (qint64)(seconds * rate);
    frames = qBound<qint64>(1, frames, totalFrames - first);
    if (frames <= 0) return false;
    const quint32 newBytes = quint32(frames * frameBytes);
    QByteArray out;
    QDataStream os(&out, QIODevice::WriteOnly);
    os.setByteOrder(QDataStream::LittleEndian);
    os.writeRawData("RIFF", 4);
    os << quint32(36 + newBytes);
    os.writeRawData("WAVE", 4);
    os.writeRawData("fmt ", 4);
    os << quint32(16) << quint16(1) << quint16(channels) << quint32(rate)
       << quint32(rate * frameBytes) << quint16(frameBytes) << quint16(bits);
    os.writeRawData("data", 4);
    os << newBytes;
    out.append(all.mid(dataOffset + first * frameBytes, int(newBytes)));
    QFile w(path);
    if (!w.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return w.write(out) == out.size();
}

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() { shutdown(); }

// Drops the synth but keeps the loaded library: switching SoundFonts must not
// dlclose/dlopen libfluidsynth, its GLib type registration is not reloadable.
void AudioEngine::releaseAudio() {
    stopLive();
    if (m_synth && m_api && m_api->delete_fluid_synth) m_api->delete_fluid_synth(m_synth);
    m_synth = nullptr;
    if (m_settings && m_api && m_api->delete_fluid_settings) m_api->delete_fluid_settings(m_settings);
    m_settings = nullptr;
    m_sfId = -1;
    m_sfIds.clear();
    m_presets.clear();
    m_sfName.clear();
    m_active.clear();
    m_sounding.clear();
    m_bassActive.clear();
}

void AudioEngine::shutdown() {
    releaseAudio();
    if (s_portAudioReady) {
        Pa_Terminate();
        s_portAudioReady = false;
    }
    if (m_api && m_api->lib) dlclose(m_api->lib);
    delete m_api;
    m_api = nullptr;
}

bool AudioEngine::init(const QString &stradellaSoundFont, const QString &msBasicSoundFont,
                       QString *error) {
    releaseAudio();
    struct InitFlag {
        std::atomic<bool> &flag;
        explicit InitFlag(std::atomic<bool> &f) : flag(f) { flag.store(true); }
        ~InitFlag() { flag.store(false); }
    } initFlag{m_initializing};
    if (!m_api) {
        m_api = new FluidApi();
        const char *candidates[] = {"libfluidsynth.so.3", "libfluidsynth.so.2",
                                    "libfluidsynth.so", nullptr};
        for (int i = 0; candidates[i] && !m_api->lib; ++i)
            m_api->lib = dlopen(candidates[i], RTLD_NOW | RTLD_LOCAL);
        if (!m_api->lib) {
            if (error) *error = QString("libfluidsynth not found (%1)").arg(dlerror());
            return false;
        }
    }
    auto sym = [this](const char *name) { return dlsym(m_api->lib, name); };
    m_api->new_fluid_settings = (void *(*)())sym("new_fluid_settings");
    m_api->delete_fluid_settings = (void (*)(void *))sym("delete_fluid_settings");
    m_api->setnum = (int (*)(void *, const char *, double))sym("fluid_settings_setnum");
    m_api->setint = (int (*)(void *, const char *, int))sym("fluid_settings_setint");
    m_api->new_fluid_synth = (void *(*)(void *))sym("new_fluid_synth");
    m_api->delete_fluid_synth = (int (*)(void *))sym("delete_fluid_synth");
    m_api->sfload = (int (*)(void *, const char *, int))sym("fluid_synth_sfload");
    m_api->program_select = (int (*)(void *, int, unsigned int, unsigned int, unsigned int))
            sym("fluid_synth_program_select");
    m_api->noteon = (int (*)(void *, int, int, int))sym("fluid_synth_noteon");
    m_api->noteoff = (int (*)(void *, int, int))sym("fluid_synth_noteoff");
    m_api->all_sounds_off = (int (*)(void *, int))sym("fluid_synth_all_sounds_off");
    m_api->write_float = (int (*)(void *, int, void *, int, int, void *, int, int))
            sym("fluid_synth_write_float");
    m_api->set_gain = (int (*)(void *, float))sym("fluid_synth_set_gain");
    m_api->set_gen = (int (*)(void *, int, int, float))sym("fluid_synth_set_gen");
    m_api->get_sfont_by_id = (void *(*)(void *, int))sym("fluid_synth_get_sfont_by_id");
    m_api->sf_iteration_start = (void (*)(void *))sym("fluid_sfont_iteration_start");
    m_api->sf_iteration_next = (void *(*)(void *))sym("fluid_sfont_iteration_next");
    m_api->preset_name = (const char *(*)(void *))sym("fluid_preset_get_name");
    m_api->preset_banknum = (int (*)(void *))sym("fluid_preset_get_banknum");
    m_api->preset_num = (int (*)(void *))sym("fluid_preset_get_num");
    if (!m_api->new_fluid_settings || !m_api->new_fluid_synth || !m_api->sfload ||
        !m_api->noteon || !m_api->noteoff || !m_api->write_float) {
        if (error) *error = "libfluidsynth is missing required symbols";
        return false;
    }
    {
        MutedStderr mute;   // SDL3 driver notice from the settings probe
        m_settings = m_api->new_fluid_settings();
    }
    if (!m_settings) {
        if (error) *error = "new_fluid_settings failed";
        return false;
    }
    if (m_api->setnum) m_api->setnum(m_settings, "synth.sample-rate", 44100.0);
    if (m_api->setint) {
        m_api->setint(m_settings, "synth.reverb.active", 1);
        m_api->setint(m_settings, "synth.chorus.active", 1);
        m_api->setint(m_settings, "synth.polyphony", 128);
        // The Ogg samples of the SF3 decode on first use instead of all at
        // load: the splash would otherwise stay up for ten seconds.
        m_api->setint(m_settings, "synth.dynamic-sample-loading", 1);
    }
    {
        MutedStderr mute;   // GLib type registration notices from the synth
        m_synth = m_api->new_fluid_synth(m_settings);
    }
    if (!m_synth) {
        if (error) *error = "new_fluid_synth failed";
        return false;
    }
    if (m_api->set_gain) m_api->set_gain(m_synth, 0.9f);
    QFileInfo info(stradellaSoundFont);
    if (!info.exists()) {
        if (error) *error = QString("SoundFont not found: %1").arg(stradellaSoundFont);
        return false;
    }
    m_sfId = m_api->sfload(m_synth, stradellaSoundFont.toUtf8().constData(), 1);
    if (m_sfId < 0) {
        if (error) *error = QString("FluidSynth could not load %1").arg(stradellaSoundFont);
        return false;
    }
    m_sfIds.append(m_sfId);
    m_fontNames.append(info.fileName());
    m_sfName = info.fileName();
    // The General MIDI fonts are optional: a fresh clone without the SF3 still
    // gets the full Stradella instrument.
    const QFileInfo msInfo(msBasicSoundFont);
    if (!msBasicSoundFont.isEmpty() && msInfo.exists()) {
        const int id = m_api->sfload(m_synth, msBasicSoundFont.toUtf8().constData(), 1);
        if (id >= 0) {
            m_sfIds.append(id);
            m_fontNames.append(msInfo.fileName());
        }
    }
    enumeratePresets();
    // Defaults: treble keyboard = "Accordion Melody", left hand = "Stradella 120".
    if (!selectPreset(true, 0, 0, 1, error)) return false;
    if (!selectPreset(false, 0, 0, 0, error)) return false;
    // The recorded notes are one-shots: the sample has a loop, but the preset
    // does not ask for it, so a key held for two beats went silent after half a
    // second. Looping the melody channel keeps the tone alive for as long as
    // the note is written, which is what a held accordion key does.
    if (m_api->set_gen) {
        m_api->set_gen(m_synth, 0, 54 /* GEN_SAMPLEMODE */, 3.0f);
    }
    return true;
}

// Walks the presets of every loaded SoundFont so the settings page can list
// all of them without hard-coding program numbers.
void AudioEngine::enumeratePresets() {
    m_presets.clear();
    if (!m_synth || !m_api || !m_api->get_sfont_by_id || !m_api->sf_iteration_start) return;
    for (int f = 0; f < m_sfIds.size(); ++f) {
        // Look the font up by the id sfload() returned: the ids are not the
        // order the files were loaded in.
        void *sf = m_api->get_sfont_by_id(m_synth, m_sfIds[f]);
        if (!sf) continue;
        m_api->sf_iteration_start(sf);
        while (void *preset = m_api->sf_iteration_next(sf)) {
            SoundPreset sp;
            sp.font = f;
            sp.bank = m_api->preset_banknum ? m_api->preset_banknum(preset) : 0;
            sp.program = m_api->preset_num ? m_api->preset_num(preset) : 0;
            sp.name = m_api->preset_name
                    ? QString::fromUtf8(m_api->preset_name(preset)).trimmed() : QString();
            sp.source = m_fontNames.value(f);
            m_presets.append(sp);
        }
    }
    std::sort(m_presets.begin(), m_presets.end(),
              [](const SoundPreset &a, const SoundPreset &b) {
                  if (a.font != b.font) return a.font < b.font;
                  if (a.bank != b.bank) return a.bank < b.bank;
                  return a.program < b.program;
              });
}

bool AudioEngine::selectPreset(bool melody, int font, int bank, int program,
                               QString *error) {
    if (!m_synth || !m_api || !m_api->program_select) {
        if (error) *error = "the synth is not ready";
        return false;
    }
    if (font < 0 || font >= m_sfIds.size()) {
        if (error) *error = "that SoundFont is not loaded";
        return false;
    }
    const int channel = melody ? 0 : 1;
    if (m_api->program_select(m_synth, channel, (unsigned int)m_sfIds[font],
                              (unsigned int)bank, (unsigned int)program) != 0) {
        if (error) *error = QString("preset bank %1 program %2 is missing").arg(bank).arg(program);
        return false;
    }
    if (melody) {
        m_melody = {font, bank, program};
        // The Stradella melody samples sit one octave below the drawn F3..A6
        // keyboard, so that channel is tuned up 12 semitones.  General MIDI
        // presets play at written pitch.
        if (m_api->set_gen) m_api->set_gen(m_synth, 0, 51, font == 0 ? 12.0f : 0.0f);
        m_sfName = m_fontNames.value(font);
    } else {
        m_bass = {font, bank, program};
    }
    return true;
}


bool AudioEngine::startLive() {
    if (m_initializing) return false;
    if (!m_synth || m_stream) return false;
    allOff();                    // no voice survives from a previous stream
    if (!s_portAudioReady) {
        MutedStderr mute;   // ALSA/JACK device probing notices
        if (Pa_Initialize() != paNoError) return false;
        s_portAudioReady = true;
    }
    g_engine = this;
    PaError err = Pa_OpenDefaultStream(&m_stream, 0, 2, paFloat32, 44100, 512,
                                       paCallback, nullptr);
    if (err != paNoError) {
        m_stream = nullptr;
        return false;
    }
    err = Pa_StartStream(m_stream);
    return err == paNoError;
}

void AudioEngine::stopLive() {
    if (m_stream && m_initializing) return;
    if (!m_stream) return;
    Pa_StopStream(m_stream);
    Pa_CloseStream(m_stream);
    m_stream = nullptr;
    g_engine = nullptr;
    // PortAudio stays initialized on purpose; see s_portAudioReady.
}

void AudioEngine::noteOn(const QString &note, float velocity) {
    if (m_initializing || !m_synth || !m_api) return;
    int midi = Theory::noteToMidi(note);
    if (midi < 0) return;
    // The Stradella melody samples are an octave down; other presets play at
    // the drawn keyboard pitch.
    if (melodyUsesStradellaTuning()) midi = melodyKeyFor(midi);
    int vel = (int)std::clamp(velocity * 127.f, 1.f, 127.f);
    m_api->noteon(m_synth, 0, midi, vel);
    m_sounding.insert(note, midi);
    m_active.insert(note, midi);
}

void AudioEngine::noteOff(const QString &note) {
    if (m_initializing || !m_synth || !m_api) return;
    auto it = m_active.find(note);
    if (it == m_active.end()) return;
    // FluidSynth ignores a second note-on for a key that is already down, so the
    // release only gets sent once the note is really over: pressing the same
    // key again before that keeps the note sounding instead of dying early.
    if (it.value() == m_sounding.value(note, -1)) {
        m_api->noteoff(m_synth, 0, it.value());
        m_sounding.remove(note);
    }
    m_active.erase(it);
}

void AudioEngine::bassNoteOn(const QString &kind, const QString &root, float velocity) {
    if (m_initializing || !m_synth || !m_api) return;
    if (!bassUsesRows()) {
        // A general MIDI preset has no Stradella rows: sound the chord itself.
        QStringList notes;
        const int pc = Theory::noteToMidi(root);
        if (pc < 0) return;
        if (kind == "bass") notes = {Theory::midiToNote(pc)};
        else if (kind == "cb") notes = {Theory::midiToNote(pc + 4)};
        else notes = Theory::chordNotes(root, kind == "cb" ? "maj" : kind);
        bassChordOn(notes, velocity);
        return;
    }
    int key = bassKeyFor(kind, root);
    if (key < 0) return;
    int vel = (int)std::clamp(velocity * 127.f, 1.f, 127.f);
    m_api->noteon(m_synth, 1, key, vel);
    m_bassActive.insert(kind + "/" + root, key);
}

void AudioEngine::bassNoteOff(const QString &kind, const QString &root) {
    if (m_initializing || !m_synth || !m_api) return;
    if (!bassUsesRows()) {
        for (auto it = m_bassActive.begin(); it != m_bassActive.end();) {
            if (it.key().startsWith("ms:")) {
                m_api->noteoff(m_synth, 1, it.value());
                it = m_bassActive.erase(it);
            } else {
                ++it;
            }
        }
        return;
    }
    const QString id = kind + "/" + root;
    auto it = m_bassActive.find(id);
    if (it == m_bassActive.end()) return;
    m_api->noteoff(m_synth, 1, it.value());
    m_bassActive.erase(it);
}

void AudioEngine::bassChordOn(const QStringList &notes, float velocity) {
    if (m_initializing || notes.isEmpty()) return;
    if (!bassUsesRows()) {
        if (!m_synth || !m_api) return;
        const int vel = (int)std::clamp(velocity * 127.f, 1.f, 127.f);
        for (const QString &n : notes) {
            int midi = Theory::noteToMidi(n);
            if (midi < 0) continue;
            // Left-hand register: an octave below the written chord, never so
            // low that the GM accordion turns to mud.
            midi = std::clamp(midi - 12, 36, 60);
            if (m_api->noteon(m_synth, 1, midi, vel) != 0) continue;
            m_bassActive.insert("ms:" + QString::number(midi), midi);
        }
        return;
    }
    const QString kind = notes.size() == 1 ? QString("bass") : classifyBassNotes(notes);
    bassNoteOn(kind, notes.first(), velocity);
}

// Ends the left hand alone, so a melody note that is still held keeps
// sounding while the bass and chord of the beat are released.
void AudioEngine::bassOff() {
    if (m_initializing) return;
    if (m_synth && m_api)
        for (int key : m_bassActive) m_api->noteoff(m_synth, 1, key);
    m_bassActive.clear();
}

void AudioEngine::allOff() {
    if (m_initializing) return;
    if (m_synth && m_api) {
        if (m_api->all_sounds_off) m_api->all_sounds_off(m_synth, -1);
        else {
            for (int midi : m_active) m_api->noteoff(m_synth, 0, midi);
            for (int key : m_bassActive) m_api->noteoff(m_synth, 1, key);
        }
    }
    m_active.clear();
    m_bassActive.clear();
}


// The imported file has its own timeline, so its notes go straight into the
// schedule instead of being quantized to a beat grid.
bool AudioEngine::renderMidiSong(const Midi::Song &song, const QVector<Midi::BassHit> &left,
                                 const QStringList &buttons, const QString &wavPath,
                                 std::atomic<bool> *cancel, double speed,
                                 double startSeconds, double seconds) {
    if (m_initializing || !m_synth || !m_api) return false;
    const bool wasLive = m_stream != nullptr;
    if (wasLive) stopLive();
    struct LiveRestart {
        AudioEngine *self;
        bool live;
        ~LiveRestart() { if (live) self->startLive(); }
    } restart{this, wasLive};
    allOff();
    const int rate = 44100;
    const double tailSeconds = 2.0;
    // The span is picked on the playback clock, the same one the picture uses,
    // so a note keeps the length the file gives it after the tempo has squeezed
    // it. Without the factor the clip runs at the file's own tempo while the
    // frames follow the number in the box, and the sound drifts away from the
    // stage instead of matching it.
    const double factor = std::clamp(speed, 0.25, 8.0);
    const double from = std::max(0.0, startSeconds);
    const long long limit = seconds > 0.0 ? (long long)(seconds * rate) : -1;
    // The clip starts at its own first frame: a note already held when it
    // begins still sounds, and one that was over before it is dropped instead
    // of being clamped onto frame zero, where its release would arrive first
    // and leave the key ringing through the whole file.
    auto played = [factor, from](double sourceSeconds) { return sourceSeconds / factor - from; };
    auto frameAt = [rate](double seconds) { return (long long)(std::max(0.0, seconds) * rate); };
    QVector<SchedEvent> events;
    events.reserve(song.notes.size() * 2 + left.size() * 2);
    for (const Midi::Note &n : song.notes) {
        if (n.pitch < song.splitPoint) continue;
        int key = n.pitch;
        if (melodyUsesStradellaTuning()) key = melodyKeyFor(key);
        if (key < 0 || key > 127) continue;
        const double at = played(n.start);
        const double end = played(n.end);
        if (end <= 0.0) continue;
        // A note shorter than a frame still needs a release after its attack,
        // otherwise it would ring until the file ends.
        const long long on = frameAt(at);
        if (limit >= 0 && on >= limit) continue;
        const int vel = std::clamp(n.velocity, 1, 127);
        events.append({on, 0, key, vel, true});
        events.append({std::max(on + 1, frameAt(end)), 0, key, 0, false});
    }
    for (int i = 0; i < left.size(); ++i) {
        const Midi::BassHit &hit = left[i];
        if (i >= buttons.size() || buttons[i] == "-") continue;
        const QStringList parts = buttons[i].split('/');
        if (parts.size() != 2) continue;
        const double at = played(hit.start);
        const double end = played(hit.end);
        if (end <= 0.0) continue;
        const long long on = frameAt(at);
        if (limit >= 0 && on >= limit) continue;
        const int vel = std::clamp(hit.velocity, 1, 127);
        const long long off = std::max(on + 1, frameAt(end));
        if (!bassUsesRows()) {
            // A general MIDI preset has no Stradella rows: sound the notes.
            QVector<int> notes;
            const QString &kind = parts[0];
            const QString &root = parts[1];
            const int pc = Theory::noteToMidi(root);
            if (pc < 0) continue;
            if (kind == "bass") notes = {pc - 24};
            else if (kind == "cb") notes = {pc + 4 - 24};
            else for (const QString &n : Theory::chordNotes(root, kind))
                notes.append(Theory::noteToMidi(n) - 12);
            for (int midi : notes) {
                midi = std::clamp(midi, 36, 60);
                events.append({on, 1, midi, vel, true});
                events.append({off, 1, midi, 0, false});
            }
            continue;
        }
        const int key = bassKeyFor(parts[0], parts[1]);
        if (key < 0) continue;
        events.append({on, 1, key, vel, true});
        events.append({off, 1, key, 0, false});
    }
    std::sort(events.begin(), events.end(), [](const SchedEvent &a, const SchedEvent &b) {
        if (a.frame != b.frame) return a.frame < b.frame;
        return int(a.on) < int(b.on);
    });
    long long total = (events.isEmpty() ? 0 : events.last().frame) + (long long)(tailSeconds * rate);
    // The tail belongs to the whole file; a cut clip stops on the second the
    // sheet asked for, so the sound and the picture end together.
    if (limit > 0) total = std::min(total, limit);
    if (total <= 0) total = rate;
    QFile f(wavPath);
    if (!f.open(QIODevice::WriteOnly)) return false;
    QByteArray header;
    QDataStream ds(&header, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::LittleEndian);
    quint32 dataBytes = (quint32)(total * 4);
    ds.writeRawData("RIFF", 4);
    ds << (quint32)(36 + dataBytes);
    ds.writeRawData("WAVE", 4);
    ds.writeRawData("fmt ", 4);
    ds << (quint32)16 << (quint16)1 << (quint16)2 << (quint32)rate
       << (quint32)(rate * 4) << (quint16)4 << (quint16)16;
    ds.writeRawData("data", 4);
    ds << dataBytes;
    f.write(header);
    const int block = 1024;
    QVector<float> buf(block * 2);
    QByteArray pcm;
    int next = 0;
    for (long long done = 0; done < total; done += block) {
        if (cancel && cancel->load()) {
            f.close();
            f.remove();
            return false;
        }
        int n = (int)std::min<long long>(block, total - done);
        while (next < events.size() && events[next].frame <= done) {
            const SchedEvent &ev = events[next++];
            if (ev.on) m_api->noteon(m_synth, ev.chan, ev.key, ev.vel);
            else m_api->noteoff(m_synth, ev.chan, ev.key);
        }
        m_api->write_float(m_synth, n, buf.data(), 0, 2, buf.data(), 1, 2);
        pcm.resize(n * 4);
        char *out = pcm.data();
        for (int i = 0; i < n * 2; ++i) {
            float v = std::clamp(buf[i], -1.f, 1.f);
            qint16 s = (qint16)(v * 32767);
            out[i * 2] = char(s & 0xff);
            out[i * 2 + 1] = char((s >> 8) & 0xff);
        }
        f.write(pcm);
    }
    f.close();
    allOff();
    return true;
}

void AudioEngine::process(float *out, int frames, int sampleRate) {
    Q_UNUSED(sampleRate)
    if (!m_synth || !m_api || !m_api->write_float) {
        std::fill(out, out + frames * 2, 0.f);
        return;
    }
    m_api->write_float(m_synth, frames, out, 0, 2, out, 1, 2);
}

bool AudioEngine::renderSong(const QVector<Theory::SongEvent> &song, int bpm,
                             const QString &wavPath, double tailSeconds,
                             Theory::BassStyle style, std::atomic<bool> *cancel) {
    if (m_initializing || !m_synth || !m_api) return false;
    // The live stream pulls audio on its own thread; stop it while rendering so
    // the exported file cannot capture live notes and one thread touches the
    // synth at a time.  It is restarted when the render finishes.
    const bool wasLive = m_stream != nullptr;
    if (wasLive) stopLive();
    struct LiveRestart {
        AudioEngine *self;
        bool live;
        ~LiveRestart() { if (live) self->startLive(); }
    } restart{this, wasLive};
    allOff();
    const int rate = 44100;
    const double beat = 60.0 / (bpm > 0 ? bpm : 120);
    QVector<SchedEvent> events;
    for (const Theory::SongEvent &e : song) {
        long long on = (long long)(e.beat * beat * rate);
        // A note written as "D3[3]" rings for its whole length; a plain token
        // keeps the old short gap, which leaves room between repeated notes.
        const double melodyBeats = e.length > 1.0 ? e.length * 0.96 : 0.9;
        long long off = on + (long long)(melodyBeats * beat * rate);
        for (const QString &n : e.melody) {
            int midi = Theory::noteToMidi(n);
            if (midi < 0) continue;
            if (melodyUsesStradellaTuning()) midi = melodyKeyFor(midi);
            const int vel = std::clamp(105 + ((int)e.beat * 29 + 7) % 9 - 4, 1, 127);
            events.append({on, 0, midi, vel, true});
            events.append({off, 0, midi, 0, false});
        }
        // Left hand from the written token, so the exported audio follows the
        // same bass / counterbass / chord pattern as live playback.
        const QVector<Theory::LeftHandHit> hits =
                Theory::leftHandPattern(e.bassToken, (int)e.beat, style);
        if (hits.isEmpty() && !e.bass.isEmpty()) {
            QString kind = e.bass.size() == 1 ? QString("bass") : classifyBassNotes(e.bass);
            int root = Theory::noteToMidi(e.bass.first());
            if (root >= 0) {
                int key = bassKeyFor(kind, Theory::midiToNote(60 + (root % 12 + 12) % 12));
                if (key >= 0) {
                    events.append({on, 1, key, 100, true});
                    events.append({off, 1, key, 0, false});
                }
            }
        }
        for (const Theory::LeftHandHit &h : hits) {
            const long long hOn = (long long)((e.beat + h.offset) * beat * rate);
            const long long hOff = hOn + (long long)(h.length * beat * rate);
            const int vel = (int)std::clamp(h.velocity * 127.f, 1.f, 127.f);
            if (!bassUsesRows()) {
                // A general MIDI preset has no Stradella rows: sound the notes.
                QVector<int> notes;
                const int pc = Theory::noteToMidi(h.root);
                if (pc < 0) continue;
                if (h.kind == "bass") notes = {pc - 24};
                else if (h.kind == "cb") notes = {pc + 4 - 24};
                else for (const QString &n : Theory::chordNotes(h.root, h.kind))
                    notes.append(Theory::noteToMidi(n) - 12);
                for (int midi : notes) {
                    midi = std::clamp(midi, 36, 60);
                    events.append({hOn, 1, midi, vel, true});
                    events.append({hOff, 1, midi, 0, false});
                }
                continue;
            }
            const int key = bassKeyFor(h.kind, h.root);
            if (key < 0) continue;
            events.append({hOn, 1, key, vel, true});
            events.append({hOff, 1, key, 0, false});
        }
    }
    std::sort(events.begin(), events.end(), [](const SchedEvent &a, const SchedEvent &b) {
        if (a.frame != b.frame) return a.frame < b.frame;
        return int(a.on) < int(b.on);
    });
    long long total = (events.isEmpty() ? 0 : events.last().frame) + (long long)(tailSeconds * rate);
    if (total <= 0) total = rate;
    QFile f(wavPath);
    if (!f.open(QIODevice::WriteOnly)) return false;
    QByteArray header;
    QDataStream ds(&header, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::LittleEndian);
    quint32 dataBytes = (quint32)(total * 4);
    ds.writeRawData("RIFF", 4);
    ds << (quint32)(36 + dataBytes);
    ds.writeRawData("WAVE", 4);
    ds.writeRawData("fmt ", 4);
    ds << (quint32)16 << (quint16)1 << (quint16)2 << (quint32)rate
       << (quint32)(rate * 4) << (quint16)4 << (quint16)16;
    ds.writeRawData("data", 4);
    ds << dataBytes;
    f.write(header);
    const int block = 1024;
    QVector<float> buf(block * 2);
    QByteArray pcm;
    int next = 0;
    for (long long done = 0; done < total; done += block) {
        if (cancel && cancel->load()) {
            f.close();
            f.remove();
            return false;
        }
        int n = (int)std::min<long long>(block, total - done);
        while (next < events.size() && events[next].frame <= done) {
            const SchedEvent &ev = events[next++];
            if (ev.on) m_api->noteon(m_synth, ev.chan, ev.key, ev.vel);
            else m_api->noteoff(m_synth, ev.chan, ev.key);
        }
        m_api->write_float(m_synth, n, buf.data(), 0, 2, buf.data(), 1, 2);
        pcm.resize(n * 4);
        char *out = pcm.data();
        for (int i = 0; i < n * 2; ++i) {
            float v = std::clamp(buf[i], -1.f, 1.f);
            qint16 s = (qint16)(v * 32767);
            out[i * 2] = char(s & 0xff);
            out[i * 2 + 1] = char((s >> 8) & 0xff);
        }
        f.write(pcm);
    }
    f.close();
    allOff();
    return true;
}
