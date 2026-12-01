#include "mainwindow.h"
#include <QApplication>
#include <QWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QProcess>
#include <QTextStream>
#include <QElapsedTimer>
#include <algorithm>

#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Acordion Studio");
    resize(1600, 1000);
    QString err, modelError;
    m_renderer = new Renderer(this);
    if (!m_renderer->loadModel(QString(ASSET_DIR) + "/accordion_front.png", &modelError))
        err = modelError;
    QString audioError;
    // m_audio.loadSamples removed - SF2 only (using built-in SF2 synthesis)
    // m_audio.startLive removed - SF2 only (using real-time synthesis disabled)

    QWidget *central = new QWidget(this);
    QHBoxLayout *root = new QHBoxLayout(central);
    root->addWidget(m_renderer, 1);

    QWidget *panel = new QWidget(central);
    QVBoxLayout *v = new QVBoxLayout(panel);
    m_melody = new QPlainTextEdit(panel);
    m_melody->setPlainText("do mi sol do5 | mi sol do5 re mi re do");
    m_melody->setMaximumHeight(90);
    m_bassLine = new QPlainTextEdit(panel);
    m_bassLine->setPlainText("C  -  G  C  | -  G C G C");
    m_bassLine->setMaximumHeight(90);
    v->addWidget(new QLabel("Melody:", panel));
    v->addWidget(m_melody);
    v->addWidget(new QLabel("Bass:", panel));
    v->addWidget(m_bassLine);

    QScrollArea *scroll = new QScrollArea(panel);
    scroll->setWidgetResizePolicy(QScrollArea::AdjustIgnored);

    root->addWidget(panel);
    setCentralWidget(central);

    m_play = new QPushButton("Play", panel);
    QPushButton *stopBtn = new QPushButton("Stop", panel);
    m_bpm = new QSpinBox(panel);
    m_bpm->setRange(40, 240);
    m_bpm->setValue(120);
    m_status = new QLabel(panel);

    v->addWidget(m_bpm);
    v->addWidget(m_play);
    v->addWidget(stopBtn);
    v->addWidget(m_status);

    connect(m_play, &QPushButton::clicked, this, &MainWindow::play);
    connect(stopBtn, &QPushButton::clicked, this, &MainWindow::stop);
    connect(&m_timer, &QTimer::timeout, this, &MainWindow::tick);
    if (!err.isEmpty()) err += " | ";
    m_status->setText(err + QString("Samples: %1 | ready").arg(m_audio.sampleCount()));
}

MainWindow::~MainWindow() { m_audio.stopLive(); }

void MainWindow::keyPressEvent(QKeyEvent *e) {
    static const QString lower = "zsxdcvgbhnjm";
    static const QString upper = "q2w3er5t6y7u";
    QString k = e->text().toLower();
    int idx = lower.indexOf(k);
    if (idx >= 0) {
        QString note = Theory::midiToNote(60 + idx);
        if (!m_held.contains(note)) { m_held.insert(note); m_audio.noteOn(note); m_renderer->setActiveNotes(m_held); }
        return;
    }
    idx = upper.indexOf(k);
    if (idx >= 0) {
        QString note = Theory::midiToNote(72 + idx);
        if (!m_held.contains(note)) { m_held.insert(note); m_audio.noteOn(note); m_renderer->setActiveNotes(m_held); }
        return;
    }
    if (e->key() == Qt::Key_Space) stop();
}

void MainWindow::keyReleaseEvent(QKeyEvent *e) {
    QString k = e->text().toLower();
    QString note;
    int idx = QString("zsxdcvgbhnjm").indexOf(k);
    if (idx >= 0) note = Theory::midiToNote(60 + idx);
    idx = QString("q2w3er5t6y7u").indexOf(k);
    if (idx >= 0) note = Theory::midiToNote(72 + idx);
    if (!note.isEmpty()) { m_held.remove(note); m_audio.noteOff(note); m_renderer->setActiveNotes(m_held); }
}

void MainWindow::stop() {
    m_timer.stop();
    m_audio.allOff();
    m_renderer->setActiveNotes({});
    m_renderer->setActiveBass({});
    m_status->setText("Stopped");
}

void MainWindow::tick() {
    if (m_step >= m_song.size()) { stop(); return; }
    const Theory::SongEvent &e = m_song[m_step];
    QSet<QString> active;
    for (const QString &n : e.melody) { m_audio.noteOn(n); active.insert(n); }
    bool haveBass = e.bass.size() == 1 && e.bass[0].contains(':');
    if (!haveBass) for (const QString &n : e.bass) m_audio.noteOn(n, 0.7f);
    m_renderer->setActiveNotes(active);
    QTimer::singleShot((int)(60000 / m_bpm->value() * 0.85), this, [this]() {
        m_audio.allOff(); this->m_renderer->setActiveNotes({}); this->m_renderer->setActiveBass({});
    });
    ++m_step;
}

void MainWindow::play() {
    stop();
    m_song = Theory::parseSong(m_melody->toPlainText(), m_bassLine->toPlainText());
    m_step = 0;
    m_timer.start(60000 / m_bpm->value());
    m_status->setText("Playing…");
}

void MainWindow::exportVideo() {
    QString out = QFileDialog::getSaveFileName(this, "Export WebM", "accordion.webm", "WebM (*.webm)");
    if (out.isEmpty()) return;
    m_status->setText("Rendering…");
    QApplication::processEvents();
    QTemporaryDir tmp;
    if (!tmp.isValid()) return;
    double beatSec = 60.0 / m_bpm->value();
    double duration = m_song.isEmpty() ? 8.0 : m_song.size() * beatSec;
    m_audio.allOff();
    m_audio.renderWav(tmp.path() + "/audio.wav", 44100, duration + 1.0);
    int fps = 30;
    int frames = (int)(duration * fps);
    for (int f = 0; f < frames; ++f) {
        double t = f / (double)fps;
        int step = (int)(t / beatSec);
        QSet<QString> active;
        if (step >= 0 && step < m_song.size())
            for (const QString &n : m_song[step].melody) active.insert(n);
        m_renderer->setActiveNotes(active);
        m_renderer->repaint();
        m_renderer->grabFramebuffer().save(QString("%1/frame%2.png").arg(tmp.path()).arg(f, 4, 10, QChar('0')));
    }
    QProcess ffmpeg;
    QStringList args {"-y", "-framerate", QString::number(fps), "-i", tmp.path() + "/frame%04d.png",
                      "-i", tmp.path() + "/audio.wav", "-c:v", "libvpx-vp9", "-b:v", "2M",
                      "-c:a", "libopus", out};
    ffmpeg.start("ffmpeg", args);
    ffmpeg.waitForFinished(-1);
    m_status->setText(ffmpeg.exitCode() == 0 ? "Exported " + out : "ffmpeg failed");
}