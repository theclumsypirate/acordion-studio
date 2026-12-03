#pragma once
#include <QString>
#include <QStringList>
#include <QVector>
#include <QHash>
#include <QSet>
#include <atomic>
#include "theory.h"
#include "midi.h"

struct FluidApi;

// Cuts a WAV written by the offline renderers down to one window, so exporting
// a part of a song ships only the sound of that part.
bool trimWavFile(const QString &path, double startSeconds, double seconds);

// One preset the engine can play: a program from one of the loaded SoundFonts.
// Font 0 is the dedicated Stradella SoundFont (its bass rows are the Stradella
// buttons), font 1 is the "MS Basic" SF3 with the general MIDI presets.
struct SoundPreset {
    int font = 0;
    int bank = 0;
    int program = 0;
    QString name;
    QString source;      // file the preset comes from, for the settings page
};

// Melody and bass each pick their own preset, so the right hand can keep the
// accordion samples while the left hand borrows e.g. a GM bass.
struct ChannelPreset {
    int font = 0;
    int bank = 0;
    int program = 0;
};

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    // Loads the Stradella SoundFont and, when present, the MS Basic SF3, so the
    // settings page can pick a preset from either one.
    bool init(const QString &stradellaSoundFont,
              const QString &msBasicSoundFont = QString(),
              QString *error = nullptr);
    // Drops the current SoundFont; init() calls it before loading a new one so
    // the settings page can switch between the two accordions at runtime.
    void shutdown();
    bool ready() const { return m_synth != nullptr; }
    QString soundFontName() const { return m_sfName; }
    // Every preset in the loaded SoundFonts, font by font.
    const QVector<SoundPreset> &presets() const { return m_presets; }
    // Points one channel at a preset.  Melody follows the Stradella octave
    // convention only while it plays font 0; the bass uses the Stradella button
    // rows only while it plays font 0.
    bool selectPreset(bool melody, int font, int bank, int program,
                      QString *error = nullptr);
    ChannelPreset melodyPreset() const { return m_melody; }
    ChannelPreset bassPreset() const { return m_bass; }
    bool bassUsesRows() const { return m_bass.font == 0; }
    bool melodyUsesStradellaTuning() const { return m_melody.font == 0; }
    bool startLive();
    void stopLive();
    void noteOn(const QString &note, float velocity = 0.9f);
    void noteOff(const QString &note);
    void bassNoteOn(const QString &kind, const QString &root, float velocity = 0.9f);
    void bassNoteOff(const QString &kind, const QString &root);
    void bassChordOn(const QStringList &notes, float velocity = 0.8f);
    // Releases only the left hand; a held melody keeps sounding.
    void bassOff();
    void allOff();
    void process(float *out, int frames, int sampleRate);
    // Renders the song offline; when *cancel becomes true the loop stops,
    // the partial WAV is removed and false comes back.
    bool renderSong(const QVector<Theory::SongEvent> &song, int bpm,
                    const QString &wavPath, double tailSeconds = 2.0,
                    Theory::BassStyle style = Theory::BassStyle::Stradella,
                    std::atomic<bool> *cancel = nullptr);
    // Same pairing the stage uses for a MIDI file: everything right of the
    // split point keeps its written pitch, every left-hand hit becomes the
    // Stradella button the chart shows. "buttons" holds a "kind/root" name per
    // hit, "-" for a hit that has no button. "speed" squeezes or stretches the
    // file the way the tempo box does live, and the clip is cut to the asked
    // span (seconds <= 0 means the whole file) instead of rendering every note
    // of a long song to throw most of it away.
    bool renderMidiSong(const Midi::Song &song, const QVector<Midi::BassHit> &left,
                        const QStringList &buttons, const QString &wavPath,
                        std::atomic<bool> *cancel = nullptr, double speed = 1.0,
                        double startSeconds = 0.0, double seconds = -1.0);

private:
    void releaseAudio();
    void enumeratePresets();
    // True while init() runs on the splash thread; the GUI may already send
    // key presses, so every call that would touch the half-built synth
    // returns immediately until the SoundFonts are in.
    std::atomic<bool> m_initializing{false};
    FluidApi *m_api = nullptr;
    void *m_settings = nullptr;
    void *m_synth = nullptr;
    void *m_stream = nullptr;
    int m_sfId = -1;
    QVector<int> m_sfIds;            // loaded fonts: 0 = Stradella, 1 = MS Basic
    QStringList m_fontNames;         // file name per font, shown with each preset
    QVector<SoundPreset> m_presets;
    ChannelPreset m_melody;
    ChannelPreset m_bass;
    QString m_sfName;
    QHash<QString, int> m_active;
    // Keys whose note-on has been sent and not yet released; a key is still
    // down between two notes of the same pitch, so pressing it again must not
    // stop the sound.
    QHash<QString, int> m_sounding;
    QHash<QString, int> m_bassActive;
};
