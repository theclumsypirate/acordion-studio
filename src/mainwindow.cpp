#include "mainwindow.h"
#include <QApplication>
#include <QWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QGridLayout>
#include <QKeyEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QProcess>
#include <QDir>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QStackedWidget>
#include <QSlider>
#include <QSettings>
#include <QShortcut>
#include <QFrame>
#include <QKeySequence>
#include <algorithm>

#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif

#include "renderer.h"
#include "audio.h"
#include "theory.h"

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Acordeon Studio");
    resize(1560, 960);
    setMinimumSize(1180, 720);

    QSettings settings("Acordeon", "Studio");
    const bool dark = settings.value("appearance/dark", true).toBool();
    const QString accentHex = settings.value("appearance/accent", "#4F9DFF").toString();

    Fluent::install(qApp, dark);
    Fluent::setAccent(QColor(accentHex));

    QString modelError;
    m_renderer = new Renderer(this);
    const bool modelOk = m_renderer->loadModel(QString(ASSET_DIR) + "/accordion_front.png", &modelError);

    QString audioError;
    const bool audioOk = m_audio.init(QString(ASSET_DIR) + "/stradella_extended.sf2", &audioError);
    if (audioOk) m_audio.startLive();

    Fluent::Mica *root = new Fluent::Mica(this);
    setCentralWidget(root);
    QHBoxLayout *row = new QHBoxLayout(root);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(buildSidebar());

    QFrame *divider = new QFrame(root);
    divider->setObjectName("divider");
    divider->setFixedWidth(1);
    row->addWidget(divider);

    QWidget *content = new QWidget(root);
    QVBoxLayout *cv = new QVBoxLayout(content);
    cv->setContentsMargins(30, 24, 30, 24);
    cv->setSpacing(18);
    cv->addWidget(buildHeader());

    m_pages = new QStackedWidget(content);
    m_pages->addWidget(buildPerformPage());
    m_pages->addWidget(buildBassPage());
    m_pages->addWidget(buildSettingsPage());
    cv->addWidget(m_pages, 1);
    row->addWidget(content, 1);

    connect(&m_timer, &QTimer::timeout, this, &MainWindow::tick);
    connect(m_play, &QAbstractButton::clicked, this, &MainWindow::play);
    connect(m_stop, &QAbstractButton::clicked, this, &MainWindow::stop);

    QShortcut *exportSc = new QShortcut(QKeySequence("Ctrl+E"), this);
    connect(exportSc, &QShortcut::activated, this, &MainWindow::exportVideo);
    QShortcut *quitSc = new QShortcut(QKeySequence("Ctrl+Q"), this);
    connect(quitSc, &QShortcut::activated, qApp, &QApplication::quit);

    showPage(0);
    if (!modelOk)
        setStatus("Model: " + modelError, QColor(0xF5A524));
    else if (!audioOk)
        setStatus("Audio: " + audioError, QColor(0xF5A524));
    else
        setStatus(QString("Ready \u00b7 %1").arg(m_audio.soundFontName()));
}

QWidget *MainWindow::buildSidebar() {
    QWidget *side = new QWidget(this);
    side->setFixedWidth(250);
    QVBoxLayout *v = new QVBoxLayout(side);
    v->setContentsMargins(18, 24, 18, 20);
    v->setSpacing(8);

    QHBoxLayout *brand = new QHBoxLayout;
    brand->setSpacing(12);
    QLabel *logo = new QLabel("A", side);
    logo->setObjectName("logo");
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedSize(38, 38);
    brand->addWidget(logo);

    QVBoxLayout *names = new QVBoxLayout;
    names->setSpacing(1);
    QLabel *title = new QLabel("Acordeon", side);
    title->setObjectName("brand");
    QLabel *tag = new QLabel("STUDIO", side);
    tag->setObjectName("brandSub");
    names->addWidget(title);
    names->addWidget(tag);
    brand->addLayout(names);
    brand->addStretch(1);
    v->addLayout(brand);
    v->addSpacing(28);

    QLabel *navLabel = new QLabel("WORKSPACE", side);
    navLabel->setObjectName("field");
    v->addWidget(navLabel);
    v->addSpacing(4);

    m_nav[0] = new Fluent::NavButton(Fluent::Glyph::Play, "Perform", side);
    m_nav[1] = new Fluent::NavButton(Fluent::Glyph::Grid, "Bass chart", side);
    m_nav[2] = new Fluent::NavButton(Fluent::Glyph::Gear, "Appearance", side);
    for (int i = 0; i < 3; ++i) {
        v->addWidget(m_nav[i]);
        connect(m_nav[i], &QAbstractButton::clicked, this, [this, i]() { showPage(i); });
    }
    v->addStretch(1);

    QHBoxLayout *themeRow = new QHBoxLayout;
    themeRow->setSpacing(10);
    QLabel *themeText = new QLabel(Fluent::isDark() ? "Dark theme" : "Light theme", side);
    themeText->setObjectName("sub");
    m_darkSwitch = new Fluent::ToggleSwitch(side);
    m_darkSwitch->setChecked(Fluent::isDark());
    connect(m_darkSwitch, &QAbstractButton::toggled, this, &MainWindow::setDarkTheme);
    connect(m_darkSwitch, &QAbstractButton::toggled, themeText, [themeText](bool on) {
        themeText->setText(on ? "Dark theme" : "Light theme");
    });
    themeRow->addWidget(themeText);
    themeRow->addStretch(1);
    themeRow->addWidget(m_darkSwitch);
    v->addLayout(themeRow);

    QLabel *version = new QLabel("Stradella 120 \u00b7 v1.0", side);
    version->setObjectName("field");
    v->addWidget(version);
    return side;
}

QWidget *MainWindow::buildHeader() {
    QWidget *head = new QWidget(this);
    QHBoxLayout *h = new QHBoxLayout(head);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(16);

    QVBoxLayout *titles = new QVBoxLayout;
    titles->setSpacing(2);
    m_pageTitle = new QLabel("Perform", head);
    m_pageTitle->setObjectName("h1");
    m_pageSub = new QLabel(head);
    m_pageSub->setObjectName("sub");
    titles->addWidget(m_pageTitle);
    titles->addWidget(m_pageSub);
    h->addLayout(titles);
    h->addStretch(1);

    m_statusBadge = new Fluent::Badge("Ready", head);
    h->addWidget(m_statusBadge, 0, Qt::AlignVCenter);

    m_export = new Fluent::PushButton("Export video", Fluent::PushButton::Primary, head);
    m_export->setGlyph(Fluent::Glyph::Download);
    m_export->setToolTip("Render the song to a WebM video (Ctrl+E)");
    connect(m_export, &QAbstractButton::clicked, this, &MainWindow::exportVideo);
    h->addWidget(m_export, 0, Qt::AlignVCenter);
    return head;
}

QWidget *MainWindow::buildPerformPage() {
    QWidget *page = new QWidget(this);
    QHBoxLayout *h = new QHBoxLayout(page);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(18);

    m_stage = new Fluent::Card(page);
    m_stage->setStrongShadow(true);
    QVBoxLayout *sv = new QVBoxLayout(m_stage);
    sv->setContentsMargins(14, 14, 14, 14);
    sv->setSpacing(0);
    Fluent::AspectBox *stageBox = new Fluent::AspectBox(m_stage);
    m_renderer->setParent(stageBox);
    stageBox->setAspect(16.0 / 9.0);
    stageBox->setRadius(10);
    stageBox->setContent(m_renderer);
    sv->addWidget(stageBox, 1);
    h->addWidget(m_stage, 1);

    QWidget *rail = new QWidget(page);
    rail->setFixedWidth(396);
    QVBoxLayout *rv = new QVBoxLayout(rail);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->setSpacing(18);

    Fluent::Card *song = new Fluent::Card(rail);
    QVBoxLayout *s = new QVBoxLayout(song);
    s->setContentsMargins(20, 18, 20, 18);
    s->setSpacing(8);
    QLabel *songTitle = new QLabel("Song", song);
    songTitle->setObjectName("h2");
    s->addWidget(songTitle);
    s->addSpacing(2);
    QLabel *melLabel = new QLabel("MELODY", song);
    melLabel->setObjectName("field");
    s->addWidget(melLabel);
    m_melody = new QPlainTextEdit(song);
    m_melody->setPlainText("do mi sol do5 | mi sol do5 re mi re do");
    m_melody->setFixedHeight(74);
    m_melody->setPlaceholderText("do re mi fa sol la si");
    s->addWidget(m_melody);
    s->addSpacing(6);
    QLabel *bassLabel = new QLabel("BASS", song);
    bassLabel->setObjectName("field");
    s->addWidget(bassLabel);
    m_bassLine = new QPlainTextEdit(song);
    m_bassLine->setPlainText("C  -  G  C  | -  G C G C");
    m_bassLine->setFixedHeight(74);
    m_bassLine->setPlaceholderText("C G Am F");
    s->addWidget(m_bassLine);
    s->addStretch(1);
    rv->addWidget(song, 1);

    Fluent::Card *transport = new Fluent::Card(rail);
    QVBoxLayout *t = new QVBoxLayout(transport);
    t->setContentsMargins(20, 18, 20, 18);
    t->setSpacing(12);
    QLabel *transTitle = new QLabel("Transport", transport);
    transTitle->setObjectName("h2");
    t->addWidget(transTitle);

    QHBoxLayout *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    m_play = new Fluent::PushButton("Play", Fluent::PushButton::Primary, transport);
    m_play->setGlyph(Fluent::Glyph::Play);
    m_play->setMinimumWidth(120);
    m_stop = new Fluent::PushButton("Stop", Fluent::PushButton::Subtle, transport);
    m_stop->setGlyph(Fluent::Glyph::Stop);
    m_stop->setMinimumWidth(110);
    buttons->addWidget(m_play);
    buttons->addWidget(m_stop);
    buttons->addStretch(1);
    t->addLayout(buttons);

    QLabel *tempoLabel = new QLabel("TEMPO", transport);
    tempoLabel->setObjectName("field");
    t->addWidget(tempoLabel);

    QHBoxLayout *tempo = new QHBoxLayout;
    tempo->setSpacing(12);
    m_bpm = new QSpinBox(transport);
    m_bpm->setRange(40, 240);
    m_bpm->setValue(120);
    m_bpm->setFixedWidth(86);
    m_bpm->setAlignment(Qt::AlignCenter);
    m_bpmSlider = new QSlider(Qt::Horizontal, transport);
    m_bpmSlider->setRange(40, 240);
    m_bpmSlider->setValue(120);
    m_bpmSlider->setPageStep(4);
    QLabel *bpmUnit = new QLabel("BPM", transport);
    bpmUnit->setObjectName("sub");
    tempo->addWidget(m_bpm);
    tempo->addWidget(m_bpmSlider, 1);
    tempo->addWidget(bpmUnit);
    t->addLayout(tempo);

    QLabel *hint = new QLabel("Space stops \u00b7 Z\u2013M and Q\u2013U play notes", transport);
    hint->setObjectName("field");
    t->addWidget(hint);
    rv->addWidget(transport);

    connect(m_bpm, &QSpinBox::valueChanged, this, [this](int value) {
        if (m_bpmSlider && m_bpmSlider->value() != value) m_bpmSlider->setValue(value);
    });
    connect(m_bpmSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_bpm && m_bpm->value() != value) m_bpm->setValue(value);
    });

    h->addWidget(rail);
    return page;
}

QWidget *MainWindow::buildBassPage() {
    QWidget *page = new QWidget(this);
    QVBoxLayout *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);

    Fluent::Card *card = new Fluent::Card(page);
    QVBoxLayout *cv = new QVBoxLayout(card);
    cv->setContentsMargins(22, 20, 22, 20);
    cv->setSpacing(10);
    QLabel *title = new QLabel("Stradella bass", card);
    title->setObjectName("h2");
    QLabel *sub = new QLabel("All 120 buttons \u00b7 click one to hear it and light it up", card);
    sub->setObjectName("sub");
    cv->addWidget(title);
    cv->addWidget(sub);
    cv->addSpacing(8);

    QScrollArea *scroll = new QScrollArea(card);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QWidget *canvas = new QWidget(scroll);
    canvas->setObjectName("bassCanvas");
    QGridLayout *grid = new QGridLayout(canvas);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(8);

    static const QStringList kinds = {"dim", "min", "maj", "7", "min7", "bass"};
    static const QStringList kindNames = {"Diminished", "Minor", "Major", "7th", "Minor 7th", "Bass"};
    static const QStringList roots = {"C", "G", "D", "A", "E", "B", "F#", "C#", "G#", "D#",
                                      "A#", "F", "C", "G", "D", "A", "E", "B", "F#", "C#"};
    m_bassLabels = Theory::stradellaLabels();
    for (int row = 0; row < kinds.size(); ++row) {
        QLabel *rowLabel = new QLabel(kindNames[row], canvas);
        rowLabel->setObjectName("field");
        rowLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        rowLabel->setFixedWidth(84);
        grid->addWidget(rowLabel, row, 0);
        for (int col = 0; col < roots.size(); ++col) {
            const int index = row * roots.size() + col;
            QPushButton *b = new QPushButton(roots[col], canvas);
            b->setObjectName("bassButton");
            b->setProperty("kind", kinds[row] == "bass" ? "bass" : "chord");
            b->setFixedSize(56, 32);
            b->setCheckable(true);
            b->setCursor(Qt::PointingHandCursor);
            b->setFocusPolicy(Qt::NoFocus);
            b->setToolTip(m_bassLabels.value(index));
            m_bassMap[index] = kinds[row] == "bass" ? QStringList{roots[col]} : QStringList();
            connect(b, &QPushButton::clicked, this, [this, index]() { bassClicked(index); });
            m_bassButtons.append(b);
            grid->addWidget(b, row, col + 1);
        }
    }
    grid->setColumnStretch(roots.size() + 1, 1);
    scroll->setWidget(canvas);
    cv->addWidget(scroll, 1);

    QLabel *legend = new QLabel("Bass row plays a single note \u00b7 chord rows light the matching button", card);
    legend->setObjectName("field");
    cv->addWidget(legend);

    v->addWidget(card);
    return page;
}

QWidget *MainWindow::buildSettingsPage() {
    QWidget *page = new QWidget(this);
    QVBoxLayout *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(18);

    Fluent::Card *look = new Fluent::Card(page);
    QVBoxLayout *lv = new QVBoxLayout(look);
    lv->setContentsMargins(22, 20, 22, 22);
    lv->setSpacing(6);
    QLabel *lookTitle = new QLabel("Accent colour", look);
    lookTitle->setObjectName("h2");
    QLabel *lookSub = new QLabel("Tints buttons, active bass keys and the background blooms.", look);
    lookSub->setObjectName("sub");
    lv->addWidget(lookTitle);
    lv->addWidget(lookSub);
    lv->addSpacing(12);
    QHBoxLayout *chips = new QHBoxLayout;
    chips->setSpacing(8);
    const QList<QPair<QString, QString>> accents = {
        {"Blue", "#4F9DFF"}, {"Teal", "#2FD6C3"}, {"Violet", "#A78BFA"}, {"Amber", "#F5A524"}};
    for (const QPair<QString, QString> &a : accents) {
        Fluent::ColorChip *chip = new Fluent::ColorChip(QColor(a.second), look);
        chip->setToolTip(a.first);
        chip->setSelected(Fluent::accent().name().compare(a.second, Qt::CaseInsensitive) == 0);
        connect(chip, &QAbstractButton::clicked, this, [this, chip]() { pickAccent(chip->color()); });
        m_chips.append(chip);
        chips->addWidget(chip);
    }
    chips->addStretch(1);
    lv->addLayout(chips);
    v->addWidget(look);

    Fluent::Card *session = new Fluent::Card(page);
    QVBoxLayout *sv = new QVBoxLayout(session);
    sv->setContentsMargins(22, 20, 22, 22);
    sv->setSpacing(6);
    QLabel *sessionTitle = new QLabel("Session", session);
    sessionTitle->setObjectName("h2");
    m_aboutInfo = new QLabel(session);
    m_aboutInfo->setObjectName("sub");
    m_aboutInfo->setText(QString("Accordion model: %1\nSoundFont: %2\nBuilt with Qt %3")
                         .arg(m_renderer->isReady() ? "loaded" : "missing")
                         .arg(m_audio.ready() ? m_audio.soundFontName() : QString("not loaded"))
                         .arg(QString::fromLatin1(QT_VERSION_STR)));
    m_aboutInfo->setWordWrap(true);
    sv->addWidget(sessionTitle);
    sv->addWidget(m_aboutInfo);
    v->addWidget(session);
    v->addStretch(1);
    return page;
}

void MainWindow::showPage(int index) {
    if (!m_pages || index < 0 || index >= m_pages->count()) return;
    m_pages->setCurrentIndex(index);
    for (int i = 0; i < 3; ++i)
        if (m_nav[i]) m_nav[i]->setSelected(i == index);
    static const char *titles[3] = {"Perform", "Bass chart", "Appearance"};
    static const char *subs[3] = {
        "Play the song and watch every key light up in real time",
        "All 120 Stradella buttons \u2014 click one to hear it",
        "Theme, accent colour and session details"};
    if (m_pageTitle) m_pageTitle->setText(titles[index]);
    if (m_pageSub) m_pageSub->setText(subs[index]);
}

void MainWindow::setDarkTheme(bool dark) {
    Fluent::setDark(dark);
    if (m_darkSwitch && m_darkSwitch->isChecked() != dark) {
        m_darkSwitch->blockSignals(true);
        m_darkSwitch->setChecked(dark);
        m_darkSwitch->blockSignals(false);
    }
    QSettings("Acordeon", "Studio").setValue("appearance/dark", dark);
    if (m_renderer) m_renderer->update();
    update();
}

void MainWindow::pickAccent(const QColor &color) {
    Fluent::setAccent(color);
    for (Fluent::ColorChip *chip : m_chips)
        chip->setSelected(chip->color().rgb() == color.rgb());
    QSettings("Acordeon", "Studio").setValue("appearance/accent", color.name());
    if (m_statusBadge) m_statusBadge->setDotColor(Fluent::accent());
    if (m_renderer) m_renderer->update();
    update();
}

void MainWindow::setStatus(const QString &text, const QColor &dot) {
    if (!m_statusBadge) return;
    m_statusBadge->setText(text);
    m_statusBadge->setDotColor(dot.isValid() ? dot : Fluent::accent());
}

void MainWindow::highlightBass(const QSet<QString> &labels) {
    for (int i = 0; i < m_bassButtons.size(); ++i) {
        QPushButton *b = m_bassButtons[i];
        if (!b) continue;
        const bool on = labels.contains(m_bassLabels.value(i));
        if (b->isChecked() == on) continue;
        b->blockSignals(true);
        b->setChecked(on);
        b->blockSignals(false);
    }
}

MainWindow::~MainWindow() { m_audio.stopLive(); }

void MainWindow::keyPressEvent(QKeyEvent *e) {
    static const QString lower = "zsxdcvgbhnjm";
    static const QString upper = "q2w3er5t6y7u";
    QString k = e->text().toLower();
    int idx = lower.indexOf(k);
    if (idx >= 0) {
        QString note = Theory::midiToNote(41 + idx);
        if (!m_held.contains(note)) {
            m_held.insert(note);
            m_audio.noteOn(note);
            m_renderer->setActiveNotes(m_held);
        }
        return;
    }
    idx = upper.indexOf(k);
    if (idx >= 0) {
        QString note = Theory::midiToNote(53 + idx);
        if (!m_held.contains(note)) {
            m_held.insert(note);
            m_audio.noteOn(note);
            m_renderer->setActiveNotes(m_held);
        }
        return;
    }
    if (e->key() == Qt::Key_Space) stop();
}

void MainWindow::keyReleaseEvent(QKeyEvent *e) {
    QString k = e->text().toLower();
    QString note;
    int idx = QString("zsxdcvgbhnjm").indexOf(k);
    if (idx >= 0) note = Theory::midiToNote(41 + idx);
    idx = QString("q2w3er5t6y7u").indexOf(k);
    if (idx >= 0) note = Theory::midiToNote(53 + idx);
    if (!note.isEmpty()) {
        m_held.remove(note);
        m_audio.noteOff(note);
        m_renderer->setActiveNotes(m_held);
    }
}

void MainWindow::stop() {
    m_timer.stop();
    m_audio.allOff();
    m_renderer->setActiveNotes({});
    m_renderer->setActiveBass({});
    highlightBass({});
    setStatus("Stopped");
}

void MainWindow::bassClicked(int id) {
    const QString label = m_bassLabels.value(id);
    if (label.isEmpty()) return;
    // Every button is live: the label decides which Stradella row it plays.
    QString kind = "maj";
    QString root = label;
    if (label.endsWith("min7")) { kind = "min7"; root.chop(4); }
    else if (label.endsWith("maj")) { kind = "maj"; root.chop(3); }
    else if (label.endsWith("min")) { kind = "min"; root.chop(3); }
    else if (label.endsWith("dim")) { kind = "dim"; root.chop(3); }
    else if (label.endsWith('7')) { kind = "7"; root.chop(1); }
    else if (label.endsWith('2')) { kind = "bass"; root.chop(1); }
    m_renderer->setActiveBass({label});
    highlightBass({label});
    m_audio.bassNoteOn(kind, root);
    QTimer::singleShot(500, this, [this, kind, root]() {
        m_audio.bassNoteOff(kind, root);
        m_renderer->setActiveBass({});
        highlightBass({});
    });
}

void MainWindow::play() {
    stop();
    m_song = Theory::parseSong(m_melody->toPlainText(), m_bassLine->toPlainText());
    m_step = 0;
    m_timer.start(60000 / m_bpm->value());
    setStatus("Playing…");
}

void MainWindow::tick() {
    if (m_step >= m_song.size()) { stop(); return; }
    const Theory::SongEvent &e = m_song[m_step];
    QSet<QString> active;
    for (const QString &n : e.melody) { m_audio.noteOn(n); active.insert(n); }
    if (!e.bass.isEmpty()) m_audio.bassChordOn(e.bass, 0.8f);
    m_renderer->setActiveNotes(active);
    // Set highlighted bass from the song event
    QSet<QString> bassButtons;
    for (const QString &l : Theory::bassLabelsForNotes(e.bass)) bassButtons.insert(l);
    m_renderer->setActiveBass(bassButtons);
    highlightBass(bassButtons);
    QTimer::singleShot((int)(60000 / m_bpm->value() * 0.85), this, [this]() {
        m_audio.allOff();
        this->m_renderer->setActiveNotes({});
        this->m_renderer->setActiveBass({});
        highlightBass({});
    });
    ++m_step;
}

void MainWindow::exportVideo() {
    QString out = QFileDialog::getSaveFileName(this, "Export video", "accordion.mp4",
                                               "MP4 video (*.mp4);;WebM video (*.webm)");
    if (out.isEmpty()) return;
    if (!QFileInfo(out).suffix().size()) out += ".mp4";
    setStatus("Rendering…");
    QApplication::processEvents();
    QTemporaryDir tmp;
    if (!tmp.isValid()) return;
    const int bpm = m_bpm->value() > 0 ? m_bpm->value() : 120;
    const double beatSec = 60.0 / bpm;
    if (m_song.isEmpty())
        m_song = Theory::parseSong(m_melody->toPlainText(), m_bassLine->toPlainText(), bpm);
    double duration = m_song.isEmpty() ? 8.0 : m_song.size() * beatSec;
    m_audio.allOff();
    if (!m_audio.renderSong(m_song, bpm, tmp.path() + "/audio.wav")) {
        setStatus("Audio render failed", QColor(0xF5A524));
        return;
    }
    int fps = 30;
    int frames = (int)(duration * fps);
    for (int f = 0; f < frames; ++f) {
        double t = f / (double)fps;
        int step = (int)(t / beatSec);
        QSet<QString> active;
        QSet<QString> bass;
        if (step >= 0 && step < m_song.size()) {
            for (const QString &n : m_song[step].melody) active.insert(n);
            for (const QString &l : Theory::bassLabelsForNotes(m_song[step].bass)) bass.insert(l);
        }
        m_renderer->setActiveNotes(active);
        m_renderer->setActiveBass(bass);
        m_renderer->repaint();
        m_renderer->grabFramebuffer().save(QString("%1/frame%2.png").arg(tmp.path()).arg(f, 4, 10, QChar('0')));
        if (f % 30 == 0) QApplication::processEvents();
    }
    m_renderer->setActiveNotes({});
    m_renderer->setActiveBass({});
    const bool webm = out.endsWith(".webm", Qt::CaseInsensitive);
    QStringList args {"-y", "-framerate", QString::number(fps), "-i", tmp.path() + "/frame%04d.png",
                      "-i", tmp.path() + "/audio.wav"};
    if (webm) {
        args << "-c:v" << "libvpx-vp9" << "-b:v" << "2M" << "-c:a" << "libopus";
    } else {
        args << "-c:v" << "libx264" << "-pix_fmt" << "yuv420p" << "-preset" << "medium"
             << "-crf" << "20" << "-c:a" << "aac" << "-b:a" << "192k"
             << "-movflags" << "+faststart";
    }
    args << "-shortest" << out;
    QProcess ffmpeg;
    ffmpeg.start("ffmpeg", args);
    ffmpeg.waitForFinished(-1);
    const bool ok = ffmpeg.exitCode() == 0;
    if (!ok) qWarning() << ffmpeg.readAllStandardError();
    setStatus(ok ? "Exported " + QFileInfo(out).fileName() : "ffmpeg failed",
              ok ? Fluent::accent() : QColor(0xF5A524));
}