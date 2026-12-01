#include "f3d_widget.h"
#include "f3d_renderer.h"
#include "audio.h"
#include "theory.h"
#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSet>
#include <QDir>
#include <QProcess>
#include <QTimer>
#include <QTemporaryDir>
#include <QPainter>
#include <QPen>
#include <iostream>
#include <memory>
#include <cmath>

struct SongEvent {
    QStringList melody;
    QStringList bass;
};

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

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    QString songFile, out = "accordion.mp4", model;
    int bpm = 120, fps = 8, width = 1280, height = 720;

    for (int i = 1; i < argc; ++i) {
        QString a = argv[i];
        if (a == "--song" && i + 1 < argc) songFile = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--model" && i + 1 < argc) model = argv[++i];
        else if (a == "--bpm" && i + 1 < argc) bpm = QString(argv[++i]).toInt();
        else if (a == "--fps" && i + 1 < argc) fps = QString(argv[++i]).toInt();
        else if (a == "--width" && i + 1 < argc) width = QString(argv[++i]).toInt();
        else if (a == "--height" && i + 1 < argc) height = QString(argv[++i]).toInt();
        else if (a == "--help") {
            std::cout << "Usage: acordeon-cli --song file --out video.mp4 "
                         "[--model path] [--bpm 120] [--fps 8] [--width 1600] [--height 900]\n";
            return 0;
        }
    }

    if (songFile.isEmpty() || model.isEmpty()) {
        std::cerr << "Usage: --song file --out video.mp4 --model path\n";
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
        if (l.startsWith("Melodie:") || l.startsWith("Melody:"))
            melodyLine = l.mid(l.indexOf(':') + 1);
        else if (l.startsWith("Bas:") || l.startsWith("Bass:"))
            bassLine = l.mid(l.indexOf(':') + 1);
    }

    QVector<Theory::SongEvent> song = Theory::parseSong(melodyLine, bassLine, bpm);
    double beat = 60.0 / bpm;
    int perBeat = std::max(1, int(fps * beat));

    // Create F3D widget
    F3DWidget widget;
    widget.resize(width, height);
    QString err;
    if (!widget.loadModel(model, &err)) {
        std::cerr << "Failed to load model: " << err.toStdString() << "\n";
        return 1;
    }

    // Prepare temp directory (keep alive until ffmpeg finishes)
    std::unique_ptr<QTemporaryDir> tmp = std::make_unique<QTemporaryDir>();
    if (!tmp->isValid()) return 1;
    QString frameDir = tmp->path() + "/frames";
    QDir().mkpath(frameDir);

    // Audio - use fluidsynth with SF2 for high-quality sound
    QString sf2Path = QCoreApplication::applicationDirPath() + "/../assets/stradella_extended.sf2";
    QString wavPath = frameDir + "/audio.wav";
    QString midiPath = frameDir + "/song.mid";
    double duration = song.size() * beat;
    
    // Generate MIDI file for the song
    QFile midiFile(midiPath);
    if (midiFile.open(QIODevice::WriteOnly)) {
        QDataStream ds(&midiFile);
        ds.setByteOrder(QDataStream::LittleEndian);
        
        // MIDI header chunk
        ds.writeRawData("MThd", 4);
        ds << (quint32)6 << (quint16)1 << (quint16)2 << (quint16)480; // format 1, 2 tracks, 480 ticks/quarter
        
        // Track 0: tempo track
        ds.writeRawData("MTrk", 4);
        QByteArray tempoTrack;
        QDataStream ts(&tempoTrack, QIODevice::WriteOnly);
        ts.setByteOrder(QDataStream::LittleEndian);
        // Time signature
        ts << (quint8)0 << (quint8)0xFF << (quint8)0x58 << (quint8)4 << (quint8)4 << (quint8)2 << (quint8)24 << (quint8)8;
        // Tempo: 120 BPM = 500000 microseconds per quarter note
        int tempo = 60000000 / bpm;
        ts << (quint8)0 << (quint8)0xFF << (quint8)0x51 << (quint8)3 
           << (quint8)(tempo >> 16) << (quint8)(tempo >> 8) << (quint8)tempo;
        // End of track
        ts << (quint8)0 << (quint8)0xFF << (quint8)0x2F << (quint8)0;
        ds << (quint32)tempoTrack.size();
        ds.writeRawData(tempoTrack.constData(), tempoTrack.size());
        
        // Track 1: melody + bass notes
        ds.writeRawData("MTrk", 4);
        QByteArray noteTrack;
        QDataStream ns(&noteTrack, QIODevice::WriteOnly);
        ns.setByteOrder(QDataStream::LittleEndian);
        
        quint32 currentTick = 0;
        int ticksPerBeat = 480;
        
        // Program change for channel 0 (melody) - accordion
        ns << (quint8)0 << (quint8)0xC0 << (quint8)20; // 20 = accordion
        // Program change for channel 1 (bass) - accordion bass
        ns << (quint8)0 << (quint8)0xC1 << (quint8)20;
        
        for (int i = 0; i < song.size(); ++i) {
            const Theory::SongEvent &e = song[i];
            quint32 beatTicks = ticksPerBeat;
            
            // Melody notes on channel 0
            for (const QString &n : e.melody) {
                int midi = noteToMidi(n);
                if (midi >= 0) {
                    ns << (quint8)0 << (quint8)0x90 << (quint8)(midi & 0x7F) << (quint8)80; // note on, velocity 80
                }
            }
            // Bass notes on channel 1
            for (const QString &b : e.bass) {
                int midi = noteToMidi(b);
                if (midi >= 0) {
                    ns << (quint8)0 << (quint8)0x91 << (quint8)(midi & 0x7F) << (quint8)90; // note on, velocity 90
                }
            }
            // Note off after beat
            for (const QString &n : e.melody) {
                int midi = noteToMidi(n);
                if (midi >= 0) {
                    ns << (quint8)beatTicks << (quint8)0x80 << (quint8)(midi & 0x7F) << (quint8)40;
                }
            }
            for (const QString &b : e.bass) {
                int midi = noteToMidi(b);
                if (midi >= 0) {
                    ns << (quint8)beatTicks << (quint8)0x81 << (quint8)(midi & 0x7F) << (quint8)40;
                }
            }
            currentTick += beatTicks;
        }
        
        // End of track
        ns << (quint8)0 << (quint8)0xFF << (quint8)0x2F << (quint8)0;
        
        ds << (quint32)noteTrack.size();
        ds.writeRawData(noteTrack.constData(), noteTrack.size());
        midiFile.close();
    }
    

    // Load key_map for overlay
    QFile kmFile(QString("assets/key_map.json"));
    kmFile.open(QIODevice::ReadOnly);
    QJsonObject kmRoot = QJsonDocument::fromJson(kmFile.readAll()).object();
    QHash<QString, QPolygonF> keyPoly, bassPoly;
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

    // Render frames using synchronous F3D render
    int frameIdx = 0;
    for (int i = 0; i < song.size(); ++i) {
        const Theory::SongEvent &e = song[i];
        QSet<QString> activeNotes, activeBass;
        for (const QString &n : e.melody) activeNotes.insert(n);
        for (const QString &b : e.bass) activeBass.insert(b);

        for (int f = 0; f < perBeat; ++f) {
            // Synchronous F3D render with current active notes/bass
            QString err;
            QImage img = F3DRenderer::renderStillExSync(model, 0.f, 0.f, 11.f, width, height, &err);
            if (img.isNull()) {
                std::cerr << "F3D render failed: " << err.toStdString() << "\n";
                continue;
            }

            // Apply overlay on the rendered image
            QImage imgWithOverlay = img;
            if (!activeNotes.isEmpty() || !activeBass.isEmpty()) {
                QPainter p(&imgWithOverlay);
                p.setRenderHint(QPainter::Antialiasing, true);
                // Keys
                for (const QString &n : activeNotes) {
                    QPolygonF src = keyPoly.value(n);
                    if (src.isEmpty()) continue;
                    QPolygonF poly;
                    double sx = img.width() / 1600.0, sy = img.height() / 900.0;
                    for (const QPointF &q : src) poly << QPointF(q.x() * sx, q.y() * sy);
                    QRectF r = poly.boundingRect();
                    QPointF c = r.center();
                    QPolygonF glow;
                    for (const QPointF &q : poly)
                        glow << QPointF(c.x() + (q.x() - c.x()) * 1.05,
                                        c.y() + (q.y() - c.y()) * 1.07);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(170, 210, 255, 20));
                    p.drawPolygon(glow);
                    QPolygonF shadow;
                    for (const QPointF &q : poly)
                        shadow << QPointF(q.x(), q.y() + 2);
                    p.setBrush(QColor(15, 30, 50, 30));
                    p.drawPolygon(shadow);
                    QPolygonF tight;
                    QPointF cc = r.center();
                    for (const QPointF &q : poly)
                        tight << QPointF(cc.x() + (q.x() - cc.x()) * 0.96,
                                         cc.y() + (q.y() - cc.y()) * 0.98);
                    QLinearGradient grad(r.topLeft(), r.bottomLeft());
                    grad.setColorAt(0.0, QColor(180, 210, 255, 18));
                    grad.setColorAt(0.55, QColor(210, 230, 255, 28));
                    grad.setColorAt(1.0, QColor(210, 240, 255, 36));
                    p.setBrush(grad);
                    p.setPen(QPen(QColor(240, 248, 255, 45), 1.0));
                    p.drawPolygon(tight);
                    p.setPen(QPen(QColor(240, 248, 255, 45), 1.0));
                    p.drawLine(tight[0], tight[1]);
                }
                // Bass buttons
                for (const QString &b : activeBass) {
                    QPolygonF src = bassPoly.value(b);
                    if (src.isEmpty()) continue;
                    QPolygonF poly;
                    double sx = img.width() / 1600.0, sy = img.height() / 900.0;
                    for (const QPointF &q : src) poly << QPointF(q.x() * sx, q.y() * sy);
                    QRectF r = poly.boundingRect();
                    QPointF c = r.center();
                    double r2 = std::max(4.0, r.width() * 0.5);
                    p.setPen(QColor(0, 170, 255, 210));
                    p.setBrush(QColor(0, 170, 255, 85));
                    p.drawEllipse(r.center(), r2, r2);
                }
            }

            QString path = QString("%1/f%2.png").arg(frameDir).arg(frameIdx++, 5, 10, QChar('0'));
            bool ok = imgWithOverlay.save(path);
            if (!ok) std::cerr << "Failed to save: " << path.toStdString() << "\n";
        }
    }

    // ffmpeg
    QStringList args = {"-y", "-framerate", QString::number(fps),
                        "-i", frameDir + "/f%05d.png",
                        "-i", wavPath,
                        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20",
                        "-c:a", "aac", "-shortest", out};
    QProcess ffmpeg;
    ffmpeg.start("ffmpeg", args);
    ffmpeg.waitForFinished(-1);
    if (ffmpeg.exitCode() != 0) {
        std::cerr << ffmpeg.readAllStandardError().constData() << "\n";
        return 1;
    }

    std::cout << "Wrote " << out.toStdString() << "\n";
    return 0;
}