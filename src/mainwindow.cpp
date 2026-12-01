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
#include <QSettings>
#include <QShortcut>
#include <QFrame>
#include <QKeySequence>
#include <QDialog>
#include <QColorDialog>
#include <QProgressBar>
#include <QFile>
#include <QLockFile>
#include <QStandardPaths>
#include <algorithm>

#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif

#include "renderer.h"
#include "audio.h"
#include "theory.h"

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Acordion Studio");
    resize(1560, 960);
    setMinimumSize(1180, 720);

    QSettings settings("Acordion", "Studio");
    // Earlier builds stored everything under the old "acordeon" spelling; bring
    // those values over once so the look does not reset.
    if (!settings.contains("appearance/dark")) {
        QSettings legacy("Acordeon", "Studio");
        for (const QString &key : legacy.allKeys()) settings.setValue(key, legacy.value(key));
    }
    const bool dark = settings.value("appearance/dark", true).toBool();
    const QString accentHex = settings.value("appearance/accent", "#4F9DFF").toString();

    Fluent::install(qApp, dark);
    Fluent::setAccent(QColor(accentHex));

    QString modelError;
    m_renderer = new Renderer(this);
    m_renderer->setKeyHighlight(QColor(settings.value("appearance/keyHighlight", "#5AB4FF").toString()));
    m_renderer->setBassHighlight(QColor(settings.value("appearance/bassHighlight", "#FFB048").toString()));
    const bool modelOk = m_renderer->loadModel(QString(ASSET_DIR) + "/accordion_front.png", &modelError);

    QString audioError;
    m_soundKey = settings.value("audio/sound", "stradella").toString();
    bool audioOk = loadSound(m_soundKey, &audioError);
    if (!audioOk && m_soundKey != "stradella") {
        // A missing optional SF3 must never leave the app silent.
        m_soundKey = "stradella";
        audioOk = loadSound(m_soundKey, &audioError);
    }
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
    QLabel *title = new QLabel("Acordion", side);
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

    m_play = new Fluent::PushButton("Play", Fluent::PushButton::Primary, head);
    m_play->setGlyph(Fluent::Glyph::Play);
    m_play->setToolTip("Play the song \u00b7 Space stops \u00b7 Z\u2013M and Q\u2013U play notes");
    connect(m_play, &QAbstractButton::clicked, this, &MainWindow::play);
    h->addWidget(m_play, 0, Qt::AlignVCenter);

    m_stop = new Fluent::PushButton("Stop", Fluent::PushButton::Subtle, head);
    m_stop->setGlyph(Fluent::Glyph::Stop);
    connect(m_stop, &QAbstractButton::clicked, this, &MainWindow::stop);
    h->addWidget(m_stop, 0, Qt::AlignVCenter);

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
    QLabel *songHint = new QLabel("One token per beat \u00b7 a Melody: or Bass: label is optional", song);
    songHint->setObjectName("sub");
    songHint->setWordWrap(true);
    s->addWidget(songTitle);
    s->addWidget(songHint);
    s->addSpacing(2);
    QLabel *melLabel = new QLabel("MELODY", song);
    melLabel->setObjectName("field");
    s->addWidget(melLabel);
    m_melody = new QPlainTextEdit(song);
    m_melody->setPlainText("Melody: E3 E3 F3 G3 G3 F3 E3 D3 C3 C3 D3 E3 E3 D3 D3 "
                           "E3 E3 F3 G3 G3 F3 E3 D3 C3 C3 D3 E3 D3 C3 C3");
    m_melody->setFixedHeight(88);
    m_melody->setPlaceholderText("do re mi fa sol la si  \u00b7  E3 F3 G3");
    s->addWidget(m_melody);
    s->addSpacing(6);
    QLabel *bassLabel = new QLabel("BASS", song);
    bassLabel->setObjectName("field");
    s->addWidget(bassLabel);
    m_bassLine = new QPlainTextEdit(song);
    m_bassLine->setPlainText("Bass: Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj "
                             "Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj");
    m_bassLine->setFixedHeight(88);
    m_bassLine->setPlaceholderText("C G Am F  \u00b7  Cmaj Gmaj");
    s->addWidget(m_bassLine);

    s->addSpacing(6);
    QHBoxLayout *tempoRow = new QHBoxLayout;
    tempoRow->setSpacing(10);
    QLabel *tempoLabel = new QLabel("TEMPO", song);
    tempoLabel->setObjectName("field");
    m_bpm = new QSpinBox(song);
    m_bpm->setRange(40, 240);
    m_bpm->setSingleStep(4);
    m_bpm->setSuffix(" BPM");
    m_bpm->setFixedWidth(108);
    m_bpm->setAlignment(Qt::AlignCenter);
    m_bpm->setValue(qBound(40, QSettings("Acordion", "Studio").value("song/bpm", 120).toInt(), 240));
    connect(m_bpm, &QSpinBox::valueChanged, this, [this](int value) {
        QSettings("Acordion", "Studio").setValue("song/bpm", value);
        if (m_timer.isActive()) m_timer.start(60000 / songBpm());
    });
    tempoRow->addWidget(tempoLabel);
    tempoRow->addWidget(m_bpm);
    tempoRow->addStretch(1);
    s->addLayout(tempoRow);
    s->addStretch(1);
    rv->addWidget(song, 1);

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

    const QStringList kinds = Theory::stradellaKinds();
    static const QStringList kindNames = {"Diminished", "7th", "Minor", "Major",
                                          "Bass", "Counterbass"};
    const QStringList roots = Theory::stradellaRoots();
    m_bassLabels = Theory::stradellaLabels();
    m_bassKinds.clear();
    m_bassRoots.clear();
    for (int row = 0; row < kinds.size(); ++row) {
        QLabel *rowLabel = new QLabel(kindNames.value(row), canvas);
        rowLabel->setObjectName("field");
        rowLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        rowLabel->setFixedWidth(96);
        grid->addWidget(rowLabel, row, 0);
        for (int col = 0; col < roots.size(); ++col) {
            const int index = row * roots.size() + col;
            const QString label = Theory::bassLabel(kinds[row], roots[col]);
            // Chord rows stay compact (the row name says the chord); the
            // counterbass row shows the note it really sounds.
            QPushButton *b = new QPushButton(kinds[row] == "cb" ? label : roots[col], canvas);
            b->setObjectName("bassButton");
            b->setProperty("kind", kinds[row] == "bass" || kinds[row] == "cb" ? "bass" : "chord");
            b->setFixedSize(56, 32);
            b->setCheckable(true);
            b->setCursor(Qt::PointingHandCursor);
            b->setFocusPolicy(Qt::NoFocus);
            b->setToolTip(QString("%1 · %2").arg(kindNames.value(row), label));
            m_bassKinds << kinds[row];
            m_bassRoots << roots[col];
            connect(b, &QPushButton::clicked, this, [this, index]() { bassClicked(index); });
            m_bassButtons.append(b);
            grid->addWidget(b, row, col + 1);
        }
    }
    grid->setColumnStretch(roots.size() + 1, 1);
    scroll->setWidget(canvas);
    cv->addWidget(scroll, 1);

    QLabel *legend = new QLabel("Rows, outermost to bellows: diminished \u00b7 7th \u00b7 minor \u00b7 major \u00b7 bass \u00b7 counterbass", card);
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

    Fluent::Card *sound = new Fluent::Card(page);
    QVBoxLayout *sndv = new QVBoxLayout(sound);
    sndv->setContentsMargins(22, 20, 22, 22);
    sndv->setSpacing(6);
    QLabel *sndTitle = new QLabel("Accordion sound", sound);
    sndTitle->setObjectName("h2");
    QLabel *sndSub = new QLabel("Samples the instrument plays through.", sound);
    sndSub->setObjectName("sub");
    sndv->addWidget(sndTitle);
    sndv->addWidget(sndSub);
    sndv->addSpacing(12);
    QHBoxLayout *sndRow = new QHBoxLayout;
    sndRow->setSpacing(8);
    m_soundStradella = new Fluent::PushButton("Stradella 120", Fluent::PushButton::Subtle, sound);
    m_soundMsBasic = new Fluent::PushButton("MS Basic \u00b7 GM 21", Fluent::PushButton::Subtle, sound);
    connect(m_soundStradella, &QAbstractButton::clicked, this, [this]() { setSound("stradella"); });
    connect(m_soundMsBasic, &QAbstractButton::clicked, this, [this]() { setSound("msbasic"); });
    sndRow->addWidget(m_soundStradella);
    sndRow->addWidget(m_soundMsBasic);
    sndRow->addStretch(1);
    sndv->addLayout(sndRow);
    sndv->addSpacing(6);
    m_soundInfo = new QLabel(sound);
    m_soundInfo->setObjectName("sub");
    m_soundInfo->setWordWrap(true);
    sndv->addWidget(m_soundInfo);
    v->addWidget(sound);
    updateSoundButtons();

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

    Fluent::Card *highlight = new Fluent::Card(page);
    QVBoxLayout *hv = new QVBoxLayout(highlight);
    hv->setContentsMargins(22, 20, 22, 22);
    hv->setSpacing(6);
    QLabel *hlTitle = new QLabel("Highlight colours", highlight);
    hlTitle->setObjectName("h2");
    QLabel *hlSub = new QLabel("Colour of the keys and buttons while they sound.", highlight);
    hlSub->setObjectName("sub");
    hv->addWidget(hlTitle);
    hv->addWidget(hlSub);

    const QList<QPair<QString, QString>> hlColors = {
        {"Sky", "#5AB4FF"}, {"Ice", "#9BE7FF"}, {"Teal", "#2FD6C3"},
        {"Violet", "#A78BFA"}, {"Coral", "#FF6B6B"}, {"Amber", "#FFB048"}};

    auto addColorRow = [&](const QString &label, QList<Fluent::ColorChip *> *chipsOut, bool piano) {
        hv->addSpacing(10);
        QLabel *rowLabel = new QLabel(label, highlight);
        rowLabel->setObjectName("field");
        hv->addWidget(rowLabel);
        QHBoxLayout *row = new QHBoxLayout;
        row->setSpacing(8);
        const QColor current = piano ? m_renderer->keyHighlight() : m_renderer->bassHighlight();
        for (const QPair<QString, QString> &entry : hlColors) {
            Fluent::ColorChip *chip = new Fluent::ColorChip(QColor(entry.second), highlight);
            chip->setToolTip(entry.first);
            chip->setSelected(current.name().compare(entry.second, Qt::CaseInsensitive) == 0);
            connect(chip, &QAbstractButton::clicked, this, [this, chip, piano]() {
                if (piano) pickKeyHighlight(chip->color());
                else pickBassHighlight(chip->color());
            });
            chipsOut->append(chip);
            row->addWidget(chip);
        }
        Fluent::PushButton *custom = new Fluent::PushButton("Custom\u2026", Fluent::PushButton::Subtle, highlight);
        custom->setCompact(true);
        connect(custom, &QAbstractButton::clicked, this, [this, piano]() {
            const QColor start = piano ? m_renderer->keyHighlight() : m_renderer->bassHighlight();
            const QColor picked = QColorDialog::getColor(start, this,
                    piano ? "Piano highlight" : "Bass highlight");
            if (!picked.isValid()) return;
            if (piano) pickKeyHighlight(picked);
            else pickBassHighlight(picked);
        });
        row->addWidget(custom);
        row->addStretch(1);
        hv->addLayout(row);
    };
    addColorRow("PIANO KEYS", &m_keyChips, true);
    addColorRow("BASS BUTTONS", &m_bassChips, false);
    v->addWidget(highlight);

    Fluent::Card *session = new Fluent::Card(page);
    QVBoxLayout *sv = new QVBoxLayout(session);
    sv->setContentsMargins(22, 20, 22, 22);
    sv->setSpacing(6);
    QLabel *sessionTitle = new QLabel("Session", session);
    sessionTitle->setObjectName("h2");
    m_aboutInfo = new QLabel(session);
    m_aboutInfo->setObjectName("sub");
    m_aboutInfo->setWordWrap(true);
    sv->addWidget(sessionTitle);
    sv->addWidget(m_aboutInfo);
    v->addWidget(session);
    updateSessionInfo();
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
        "Theme, accent colour, highlight colours and session details"};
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
    QSettings("Acordion", "Studio").setValue("appearance/dark", dark);
    if (m_renderer) m_renderer->update();
    update();
}

void MainWindow::pickAccent(const QColor &color) {
    Fluent::setAccent(color);
    for (Fluent::ColorChip *chip : m_chips)
        chip->setSelected(chip->color().rgb() == color.rgb());
    QSettings("Acordion", "Studio").setValue("appearance/accent", color.name());
    if (m_statusBadge) m_statusBadge->setDotColor(Fluent::accent());
    if (m_renderer) m_renderer->update();
    update();
}

void MainWindow::pickKeyHighlight(const QColor &color) {
    if (!color.isValid()) return;
    m_renderer->setKeyHighlight(color);
    for (Fluent::ColorChip *chip : m_keyChips)
        chip->setSelected(chip->color().rgb() == color.rgb());
    QSettings("Acordion", "Studio").setValue("appearance/keyHighlight", color.name());
}

void MainWindow::pickBassHighlight(const QColor &color) {
    if (!color.isValid()) return;
    m_renderer->setBassHighlight(color);
    for (Fluent::ColorChip *chip : m_bassChips)
        chip->setSelected(chip->color().rgb() == color.rgb());
    QSettings("Acordion", "Studio").setValue("appearance/bassHighlight", color.name());
}

void MainWindow::setStatus(const QString &text, const QColor &dot) {
    if (!m_statusBadge) return;
    m_statusBadge->setText(text);
    m_statusBadge->setDotColor(dot.isValid() ? dot : Fluent::accent());
}

int MainWindow::songBpm() const {
    return m_bpm ? m_bpm->value() : 120;
}

void MainWindow::highlightBass(const QSet<int> &ids) {
    for (int i = 0; i < m_bassButtons.size(); ++i) {
        QPushButton *b = m_bassButtons[i];
        if (!b) continue;
        const bool on = ids.contains(i);
        if (b->isChecked() == on) continue;
        b->blockSignals(true);
        b->setChecked(on);
        b->blockSignals(false);
    }
}

void MainWindow::setActiveBassIds(const QSet<int> &ids) {
    m_renderer->setActiveBassIds(ids);
    highlightBass(ids);
}

// A label appears twice per row (the 20 columns repeat the first 12 roots), so
// pick the first button: exactly one bass key lights up for a given note.
QSet<int> MainWindow::bassIdsForLabels(const QSet<QString> &labels) const {
    QSet<int> ids;
    for (const QString &l : labels) {
        const int id = m_bassLabels.indexOf(l);
        if (id >= 0) ids.insert(id);
    }
    return ids;
}

MainWindow::~MainWindow() { m_audio.stopLive(); }

void MainWindow::keyPressEvent(QKeyEvent *e) {
    static const QString lower = "zsxdcvgbhnjm";
    static const QString upper = "q2w3er5t6y7u";
    QString k = e->text().toLower();
    int idx = lower.indexOf(k);
    if (idx >= 0) {
        QString note = Theory::midiToNote(53 + idx);
        if (!m_held.contains(note)) {
            m_held.insert(note);
            m_audio.noteOn(note);
            m_renderer->setActiveNotes(m_held);
        }
        return;
    }
    idx = upper.indexOf(k);
    if (idx >= 0) {
        QString note = Theory::midiToNote(65 + idx);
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
    if (idx >= 0) note = Theory::midiToNote(53 + idx);
    idx = QString("q2w3er5t6y7u").indexOf(k);
    if (idx >= 0) note = Theory::midiToNote(65 + idx);
    if (!note.isEmpty()) {
        m_held.remove(note);
        m_audio.noteOff(note);
        m_renderer->setActiveNotes(m_held);
    }
}

void MainWindow::stop() {
    m_timer.stop();
    ++m_gate;                    // pending release callbacks belong to the old run
    m_audio.allOff();
    m_renderer->setActiveNotes({});
    setActiveBassIds({});
    setStatus("Stopped");
}

void MainWindow::bassClicked(int id) {
    if (id < 0 || id >= m_bassKinds.size()) return;
    // The row and column decide the sound, not the printed label: counterbass
    // buttons read as the note they sound, chord rows read as the root.
    const QString kind = m_bassKinds[id];
    const QString root = m_bassRoots[id];
    setActiveBassIds({id});
    m_audio.bassNoteOn(kind, root);
    QTimer::singleShot(500, this, [this, kind, root]() {
        m_audio.bassNoteOff(kind, root);
        setActiveBassIds({});
    });
}

void MainWindow::play() {
    stop();
    m_song = Theory::parseSong(m_melody->toPlainText(), m_bassLine->toPlainText());
    m_step = 0;
    m_timer.start(60000 / songBpm());
    setStatus("Playing…");
}

// Plays one left-hand hit and lights the matching button.  Timers rather than a
// longer chord keep the bass and the chord stabs separate, the way a Stradella
// player alternates them.
void MainWindow::fireLeftHand(const Theory::LeftHandHit &hit, int gate, int holdMs) {
    if (gate != m_gate) return;   // a newer run (or Stop) owns the keyboard now
    m_audio.bassNoteOn(hit.kind, hit.root, hit.velocity);
    setActiveBassIds(bassIdsForLabels({Theory::bassLabel(hit.kind, hit.root)}));
    QTimer::singleShot(holdMs, this, [this, hit, gate]() {
        if (gate != m_gate) return;
        m_audio.bassNoteOff(hit.kind, hit.root);
        setActiveBassIds({});
    });
}

void MainWindow::tick() {
    if (m_step >= m_song.size()) { stop(); return; }
    const Theory::SongEvent &e = m_song[m_step];
    const int gate = m_gate;
    const double beatMs = 60000.0 / songBpm();
    QSet<QString> active;
    const float melodyVel = 0.82f + ((m_step * 29 + 7) % 9 - 4) * 0.008f;
    for (const QString &n : e.melody) { m_audio.noteOn(n, melodyVel); active.insert(n); }
    m_renderer->setActiveNotes(active);
    // Left hand: bass on the beat, a short chord on the off-beat.
    const QVector<Theory::LeftHandHit> hits = Theory::leftHandPattern(e.bassToken, m_step);
    for (const Theory::LeftHandHit &h : hits) {
        const int delay = (int)(h.offset * beatMs);
        const int hold = std::max(40, (int)(h.length * beatMs));
        if (delay <= 0) fireLeftHand(h, gate, hold);
        else QTimer::singleShot(delay, this, [this, h, gate, hold]() { fireLeftHand(h, gate, hold); });
    }
    if (hits.isEmpty() && !e.bass.isEmpty()) {
        // Songs typed without a readable chord token keep the old block chord.
        m_audio.bassChordOn(e.bass, 0.8f);
        QSet<QString> bassLabels;
        for (const QString &l : Theory::bassLabelsForNotes(e.bass)) bassLabels.insert(l);
        setActiveBassIds(bassIdsForLabels(bassLabels));
    }
    QTimer::singleShot((int)(beatMs * 0.85), this, [this, gate]() {
        if (gate != m_gate) return;
        m_audio.allOff();
        this->m_renderer->setActiveNotes({});
        this->setActiveBassIds({});
    });
    ++m_step;
}

void MainWindow::exportVideo() {
    if (m_exporting) return;
    QString out = QFileDialog::getSaveFileName(this, "Export video", "accordion.mp4",
                                               "MP4 video (*.mp4);;WebM video (*.webm)");
    if (out.isEmpty()) return;
    if (!QFileInfo(out).suffix().size()) out += ".mp4";
    exportToFile(out);
}

void MainWindow::setSong(const QString &melody, const QString &bass, int bpm) {
    if (m_melody) m_melody->setPlainText(melody.trimmed());
    if (m_bassLine) m_bassLine->setPlainText(bass.trimmed());
    if (m_bpm) m_bpm->setValue(bpm);
    if (m_melody && m_bassLine)
        m_song = Theory::parseSong(m_melody->toPlainText(), m_bassLine->toPlainText(), songBpm());
}

bool MainWindow::loadSound(const QString &key, QString *error) {
    const bool ms = key == "msbasic";
    const QString path = QString(ASSET_DIR) + (ms ? "/MS Basic.sf3" : "/stradella_extended.sf2");
    if (!QFileInfo::exists(path)) {
        if (error) *error = QString("%1 is missing from assets").arg(QFileInfo(path).fileName());
        return false;
    }
    return m_audio.init(path, ms ? SoundProfile::MsBasic : SoundProfile::Stradella, error);
}

void MainWindow::updateSoundButtons() {
    if (m_soundStradella)
        m_soundStradella->setKind(m_soundKey == "msbasic" ? Fluent::PushButton::Subtle
                                                          : Fluent::PushButton::Primary);
    if (m_soundMsBasic)
        m_soundMsBasic->setKind(m_soundKey == "msbasic" ? Fluent::PushButton::Primary
                                                        : Fluent::PushButton::Subtle);
    if (m_soundInfo)
        m_soundInfo->setText(m_soundKey == "msbasic"
            ? "MS Basic.sf3 \u00b7 bank 0, program 21 (General MIDI Accordion). The bass row plays the chord notes."
            : "stradella_extended.sf2 \u00b7 dedicated 120-bass Stradella samples.");
}

void MainWindow::updateSessionInfo() {
    if (!m_aboutInfo) return;
    m_aboutInfo->setText(QString("Accordion model: %1\nSoundFont: %2\nBuilt with Qt %3")
                         .arg(m_renderer->isReady() ? "loaded" : "missing")
                         .arg(m_audio.ready() ? m_audio.soundFontName() : QString("not loaded"))
                         .arg(QString::fromLatin1(QT_VERSION_STR)));
}

bool MainWindow::setSound(const QString &key) {
    if (key != "stradella" && key != "msbasic") return false;
    if (key == m_soundKey && m_audio.ready()) return true;
    const bool wasPlaying = m_timer.isActive();
    stop();
    QString err;
    if (!loadSound(key, &err)) {
        setStatus("Audio: " + err, QColor(0xF5A524));
        return false;
    }
    m_soundKey = key;
    QSettings("Acordion", "Studio").setValue("audio/sound", key);
    m_audio.startLive();
    updateSoundButtons();
    updateSessionInfo();
    setStatus(QString("Ready \u00b7 %1").arg(m_audio.soundFontName()));
    if (wasPlaying) play();
    return true;
}

bool MainWindow::exportToFile(const QString &out) {
    if (m_exporting || out.isEmpty()) return false;
    const bool webm = out.endsWith(".webm", Qt::CaseInsensitive);
    // Only one export may run at a time, even when several windows are open:
    // two encoders double the CPU load and write into the same output file.
    const QString lockDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(lockDir);
    QLockFile exportLock(lockDir + "/export.lock");
    exportLock.setStaleLockTime(60000);
    if (!exportLock.tryLock(0)) {
        setStatus("An export is already running", QColor(0xF5A524));
        return false;
    }
    m_exporting = true;
    struct ExportFlag { bool *flag; ~ExportFlag() { *flag = false; } } flag{&m_exporting};

    setStatus("Rendering…");
    QApplication::processEvents();
    QTemporaryDir tmp;
    if (!tmp.isValid()) return false;
    const int bpm = songBpm();
    const double beatSec = 60.0 / bpm;
    if (m_song.isEmpty())
        m_song = Theory::parseSong(m_melody->toPlainText(), m_bassLine->toPlainText(), bpm);
    const double duration = m_song.isEmpty() ? 8.0 : m_song.size() * beatSec;
    m_audio.allOff();
    if (!m_audio.renderSong(m_song, bpm, tmp.path() + "/audio.wav")) {
        setStatus("Audio render failed", QColor(0xF5A524));
        return false;
    }

    // ---- fluent progress sheet -------------------------------------------
    QDialog dlg(this);
    dlg.setWindowTitle("Exporting video");
    dlg.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    dlg.setAttribute(Qt::WA_TranslucentBackground);
    dlg.setModal(true);
    auto *sheet = new QVBoxLayout(&dlg);
    sheet->setContentsMargins(0, 0, 0, 0);
    Fluent::Card *card = new Fluent::Card(&dlg);
    card->setRadius(18);
    card->setStrongShadow(true);
    card->setFixedWidth(460);
    sheet->addWidget(card);
    auto *cv = new QVBoxLayout(card);
    cv->setContentsMargins(26, 22, 26, 20);
    cv->setSpacing(13);
    auto *title = new QLabel("Exporting video", card);
    title->setObjectName("h2");
    auto *detail = new QLabel(QFileInfo(out).fileName(), card);
    detail->setObjectName("sub");
    auto *bar = new QProgressBar(card);
    bar->setRange(0, 1000);
    bar->setValue(0);
    bar->setTextVisible(false);
    bar->setFixedHeight(12);
    bar->setCursor(Qt::ArrowCursor);
    auto rgba = [](const QColor &c, int a) {
        return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(a);
    };
    bar->setStyleSheet(QString(
        "QProgressBar { border: none; border-radius: 6px; background: %1; }"
        "QProgressBar::chunk { border-radius: 6px; background: qlineargradient("
        "x1:0, y1:0, x2:1, y2:0, stop:0 %2, stop:1 %3); }")
        .arg(rgba(Fluent::pal().stroke, 90),
             rgba(Fluent::accent(), 205),
             rgba(Fluent::mix(Fluent::accent(), QColor(255, 255, 255), 0.38f), 235)));
    auto *foot = new QHBoxLayout;
    foot->setSpacing(10);
    auto *pct = new QLabel("0%", card);
    pct->setObjectName("field");
    auto *cancel = new Fluent::PushButton("Cancel", Fluent::PushButton::Subtle, card);
    cancel->setCursor(Qt::PointingHandCursor);
    cancel->setFocusPolicy(Qt::NoFocus);
    cancel->setCompact(true);
    foot->addWidget(pct, 0, Qt::AlignVCenter);
    foot->addStretch(1);
    foot->addWidget(cancel, 0, Qt::AlignVCenter);
    cv->addWidget(title);
    cv->addWidget(detail);
    cv->addWidget(bar);
    cv->addLayout(foot);

    bool cancelled = false;
    QObject::connect(cancel, &QAbstractButton::clicked, &dlg, [&cancelled]() { cancelled = true; });
    dlg.show();
    dlg.move(frameGeometry().center() - QPoint(dlg.width() / 2, dlg.height() / 2));
    QApplication::processEvents();

    // ---- frames + encoder -------------------------------------------------
    const int fps = 30;
    const int frames = std::max(1, (int)(duration * fps + 0.5));
    // Export at the resolution the artwork was drawn for, not at whatever size
    // the window happens to have: a minimized window used to export a 52px
    // wide video.  Both numbers are even, as the encoders require.
    const int vw = 1600, vh = 900;
    struct SizeGuard {
        QWidget *w; QSize min, max;
        ~SizeGuard() { w->setMinimumSize(min); w->setMaximumSize(max); }
    } sizeGuard{m_renderer, m_renderer->minimumSize(), m_renderer->maximumSize()};
    m_renderer->setMinimumSize(vw, vh);
    m_renderer->setMaximumSize(vw, vh);
    m_renderer->resize(vw, vh);

    // Frames go straight into ffmpeg through a pipe instead of a temporary
    // folder: /tmp is a tmpfs on this machine, so a full song cached several
    // GB of PNG files in RAM and the OOM killer ended the export.
    QStringList args{"-y", "-progress", "pipe:1", "-nostats",
                     "-f", "rawvideo", "-pix_fmt", "rgba",
                     "-s", QString("%1x%2").arg(vw).arg(vh),
                     "-r", QString::number(fps), "-i", "-",
                     "-i", tmp.path() + "/audio.wav",
                     "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2"};
    if (webm) {
        args << "-c:v" << "libvpx-vp9" << "-b:v" << "2M" << "-pix_fmt" << "yuv420p"
             << "-c:a" << "libopus";
    } else {
        // veryfast keeps the CPU temperature down; crf 20 still looks clean.
        args << "-c:v" << "libx264" << "-pix_fmt" << "yuv420p" << "-preset" << "veryfast"
             << "-crf" << "20" << "-c:a" << "aac" << "-b:a" << "192k"
             << "-movflags" << "+faststart";
    }
    args << "-shortest" << out;

    QProcess ffmpeg;
    ffmpeg.setProcessChannelMode(QProcess::MergedChannels);
    ffmpeg.start("ffmpeg", args);
    if (!ffmpeg.waitForStarted(8000)) {
        dlg.close();
        QFile::remove(out);
        setStatus("ffmpeg did not start", QColor(0xF5A524));
        return false;
    }
    QByteArray buf, log;
    bool writeFailed = false;
    auto pumpOutput = [&]() {
        if (ffmpeg.bytesAvailable() > 0) {
            const QByteArray chunk = ffmpeg.readAll();
            log += chunk;
            buf += chunk;
        }
        int nl;
        while ((nl = buf.indexOf('\n')) >= 0) {
            const QByteArray line = buf.left(nl).trimmed();
            buf.remove(0, nl + 1);
            if (!line.startsWith("out_time_")) continue;
            const double sec = line.mid(line.indexOf('=') + 1).toDouble() / 1e6;
            if (duration <= 0) continue;
            const int v = 850 + std::clamp((int)(150.0 * sec / duration), 0, 150);
            bar->setValue(v);
            pct->setText(QString("%1%").arg(v / 10));
        }
    };
    for (int f = 0; f < frames && !cancelled; ++f) {
        const double t = f / (double)fps;
        const int step = (int)(t / beatSec);
        QSet<QString> active;
        QSet<int> bass;
        if (step >= 0 && step < m_song.size()) {
            for (const QString &n : m_song[step].melody) active.insert(n);
            QSet<QString> labels;
            for (const QString &l : Theory::bassLabelsForNotes(m_song[step].bass)) labels.insert(l);
            bass = bassIdsForLabels(labels);
        }
        m_renderer->setActiveNotes(active);
        m_renderer->setActiveBassIds(bass);
        const QImage img = m_renderer->grabFramebuffer()
                               .scaled(vw, vh, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                               .convertToFormat(QImage::Format_RGBA8888);
        for (int y = 0; y < img.height(); ++y) {
            if (ffmpeg.write(reinterpret_cast<const char *>(img.constScanLine(y)),
                             img.width() * 4) < 0) { writeFailed = true; break; }
        }
        // libx264 is slower than the renderer, so wait for it to drain: an
        // unbounded queue of raw frames is what ate the RAM before.
        int stalls = 0;
        while (!writeFailed && ffmpeg.bytesToWrite() > 4 * 1024 * 1024
               && ffmpeg.state() == QProcess::Running) {
            // Never hang forever if the encoder stops consuming frames.
            if (!ffmpeg.waitForBytesWritten(1000) && ++stalls > 60) { writeFailed = true; break; }
        }
        pumpOutput();
        if (f % 2 == 0 || f + 1 == frames) {
            const int v = (int)(850.0 * (f + 1) / frames);
            bar->setValue(v);
            pct->setText(QString("%1%").arg(v / 10));
            detail->setText(QString("Frame %1 of %2").arg(f + 1).arg(frames));
            QApplication::processEvents(QEventLoop::AllEvents);
        }
    }
    m_renderer->setActiveNotes({});
    m_renderer->setActiveBassIds({});
    if (cancelled || writeFailed) {
        ffmpeg.kill();
        ffmpeg.waitForFinished(3000);
        dlg.close();
        QFile::remove(out);
        setStatus(writeFailed ? "ffmpeg stopped" : "Export cancelled", QColor(0xF5A524));
        return false;
    }

    // ---- finish the encode -----------------------------------------------
    detail->setText("Encoding video and audio…");
    bar->setValue(900);
    pct->setText("90%");
    QApplication::processEvents();
    ffmpeg.closeWriteChannel();
    while (ffmpeg.state() != QProcess::NotRunning) {
        ffmpeg.waitForFinished(100);
        pumpOutput();
        QApplication::processEvents(QEventLoop::AllEvents);
        if (cancelled) ffmpeg.kill();
    }
    ffmpeg.waitForFinished(3000);
    const bool ok = !cancelled && ffmpeg.exitCode() == 0;
    if (!ok) {
        if (!cancelled) qWarning().noquote() << QString::fromUtf8(log.right(4000));
        QFile::remove(out);
    }
    dlg.close();
    setStatus(ok ? "Exported " + QFileInfo(out).fileName()
                 : (cancelled ? "Export cancelled" : "ffmpeg failed"),
              ok ? Fluent::accent() : QColor(0xF5A524));
    return ok;
}