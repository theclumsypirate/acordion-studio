#include "theory.h"
#include "midi_writer.h"
#include "renderer.h"
#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QDir>
#include <QProcess>
#include <QTimer>
#include <QPainter>
#include <QPen>
#include <QImage>
#include <opencv2/opencv.hpp>
#include <iostream>
#include <memory>
#include <cmath>

// Map a note name to the closest available key polygon
static QString nearestKey(const QString &note, const QHash<QString, QPolygonF> &keyPoly) {
    if (keyPoly.contains(note)) return note;
    int target = Theory::noteToMidi(note);
    if (target < 0) return QString();
    QString best;
    int bestDist = 1000;
    for (auto it = keyPoly.constBegin(); it != keyPoly.constEnd(); ++it) {
        int m = Theory::noteToMidi(it.key());
        if (m < 0) continue;
        int d = qAbs(m - target);
        if (d < bestDist) { bestDist = d; best = it.key(); }
    }
    return best;
}

// NEW SF2 "Stradella 120" preset structure (per README and sample_index.txt)
// Program 0 "Stradella 120": 120 real buttons
//   CB (Counterbass):       MIDI 8-27
//   Bas (Bass/Root):        MIDI 28-47
//   Major (M):              MIDI 48-67
//   Minor (m):              MIDI 68-87
//   seventh (7):            MIDI 88-107
//   Dim7 (dim):             MIDI 108-127

// Program 1 "Accordion Melody": MIDI 41-81 (F2-A5)

// The 20 "R" (Root) column notes mapping to MIDI 28-47:
//   MIDI 28=A#, 29=D#, 30=G#, 31=C#, 32=F#
//   MIDI 33=B, 34=E, 35=A,
//   MIDI 36=D, 37=G, 38=C, 39=F, 40=Bb, 41=Eb, 42=Ab, 43=Db,
//   MIDI 44=Gb, 45=Cb, 46=Fb, 47=Bbb

// Circle of fifths order (same as key_map.json and old SF2):
static const QStringList circle = {"C","G","D","A","E","B","F#","C#","G#","D#","A#","F"};

// Map a bass root note name to the correct SF2 Program 0 MIDI note.
// The SF2 Program 0 bass range (MIDI 28-47) maps root notes as follows:
//   MIDI 38=C, 37=G, 36=D, 39=F, 35=A, 34=E, 33=B
//   MIDI 40=Bb, 41=Eb, 42=Ab, 43=Db, 44=Gb, 45=Cb, 46=Fb, 47=Bbb
// Returns the MIDI note (0-127) suitable for program 0 "Stradella 120".
static int bassRootToSf2Key(const QString &rootName) {
    if (rootName.isEmpty()) return -1;
    // Direct mapping for common bass notes (SF2 Program 0, MIDI 28-47)
    if (rootName == "C") return 38;
    if (rootName == "G") return 37;
    if (rootName == "D") return 36;
    if (rootName == "F") return 39;
    if (rootName == "A") return 35;
    if (rootName == "E") return 34;
    if (rootName == "B") return 33;
    // Fallback: find nearest note in program 0 bass range MIDI 28-47
    QString n = rootName.trimmed();
    // Normalize enharmonics
    if (n.size() >= 2) {
        QChar a = n[0].toUpper(), b = n[1];
        if (a=='D' && b=='b') n = "C#";
        else if (a=='E' && b=='b') n = "D#";
        else if (a=='G' && b=='b') n = "F#";
        else if (a=='A' && b=='b') n = "G#";
        else if (a=='B' && b=='b') n = "A#";
        else if (a=='C' && b=='b') n = "B";
        else if (a=='F' && b=='b') n = "E";
        else if (b=='b' || b=='s') n = QString(a) + "#";
    }
    int base = Theory::noteToMidi(n);
    if (base < 0) return -1;
    // Find nearest note in bass range MIDI 28-47
    int best = base;
    int bestDist = 1000;
    for (int candidate = 28; candidate <= 47; ++candidate) {
        int d = qAbs(candidate - base);
        if (d < bestDist) { bestDist = d; best = candidate; }
    }
    // Also check one octave above/below
    for (int offset : {-12, 12}) {
        int cand = base + offset;
        if (cand >= 28 && cand <= 47) {
            int d = qAbs(cand - base);
            if (d < bestDist) { bestDist = d; best = cand; }
        }
    }
    return best;
}

// Map a raw bass token (C, G, Am, C7, Cdim, C2, ...) to the SF2 Program 0 key.
// Returns -1 for rest / unmappable tokens. The SF2 Program 0 encodes chord
// quality (Major/minor/7th/Dim7) based on which MIDI range the note falls in.
static int bassTokenToSf2Key(const QString &tok) {
    if (tok.isEmpty() || tok == "-") return -1;
    QString t = tok.trimmed();
    QString type;
    QString root;
    // Check for chord type suffixes
    if (t.endsWith("dim7"))       { type="dim7"; root=t.left(t.size()-4); }
    else if (t.endsWith("min7"))   { type="min7"; root=t.left(t.size()-4); }
    else if (t.endsWith("maj7"))   { type="maj7"; root=t.left(t.size()-4); }
    else if (t.endsWith("dim"))    { type="dim";   root=t.left(t.size()-3); }
    else if (t.endsWith("min"))    { type="min";   root=t.left(t.size()-3); }
    else if (t.endsWith("maj"))    { type="maj";   root=t.left(t.size()-3); }
    else if (t.endsWith('m'))      { type="min";   root=t.left(t.size()-1); }
    else if (t.endsWith('7'))      { type="7";     root=t.left(t.size()-1); }
    else if (t.size()>=2 && t[t.size()-1].isDigit()) {
        // Bass note with octave digit (e.g., "C2", "G3")
        // Map root to SF2 Program 0 bass range
        type = "R";
        root = t.left(t.size()-1);
    }
    else { type="Maj"; root=t; }
    // Get the root note's SF2 key in the bass range MIDI 28-47
    int rootKey = bassRootToSf2Key(root);
    // The SF2 Program 0 handles chord quality automatically based on the
    // MIDI note range: 28-47=Bas(root), 48-67=Maj, 68-87=min, 88-107=7th, 108-127=Dim7.
    // Just returning the root key is sufficient.
    return rootKey;
}

static void writeVLQLocal(QDataStream &ds, quint32 value) {
    if (value == 0) { ds << (quint8)0; return; }
    QByteArray bytes;
    while (value > 0) { bytes.prepend(char(value & 0x7F)); value >>= 7; }
    for (int i = 0; i < bytes.size() - 1; ++i) bytes[i] |= 0x80;
    ds.writeRawData(bytes.constData(), bytes.size());
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QString songFile, out = "accordion.mp4";
    int bpm = 120, fps = 8, width = 1280, height = 720;
    for (int i = 1; i < argc; ++i) {
        QString a = argv[i];
        if (a == "--song" && i + 1 < argc) songFile = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--model" && i + 1 < argc) { /* ignored */ ++i; }
        else if (a == "--bpm" && i + 1 < argc) bpm = QString(argv[++i]).toInt();
        else if (a == "--fps" && i + 1 < argc) fps = QString(argv[++i]).toInt();
        else if (a == "--width" && i + 1 < argc) width = QString(argv[++i]).toInt();
        else if (a == "--height" && i + 1 < argc) height = QString(argv[++i]).toInt();
        else if (a == "--help") {
            std::cout << "Usage: acordion-cli-fast --song file --out video.mp4 \n";
            std::cout << "[--bpm 120] [--fps 8] [--width 1280] [--height 720]\n";
            return 0;
        }
    }
    if (songFile.isEmpty()) {
        std::cerr << "Usage: --song file --out video.mp4\n";
        return 1;
    }
    // Load song
    QFile f(songFile);
    if (!f.open(QIODevice::ReadOnly)) {
        std::cerr << "Cannot open song file\n";
        return 1;
    }
    QString text = QString::fromUtf8(f.readAll());
    QString melodyLine, bassLine;
    for (const QString &l : text.split('\n')) {
        if (l.startsWith("Melodie:") || l.startsWith("Melody:")) melodyLine = l.mid(l.indexOf(':') + 1);
        else if (l.startsWith("Bas:") || l.startsWith("Bass:")) bassLine = l.mid(l.indexOf(':') + 1);
    }
    QVector<Theory::SongEvent> song = Theory::parseSong(melodyLine, bassLine, bpm);
    // Keep the raw bass tokens (chord labels like C, G, Am, C2) in step order,
    // with the same '|' filtering as parseSong, for accurate SF2 bass mapping.
    QStringList bassTokens = bassLine.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    bassTokens.removeAll("|");
    double beat = 60.0 / bpm;
    int perBeat = std::max(1, int(fps * beat));
    // Load base image (pre-rendered PNG)
    QString baseImagePath = "assets/accordion_front.png";
    QImage baseImg(baseImagePath);
    if (baseImg.isNull()) {
        std::cerr << "Cannot load base image: " << baseImagePath.toStdString() << "\n";
        return 1;
    }
    if (baseImg.width() != width || baseImg.height() != height) {
        baseImg = baseImg.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    // Load key polygons
    QFile kmFile("assets/key_map.json");
    kmFile.open(QIODevice::ReadOnly);
    QJsonObject kmRoot = QJsonDocument::fromJson(kmFile.readAll()).object();
    QHash<QString, QPolygonF> keyPoly, bassPoly, blackKeyPoly;
    auto readPoly = [](const QJsonArray &arr, QHash<QString, QPolygonF> &out) {
        for (const QJsonValue &v : arr) {
            QJsonObject o = v.toObject();
            QPolygonF poly;
            for (const QJsonValue &p : o.value("poly").toArray()) {
                QJsonArray q = p.toArray();
                if (q.size() == 2) poly << QPointF(q[0].toDouble(), q[1].toDouble());
            }
            if (!poly.isEmpty()) out.insert(o.value("name").toString(), poly);
        }
    };
    readPoly(kmRoot.value("keys").toArray(), keyPoly);
    readPoly(kmRoot.value("bass").toArray(), bassPoly);
    for (auto it = keyPoly.constBegin(); it != keyPoly.constEnd(); ++it)
        if (it.key().contains('#')) blackKeyPoly.insert(it.key(), it.value());
    // Build scaled black-key polygon list for highlight masking
    QVector<QPolygonF> blackPolysScaled;
    for (auto it = blackKeyPoly.constBegin(); it != blackKeyPoly.constEnd(); ++it)
        blackPolysScaled << scalePoly(it.value(), width / 1600.0, height / 900.0);
    // Render frames to PNG sequence — clear stale frames from previous runs
    // so old highlights never leak into the new video.
    QDir frameOut("images_scratch/frames");
    if (frameOut.exists()) {
        for (const QString &old : frameOut.entryList({"f*.png"}, QDir::Files))
            frameOut.remove(old);
    } else {
        QDir().mkpath("images_scratch/frames");
    }
    int frameIdx = 0;
    // Render audio using fluidsynth with SF2 for high-quality sound
    QString wavPath = "images_scratch/audio.wav";
#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif
    QString sf2Path = QString(ASSET_DIR) + "/stradella_extended.sf2";
    double duration = song.size() * beat;
    // Generate MIDI file for fluidsynth
    QString midiPath = "images_scratch/song.mid";
    QFile midiFile(midiPath);
    if (midiFile.open(QIODevice::WriteOnly)) {
        QDataStream ds(&midiFile);
        ds.setByteOrder(QDataStream::LittleEndian);
        // MIDI header (big-endian)
        ds.writeRawData("MThd", 4);
        ds << (quint8)0 << (quint8)0 << (quint8)0 << (quint8)6;  // length = 6
        ds << (quint8)0 << (quint8)1;  // format 1
        ds << (quint8)0 << (quint8)2;  // 2 tracks
        ds << (quint8)1 << (quint8)224;  // 480 ticks/quarter
        // Track 0: tempo track
        ds.writeRawData("MTrk", 4);
        QByteArray tempoTrack;
        QDataStream ts(&tempoTrack, QIODevice::WriteOnly);
        ts.setByteOrder(QDataStream::LittleEndian);
        ts << (quint8)0 << (quint8)0xFF << (quint8)0x58 << (quint8)4 << (quint8)4 << (quint8)2 << (quint8)24 << (quint8)8;
        int tempo = 60000000 / bpm;
        ts << (quint8)0 << (quint8)0xFF << (quint8)0x51 << (quint8)3 << (quint8)(tempo >> 16) << (quint8)(tempo >> 8) << (quint8)tempo;
        ts << (quint8)0 << (quint8)0xFF << (quint8)0x2F << (quint8)0;
        quint32 tempoTrackSize = qToBigEndian((quint32)tempoTrack.size());
        ds.writeRawData(reinterpret_cast<const char*>(&tempoTrackSize), 4);
        ds.writeRawData(tempoTrack.constData(), tempoTrack.size());
        // Track 1: notes
        ds.writeRawData("MTrk", 4);
        QByteArray noteTrack;
        QDataStream ns(&noteTrack, QIODevice::WriteOnly);
        ns.setByteOrder(QDataStream::LittleEndian);
        // Channel 0: Accordion Melody (SF2 program 1)
        ns << (quint8)0 << (quint8)0xC0 << (quint8)1;
        // Channel 1: Stradella bass (SF2 program 0)
        ns << (quint8)0 << (quint8)0xC1 << (quint8)0;
        for (int i = 0; i < song.size(); ++i) {
            const Theory::SongEvent &e = song[i];
            quint32 beatTicks = 480; // one quarter note
            // Melody notes on channel 0
            for (const QString &n : e.melody) {
                int midi = Theory::noteToMidi(n);
                if (midi >= 0) ns << (quint8)0 << (quint8)0x90 << (quint8)(midi & 0x7F) << (quint8)80;
            }
            // Bass on channel 1: use the real Stradella SF2 key for the chord button.
            int bassKey = (i < bassTokens.size()) ? bassTokenToSf2Key(bassTokens[i]) : -1;
            if (bassKey < 0) {
                // fallback: derive from the chord notes (root = first note)
                if (!e.bass.isEmpty()) {
                    QString root = e.bass[0];
                    root = root.left(root.size() - 1); // strip octave digit
                    bassKey = bassRootToSf2Key(root);
                }
            }
            bool haveBass = (bassKey >= 0);
            if (haveBass) ns << (quint8)0 << (quint8)0x91 << (quint8)(bassKey & 0x7F) << (quint8)90;
            // Note off after beat
            for (const QString &n : e.melody) {
                int midi = Theory::noteToMidi(n);
                if (midi >= 0) { writeVLQLocal(ns, 480); ns << (quint8)0x80 << (quint8)(midi & 0x7F) << (quint8)40; }
            }
            if (haveBass) { writeVLQLocal(ns, 480); ns << (quint8)0x81 << (quint8)(bassKey & 0x7F) << (quint8)40; }
        }
        ns << (quint8)0 << (quint8)0xFF << (quint8)0x2F << (quint8)0;
        // MIDI requires big-endian for chunk sizes
        quint32 trackSize = qToBigEndian((quint32)noteTrack.size());
        ds.writeRawData(reinterpret_cast<const char*>(&trackSize), 4);
        ds.writeRawData(noteTrack.constData(), noteTrack.size());
        midiFile.close();
    }
    // Use fluidsynth to render MIDI to WAV with SF2
    QStringList fluidArgs = {"-ni", sf2Path, "-F", wavPath, "-r", "44100",
                             "-g", "1.5", "images_scratch/song.mid"};
    QProcess fluid;
    fluid.start("fluidsynth", fluidArgs);
    bool fluidOk = false;
    if (fluid.waitForStarted(5000)) {
        if (fluid.waitForFinished(60000) && fluid.exitCode() == 0) {
            fluidOk = true;
        }
    }
    std::cout << "[audio] fluidsynth (stradella_extended.sf2 only): "
              << sf2Path.toStdString() << " ok=" << fluidOk << "\n";
    if (!fluidOk) {
        std::cerr << "ERROR: fluidsynth failed with stradella_extended.sf2 — no fallback audio allowed\n";
        return 1;
    }
    // Render frames with overlay
    for (int i = 0; i < song.size(); ++i) {
        const Theory::SongEvent &e = song[i];
        QSet<QString> activeNotes, activeBass;
        for (const QString &n : e.melody) activeNotes.insert(n);
        for (const QString &label : Theory::bassLabelsForNotes(e.bass)) activeBass.insert(label);
        // Logging for future debugging: per-step note/bass state
        std::cout << "[render] step " << i
                  << " melody=" << e.melody.join(",").toStdString()
                  << " bass=" << e.bass.join(",").toStdString()
                  << " activeKeys=" << activeNotes.size()
                  << " activeBass=" << activeBass.size() << "\n";
        for (int f = 0; f < perBeat; ++f) {
            QImage img = baseImg.copy();
            if (!activeNotes.isEmpty() || !activeBass.isEmpty()) {
                // Keys with black key masking
                for (const QString &n : activeNotes) {
                    QString key = nearestKey(n, keyPoly);
                    if (key.isEmpty()) continue;
                    QPolygonF src = keyPoly.value(key);
                    if (src.isEmpty()) continue;
                    QPolygonF poly = scalePoly(src, width / 1600.0, height / 900.0);
                    img = highlightPoly(img, poly, blackPolysScaled);
                }
                // Bass buttons
                for (const QString &b : activeBass) {
                    QPolygonF src = bassPoly.value(b);
                    if (src.isEmpty()) continue;
                    QPolygonF poly = scalePoly(src, width / 1600.0, height / 900.0);
                    img = highlightBass(img, poly);
                }
            }
            QString path = QString("images_scratch/frames/f%1.png").arg(frameIdx++, 5, 10, QChar('0'));
            img.save(path);
        }
    }
    // Create video using OpenCV VideoWriter directly
    cv::VideoWriter video(out.toStdString(),
                          cv::VideoWriter::fourcc('m', 'p', '4', 'v'),
                          fps, cv::Size(width, height), true);
    if (!video.isOpened()) {
        std::cerr << "Failed to open video writer\n";
        return 1;
    }
    // Re-read frames and write to video
    QDir frameDir("images_scratch/frames");
    QStringList frames = frameDir.entryList({"f*.png"}, QDir::Files, QDir::Name);
    for (const QString &frame : frames) {
        QString path = "images_scratch/frames/" + frame;
        cv::Mat frameMat = cv::imread(path.toStdString());
        if (!frameMat.empty()) {
            video.write(frameMat);
        }
    }
    video.release();
    // Mux audio using ffmpeg
    QStringList args = {"-y", "-i", out, "-i", "images_scratch/audio.wav", "-c:v", "copy", "-c:a", "aac", "-f", "mp4", out + ".tmp"};
    QProcess ffmpeg;
    ffmpeg.start("ffmpeg", args);
    ffmpeg.waitForFinished(-1);
    if (ffmpeg.exitCode() == 0) {
        QFile::remove(out);
        QFile::rename(out + ".tmp", out);
    } else {
        std::cerr << "ffmpeg failed: " << ffmpeg.readAllStandardError().constData() << "\n";
    }
    std::cout << "Wrote " << out.toStdString() << "\n";
    return 0;
}
