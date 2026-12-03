#include "mainwindow.h"
#include <QApplication>
#include <QWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QGridLayout>
#include <QKeyEvent>
#include <QFileDialog>
#include <QComboBox>
#include <QSlider>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QFileInfo>
#include <QProcess>
#include <QDir>
#include <QTemporaryDir>
#include <QStackedWidget>
#include <QSettings>
#include <QShortcut>
#include <QFrame>
#include <QKeySequence>
#include <QDialog>
#include <QColorDialog>
#include <QFontMetricsF>
#include <QProgressBar>
#include <QFile>
#include <QLockFile>
#include <QStandardPaths>
#include <QThread>
#include <QPropertyAnimation>
#include <QEventLoop>
#include "backgroundeditor.h"
#include <QMouseEvent>
#include <QResizeEvent>
#include <functional>
#include <QPixmap>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif

// The brand mark in the sidebar is the same picture the window icon uses.
#ifndef APP_ICON
#define APP_ICON ASSET_DIR "/../icon.jpg"
#endif

#include "renderer.h"
#include "audio.h"
#include "theory.h"

// Plasma ships its file dialog as a separate program. Using it keeps the dialog
// the user already knows, and it keeps KIO out of the process: the Qt widgets
// on Plasma go through the same KIO stack and print "kdirmodel: No node found"
// for every file that disappears from the folder while the dialog is open.
static bool plasmaSession() {
    const QByteArray desktop = qgetenv("XDG_CURRENT_DESKTOP").toUpper();
    return desktop.contains("KDE") || !qgetenv("KDE_FULL_SESSION").isEmpty()
           || qgetenv("XDG_SESSION_DESKTOP").toUpper().startsWith("KDE");
}

static QString kdialogTool() {
    return QStandardPaths::findExecutable(QStringLiteral("kdialog"));
}

// Single quotes keep the shell out of the value; the only character they cannot
// hold is the quote itself, so it is closed, escaped and opened again.
static QString shellQuote(const QString &text) {
    QString quoted = text;
    quoted.replace(QLatin1Char('\''), QLatin1String("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

QString MainWindow::dialogCommand() const {
    return QSettings("Acordion", "Studio").value("dialogs/custom").toString().trimmed();
}

// Minutes and seconds, the way every player shows a length.
static QString clockText(double seconds) {
    const int whole = qMax(0, int(seconds + 0.5));
    return QString("%1:%2").arg(whole / 60).arg(whole % 60, 2, 10, QChar('0'));
}

// Dims the workspace behind the navigation rail. A click anywhere on it closes
// the rail, the way tapping outside a drawer does.
class Scrim : public QWidget {
public:
    explicit Scrim(QWidget *parent) : QWidget(parent) { setCursor(Qt::PointingHandCursor); }
    std::function<void()> onClose;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(0, 0, 0, Fluent::isDark() ? 110 : 60));
    }
    void mousePressEvent(QMouseEvent *) override {
        if (onClose) onClose();
    }
};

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
    // Watch the application itself, so losing the focus while a key is down
    // still lets that key go (see eventFilter).
    qApp->installEventFilter(this);

    QString modelError;
    m_renderer = new Renderer(this);
    m_renderer->setKeyHighlight(QColor(settings.value("appearance/keyHighlight", "#5AB4FF").toString()));
    m_renderer->setBassHighlight(QColor(settings.value("appearance/bassHighlight", "#FFB048").toString()));
    m_renderer->setInstrumentLight(
            qBound(60, settings.value("appearance/stageLight", 100).toInt(), 200) / 100.0f);
    const bool modelOk = m_renderer->loadModel(QString(ASSET_DIR) + "/accordion_front.png", &modelError);
    // A saved photo is restored here, before the window is built, so the stage
    // never flashes the plain background while the settings page loads it.
    {
        const QString path = settings.value("stage/backdrop").toString();
        const QImage photo = path.isEmpty() ? QImage() : QImage(path);
        if (!photo.isNull()) {
            m_renderer->setBackdrop(photo);
            m_renderer->setBackdropPlacement(
                settings.value("stage/backdropZoom", 1.0).toFloat(),
                QPointF(settings.value("stage/backdropX", 800.0).toDouble(),
                        settings.value("stage/backdropY", 450.0).toDouble()));
        }
    }

    m_soundKey = settings.value("audio/sound", "msbasic").toString();
    // The SF3 needs a few seconds to load, so it happens on a helper thread
    // while the window is already on screen; finishAudioLoad() applies the
    // saved presets as soon as the synth is ready.
    startAudioAsync();

    Fluent::Mica *root = new Fluent::Mica(this);
    setCentralWidget(root);
    QHBoxLayout *row = new QHBoxLayout(root);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    // The workspace owns the whole window: navigation lives in a panel that
    // only slides in when it is asked for.

    QWidget *content = new QWidget(root);
    QVBoxLayout *cv = new QVBoxLayout(content);
    cv->setContentsMargins(22, 16, 22, 16);
    cv->setSpacing(18);
    cv->addWidget(buildHeader());

    m_pages = new QStackedWidget(content);
    m_pages->addWidget(buildPerformPage());
    m_pages->addWidget(buildBassPage());
    m_pages->addWidget(buildSettingsPage());
    cv->addWidget(m_pages, 1);
    row->addWidget(content, 1);

    // The rail is a child of the window, not of the row: it slides over the
    // workspace instead of squeezing it, and it starts hidden so the stage owns
    // the full width. The scrim under it closes it on an outside click.
    Scrim *scrim = new Scrim(root);
    scrim->hide();
    scrim->onClose = [this]() { setNavOpen(false); };
    m_scrim = scrim;
    m_sidebar = buildSidebar();
    m_sidebar->setParent(root);
    m_sidebar->hide();
    m_navSlide = new QPropertyAnimation(m_sidebar, "pos", this);
    m_navSlide->setDuration(170);
    m_navSlide->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_navSlide, &QPropertyAnimation::finished, this, [this]() {
        if (!m_navOpen && m_sidebar) m_sidebar->hide();
    });

    connect(&m_timer, &QTimer::timeout, this, &MainWindow::tick);

    // The stage playhead only needs to follow coarse enough for the eye, and a
    // slow timer keeps it off the audio thread's back.
    m_headTimer.setInterval(40);
    connect(&m_headTimer, &QTimer::timeout, this, &MainWindow::updateTransport);

    m_midiPlayer = new MidiPlayer(&m_audio, this);
    connect(m_midiPlayer, &MidiPlayer::soundingChanged, this,
            [this](const QSet<QString> &notes, const QSet<int> &bass) {
                m_renderer->setActiveNotes(notes);
                setActiveBassIds(bass);
            });
    connect(m_midiPlayer, &MidiPlayer::finished, this, [this]() {
        m_renderer->setActiveNotes({});
        setActiveBassIds({});
        setStatus("MIDI file finished");
    });

    QShortcut *exportSc = new QShortcut(QKeySequence("Ctrl+E"), this);
    connect(exportSc, &QShortcut::activated, this, &MainWindow::exportVideo);
    // Ctrl+B opens or closes the navigation rail from anywhere.
    QShortcut *navSc = new QShortcut(QKeySequence("Ctrl+B"), this);
    connect(navSc, &QShortcut::activated, this, &MainWindow::toggleNav);
    QShortcut *quitSc = new QShortcut(QKeySequence("Ctrl+Q"), this);
    connect(quitSc, &QShortcut::activated, qApp, &QApplication::quit);

    showPage(0);
    if (!modelOk)
        setStatus("Model: " + modelError, QColor(0xF5A524));
    else if (m_audioLoading)
        setStatus("Loading sounds\u2026");
    else
        setStatus(QString("Ready \u00b7 %1").arg(m_audio.soundFontName()));
}

QWidget *MainWindow::buildSidebar() {
    // The rail floats over the workspace, so it paints its own card background
    // instead of sitting on the window gradient.
    Fluent::Card *panel = new Fluent::Card(this);
    panel->setObjectName("sidePanel");
    panel->setRadius(15);
    panel->setFixedWidth(252);
    QWidget *side = new QWidget(panel);
    QVBoxLayout *outer = new QVBoxLayout(panel);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(side);
    QVBoxLayout *v = new QVBoxLayout(side);
    v->setContentsMargins(18, 24, 18, 20);
    v->setSpacing(8);

    QHBoxLayout *brand = new QHBoxLayout;
    brand->setSpacing(12);
    QLabel *logo = new QLabel(side);
    logo->setObjectName("logo");
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedSize(38, 38);
    // The mark is the application icon itself: scaled into the slot, rounded to
    // the same 11 px the letter badge used and drawn at the screen's pixel ratio
    // so it stays sharp on a high density display.
    const int box = 38;
    const qreal ratio = logo->devicePixelRatioF();
    const QPixmap mark(QString::fromUtf8(APP_ICON));
    if (mark.isNull()) {
        logo->setObjectName("logoLetter");
        logo->setText("A");
    } else {
        QPixmap rounded(QSize(box, box) * ratio);
        rounded.setDevicePixelRatio(ratio);
        rounded.fill(Qt::transparent);
        QPainter painter(&rounded);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, box, box), 11, 11);
        painter.setClipPath(clip);
        QPixmap scaled = mark.scaled(QSize(box, box) * ratio,
                                     Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(ratio);
        painter.drawPixmap(0, 0, scaled);
        painter.end();
        logo->setPixmap(rounded);
    }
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

    QLabel *version = new QLabel("v1.0.1", side);
    version->setObjectName("field");
    v->addWidget(version);
    return panel;
}

QWidget *MainWindow::buildHeader() {
    QWidget *head = new QWidget(this);
    QHBoxLayout *h = new QHBoxLayout(head);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(16);

    // The navigation rail is hidden by default, so the header carries the only
    // way to bring it back.
    m_menuButton = new Fluent::PushButton(QString(), Fluent::PushButton::Ghost, head);
    m_menuButton->setGlyph(Fluent::Glyph::Menu);
    m_menuButton->setCompact(true);
    m_menuButton->setFixedSize(40, 40);
    m_menuButton->setToolTip("Navigation \u00b7 Ctrl+B");
    connect(m_menuButton, &QAbstractButton::clicked, this, &MainWindow::toggleNav);
    h->addWidget(m_menuButton, 0, Qt::AlignVCenter);

    QVBoxLayout *titles = new QVBoxLayout;
    titles->setSpacing(2);
    m_pageTitle = new QLabel("Perform", head);
    m_pageTitle->setObjectName("h1");
    m_pageTitle->setWordWrap(true);
    m_pageSub = new QLabel(head);
    m_pageSub->setObjectName("sub");
    // The page sentence is long, and the header also carries the warning pill
    // and the transport: wrapping keeps it readable in a narrow window instead
    // of cutting it off with no way to read the rest.
    m_pageSub->setWordWrap(true);
    // The block has to be allowed to squeeze and to wrap, or the stretch on the
    // right would hand it its full single-line width and let it be clipped.
    m_pageTitle->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    QSizePolicy subPolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    // Height for width: the row has to grow tall when the sentence wraps, or
    // the second line is drawn outside the label and stays unreadable.
    subPolicy.setHeightForWidth(true);
    m_pageSub->setSizePolicy(subPolicy);
    // Two lines are always reserved for the sentence under the title. The MIDI
    // file line is long enough to wrap, and a header squeezed to a single line
    // drew the rest outside the label, where it could not be read.
    QFont subFont = m_pageSub->font();
    subFont.setPixelSize(13);
    m_pageSub->setMinimumHeight(QFontMetrics(subFont).lineSpacing() * 2);
    titles->addWidget(m_pageTitle);
    titles->addWidget(m_pageSub);
    h->addLayout(titles, 1);

    // The experimental MIDI arrangement is easy to leave switched on, so the
    // header keeps saying what it changes for as long as it is on.
    m_arrangeWarning = new Fluent::WarningPill("Experimental", head);
    m_arrangeWarning->setObjectName("arrangeWarning");
    m_arrangeWarning->setToolTip("The experimental MIDI arrangement is on: the file may not "
                                "sound accurate. Turn it off in Settings \u203a MIDI files.");
    m_arrangeWarning->setVisible(arrangeMidi());
    h->addWidget(m_arrangeWarning, 0, Qt::AlignVCenter);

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

    m_midiButton = new Fluent::PushButton("Open MIDI", Fluent::PushButton::Subtle, head);
    m_midiButton->setToolTip(
            "Play a MIDI file on the accordion \u00b7 the file keeps its own rhythm");
    connect(m_midiButton, &QAbstractButton::clicked, this, &MainWindow::importMidi);
    h->addWidget(m_midiButton, 0, Qt::AlignVCenter);

    m_midiClear = new Fluent::PushButton("Close", Fluent::PushButton::Subtle, head);
    m_midiClear->setToolTip("Unload the MIDI file and go back to the typed song");
    connect(m_midiClear, &QAbstractButton::clicked, this, &MainWindow::clearMidi);
    m_midiClear->hide();
    h->addWidget(m_midiClear, 0, Qt::AlignVCenter);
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
    sv->setContentsMargins(12, 12, 12, 12);
    sv->setSpacing(0);
    Fluent::AspectBox *stageBox = new Fluent::AspectBox(m_stage);
    m_renderer->setParent(stageBox);
    stageBox->setAspect(16.0 / 9.0);
    stageBox->setRadius(10);
    stageBox->setContent(m_renderer);
    sv->addWidget(stageBox, 1);

    // Transport for a loaded MIDI file: drag anywhere on the bar to jump, so a
    // rehearsal can start in the middle without playing up to that point.
    m_transport = new QWidget(m_stage);
    QHBoxLayout *tv = new QHBoxLayout(m_transport);
    tv->setContentsMargins(4, 10, 4, 2);
    tv->setSpacing(12);
    m_playhead = new Fluent::Playhead(m_transport);
    connect(m_playhead, &Fluent::Playhead::seeking, this, &MainWindow::onMidiSeeking);
    connect(m_playhead, &Fluent::Playhead::seekReleased, this, &MainWindow::onMidiSeeked);
    m_timeLabel = new QLabel("0:00 / 0:00", m_transport);
    m_timeLabel->setObjectName("sub");
    tv->addWidget(m_playhead, 1);
    tv->addWidget(m_timeLabel, 0, Qt::AlignVCenter);
    m_transport->hide();
    sv->addWidget(m_transport, 0);

    // What the loaded file is: name, length, note count, left-hand buttons and
    // the key. Far too long for the status pill in the header, which used to
    // cut it, so it has its own two lines here under the transport.
    m_midiInfo = new QLabel(m_stage);
    m_midiInfo->setObjectName("sub");
    m_midiInfo->setWordWrap(true);
    m_midiInfo->setContentsMargins(4, 6, 4, 0);
    QFont infoFont = m_midiInfo->font();
    infoFont.setPixelSize(13);
    m_midiInfo->setFixedHeight(QFontMetrics(infoFont).lineSpacing() * 2 + 6);
    m_midiInfo->hide();
    sv->addWidget(m_midiInfo, 0);
    h->addWidget(m_stage, 1);

    QWidget *rail = new QWidget(page);
    rail->setFixedWidth(372);
    QVBoxLayout *rv = new QVBoxLayout(rail);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->setSpacing(18);

    Fluent::Card *song = new Fluent::Card(rail);
    QVBoxLayout *s = new QVBoxLayout(song);
    s->setContentsMargins(20, 18, 20, 18);
    s->setSpacing(8);
    QLabel *songTitle = new QLabel("Song", song);
    songTitle->setObjectName("h2");
    QLabel *songHint = new QLabel(
            "One token per beat \u00b7 D3[3] holds that note \u00b7 [Dm] plays a chord", song);
    songHint->setObjectName("sub");
    songHint->setWordWrap(true);
    s->addWidget(songTitle);
    s->addWidget(songHint);
    s->addSpacing(2);
    QLabel *melLabel = new QLabel("MELODY", song);
    melLabel->setObjectName("field");
    s->addWidget(melLabel);
    m_melody = new QPlainTextEdit(song);
    m_melody->setPlainText("Melody: E3 E3 F4 G3 G3 F4 E3 D3 C3 C3 D3 E3 E3 D3 D3 "
                           "E3 E3 F4 G3 G3 F4 E3 D3 C3 C3 D3 E3 D3 C3 C3");
    m_melody->setFixedHeight(88);
    m_melody->setPlaceholderText("do re mi fa sol la si  \u00b7  E3 F3 G3, D3[4] \u00b7 [Dm] [D7] [Cmaj7]");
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
    QHBoxLayout *styleRow = new QHBoxLayout;
    styleRow->setSpacing(10);
    QLabel *styleLabel = new QLabel("BASS STYLE", song);
    styleLabel->setObjectName("field");
    m_styleBox = new QComboBox(song);
    for (const QString &name : Theory::bassStyleNames()) m_styleBox->addItem(name);
    // The style is stored by name, not by index, so a new style added to the
    // list does not silently turn a saved "Waltz" into something else.
    QString savedStyle = QSettings("Acordion", "Studio").value("song/bassStyle").toString();
    // The style used to be called "Counterbass chord"; keep a saved session
    // pointing at the figure it names now.
    if (savedStyle == "Counterbass chord") savedStyle = "Bass chord";
    const int savedIndex = Theory::bassStyleNames().indexOf(savedStyle);
    m_bassStyle = static_cast<Theory::BassStyle>(
            qBound(0, savedIndex < 0 ? 0 : savedIndex, Theory::bassStyleNames().size() - 1));
    m_styleBox->setCurrentIndex((int)m_bassStyle);
    m_styleBox->setFixedWidth(190);
    m_styleBox->setToolTip(Theory::bassStyleHint(m_bassStyle));
    connect(m_styleBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                m_bassStyle = static_cast<Theory::BassStyle>(
                        qBound(0, index, Theory::bassStyleNames().size() - 1));
                QSettings("Acordion", "Studio").setValue("song/bassStyle",
                        Theory::bassStyleNames().value(index));
                m_styleBox->setToolTip(Theory::bassStyleHint(m_bassStyle));
            });
    styleRow->addWidget(styleLabel);
    styleRow->addWidget(m_styleBox);
    styleRow->addStretch(1);
    s->addLayout(styleRow);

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
    m_bpm->setToolTip("Tempo of the typed song, and of the loaded MIDI file: "
                      "the file keeps its own rhythm, only faster or slower.");
    connect(m_bpm, &QSpinBox::valueChanged, this, [this](int value) {
        QSettings("Acordion", "Studio").setValue("song/bpm", value);
        // An imported file follows the box too, so the tempo written here is
        // the tempo it is heard and exported at.
        if (m_midiPlayer && m_midiPlayer->hasSong()) applyMidiTempo();
        else if (m_timer.isActive()) m_timer.start(60000 / songBpm());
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
            b->setToolTip(QString("%1 · %2").arg(kindNames.value(row), kinds[row] == "cb" ? label : roots[col]));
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
    QLabel *legendNote = new QLabel(
        "The counterbass row prints the note it sounds: a major third above the "
        "column, so the C column reads E.", card);
    legendNote->setObjectName("field");
    legendNote->setWordWrap(true);
    cv->addWidget(legendNote);

    v->addWidget(card);
    return page;
}

QWidget *MainWindow::buildSettingsPage() {
    // The four cards are taller than a short window: the page scrolls, so the
    // cards keep their own spacing instead of being squeezed into each other.
    QScrollArea *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    QWidget *page = new QWidget(scroll);
    page->setObjectName("settingsPage");
    QVBoxLayout *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(18);

    Fluent::Card *sound = new Fluent::Card(page);
    QVBoxLayout *sndv = new QVBoxLayout(sound);
    sndv->setContentsMargins(22, 20, 22, 22);
    sndv->setSpacing(6);
    QLabel *sndTitle = new QLabel("Sound presets", sound);
    sndTitle->setObjectName("h2");
    QLabel *sndSub = new QLabel("Two fixed accordion sounds for the melody hand.", sound);
    sndSub->setObjectName("sub");
    sndv->addWidget(sndTitle);
    sndv->addWidget(sndSub);
    sndv->addSpacing(12);
    QGridLayout *sndGrid = new QGridLayout;
    sndGrid->setHorizontalSpacing(12);
    sndGrid->setVerticalSpacing(10);
    m_melodyPresetButton = new Fluent::PushButton("Accordion MS", Fluent::PushButton::Subtle, sound);
    m_stradellaButton = new Fluent::PushButton("Stradella", Fluent::PushButton::Subtle, sound);
    for (Fluent::PushButton *button : {m_melodyPresetButton, m_stradellaButton}) {
        button->setFixedWidth(196);
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }
    connect(m_melodyPresetButton, &QAbstractButton::clicked, this, [this]() { useAccordion("msbasic"); });
    connect(m_stradellaButton, &QAbstractButton::clicked, this, [this]() { useAccordion("stradella"); });
    sndGrid->addWidget(m_melodyPresetButton, 0, 0);
    sndGrid->addWidget(m_stradellaButton, 0, 1);
    sndGrid->setColumnStretch(2, 1);
    sndv->addLayout(sndGrid);
    sndv->addSpacing(4);
    QLabel *sndHint = new QLabel("The left hand always keeps the Stradella bass rows.", sound);
    sndHint->setObjectName("sub");
    sndv->addWidget(sndHint);
    sndv->addSpacing(6);
    m_soundInfo = new QLabel(sound);
    m_soundInfo->setObjectName("sub");
    m_soundInfo->setWordWrap(true);
    sndv->addWidget(m_soundInfo);
    v->addWidget(sound);
    updateSoundPresets();

    // A piano piece is not an accordion piece: this card is the only place the
    // arrangement is switched on, and it says plainly what it does, because a
    // file that already suits the instrument should play exactly as written.
    Fluent::Card *midiCard = new Fluent::Card(page);
    QVBoxLayout *mv = new QVBoxLayout(midiCard);
    mv->setContentsMargins(22, 20, 22, 22);
    mv->setSpacing(6);
    QLabel *midiTitle = new QLabel("MIDI files", midiCard);
    midiTitle->setObjectName("h2");
    QLabel *midiSub = new QLabel("Optional, experimental: a simpler way to play a piano file.", midiCard);
    midiSub->setObjectName("sub");
    mv->addWidget(midiTitle);
    mv->addWidget(midiSub);
    mv->addSpacing(12);
    QHBoxLayout *midiRow = new QHBoxLayout;
    midiRow->setSpacing(16);
    QVBoxLayout *midiText = new QVBoxLayout;
    midiText->setSpacing(2);
    // The settings card wears the same amber warning the header shows, so the
    // experimental state is obvious before the switch is even touched.
    QHBoxLayout *arrangeTitleRow = new QHBoxLayout;
    arrangeTitleRow->setSpacing(10);
    QLabel *arrangeName = new QLabel("Arrange for the accordion", midiCard);
    Fluent::WarningPill *arrangeTag = new Fluent::WarningPill("experimental", midiCard);
    arrangeTag->setToolTip("Still being tuned. When switched on, the MIDI file may not sound "
                           "accurate, and the header warns about it while it is on.");
    arrangeTitleRow->addWidget(arrangeName, 0, Qt::AlignVCenter);
    arrangeTitleRow->addWidget(arrangeTag, 0, Qt::AlignVCenter);
    arrangeTitleRow->addStretch(1);
    QLabel *arrangeHint = new QLabel("Still being tuned: the result depends on the piece and may "
                                     "differ from what an accordionist would choose. It plays the "
                                     "melody alone in the right hand and the chords as Stradella "
                                     "buttons close to each other, in the key found in the file. "
                                     "Off, the file plays exactly as written.",
                                     midiCard);
    arrangeHint->setObjectName("sub");
    arrangeHint->setWordWrap(true);
    midiText->addLayout(arrangeTitleRow);
    midiText->addWidget(arrangeHint);
    m_arrangeSwitch = new Fluent::ToggleSwitch(midiCard);
    m_arrangeSwitch->setObjectName("arrangeSwitch");
    m_arrangeSwitch->setChecked(arrangeMidi());
    connect(m_arrangeSwitch, &QAbstractButton::toggled, this, &MainWindow::setArrangeMidi);
    midiRow->addLayout(midiText, 1);
    midiRow->addWidget(m_arrangeSwitch, 0, Qt::AlignTop);
    mv->addLayout(midiRow);
    v->addWidget(midiCard);

    // Plasma has its own file dialog, a separate program, so the choice is
    // written down here instead of being forced on every session: the built-in
    // widget stays for the machines that do not ship kdialog.
    Fluent::Card *files = new Fluent::Card(page);
    QVBoxLayout *fv = new QVBoxLayout(files);
    fv->setContentsMargins(22, 20, 22, 22);
    fv->setSpacing(6);
    QLabel *filesTitle = new QLabel("File dialogs", files);
    filesTitle->setObjectName("h2");
    QLabel *filesSub = new QLabel("Which window opens when a file is chosen.", files);
    filesSub->setObjectName("sub");
    fv->addWidget(filesTitle);
    fv->addWidget(filesSub);
    fv->addSpacing(12);
    m_dialogBox = new QComboBox(files);
    m_dialogBox->addItem("Automatic \u00b7 kdialog on Plasma", "auto");
    m_dialogBox->addItem("kdialog", "kdialog");
    m_dialogBox->addItem("Qt, built-in", "builtin");
    m_dialogBox->addItem("Custom command", "custom");
    m_dialogBox->setFixedWidth(250);
    m_dialogBox->setCurrentIndex(qMax(0, m_dialogBox->findData(
            QSettings("Acordion", "Studio").value("dialogs/tool", "auto").toString())));
    const bool hasKdialog = !kdialogTool().isEmpty();
    m_dialogBox->setToolTip(hasKdialog
            ? "kdialog is the Plasma file dialog; the built-in one is the Qt widget "
              "inside this window and never opens another program."
            : "kdialog is not installed, so the built-in dialog is used.");
    // Any other picker that prints the chosen path works here: zenity, yad, a
    // wrapper around nautilus, a portal helper. The placeholders keep the
    // command from having to guess the folder, the title or the filter.
    m_dialogCommand = new QLineEdit(files);
    m_dialogCommand->setText(QSettings("Acordion", "Studio").value("dialogs/custom").toString());
    m_dialogCommand->setPlaceholderText(
            "zenity --file-selection --title={title} --filename={file}");
    m_dialogCommand->setClearButtonEnabled(true);
    m_dialogCommand->setEnabled(m_dialogBox->currentData().toString() == "custom");
    m_dialogCommand->setToolTip(
            "The command prints the chosen path on its output. {title}, {mode} "
            "(open or save), {dir}, {name}, {file} and {filter} are filled in first.");
    connect(m_dialogCommand, &QLineEdit::textChanged, this, [](const QString &text) {
        QSettings("Acordion", "Studio").setValue("dialogs/custom", text.trimmed());
    });
    connect(m_dialogBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                if (!m_dialogBox) return;
                const QString mode = m_dialogBox->itemData(index).toString();
                QSettings("Acordion", "Studio").setValue("dialogs/tool", mode);
                if (m_dialogCommand) m_dialogCommand->setEnabled(mode == "custom");
            });
    QLabel *filesHint = new QLabel(hasKdialog
            ? "Automatic already picks kdialog on Plasma. The last folder is remembered "
              "the same way by all of them. A custom command runs through the shell and "
              "prints the chosen path; {dir}, {name} and {file} are the folder, the file "
              "name and the full path it starts on, {mode} is open or save, {filter} is "
              "the file pattern."
            : "kdialog was not found on this system, so the built-in dialog is used. A "
              "custom command runs through the shell and prints the chosen path; {dir}, "
              "{name} and {file} are the folder, the file name and the full path it "
              "starts on, {mode} is open or save, {filter} is the file pattern.", files);
    filesHint->setObjectName("sub");
    filesHint->setWordWrap(true);
    fv->addWidget(m_dialogBox);
    fv->addSpacing(8);
    fv->addWidget(m_dialogCommand);
    fv->addSpacing(6);
    fv->addWidget(filesHint);
    v->addWidget(files);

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
        {"Blue", "#4F9DFF"}, {"Teal", "#2FD6C3"}, {"Violet", "#A78BFA"}, {"Amber", "#F5A524"},
        {"Grey", "#8A8F98"}};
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
        hv->addSpacing(12);
        QLabel *rowLabel = new QLabel(label, highlight);
        rowLabel->setObjectName("field");
        hv->addWidget(rowLabel);
        QHBoxLayout *row = new QHBoxLayout;
        row->setSpacing(10);
        row->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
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

    // The artwork is a photograph, not a render, so in a dark room the case
    // swallows the keys. The slider lifts the shadows of the picture without
    // touching the file on disk, and the exported video follows the same value.
    Fluent::Card *light = new Fluent::Card(page);
    QVBoxLayout *ltv = new QVBoxLayout(light);
    ltv->setContentsMargins(22, 20, 22, 22);
    ltv->setSpacing(6);
    QLabel *lightTitle = new QLabel("Stage light", light);
    lightTitle->setObjectName("h2");
    QLabel *lightSub = new QLabel("How brightly the instrument is lit on the stage.", light);
    lightSub->setObjectName("sub");
    ltv->addWidget(lightTitle);
    ltv->addWidget(lightSub);
    ltv->addSpacing(12);
    QHBoxLayout *lightRow = new QHBoxLayout;
    lightRow->setSpacing(12);
    m_lightSlider = new QSlider(Qt::Horizontal, light);
    m_lightSlider->setRange(60, 200);
    m_lightSlider->setSingleStep(5);
    m_lightSlider->setPageStep(10);
    m_lightSlider->setValue(qBound(60, QSettings("Acordion", "Studio")
                                               .value("appearance/stageLight", 100).toInt(),
                                    200));
    m_lightValue = new QLabel(light);
    m_lightValue->setObjectName("field");
    m_lightValue->setFixedWidth(52);
    m_lightValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_lightValue->setText(QString("%1%").arg(m_lightSlider->value()));
    connect(m_lightSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_lightValue) m_lightValue->setText(QString("%1%").arg(value));
        QSettings("Acordion", "Studio").setValue("appearance/stageLight", value);
        if (m_renderer) m_renderer->setInstrumentLight(value / 100.0f);
    });
    QLabel *lightHint = new QLabel("100% is the picture as it is; raise it when the room is "
                                   "dark, lower it when the case glares.", light);
    lightHint->setObjectName("sub");
    lightHint->setWordWrap(true);
    lightRow->addWidget(m_lightSlider, 1);
    lightRow->addWidget(m_lightValue, 0, Qt::AlignVCenter);
    ltv->addLayout(lightRow);
    ltv->addSpacing(4);
    ltv->addWidget(lightHint);
    v->addWidget(light);

    v->addWidget(buildBackdropCard(page));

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
    scroll->setWidget(page);
    return scroll;
}

QWidget *MainWindow::buildBackdropCard(QWidget *page) {
    Fluent::Card *card = new Fluent::Card(page);
    QVBoxLayout *v = new QVBoxLayout(card);
    v->setContentsMargins(22, 20, 22, 22);
    v->setSpacing(6);
    QLabel *title = new QLabel("Stage background", card);
    title->setObjectName("h2");
    QLabel *sub = new QLabel("Put your own photo behind the accordion: it sits behind the keys on the perform page and in the exported video.", card);
    sub->setObjectName("sub");
    sub->setWordWrap(true);
    v->addWidget(title);
    v->addWidget(sub);
    v->addSpacing(12);

    QHBoxLayout *row = new QHBoxLayout;
    row->setSpacing(10);
    m_backdropName = new QLabel(card);
    m_backdropName->setObjectName("field");
    auto *choose = new Fluent::PushButton("Choose photo\u2026", Fluent::PushButton::Subtle, card);
    m_editBackdrop = new Fluent::PushButton("Edit framing\u2026", Fluent::PushButton::Subtle, card);
    m_clearBackdrop = new Fluent::PushButton("Remove", Fluent::PushButton::Ghost, card);
    for (Fluent::PushButton *button : {choose, m_editBackdrop, m_clearBackdrop})
        button->setCompact(true);
    connect(choose, &QAbstractButton::clicked, this, &MainWindow::chooseBackdrop);
    connect(m_editBackdrop, &QAbstractButton::clicked, this, &MainWindow::editBackdrop);
    connect(m_clearBackdrop, &QAbstractButton::clicked, this, &MainWindow::clearBackdrop);
    row->addWidget(m_backdropName, 1);
    row->addWidget(choose);
    row->addWidget(m_editBackdrop);
    row->addWidget(m_clearBackdrop);
    v->addLayout(row);
    updateBackdropUi();
    return card;
}

QString MainWindow::lastDir(const QString &key, QStandardPaths::StandardLocation fallback) const {
    const QString saved = QSettings("Acordion", "Studio").value("paths/" + key).toString();
    // A folder can be moved or deleted between runs; the usual place is a much
    // better answer than a dialog that opens on nothing.
    if (!saved.isEmpty() && QDir(saved).exists()) return saved;
    return QStandardPaths::writableLocation(fallback);
}

void MainWindow::rememberDir(const QString &key, const QString &file) {
    const QString folder = QFileInfo(file).absolutePath();
    if (folder.isEmpty() || !QDir(folder).exists()) return;
    QSettings("Acordion", "Studio").setValue("paths/" + key, folder);
}

bool MainWindow::useDesktopDialog() const {
    const QString mode = QSettings("Acordion", "Studio").value("dialogs/tool", "auto").toString();
    if (mode == "builtin") return false;
    // A custom command with nothing typed in it is no command at all.
    if (mode == "custom") return !dialogCommand().isEmpty();
    if (kdialogTool().isEmpty()) return false; // nothing to run, so keep the widgets
    return mode == "kdialog" || plasmaSession();
}

QString MainWindow::desktopDialog(bool save, const QString &title, const QString &start,
                                  const QString &patterns, bool *handled) {
    *handled = false;
    const QString folder = start.isEmpty() ? QDir::homePath() : start;
    const QString mode = QSettings("Acordion", "Studio").value("dialogs/tool", "auto").toString();
    QString program;
    QStringList args;
    if (mode == "custom") {
        // The command is the user's own; the values are quoted so a folder with
        // a space or a quote in it reaches it exactly as it was typed.
        QString command = dialogCommand();
        if (command.isEmpty()) return QString();
        command.replace("{title}", shellQuote(title));
        command.replace("{mode}", save ? "save" : "open");
        command.replace("{dir}", shellQuote(QFileInfo(folder).absolutePath()));
        command.replace("{name}", shellQuote(QFileInfo(folder).fileName()));
        command.replace("{file}", shellQuote(folder));
        command.replace("{filter}", shellQuote(patterns));
        program = QStringLiteral("/bin/sh");
        args << "-c" << command;
    } else {
        program = kdialogTool();
        if (program.isEmpty()) return QString();
        args << "--title" << title
             << (save ? "--getsavefilename" : "--getopenfilename")
             << folder << patterns;
    }
    QProcess p;
    // The wait goes through the event loop: kdialog is a window of its own, and
    // a blocking wait would freeze the stage behind it while the user browses.
    QEventLoop loop;
    QObject::connect(&p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                     &loop, &QEventLoop::quit);
    p.start(program, args);
    if (!p.waitForStarted(3000)) return QString();
    // From here the answer is the dialog's own: a cancel is an exit code, not a
    // failure, and showing the Qt dialog behind it would ask the same thing
    // twice.
    *handled = true;
    loop.exec();
    // 127 is the shell saying it could not find the program: that is a typo in
    // the command, so the built-in dialog opens instead of nothing happening.
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 127) {
        *handled = false;
        return QString();
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) return QString();
    // A tool may print more than the path, so the first line that names a real
    // file wins; a save names a file that does not exist yet.
    const QStringList lines = QString::fromLocal8Bit(p.readAllStandardOutput())
                                  .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QString picked = line.trimmed();
        if (picked.isEmpty()) continue;
        if (save || QFileInfo::exists(picked)) return picked;
    }
    return QString();
}

QString MainWindow::openFileDialog(const QString &title, const QString &start,
                                   const QString &filter, const QString &patterns) {
    if (useDesktopDialog()) {
        bool handled = false;
        const QString picked = desktopDialog(false, title, start, patterns, &handled);
        if (handled) return picked;
    }
    // DontUseNativeDialog keeps the Qt widgets in this process: the native path
    // is the KIO one that prints the warnings above.
    return QFileDialog::getOpenFileName(this, title, start, filter, nullptr,
                                        QFileDialog::DontUseNativeDialog);
}

QString MainWindow::saveFileDialog(const QString &title, const QString &start,
                                   const QString &filter, const QString &patterns) {
    if (useDesktopDialog()) {
        bool handled = false;
        const QString picked = desktopDialog(true, title, start, patterns, &handled);
        if (handled) return picked;
    }
    return QFileDialog::getSaveFileName(this, title, start, filter, nullptr,
                                        QFileDialog::DontUseNativeDialog);
}

void MainWindow::chooseBackdrop() {
    const QString start = lastDir("backdrop", QStandardPaths::PicturesLocation);
    const QString file = openFileDialog("Choose a background picture", start,
        "Images (*.png *.jpg *.jpeg *.webp *.bmp)",
        "*.png *.jpg *.jpeg *.webp *.bmp|Images");
    if (file.isEmpty()) return;
    rememberDir("backdrop", file);
    const QImage photo(file);
    if (photo.isNull()) {
        setStatus("That picture could not be opened", QColor(0xF5A524));
        return;
    }
    // Choosing a picture is only half the job: the framing is what decides
    // where it lands, so the editor opens straight away.
    openBackdropEditor(photo, file);
}

void MainWindow::editBackdrop() {
    QSettings settings("Acordion", "Studio");
    const QString path = settings.value("stage/backdrop").toString();
    const QImage photo = path.isEmpty() ? QImage() : QImage(path);
    if (photo.isNull()) {
        chooseBackdrop();
        return;
    }
    openBackdropEditor(photo, path);
}

void MainWindow::openBackdropEditor(const QImage &photo, const QString &sourcePath) {
    // The accordion is drawn over the photo inside the editor, so the crop is
    // picked against the composition the perform page will show.
    BackgroundEditor editor(photo,
                            m_renderer->backdropEnabled() ? m_renderer->backdropZoom() : 1.f,
                            m_renderer->backdropCenter(), m_renderer->artwork(), this);
    if (editor.exec() != QDialog::Accepted) return;
    QSettings("Acordion", "Studio").setValue("stage/backdrop", sourcePath);
    applyBackdrop(photo, editor.zoom(), editor.center());
    setStatus("Background updated");
}

void MainWindow::applyBackdrop(const QImage &photo, float zoom, const QPointF &center) {
    if (!m_renderer) return;
    m_renderer->setBackdrop(photo);
    m_renderer->setBackdropPlacement(zoom, center);
    QSettings settings("Acordion", "Studio");
    settings.setValue("stage/backdropZoom", zoom);
    settings.setValue("stage/backdropX", center.x());
    settings.setValue("stage/backdropY", center.y());
    updateBackdropUi();
}

void MainWindow::clearBackdrop() {
    if (!m_renderer) return;
    m_renderer->setBackdrop(QImage());
    m_renderer->setBackdropPlacement(1.f, QPointF(800, 450));
    QSettings settings("Acordion", "Studio");
    settings.remove("stage/backdrop");
    settings.remove("stage/backdropZoom");
    settings.remove("stage/backdropX");
    settings.remove("stage/backdropY");
    updateBackdropUi();
    setStatus("Background removed");
}

void MainWindow::updateBackdropUi() {
    if (!m_backdropName) return;
    const QString path = QSettings("Acordion", "Studio").value("stage/backdrop").toString();
    const bool hasPhoto = m_renderer && m_renderer->backdropEnabled();
    m_backdropName->setText(hasPhoto && !path.isEmpty()
                                ? QFileInfo(path).fileName()
                                : "No picture \u2014 the stage keeps its plain background");
    if (m_editBackdrop) m_editBackdrop->setEnabled(hasPhoto);
    if (m_clearBackdrop) m_clearBackdrop->setEnabled(hasPhoto);
}

void MainWindow::showPage(int index) {
    if (!m_pages || index < 0 || index >= m_pages->count()) return;
    m_pages->setCurrentIndex(index);
    for (int i = 0; i < 3; ++i)
        if (m_nav[i]) m_nav[i]->setSelected(i == index);
    static const char *titles[3] = {"Perform", "Bass chart", "Appearance"};
    if (m_pageTitle) m_pageTitle->setText(titles[index]);
    updatePageSub();
    // Coming back to the stage repaints the whole instrument: the pages are
    // stacked on top of each other, and a stale frame from the bass chart used
    // to survive in the corners of the stage.
    if (index == 0 && m_renderer) m_renderer->update();
    // Picking a page is the whole point of the rail, so it steps out of the way
    // again and leaves the workspace alone.
    setNavOpen(false);
}

// The page sentence sits under the title, where it can wrap onto two lines. The
// file line is far too long for it and gets its own row on the Perform page.
void MainWindow::updatePageSub() {
    if (!m_pageSub) return;
    static const char *subs[3] = {
        "Play the song and watch every key light up in real time",
        "All 120 Stradella buttons \u2014 click one to hear it",
        "Theme, accent colour, highlight colours and session details"};
    m_pageSub->setText(subs[qBound(0, m_pages ? m_pages->currentIndex() : 0, 2)]);
}

void MainWindow::toggleNav() { setNavOpen(!m_navOpen); }

bool MainWindow::navOpen() const { return m_navOpen; }

void MainWindow::setNavOpen(bool open) {
    if (!m_sidebar || !m_scrim || !m_navSlide) return;
    if (m_navOpen == open) return;
    m_navOpen = open;
    QWidget *host = m_sidebar->parentWidget();
    if (!host) return;
    m_scrim->setGeometry(host->rect());
    m_sidebar->resize(m_sidebar->width(), host->height());
    m_navSlide->stop();
    if (open) {
        m_sidebar->move(-m_sidebar->width(), 0);
        m_scrim->show();
        m_scrim->raise();
        m_sidebar->show();
        m_sidebar->raise();
        m_navSlide->setStartValue(QPoint(-m_sidebar->width(), 0));
    } else {
        m_scrim->hide();
        m_navSlide->setStartValue(m_sidebar->pos());
    }
    m_navSlide->setEndValue(QPoint(open ? 0 : -m_sidebar->width(), 0));
    m_navSlide->start();
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    if (!m_sidebar || !m_scrim) return;
    QWidget *host = m_sidebar->parentWidget();
    if (!host) return;
    m_scrim->setGeometry(host->rect());
    m_sidebar->resize(m_sidebar->width(), host->height());
    m_sidebar->move(m_navOpen ? 0 : -m_sidebar->width(), 0);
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

bool MainWindow::arrangeMidi() const {
    return QSettings("Acordion", "Studio").value("midi/arrange", false).toBool();
}

// Read when a file is loaded, and applied at once when the switch moves, so a
// file already open follows the setting instead of needing to be reopened.
void MainWindow::setArrangeMidi(bool on) {
    QSettings("Acordion", "Studio").setValue("midi/arrange", on);
    if (m_arrangeWarning) m_arrangeWarning->setVisible(on);
    if (!m_midiPlayer) return;
    const double was = m_midiPlayer->position();
    const bool wasPlaying = m_midiPlayer->playing();
    m_midiPlayer->setArrange(on);
    refreshMidiUi();
    if (m_midiPlayer->hasSong() && was > 0.0) {
        m_midiPlayer->seek(std::min(was, m_midiPlayer->duration()));
        if (m_playhead) m_playhead->setPosition(m_midiPlayer->position());
    }
    if (wasPlaying) {
        m_midiPlayer->play();
        if (m_midiPlayer->playing()) m_headTimer.start();
    }
}

void MainWindow::setStatus(const QString &text, const QColor &dot) {
    if (!m_statusBadge) return;
    m_statusBadge->setText(text);
    m_statusBadge->setDotColor(dot.isValid() ? dot : Fluent::accent());
}

int MainWindow::songBpm() const {
    return m_bpm ? m_bpm->value() : 120;
}

// A MIDI file carries its own tempo, so the box cannot replace it note by note.
// The first tempo in the file is kept as the reference: one typed number then
// plays the whole file faster or slower, and the export follows the same clock.
void MainWindow::applyMidiTempo() {
    if (!m_midiPlayer || !m_midiPlayer->hasSong()) return;
    const int source = std::max(1, m_midiPlayer->song().tempo);
    m_midiPlayer->setSpeed(double(songBpm()) / source);
    if (m_midiPlayer->playing()) m_headTimer.start();
    updateTransport();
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

MainWindow::~MainWindow() {
    if (m_audioLoader.joinable()) m_audioLoader.join();
    m_audio.stopLive();
}

// The laptop keyboard is laid out like a piano: the bottom letter row is the
// lower octave and the number row the octave above. The table is keyed by Qt
// key code, never by the character the key produces, so a layout or a
// shortcut that turns a key into some other character cannot play a note.
static const QHash<int, int> &laptopKeys() {
    static const QHash<int, int> map = [] {
        const int lower[12] = {Qt::Key_Z, Qt::Key_S, Qt::Key_X, Qt::Key_D, Qt::Key_C,
                               Qt::Key_V, Qt::Key_G, Qt::Key_B, Qt::Key_H, Qt::Key_N,
                               Qt::Key_J, Qt::Key_M};
        const int upper[12] = {Qt::Key_Q, Qt::Key_2, Qt::Key_W, Qt::Key_3, Qt::Key_E,
                               Qt::Key_R, Qt::Key_5, Qt::Key_T, Qt::Key_6, Qt::Key_Y,
                               Qt::Key_7, Qt::Key_U};
        QHash<int, int> m;
        for (int i = 0; i < 12; ++i) m.insert(lower[i], 53 + i);
        for (int i = 0; i < 12; ++i) m.insert(upper[i], 65 + i);
        return m;
    }();
    return map;
}

QString MainWindow::noteForKey(const QKeyEvent *e) const {
    const auto it = laptopKeys().constFind(e->key());
    if (it == laptopKeys().constEnd()) return QString();
    return Theory::midiToNote(it.value());
}

void MainWindow::releaseHeldKeys() {
    if (m_held.isEmpty()) return;
    const QSet<QString> held = m_held;
    m_held.clear();
    for (const QString &n : held) m_audio.noteOff(n);
    m_renderer->setActiveNotes(m_melodyHeld);
}

void MainWindow::changeEvent(QEvent *e) {
    QMainWindow::changeEvent(e);
    // Switching to another program while a key is down means the release
    // never arrives, so the note would sound forever: let every key go.
    const bool leaving = e->type() == QEvent::WindowDeactivate
            || (e->type() == QEvent::ActivationChange && !isActiveWindow());
    if (leaving) releaseHeldKeys();
}

bool MainWindow::eventFilter(QObject *o, QEvent *e) {
    // A window manager reports the switch to another program in more than one
    // way, so both the application and this window are watched. Either one
    // means the same thing: no key can still be down.
    if (e->type() == QEvent::ApplicationDeactivate
        || e->type() == QEvent::WindowDeactivate
        || (e->type() == QEvent::FocusOut && o == this))
        releaseHeldKeys();
    return QMainWindow::eventFilter(o, e);
}

void MainWindow::keyPressEvent(QKeyEvent *e) {
    // Keys play only while this window is the one in use, and a modifier is
    // never a note: the Windows key on this laptop used to strike F3 from
    // another program because its character ended up in the piano rows.
    if (e->key() == Qt::Key_Escape) {
        if (m_navOpen) setNavOpen(false);
        return;
    }
    if (QApplication::activeWindow() && QApplication::activeWindow() != this) return;
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return; // a shortcut or the Windows key is never a note
    if (e->isAutoRepeat()) return; // a held key is one note, not a drum roll
    const QString note = noteForKey(e);
    if (!note.isEmpty()) {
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
    if (e->isAutoRepeat()) return;
    // The release is read without the modifier test, so a note that was
    // struck before Shift or Alt went down still stops when the key is let go.
    const QString note = noteForKey(e);
    if (!note.isEmpty() && m_held.remove(note)) {
        m_audio.noteOff(note);
        m_renderer->setActiveNotes(m_melodyHeld);
    }
}

// Puts the transport back to the start without playing anything. Stop uses
// it, so the playhead and the file agree on what "from the beginning" means.
void MainWindow::resetTransport() {
    if (m_midiPlayer) m_midiPlayer->stop();
    m_headTimer.stop();
    if (m_playhead) {
        m_playhead->setDuration(m_midiPlayer ? m_midiPlayer->duration() : 0.0);
        m_playhead->setPosition(0.0);
    }
    updateTransport();
}

void MainWindow::updateTransport() {
    if (!m_midiPlayer || !m_playhead) return;
    const bool loaded = m_midiPlayer->hasSong();
    const double total = loaded ? m_midiPlayer->duration() : 0.0;
    const double now = loaded ? m_midiPlayer->position() : 0.0;
    m_playhead->setDuration(total);
    m_playhead->setPosition(now);
    if (m_timeLabel)
        m_timeLabel->setText(QString("%1 / %2").arg(clockText(now), clockText(total)));
    if (!m_midiPlayer->playing() && m_headTimer.isActive()) m_headTimer.stop();
}

// Dragging the playhead pauses the file first, so the hands on stage move with
// the slider instead of fighting the score that is still running.
void MainWindow::onMidiSeeking(double seconds) {
    if (!m_midiPlayer || !m_midiPlayer->hasSong()) return;
    if (m_midiPlayer->playing()) {
        m_seekResume = true;
        m_midiPlayer->pause();
    }
    m_midiPlayer->seek(seconds);
    updateTransport();
}

void MainWindow::onMidiSeeked(double seconds) {
    if (!m_midiPlayer || !m_midiPlayer->hasSong()) return;
    m_midiPlayer->seek(seconds);
    if (m_seekResume) {
        m_seekResume = false;
        m_midiPlayer->play();
        if (m_midiPlayer->playing()) m_headTimer.start();
    }
    updateTransport();
}

void MainWindow::stop() {
    m_timer.stop();
    if (m_midiPlayer) m_midiPlayer->stop();
    ++m_gate; // pending release callbacks belong to the old run
    m_melodyHeld.clear();
    m_melodyHeldGen.clear();
    m_bassHoldCount.clear();
    m_audio.allOff();
    m_renderer->setActiveNotes({});
    setActiveBassIds({});
    resetTransport();
    setStatus("Stopped");
}

void MainWindow::bassClicked(int id) {
    if (id < 0 || id >= m_bassKinds.size()) return;
    // The row and column decide the sound, not the printed label: counterbass
    // buttons read as the note they sound, chord rows read as the root.
    const QString kind = m_bassKinds[id];
    const QString root = m_bassRoots[id];
    ++m_bassHoldCount[id];
    refreshBassHighlight();
    m_audio.bassNoteOn(kind, root);
    const int gate = m_gate;
    QTimer::singleShot(500, this, [this, kind, root, gate, id]() {
        if (gate != m_gate) return; // Stop already silenced this note
        m_audio.bassNoteOff(kind, root);
        const int left = m_bassHoldCount.value(id) - 1;
        if (left > 0) m_bassHoldCount[id] = left;
        else m_bassHoldCount.remove(id);
        refreshBassHighlight();
    });
}


void MainWindow::importMidi() {
    const QString path = openFileDialog(
            "Open a MIDI file", lastDir("midi", QStandardPaths::MusicLocation),
            "MIDI files (*.mid *.midi);;All files (*)",
            "*.mid *.midi|MIDI files\n*|All files");
    if (path.isEmpty()) return;
    loadMidiFile(path);
}

// Separated from the file dialog so the window can be driven headlessly.
bool MainWindow::loadMidiFile(const QString &path) {
    stop();
    QString error;
    if (!m_midiPlayer->load(path, &error)) {
        setStatus(error, QColor(0xF5A524));
        return false;
    }
    // However the file got here, dropped or picked, the next Open starts in the
    // folder it came from.
    rememberDir("midi", path);
    // The file was built around its own tempo, so the box shows that number
    // and the file starts out at exactly the speed it was written for.
    m_midiPlayer->setSpeed(1.0);
    if (m_bpm) {
        const QSignalBlocker block(m_bpm);
        m_bpm->setValue(std::clamp(m_midiPlayer->song().tempo, m_bpm->minimum(),
                                   m_bpm->maximum()));
    }
    m_midiPlayer->setArrange(arrangeMidi());
    refreshMidiUi();
    setStatus("MIDI \u00b7 press Play");
    // Whatever is left in the tempo box is the speed the file is wanted at, and
    // two ways of loading a file must not end up at two different speeds.
    applyMidiTempo();
    return true;
}

void MainWindow::clearMidi() {
    if (!m_midiPlayer || !m_midiPlayer->hasSong()) return;
    stop();
    m_midiPlayer->clear();
    m_renderer->setActiveNotes({});
    setActiveBassIds({});
    refreshMidiUi();
    setStatus("MIDI file unloaded");
}

// The header tells which file plays instead of the typed song, and how long
// it lasts, so an import that went to the wrong file is obvious right away.
void MainWindow::refreshMidiUi() {
    if (!m_midiPlayer || !m_midiButton) return;
    const bool loaded = m_midiPlayer->hasSong();
    m_midiButton->setText(loaded ? "Change MIDI" : "Open MIDI");
    if (m_midiClear) m_midiClear->setVisible(loaded);
    if (m_transport) m_transport->setVisible(loaded);
    if (m_midiInfo) {
        m_midiInfo->setText(loaded ? midiInfoLine() : QString());
        m_midiInfo->setVisible(loaded);
    }
    if (!loaded) {
        if (m_headTimer.isActive()) m_headTimer.stop();
        setWindowTitle("Acordion Studio");
        updatePageSub();
        return;
    }
    if (m_playhead) {
        m_playhead->setDuration(m_midiPlayer->duration());
        m_playhead->setPosition(m_midiPlayer->position());
    }
    updateTransport();
    setWindowTitle(QString("Acordion Studio \u00b7 %1").arg(m_midiPlayer->song().name));
    updatePageSub();
    // The badge keeps only the short state; the file line has room under the
    // page title.
    setStatus("MIDI \u00b7 press Play");
}

// The key is named because the arranger picks the chords from it: a wrong
// reading shows up there before the first bar is heard.
QString MainWindow::midiInfoLine() const {
    if (!m_midiPlayer || !m_midiPlayer->hasSong()) return QString();
    QString line = QString("%1 \u00b7 %2 \u00b7 %3 notes \u00b7 %4 left-hand buttons")
                           .arg(m_midiPlayer->song().name, clockText(m_midiPlayer->duration()))
                           .arg(m_midiPlayer->noteCount())
                           .arg(m_midiPlayer->leftCount());
    if (!m_midiPlayer->keyName().isEmpty())
        line += QString(" \u00b7 %1%2").arg(m_midiPlayer->keyName(),
                                             m_midiPlayer->arranged() ? QString(" (arranged)")
                                                                      : QString());
    return line;
}

void MainWindow::play() {
    if (m_audioLoading) {
        setStatus("Loading sounds\u2026");
        return;
    }
    if (m_midiPlayer && m_midiPlayer->hasSong()) {
        if (m_midiPlayer->playing()) return;
        // Starting from the playhead: a file that was scrubbed to 1:20 runs
        // from 1:20, the way a transport is expected to behave.
        m_midiPlayer->play();
        if (m_midiPlayer->playing()) {
            m_headTimer.start();
            setStatus("Playing the MIDI file\u2026");
        }
        return;
    }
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
    if (gate != m_gate) return; // a newer run (or Stop) owns the keyboard now
    m_audio.bassNoteOn(hit.kind, hit.root, hit.velocity);
    // Every button is counted instead of replaced, so a release can only
    // darken a button when nothing else still holds it down; two hits that
    // land on the same button (or on the same beat) cannot switch each
    // other off.
    const int id = Theory::stradellaId(hit.kind, hit.root);
    if (id >= 0) ++m_bassHoldCount[id];
    refreshBassHighlight();
    QTimer::singleShot(holdMs, this, [this, hit, gate, id]() {
        if (gate != m_gate) return;
        m_audio.bassNoteOff(hit.kind, hit.root);
        if (id >= 0) {
            const int left = m_bassHoldCount.value(id) - 1;
            if (left > 0) m_bassHoldCount[id] = left;
            else m_bassHoldCount.remove(id);
        }
        refreshBassHighlight();
    });
}

void MainWindow::refreshBassHighlight() {
    QSet<int> ids;
    for (auto it = m_bassHoldCount.cbegin(); it != m_bassHoldCount.cend(); ++it)
        if (it.value() > 0) ids.insert(it.key());
    setActiveBassIds(ids);
}

void MainWindow::tick() {
    // A timeout that was already queued when Stop was pressed still arrives
    // after QTimer::stop(), so without this check it would start one more beat
    // and sound a note after the performance ended.
    if (!m_timer.isActive()) return;
    if (m_step >= m_song.size()) { stop(); return; }
    const Theory::SongEvent &e = m_song[m_step];
    const int gate = m_gate;
    const double beatMs = 60000.0 / songBpm();
    QSet<QString> active;
    const float melodyVel = 0.82f + ((m_step * 29 + 7) % 9 - 4) * 0.008f;
    // A key that is still down from an earlier beat keeps sounding: a note
    // written with a length is held on, so D3[2] D3[2] is one tone of four
    // beats, while a plain token is a fresh attack and strikes the key again.
    for (const QString &n : e.melody) {
        if (m_melodyHeld.contains(n)) {
            if (e.held) continue; // held on, no second attack
            m_audio.noteOff(n);   // a plain token is played again
            m_melodyHeld.remove(n);
            m_melodyHeldGen.remove(n);
        }
        m_audio.noteOn(n, melodyVel);
        active.insert(n);
    }
    // "D3[3]" is held, not stabbed: it keeps sounding over the next beats and
    // is released by its own timer, so the length typed is the length heard.
    // A plain token still ends with its beat, which keeps a fast line crisp.
    QSet<QString> holding;
    if (e.length > 1.0 || !active.isEmpty()) {
        holding = active;
        m_melodyHeld += holding;
        // The release timer belongs to this hold only. Retriggering the same
        // key before it ends must not let the older timer cut the newer note.
        const int holdGen = ++m_holdGeneration;
        for (const QString &n : holding) m_melodyHeldGen[n] = holdGen;
        const int holdMs = std::max(60, (int)(beatMs * e.length * 0.96));
        QTimer::singleShot(holdMs, this, [this, holding, gate, holdGen]() {
            if (gate != m_gate) return;
            for (const QString &n : holding) {
                if (m_melodyHeldGen.value(n) != holdGen) continue;
                m_melodyHeldGen.remove(n);
                m_melodyHeld.remove(n);
                m_audio.noteOff(n);
            }
            m_renderer->setActiveNotes(m_melodyHeld);
        });
    }
    m_renderer->setActiveNotes(m_melodyHeld + active);
    // Left hand: bass on the beat, a short chord on the off-beat.
    const QVector<Theory::LeftHandHit> hits =
            Theory::leftHandPattern(e.bassToken, m_step, m_bassStyle);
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
    QTimer::singleShot((int)(beatMs * 0.85), this, [this, gate, active, holding]() {
        if (gate != m_gate) return;
        // Only the notes that were not written with a length stop here: a held
        // one is still sounding and must not be cut by the next beat.
        for (const QString &n : active)
            if (!holding.contains(n)) m_audio.noteOff(n);
        // The left hand is short by design, so it ends with the beat either
        // way. Clearing the counts before the next beat counts its own buttons
        // keeps the previous beat from darkening the chords of the new one.
        m_audio.bassOff();
        m_bassHoldCount.clear();
        this->m_renderer->setActiveNotes(m_melodyHeld);
        this->setActiveBassIds({});
    });
    ++m_step;
}

// What the export sheet shows before anything is rendered: the length of the
// file, the part that will be cut out of it, and the file it goes to.
double MainWindow::exportLength() const {
    if (m_midiPlayer && m_midiPlayer->hasSong()) return m_midiPlayer->duration();
    const int bpm = songBpm();
    const double beatSec = 60.0 / bpm;
    if (m_song.isEmpty()) return 8.0;
    return m_song.size() * beatSec;
}

bool MainWindow::askExportRange(double *start, double *end) {
    const double total = exportLength();
    const bool midi = m_midiPlayer && m_midiPlayer->hasSong();
    QDialog dlg(this);
    dlg.setWindowTitle("Export video");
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

    auto *title = new QLabel("Export video", card);
    title->setObjectName("h2");
    auto *detail = new QLabel(card);
    detail->setObjectName("sub");
    detail->setWordWrap(true);
    detail->setText(midi ? QString("MIDI file \u00b7 %1").arg(m_midiPlayer->song().name)
                          : QString("Typed song \u00b7 %1").arg(clockText(total)));

    auto *rangeTitle = new QLabel("Time range", card);
    rangeTitle->setObjectName("field");
    auto *range = new Fluent::RangeSlider(card);
    range->setMinimumSpan(0.5);
    range->setMaximum(total);
    range->setTicks(qMax(2, qMin(48, int(total / 4.0) + 1)));
    range->setValues(0.0, total);
    auto *span = new QLabel(card);
    span->setObjectName("sub");
    auto updateSpan = [range, span, total]() {
        span->setText(QString("From %1 to %2 \u00b7 %3 of %4")
                              .arg(clockText(range->start()), clockText(range->end()))
                              .arg(clockText(range->end() - range->start()), clockText(total)));
    };
    updateSpan();
    QObject::connect(range, &Fluent::RangeSlider::valuesChanged, range, updateSpan);

    auto *foot = new QHBoxLayout;
    foot->setSpacing(10);
    auto *reset = new Fluent::PushButton("Whole file", Fluent::PushButton::Ghost, card);
    reset->setCompact(true);
    auto *cancel = new Fluent::PushButton("Cancel", Fluent::PushButton::Subtle, card);
    cancel->setCompact(true);
    auto *go = new Fluent::PushButton("Export", Fluent::PushButton::Primary, card);
    go->setCompact(true);
    go->setGlyph(Fluent::Glyph::Download);
    QObject::connect(reset, &QAbstractButton::clicked, range, [range, total]() {
        range->setValues(0.0, total);
    });
    QObject::connect(cancel, &QAbstractButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(go, &QAbstractButton::clicked, &dlg, &QDialog::accept);
    foot->addWidget(reset, 0, Qt::AlignVCenter);
    foot->addStretch(1);
    foot->addWidget(cancel, 0, Qt::AlignVCenter);
    foot->addWidget(go, 0, Qt::AlignVCenter);

    cv->addWidget(title);
    cv->addWidget(detail);
    cv->addSpacing(2);
    cv->addWidget(rangeTitle);
    cv->addWidget(range);
    cv->addWidget(span);
    cv->addSpacing(4);
    cv->addLayout(foot);
    dlg.show();
    dlg.move(frameGeometry().center() - QPoint(dlg.width() / 2, dlg.height() / 2));
    dlg.raise();
    dlg.activateWindow();
    if (dlg.exec() != QDialog::Accepted) return false;
    *start = range->start();
    *end = range->end();
    return true;
}

void MainWindow::exportVideo() {
    if (m_exporting) return;
    if (m_audioLoading) {
        setStatus("Loading sounds\u2026");
        return;
    }
    const QString suggested =
            QDir(lastDir("export", QStandardPaths::MoviesLocation)).filePath("accordion.mp4");
    QString out = saveFileDialog("Export video", suggested,
                                 "MP4 video (*.mp4);;WebM video (*.webm)",
                                 "*.mp4|MP4 video\n*.webm|WebM video");
    if (out.isEmpty()) return;
    if (!QFileInfo(out).suffix().size()) out += ".mp4";
    rememberDir("export", out);
    double start = 0.0, end = -1.0;
    if (!askExportRange(&start, &end)) return;
    exportToFile(out, start, end);
}

void MainWindow::setSong(const QString &melody, const QString &bass, int bpm) {
    if (m_melody) m_melody->setPlainText(melody.trimmed());
    if (m_bassLine) m_bassLine->setPlainText(bass.trimmed());
    if (m_bpm) m_bpm->setValue(bpm);
    if (m_melody && m_bassLine)
        m_song = Theory::parseSong(m_melody->toPlainText(), m_bassLine->toPlainText(), songBpm());
}

// Loads both SoundFonts once: the Stradella one is required, MS Basic is only
// there for the extra general MIDI presets.
bool MainWindow::startAudio(QString *error) {
    if (!m_audio.init(QString(ASSET_DIR) + "/stradella_extended.sf2",
                      QString(ASSET_DIR) + "/MS Basic.sf3", error))
        return false;
    m_presets = m_audio.presets();
    return true;
}

// The SF3 needs a few seconds to load, so it is read on a helper thread while
// the window is already up.  finishAudioLoad() runs back on the GUI thread and
// only then applies the presets and starts the stream.
void MainWindow::startAudioAsync() {
    m_audioLoading = true;
    const QString stradella = QString(ASSET_DIR) + "/stradella_extended.sf2";
    const QString msBasic = QString(ASSET_DIR) + "/MS Basic.sf3";
    m_audioLoader = std::thread([this, stradella, msBasic]() {
        QString error;
        const bool ok = m_audio.init(stradella, msBasic, &error);
        QMetaObject::invokeMethod(this, [this, ok, error]() {
            finishAudioLoad(ok, error);
        }, Qt::QueuedConnection);
    });
}

void MainWindow::waitForAudio() {
    if (m_audioLoader.joinable()) m_audioLoader.join();
    QCoreApplication::processEvents();
}

void MainWindow::finishAudioLoad(bool ok, const QString &error) {
    m_audioLoading = false;
    if (ok) {
        m_presets = m_audio.presets();
        restoreSavedPresets();
        m_audio.startLive();
        setStatus(QString("Ready \u00b7 %1").arg(m_audio.soundFontName()));
    } else {
        // A missing optional SF3 must never leave the app silent.
        m_soundKey = "stradella";
        QString retryError = error;
        if (startAudio(&retryError)) {
            m_audio.startLive();
            setStatus(QString("Ready \u00b7 %1").arg(m_audio.soundFontName()));
        } else {
            setStatus("Audio: " + retryError, QColor(0xF5A524));
        }
    }
    updateSoundPresets();
    updateSessionInfo();
}

// The saved sound is one of the two fixed accordions; the left hand always
// keeps the Stradella bass rows.
void MainWindow::restoreSavedPresets() {
    SoundPreset melody;
    melody.font = m_soundKey == "stradella" ? 0 : 1;
    melody.bank = 0;
    melody.program = m_soundKey == "stradella" ? 1 : 21;
    for (const SoundPreset &candidate : m_presets)
        if (candidate.font == melody.font && candidate.bank == 0 &&
            candidate.program == melody.program) {
            melody = candidate;
            break;
        }
    if (!applyPreset(true, melody)) {
        // A SoundFont that is no longer there: fall back to Stradella.
        melody.font = 0;
        melody.bank = 0;
        melody.program = 1;
        applyPreset(true, melody);
    }
    SoundPreset bass;
    bass.font = 0;
    bass.bank = 0;
    bass.program = 0;
    applyPreset(false, bass);
}

int MainWindow::presetIndex(const ChannelPreset &channel) const {
    for (int i = 0; i < m_presets.size(); ++i) {
        const SoundPreset &preset = m_presets.at(i);
        if (preset.font == channel.font && preset.bank == channel.bank &&
            preset.program == channel.program)
            return i;
    }
    return -1;
}

bool MainWindow::applyPreset(bool melody, const SoundPreset &preset, QString *error) {
    if (!m_audio.selectPreset(melody, preset.font, preset.bank, preset.program, error))
        return false;
    QSettings settings("Acordion", "Studio");
    settings.setValue(melody ? "audio/melodyPreset" : "audio/bassPreset",
                      QString("%1:%2:%3").arg(preset.font).arg(preset.bank).arg(preset.program));
    updateSoundPresets();
    updateSessionInfo();
    return true;
}

// The instrument offers exactly two accordion sounds, no list: the General
// MIDI accordion from MS Basic (font 1, bank 0, program 21) and the Stradella
// one (font 0, bank 0, program 1).  The left hand always keeps the Stradella
// bass rows, whichever accordion the melody hand plays.
void MainWindow::useAccordion(const QString &key) {
    if (key != "msbasic" && key != "stradella") return;
    const int font = key == "msbasic" ? 1 : 0;
    const int program = key == "msbasic" ? 21 : 1;
    SoundPreset melody;
    bool found = false;
    for (const SoundPreset &preset : m_presets)
        if (preset.font == font && preset.bank == 0 && preset.program == program) {
            melody = preset;
            found = true;
            break;
        }
    if (!found) {
        setStatus(key == "msbasic" ? "Accordion MS: MS Basic is not loaded"
                                   : "Stradella: the SoundFont is not loaded",
                  QColor(0xF5A524));
        return;
    }
    SoundPreset bass;
    bass.font = 0;
    bass.bank = 0;
    bass.program = 0;
    const bool wasPlaying = m_timer.isActive();
    stop();
    QString error;
    if (!applyPreset(true, melody, &error)) {
        setStatus("Accordion: " + error, QColor(0xF5A524));
        updateSoundPresets();
        return;
    }
    applyPreset(false, bass);
    m_soundKey = key;
    QSettings("Acordion", "Studio").setValue("audio/sound", key);
    m_audio.startLive();
    updateSoundPresets();
    updateSessionInfo();
    setStatus(key == "msbasic" ? "Accordion: Accordion MS" : "Accordion: Stradella");
    if (wasPlaying) play();
}

void MainWindow::setBassStyle(Theory::BassStyle style) {
    m_bassStyle = style;
    if (m_styleBox) {
        const QSignalBlocker block(m_styleBox);
        m_styleBox->setCurrentIndex((int)style);
        m_styleBox->setToolTip(Theory::bassStyleHint(style));
    }
}

void MainWindow::updateSoundPresets() {
    if (m_audioLoading) {
        if (m_melodyPresetButton) {
            m_melodyPresetButton->setText("Accordion MS");
            m_melodyPresetButton->setKind(Fluent::PushButton::Subtle);
            m_melodyPresetButton->setEnabled(false);
        }
        if (m_stradellaButton) {
            m_stradellaButton->setText("Stradella");
            m_stradellaButton->setKind(Fluent::PushButton::Subtle);
            m_stradellaButton->setEnabled(false);
        }
        if (m_soundInfo) m_soundInfo->setText("Loading the SoundFonts...");
        return;
    }
    const ChannelPreset melody = m_audio.melodyPreset();
    const ChannelPreset bass = m_audio.bassPreset();
    auto available = [this](int font, int program) {
        for (const SoundPreset &preset : m_presets)
            if (preset.font == font && preset.bank == 0 && preset.program == program)
                return true;
        return false;
    };
    const bool msAvailable = available(1, 21);
    const bool stradellaAvailable = available(0, 1);
    if (m_melodyPresetButton) {
        const bool active = melody.font == 1 && melody.bank == 0 && melody.program == 21;
        m_melodyPresetButton->setEnabled(msAvailable);
        m_melodyPresetButton->setText("Accordion MS");
        m_melodyPresetButton->setToolTip(msAvailable
                ? "General MIDI accordion from MS Basic (bank 0, program 21)"
                : "MS Basic is not loaded");
        m_melodyPresetButton->setKind(active ? Fluent::PushButton::Primary
                                             : Fluent::PushButton::Subtle);
    }
    if (m_stradellaButton) {
        const bool active = melody.font == 0 && melody.bank == 0 && melody.program == 1;
        m_stradellaButton->setEnabled(stradellaAvailable);
        m_stradellaButton->setText("Stradella");
        m_stradellaButton->setToolTip(stradellaAvailable
                ? "Accordion from the Stradella SoundFont (bank 0, program 1)"
                : "stradella_extended.sf2 is not loaded");
        m_stradellaButton->setKind(active ? Fluent::PushButton::Primary
                                          : Fluent::PushButton::Subtle);
    }
    if (!m_soundInfo) return;
    if (!m_audio.ready()) {
        m_soundInfo->setText("No SoundFont loaded, so the instrument is silent.");
        return;
    }
    auto describe = [this](const ChannelPreset &channel) {
        const int index = presetIndex(channel);
        if (index < 0) return QString("missing preset");
        const SoundPreset &preset = m_presets.at(index);
        return QString("%1 - %2 (bank %3, program %4)")
                .arg(preset.name.isEmpty() ? QString("preset") : preset.name, preset.source)
                .arg(preset.bank)
                .arg(preset.program);
    };
    m_soundInfo->setText(QString("Melody: %1\nBass: %2")
                             .arg(describe(melody), describe(bass)));
}

void MainWindow::updateSessionInfo() {
    if (!m_aboutInfo) return;
    m_aboutInfo->setText(QString("Accordion model: %1\nSoundFont: %2\nBuilt with Qt %3")
                         .arg(m_renderer->isReady() ? "loaded" : "missing")
                         .arg(m_audio.ready() ? m_audio.soundFontName() : QString("not loaded"))
                         .arg(QString::fromLatin1(QT_VERSION_STR)));
}

bool MainWindow::setSound(const QString &key) {
    if (!m_audio.ready()) return false;
    if (key != "stradella" && key != "msbasic") return false;
    const bool wasPlaying = m_timer.isActive();
    stop();
    const bool ms = key == "msbasic";
    SoundPreset melody;
    melody.font = ms ? 1 : 0;
    melody.bank = 0;
    melody.program = ms ? 21 : 1;
    // The left hand always keeps the Stradella bass rows, whichever accordion
    // the melody hand plays: a General MIDI preset has no rows, so its chords
    // would stack under the melody and sound like a second arrangement.
    SoundPreset bass;
    bass.font = 0;
    bass.bank = 0;
    bass.program = 0;
    QString error;
    if (!applyPreset(true, melody, &error) || !applyPreset(false, bass, &error)) {
        setStatus("Audio: " + error, QColor(0xF5A524));
        return false;
    }
    m_soundKey = key;
    QSettings("Acordion", "Studio").setValue("audio/sound", key);
    m_audio.startLive();
    updateSoundPresets();
    updateSessionInfo();
    setStatus(QString("Ready \u00b7 %1").arg(m_audio.soundFontName()));
    if (wasPlaying) play();
    return true;
}

bool MainWindow::exportToFile(const QString &out, double start, double end) {
    if (m_exporting || out.isEmpty()) return false;
    // A loaded MIDI file has its own timeline, so it is drawn from its events
    // instead of the beat grid the typed song is laid out on.
    const bool midi = m_midiPlayer && m_midiPlayer->hasSong();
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
    if (!midi && m_song.isEmpty())
        m_song = Theory::parseSong(m_melody->toPlainText(), m_bassLine->toPlainText(), bpm);
    // -1 asks for the whole file; anything else is the range picked in the
    // sheet, kept inside the file and at least a tenth of a second long so the
    // encoder always gets a frame.
    const double fileLength = exportLength();
    const double from = std::clamp(start, 0.0, fileLength);
    const double to = end < 0.0 ? fileLength : std::clamp(end, from + 0.1, fileLength);
    const double duration = qMax(0.1, to - from);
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

    std::atomic<bool> cancelled{false};
    auto requestCancel = [&cancelled, cancel]() {
        if (cancelled) return;
        cancelled = true;
        cancel->setText("Cancelling...");
        cancel->setEnabled(false);
    };
    QObject::connect(cancel, &QAbstractButton::clicked, &dlg, requestCancel);
    QShortcut *escape = new QShortcut(QKeySequence(Qt::Key_Escape), &dlg);
    QObject::connect(escape, &QShortcut::activated, &dlg, requestCancel);
    bar->setRange(0, 0);   // busy while the audio is rendered offline
    detail->setText("Preparing audio");
    dlg.show();
    dlg.move(frameGeometry().center() - QPoint(dlg.width() / 2, dlg.height() / 2));
    dlg.raise();
    dlg.activateWindow();
    QApplication::processEvents();

    // ---- offline audio ----------------------------------------------------
    // Its own thread, so the sheet keeps painting and Cancel stays live while
    // the synth renders the whole song.
    m_audio.allOff();
    std::atomic<bool> audioDone{false};
    bool audioOk = false;
    std::thread audioThread([this, &audioDone, &cancelled, &audioOk, bpm, &tmp, midi, from, duration]() {
        const QString wav = tmp.path() + "/audio.wav";
        // A MIDI file is rendered straight into the picked span and on the
        // playback clock: the tempo the user typed squeezes the notes exactly
        // as it does live, and a two second clip no longer renders the song.
        const bool rendered = midi
                ? m_audio.renderMidiSong(m_midiPlayer->song(), m_midiPlayer->leftHand(),
                                         m_midiPlayer->leftButtons(), wav, &cancelled,
                                         m_midiPlayer->speed, from, duration)
                : m_audio.renderSong(m_song, bpm, wav, 2.0, m_bassStyle, &cancelled);
        // A typed song is rendered whole and then cut down to the picked span,
        // so the picture and the audio always cover the same seconds; the MIDI
        // render already starts on the first frame of the clip.
        audioOk = rendered && trimWavFile(wav, midi ? 0.0 : from, duration);
        audioDone = true;
    });
    while (!audioDone) {
        QApplication::processEvents(QEventLoop::AllEvents);
        QThread::msleep(2);
    }
    audioThread.join();
    if (cancelled) {
        m_audio.allOff();   // the partial render may leave notes sounding
        dlg.close();
        setStatus("Export cancelled", QColor(0xF5A524));
        return false;
    }
    if (!audioOk) {
        dlg.close();
        setStatus("Audio render failed", QColor(0xF5A524));
        return false;
    }
    bar->setRange(0, 1000);
    bar->setValue(0);
    detail->setText(QFileInfo(out).fileName());

    // ---- frames + encoder -------------------------------------------------
    const int fps = 30;
    const int frames = std::max(1, (int)(duration * fps + 0.5));
    // Export at the resolution the artwork was drawn for, not at whatever size
    // the window happens to have: a minimized window used to export a 52px
    // wide video.  Both numbers are even, as the encoders require.
    const int vw = 1600, vh = 900;
    // Frames come from a private renderer: resizing the widget on screen to
    // 1600x900 blew the artwork up in the window and left it zoomed afterwards.
    Renderer exporter;
    QString artError;
    if (!exporter.loadModel(QString(ASSET_DIR) + "/accordion_front.png", &artError)) {
        dlg.close();
        setStatus("Export needs the artwork", QColor(0xF5A524));
        return false;
    }
    exporter.setKeyHighlight(m_renderer->keyHighlight());
    exporter.setBassHighlight(m_renderer->bassHighlight());
    // The video is the stage, so it is lit the way the window is lit.
    exporter.setInstrumentLight(m_renderer->instrumentLight());
    // The video is the stage, so it gets the same photo and the same framing
    // the user picked in the editor.
    exporter.setBackdrop(m_renderer->backdrop());
    exporter.setBackdropPlacement(m_renderer->backdropZoom(), m_renderer->backdropCenter());
    exporter.setBackdropEnabled(m_renderer->backdropEnabled());
    exporter.resize(vw, vh);

    // Frames go straight into ffmpeg through a pipe instead of a temporary
    // folder: /tmp is a tmpfs on this machine, so a full song cached several
    // GB of PNG files in RAM and the OOM killer ended the export.
    QStringList args{"-y", "-progress", "pipe:1", "-nostats",
                     "-f", "rawvideo", "-pix_fmt", "rgba",
                     "-s", QString("%1x%2").arg(vw).arg(vh),
                     "-r", QString::number(fps), "-i", "-",
                     "-ss", QString::number(from, 'f', 3),
                     "-t", QString::number(duration, 'f', 3),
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
        // The strip starts at the picked second, so frame 0 is "from" and not
        // the beginning of the file.
        const double t = from + f / (double)fps;
        const int step = (int)(t / beatSec);
        QSet<QString> active;
        QSet<int> bass;
        if (midi) {
            m_midiPlayer->handsAt(t, &active, &bass);
        } else if (step >= 0 && step < m_song.size()) {
            const Theory::SongEvent &e = m_song[step];
            for (const QString &n : e.melody) active.insert(n);
            // Light what is actually sounding: the pattern alternates bass,
            // chord and counterbass, so the old "whole chord" highlight showed
            // the chord row while the bass row stayed dark.
            const double inBeat = t - step * beatSec;
            const QVector<Theory::LeftHandHit> hits =
                    Theory::leftHandPattern(e.bassToken, step, m_bassStyle);
            for (const Theory::LeftHandHit &h : hits) {
                if (inBeat < h.offset * beatSec) continue;
                if (inBeat >= (h.offset + h.length) * beatSec) continue;
                const int id = Theory::stradellaId(h.kind, h.root);
                if (id >= 0) bass.insert(id);
            }
            if (hits.isEmpty() && !e.bass.isEmpty()) {
                QSet<QString> labels;
                for (const QString &l : Theory::bassLabelsForNotes(e.bass)) labels.insert(l);
                bass = bassIdsForLabels(labels);
            }
        }
        exporter.setActiveNotes(active);
        exporter.setActiveBassIds(bass);
        const QImage img = exporter.grabFramebuffer()
                               .scaled(vw, vh, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                               .convertToFormat(QImage::Format_RGBA8888);
        for (int y = 0; y < img.height(); ++y) {
            if (ffmpeg.write(reinterpret_cast<const char *>(img.constScanLine(y)),
                             img.width() * 4) < 0) { writeFailed = true; break; }
        }
        // libx264 is slower than the renderer, so wait for it to drain: an
        // unbounded queue of raw frames is what ate the RAM before.
        int stalls = 0;
        while (!writeFailed && !cancelled && ffmpeg.bytesToWrite() > 4 * 1024 * 1024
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