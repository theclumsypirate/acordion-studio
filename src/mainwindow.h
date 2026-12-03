#pragma once
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QLabel>
#include <QTimer>
#include <QSet>
#include <QStandardPaths>
#include <atomic>
#include <thread>
#include "renderer.h"
#include "audio.h"
#include "theory.h"
#include "midiplayer.h"
#include "fluent/fluent.h"

class QStackedWidget;
class QComboBox;
class QSlider;
class QLineEdit;
class QPropertyAnimation;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Export the current song to an MP4/WebM file.  Also used by the headless
    // --export mode, so the checked path is the one the Export button runs.
    bool exportToFile(const QString &out, double start = 0.0, double end = -1.0);
    void setSong(const QString &melody, const QString &bass, int bpm);
    // Applies a ready-made pair of presets ("stradella" / "msbasic") and
    // remembers the choice.  Returns false when the samples cannot be loaded.
    bool setSound(const QString &key);
    void setBassStyle(Theory::BassStyle style);
    QString soundKey() const { return m_soundKey; }
    // Blocks until the SoundFonts are loaded; the headless export modes call
    // this because they need the synth before the window's event loop runs.
    void waitForAudio();
    // The photo behind the instrument: pick one, re-edit the framing, or drop
    // it and go back to the plain stage background.
    void chooseBackdrop();
    void editBackdrop();
    void clearBackdrop();
    // Separated from the file dialog so the window can be driven headlessly.
    bool loadMidiFile(const QString &path);

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void changeEvent(QEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private slots:
    void play();
    void stop();
    void exportVideo();
    // Opens a MIDI file and plays its own rhythm on the instrument; the typed
    // song keeps working once the file is unloaded again.
    void importMidi();
    void clearMidi();
    void tick();
    // Length of whatever would be exported right now, in seconds.
    double exportLength() const;
    // Sheet with the time range; false when the user cancels it.
    bool askExportRange(double *start, double *end);
    // Moves the playhead while a MIDI file plays, and seeks when it is dragged.
    void updateTransport();
    void resetTransport();
    void onMidiSeeking(double seconds);
    void onMidiSeeked(double seconds);
    void bassClicked(int id);
    void showPage(int index);
    // Slides the navigation rail in over the workspace, then out again.
    void toggleNav();
    void setNavOpen(bool open);
    bool navOpen() const;
    void setDarkTheme(bool dark);
    void pickAccent(const QColor &color);
    void pickKeyHighlight(const QColor &color);
    // The optional arrangement for MIDI files, kept in the settings so it only
    // applies when the player ticks it there.
    bool arrangeMidi() const;
    void setArrangeMidi(bool on);
    void pickBassHighlight(const QColor &color);

private:
    QWidget *buildSidebar();
    QWidget *buildHeader();
    QWidget *buildPerformPage();
    QWidget *buildBassPage();
    QWidget *buildSettingsPage();
    // One card on the settings page: the photo behind the instrument.
    QWidget *buildBackdropCard(QWidget *page);
    // Shows the photo and the framing of the last save in the editor, then
    // stores the result so the perform page picks it up immediately.
    void openBackdropEditor(const QImage &photo, const QString &sourcePath);
    void applyBackdrop(const QImage &photo, float zoom, const QPointF &center);
    void updateBackdropUi();
    void setStatus(const QString &text, const QColor &dot = QColor());
    bool startAudio(QString *error);
    bool applyPreset(bool melody, const SoundPreset &preset, QString *error = nullptr);
    void useAccordion(const QString &key);
    void startAudioAsync();
    void finishAudioLoad(bool ok, const QString &error);
    void restoreSavedPresets();
    void updateSoundPresets();
    int presetIndex(const ChannelPreset &channel) const;
    void updateSessionInfo();
    int songBpm() const;
    // Carries the tempo typed in the window over to the loaded MIDI file.
    void applyMidiTempo();
    void highlightBass(const QSet<int> &ids);
    void setActiveBassIds(const QSet<int> &ids);
    QSet<int> bassIdsForLabels(const QSet<QString> &labels) const;
    void fireLeftHand(const Theory::LeftHandHit &hit, int gate, int holdMs);
    void refreshBassHighlight();

    Renderer *m_renderer = nullptr;
    // Melody notes written with a length ("D3[3]") that are still sounding,
    // so the next beat does not cut them and the drawn keys keep glowing.
    QSet<QString> m_melodyHeld;
    // Which hold owns each of those notes, so an older release timer cannot
    // stop a key that was struck again in the meantime.
    QHash<QString, int> m_melodyHeldGen;
    int m_holdGeneration = 0;
    AudioEngine m_audio;
    std::thread m_audioLoader;             // only while the SoundFonts load
    std::atomic<bool> m_audioLoading{false};
    QPlainTextEdit *m_melody = nullptr;
    QPlainTextEdit *m_bassLine = nullptr;
    QSpinBox *m_bpm = nullptr;
    Fluent::PushButton *m_play = nullptr;
    Fluent::PushButton *m_stop = nullptr;
    Fluent::PushButton *m_export = nullptr;
    Fluent::Badge *m_statusBadge = nullptr;
    Fluent::ToggleSwitch *m_darkSwitch = nullptr;
    Fluent::ToggleSwitch *m_arrangeSwitch = nullptr;
    // Shown in the header while the experimental MIDI arrangement is on.
    Fluent::WarningPill *m_arrangeWarning = nullptr;
    Fluent::NavButton *m_nav[3] = {nullptr, nullptr, nullptr};
    Fluent::Card *m_stage = nullptr;
    QLabel *m_backdropName = nullptr;
    Fluent::PushButton *m_editBackdrop = nullptr;
    Fluent::PushButton *m_clearBackdrop = nullptr;
    QWidget *m_sidebar = nullptr;
    Fluent::PushButton *m_menuButton = nullptr;
    QWidget *m_scrim = nullptr;
    QPropertyAnimation *m_navSlide = nullptr;
    bool m_navOpen = false;
    QStackedWidget *m_pages = nullptr;
    QLabel *m_pageTitle = nullptr;
    QLabel *m_pageSub = nullptr;
    QLabel *m_aboutInfo = nullptr;
    QLabel *m_soundInfo = nullptr;
    QSlider *m_lightSlider = nullptr;
    QLabel *m_lightValue = nullptr;
    Fluent::PushButton *m_melodyPresetButton = nullptr;
    Fluent::PushButton *m_stradellaButton = nullptr;
    QComboBox *m_styleBox = nullptr;
    Theory::BassStyle m_bassStyle = Theory::BassStyle::Stradella;
    QVector<SoundPreset> m_presets;
    QString m_soundKey = "stradella";
    QList<Fluent::ColorChip *> m_chips;
    QList<Fluent::ColorChip *> m_keyChips;   // piano highlight presets
    QList<Fluent::ColorChip *> m_bassChips;  // bass highlight presets
    QList<QPushButton *> m_bassButtons;
    // How many sounding left-hand hits hold each button down at the moment.
    QHash<int, int> m_bassHoldCount;
    QTimer m_timer;
    QVector<Theory::SongEvent> m_song;
    int m_step = 0;
    int m_gate = 0;              // invalidates the note-release callbacks of an old run
    QSet<QString> m_held;
    // Note the laptop keyboard plays for a key event, empty when the key is
    // not one of the piano keys.
    QString noteForKey(const QKeyEvent *e) const;
    void releaseHeldKeys();
    QStringList m_bassLabels;    // display label per bass button id (120)
    QStringList m_bassKinds;     // Stradella row per id: dim/7/min/maj/bass/cb
    QStringList m_bassRoots;     // column root per id: C, G, D ...
    bool m_exporting = false;
    MidiPlayer *m_midiPlayer = nullptr;
    QLabel *m_midiLabel = nullptr;
    Fluent::PushButton *m_midiButton = nullptr;
    Fluent::PushButton *m_midiClear = nullptr;
    // Transport under the stage: only shown while a MIDI file is loaded.
    QWidget *m_transport = nullptr;
    Fluent::Playhead *m_playhead = nullptr;
    QLabel *m_timeLabel = nullptr;
    // What the loaded file is, under the transport bar. The status pill in the
    // header is too short for it and used to cut the numbers off.
    QLabel *m_midiInfo = nullptr;
    QTimer m_headTimer;
    bool m_seekResume = false;
    void refreshMidiUi();
    // One line for the header: what plays, how long, in which key, and what the
    // two hands get. Used both when a file loads and when the arrangement
    // setting changes under it.
    QString midiInfoLine() const;
    void updatePageSub();
    // File dialogs open where the last pick was made, per kind of file, so a
    // second person on the same machine does not land in the first one's
    // folders. Each user has their own settings, so each keeps their own.
    QString lastDir(const QString &key, QStandardPaths::StandardLocation fallback) const;
    void rememberDir(const QString &key, const QString &file);
    // Plasma has its own file dialog, kdialog, and it is the only one that looks
    // like the desktop; the Qt widgets stay for the sessions that have it not.
    bool useDesktopDialog() const;
    // What the user typed for a dialog tool of their own, empty when none.
    QString dialogCommand() const;
    QString desktopDialog(bool save, const QString &title, const QString &start,
                          const QString &patterns, bool *handled);
    QString openFileDialog(const QString &title, const QString &start, const QString &filter,
                           const QString &patterns);
    QString saveFileDialog(const QString &title, const QString &start, const QString &filter,
                           const QString &patterns);
    // Only the settings page owns one, so the check may outlive a rebuild.
    QComboBox *m_dialogBox = nullptr;
    QLineEdit *m_dialogCommand = nullptr;
};