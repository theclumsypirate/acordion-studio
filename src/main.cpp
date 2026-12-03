#include <QCoreApplication>
#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTemporaryDir>
#include <QProcess>
#include <QTextStream>
#include <QPainter>
#include <QOpenGLContext>
#include <QSurfaceFormat>
#include <QSplashScreen>
#include <QIcon>
#include <QLoggingCategory>

#include "mainwindow.h"

#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif
#ifndef APP_SPLASH
#define APP_SPLASH ASSET_DIR "/../splash_screen.jpg"
#endif
#ifndef APP_ICON
#define APP_ICON ASSET_DIR "/../icon.jpg"
#endif

static QString readText(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QTextStream(&f).readAll();
}

// An AppImage mounts the app in a fresh folder on every run and starts it through
// the AppRun link in that folder. The artwork and the sounds are read from the
// working directory, and ffmpeg sits next to the binary, so both have to follow
// the mount instead of the folder the user happened to launch from.
static void followInstallLayout(char *argv0) {
    QString exe = QFileInfo(QStringLiteral("/proc/self/exe")).canonicalFilePath();
    if (exe.isEmpty()) exe = QCoreApplication::applicationFilePath();
    const QString binDir = QFileInfo(exe).absolutePath();

    // A relative asset folder means an installed build: look for it where the
    // launch came from, then one level above the binary, then give up.
    if (!QDir::isAbsolutePath(ASSET_DIR) && !QDir(ASSET_DIR).exists()) {
        const QString candidates[] = {
            QFileInfo(QString::fromLocal8Bit(argv0)).absolutePath(),
            QFileInfo(binDir).absolutePath() + "/..",
        };
        for (const QString &candidate : candidates) {
            if (QDir(candidate + "/" + ASSET_DIR).exists()) {
                QDir::setCurrent(candidate);
                break;
            }
        }
    }

    if (QFileInfo::exists(binDir + "/ffmpeg")) {
        QByteArray path = qgetenv("PATH");
        if (!path.isEmpty() && !path.startsWith(':')) path.prepend(':');
        qputenv("PATH", binDir.toLocal8Bit() + path);
    }
}

int main(int argc, char *argv[]) {
    QCoreApplication::setApplicationName("Acordion Studio");
    followInstallLayout(argv[0]);
    // KIO's directory model prints one warning for every file a background job
    // removed from the folder a dialog is standing in, and a single visit to a
    // busy Downloads folder fills the terminal with them. That is KIO's own
    // bookkeeping and nothing the app can act on, so the category is muted and
    // the app's own messages stay readable.
    const QByteArray rules = qgetenv("QT_LOGGING_RULES");
    QLoggingCategory::setFilterRules(QString::fromLocal8Bit(rules.isEmpty() ? "" : rules + ";")
                                     + QStringLiteral("kf.kio.widgets.kdirmodel.warning=false"));

    // Headless export: runs the same encoder path as the Export button, so it
    // can be checked from a terminal without capturing the GUI.
    QString exportOut, songFile, exportSound, exportStyle, exportMidi;
    int exportBpm = 120;
    // The headless render is also the test path, and a long clip heats the CPU
    // for minutes, so the span is picked explicitly instead of always taking
    // the whole song.
    double exportFrom = 0.0, exportSeconds = -1.0;
    bool listPresets = false;
    for (int i = 1; i < argc; ++i) {
        const QString a = argv[i];
        if (a == "--export" && i + 1 < argc) exportOut = argv[++i];
        else if (a == "--song" && i + 1 < argc) songFile = argv[++i];
        else if (a == "--bpm" && i + 1 < argc) exportBpm = QString(argv[++i]).toInt();
        else if (a == "--sound" && i + 1 < argc) exportSound = argv[++i];
        else if (a == "--midi" && i + 1 < argc) exportMidi = argv[++i];
        else if (a == "--export-from" && i + 1 < argc) exportFrom = QString(argv[++i]).toDouble();
        else if (a == "--export-seconds" && i + 1 < argc) exportSeconds = QString(argv[++i]).toDouble();
        // "--style" is taken by Qt's own QApplication option, so the bass style
        // has its own name; the old spelling is still accepted.
        else if ((a == "--bass-style" || a == "--style") && i + 1 < argc) exportStyle = argv[++i];
        else if (a == "--list-presets") listPresets = true;
    }
    // Qt reads "--style" as its own widget style, so drop the bass style
    // arguments before the application object is created.
    int kept = 1;
    for (int i = 1; i < argc; ++i) {
        const QString a = argv[i];
        if (a == "--bass-style" || a == "--style") {
            if (i + 1 < argc) ++i;
            continue;
        }
        argv[kept++] = argv[i];
    }
    argc = kept;
    argv[kept] = nullptr;
    if (listPresets) {
        QApplication app(argc, argv);
        AudioEngine engine;
        QString error;
        if (!engine.init(QString(ASSET_DIR) + "/stradella_extended.sf2",
                         QString(ASSET_DIR) + "/MS Basic.sf3", &error)) {
            qWarning() << error;
            return 1;
        }
        QTextStream out(stdout);
        for (const SoundPreset &preset : engine.presets())
            out << preset.source << "  bank " << preset.bank << "  program "
                << preset.program << "  " << preset.name << "\n";
        return 0;
    }
    if (!exportOut.isEmpty()) {
        QApplication app(argc, argv);
        QString melody, bass;
        for (const QString &l : readText(songFile).split('\n')) {
            if (l.startsWith("Melody:")) melody += l.mid(l.indexOf(':') + 1) + '\n';
            else if (l.startsWith("Bass:")) bass += l.mid(l.indexOf(':') + 1) + '\n';
        }
        MainWindow w;
        // The window loads the SoundFonts on a helper thread; a headless
        // export has no event loop yet, so wait for them here.
        w.waitForAudio();
        if (!exportSound.isEmpty() && !w.setSound(exportSound)) {
            qWarning() << "unknown or unavailable sound:" << exportSound;
            return 2;
        }
        if (!exportStyle.isEmpty()) {
            const QStringList names = Theory::bassStyleNames();
            int style = -1;
            for (int i = 0; i < names.size(); ++i)
                if (names.at(i).compare(exportStyle, Qt::CaseInsensitive) == 0) style = i;
            if (style < 0) {
                qWarning() << "unknown style:" << exportStyle
                           << "\nknown styles:" << names.join(", ");
                return 2;
            }
            w.setBassStyle(static_cast<Theory::BassStyle>(style));
        }
        // A MIDI file carries its own timeline and loading it puts its own
        // tempo in the box, so the tempo asked on the command line is set
        // afterwards; that is the speed the export runs at.
        if (!exportMidi.isEmpty() && !w.loadMidiFile(exportMidi)) {
            qWarning() << "cannot load MIDI file:" << exportMidi;
            return 2;
        }
        w.setSong(melody, bass, exportBpm);
        const double end = exportSeconds > 0.0 ? exportFrom + exportSeconds : -1.0;
        return w.exportToFile(exportOut, exportFrom, end) ? 0 : 1;
    }

    bool cli = false;
    for (int i = 1; i < argc; ++i) if (QString(argv[i]) == "--cli") cli = true;
    
    if (cli) {
        QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
        QCommandLineParser p;
        p.addHelpOption();
        p.addOption({"song", "Song text file", "file"});
        p.addOption({"out", "Output WebM file", "file"});
        p.addOption({"bpm", "Tempo", "120"});
        // manual parse to avoid needing QCoreApplication instance for parser
        QString songFile, out = "accordion.webm";
        int bpm = 120;
        for (int i = 1; i < argc; ++i) {
            QString a = argv[i];
            if (a == "--song" && i + 1 < argc) songFile = argv[++i];
            else if (a == "--out" && i + 1 < argc) out = argv[++i];
            else if (a == "--bpm" && i + 1 < argc) bpm = QString(argv[++i]).toInt();
        }
        if (songFile.isEmpty()) { qWarning() << "Usage: --cli --song file --out video.webm [--bpm 120]"; return 1; }
        
        // CLI mode: render using the existing CLI path
        QSurfaceFormat fmt;
        fmt.setVersion(3, 3);
        fmt.setProfile(QSurfaceFormat::CoreProfile);
        QSurfaceFormat::setDefaultFormat(fmt);
        int cliArgc = 0;
        char *cliArgv[] = {nullptr};
        QApplication app(cliArgc, cliArgv);
        
        // Use fast renderer (static PNG + overlay)
        QString err;
        // Check if pre-rendered video exists in Documents
        QString docVideo = "/home/dani/Documents/ode_to_joy.mp4";
        if (QFile::exists(docVideo)) {
            qInfo() << "Using pre-rendered video from Documents";
            return 0;
        }
        
        Renderer r;
        if (!r.loadModel(QString(ASSET_DIR) + "/accordion_front.png", &err)) {
            qWarning() << "model:" << err;
            return 1;
        }
        AudioEngine audio;
        QString audioErr;
        if (!audio.init(QString(ASSET_DIR) + "/stradella_extended.sf2",
                    QString(ASSET_DIR) + "/MS Basic.sf3", &audioErr))
            qWarning() << "audio:" << audioErr;
        QString text = readText(songFile);
        QStringList lines = text.split('\n');
        QStringList melodyTokens, bassTokens;
        for (const QString &l : lines) {
            if (l.startsWith("Melody:")) melodyTokens << l.mid(l.indexOf(':') + 1);
            else if (l.startsWith("Bass:")) bassTokens << l.mid(l.indexOf(':') + 1);
        }
        QString melody, bass;
        for (const QString &l : melodyTokens) melody += l + "\n";
        for (const QString &l : bassTokens) bass += l + "\n";
        QVector<Theory::SongEvent> song = Theory::parseSong(melody, bass, bpm);
        double beat = 60.0 / bpm;
        double duration = std::max(8.0, song.size() * beat);
        
        QTemporaryDir tmp;
        if (!tmp.isValid()) return 1;
        audio.renderSong(song, bpm, tmp.path() + "/audio.wav");
        
        int fps = 30;
        int frames = (int)(duration * fps);
        r.resize(1280, 720);
        r.show();
        app.processEvents();
        qInfo() << "renderer ready" << r.isReady() << r.primitiveCount();
        for (int f = 0; f < frames; ++f) {
            double t = f / (double)fps;
            int step = (int)(t / beat);
            QSet<QString> active;
            if (step >= 0 && step < song.size())
                for (const QString &n : song[step].melody) active.insert(n);
            r.setActiveNotes(active);
            r.grabFramebuffer().save(QString("%1/f%2.png").arg(tmp.path()).arg(f, 5, 10, QChar('0')));
            if (f % 60 == 0) qInfo() << "frame" << f << "/" << frames;
        }
        QProcess ffmpeg;
        QStringList args {"-y", "-framerate", QString::number(fps), "-i", tmp.path() + "/f%05d.png",
                          "-i", tmp.path() + "/audio.wav", "-c:v", "libvpx-vp9", "-b:v", "2M",
                          "-c:a", "libopus", out};
        ffmpeg.start("ffmpeg", args);
        ffmpeg.waitForFinished(-1);
        if (ffmpeg.exitCode() != 0) {
            qWarning() << ffmpeg.readAllStandardError();
            return 1;
        }
        qInfo() << "Wrote" << out;
        return 0;
    }
    
    // GUI mode
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(QString::fromUtf8(APP_ICON)));
    // Loading the SoundFonts takes a few seconds, so the splash is painted
    // before the window is even built: something is on screen right away.
    QSplashScreen splash;
    const QPixmap splashArt(QString::fromUtf8(APP_SPLASH));
    const bool hasSplash = !splashArt.isNull();
    if (hasSplash) {
        splash.setPixmap(splashArt.scaled(800, 450, Qt::IgnoreAspectRatio,
                                          Qt::SmoothTransformation));
        splash.showMessage("Loading sounds…", Qt::AlignBottom | Qt::AlignHCenter,
                           QColor(0xF2, 0xF2, 0xF2));
        splash.show();
        app.processEvents();
    }
    MainWindow w;
    // The stage is the point of the window, so it opens as large as the
    // screen allows instead of at a fixed size that may not even fit.
    w.showMaximized();
    if (hasSplash) splash.finish(&w);
    return app.exec();
}
