// Pure CLI video capture: EGL surfaceless (no GUI, no xvfb), works on Wayland.
#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QProcess>
#include <QTextStream>
#include <QSet>
#include <QStringList>
#include <QImage>
#include <cmath>
#include <cstdio>
#include "offscreen.h"
#include "audio.h"
#include "theory.h"

#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif

static QString readText(const QString &p) {
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QTextStream(&f).readAll();
}

int main(int argc, char **argv) {
    QString songFile, out = "accordion.webm", still;
    // The renderer draws the pre-rendered artwork PNG; no 3D model is loaded.
    const QString artwork = QString(ASSET_DIR) + "/accordion_front.png";
    float squeeze = 1.0f, yaw = 0.f, pitch = 0.f, dist = 3.8f;
    int bpm = 120, width = 1280, height = 720, fps = 30;
    for (int i = 1; i < argc; ++i) {
        QString a = argv[i];
        if (a == "--song" && i + 1 < argc) songFile = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--bpm" && i + 1 < argc) bpm = QString(argv[++i]).toInt();
        else if (a == "--width" && i + 1 < argc) width = QString(argv[++i]).toInt();
        else if (a == "--height" && i + 1 < argc) height = QString(argv[++i]).toInt();
        else if (a == "--fps" && i + 1 < argc) fps = QString(argv[++i]).toInt();
        else if (a == "--still" && i + 1 < argc) still = argv[++i];
        else if (a == "--squeeze" && i + 1 < argc) squeeze = QString(argv[++i]).toFloat();
        else if (a == "--yaw" && i + 1 < argc) yaw = QString(argv[++i]).toFloat();
        else if (a == "--pitch" && i + 1 < argc) pitch = QString(argv[++i]).toFloat();
        else if (a == "--dist" && i + 1 < argc) dist = QString(argv[++i]).toFloat();
        else if (a == "--help") {
            printf("Usage: acordion-capture --song file --out video.webm [--bpm 120] [--width 1280] [--height 720] [--fps 30]\n");
            return 0;
        }
    }
    if (songFile.isEmpty()) {
        fprintf(stderr, "--song is required\n");
        return 1;
    }

    QString err;
    OffscreenRenderer renderer;
    bool showMarkers = true;
    for (int i = 1; i < argc; ++i) if (QString(argv[i]) == QLatin1String("--no-markers")) showMarkers = false;
    renderer.setShowMarkers(showMarkers);
    renderer.setSqueeze(squeeze);
    renderer.setCamera(yaw, pitch, dist);
    if (!renderer.init(artwork, width, height, &err)) {
        fprintf(stderr, "render init: %s\n", qPrintable(err));
        return 1;
    }
    renderer.loadMarkers(QString(ASSET_DIR) + "/markers.json");
    AudioEngine audio;
    QString audioErr;
    if (!audio.init(QString(ASSET_DIR) + "/stradella_extended.sf2",
                    QString(ASSET_DIR) + "/MS Basic.sf3", &audioErr))
        fprintf(stderr, "audio: %s\n", qPrintable(audioErr));

    QStringList lines = readText(songFile).split('\n');
    QString melody, bass;
    for (const QString &l : lines) {
        if (l.startsWith("Melody:")) melody = l.mid(l.indexOf(':') + 1);
        else if (l.startsWith("Bass:")) bass = l.mid(l.indexOf(':') + 1);
    }
    QVector<Theory::SongEvent> song = Theory::parseSong(melody, bass, bpm);
    double beat = 60.0 / bpm;
    double duration = std::max(2.0, song.size() * beat);

    if (!still.isEmpty()) {
        QSet<QString> active, bassNotes;
        if (!song.isEmpty()) {
            for (const QString &n : song[0].melody) active.insert(n);
            for (const QString &l : Theory::bassLabelsForNotes(song[0].bass)) bassNotes.insert(l);
        }
        if (!renderer.renderFrame(active, bassNotes).save(still)) {
            fprintf(stderr, "cannot save %s\n", qPrintable(still));
            return 1;
        }
        printf("Wrote %s\n", qPrintable(still));
        return 0;
    }

    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    audio.renderSong(song, bpm, tmp.path() + "/audio.wav");

    int frames = (int)(duration * fps);
    for (int f = 0; f < frames; ++f) {
        int step = (int)((f / (double)fps) / beat);
        QSet<QString> active, bassNotes;
        if (step >= 0 && step < song.size()) {
            for (const QString &n : song[step].melody) active.insert(n);
            for (const QString &l : Theory::bassLabelsForNotes(song[step].bass)) bassNotes.insert(l);
        }
        QImage img = renderer.renderFrame(active, bassNotes);
        img.save(QString("%1/f%2.png").arg(tmp.path()).arg(f, 5, 10, QChar('0')));
        if (f % 60 == 0) printf("frame %d/%d\n", f, frames);
    }

    QProcess ffmpeg;
    QStringList args {"-y", "-framerate", QString::number(fps), "-i", tmp.path() + "/f%05d.png",
                      "-i", tmp.path() + "/audio.wav",
                      // libvpx needs even frame dimensions; --width/--height
                      // are free-form, so round down here.
                      "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2",
                      "-c:v", "libvpx-vp9", "-b:v", "2M",
                      "-c:a", "libopus", out};
    ffmpeg.start("ffmpeg", args);
    ffmpeg.waitForFinished(-1);
    if (ffmpeg.exitCode() != 0) {
        fprintf(stderr, "%s\n", ffmpeg.readAllStandardError().constData());
        return 1;
    }
    printf("Wrote %s\n", qPrintable(out));
    return 0;
}
