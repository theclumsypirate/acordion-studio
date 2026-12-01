#pragma once
#include <QString>
#include <QVector>
#include <QHash>
#include <QSet>
#include "theory.h"

struct FluidApi;

// Which sample set the engine plays through.  Stradella uses the dedicated
// 120-bass SoundFont; MsBasic uses the General MIDI Accordion preset (program
// 21) from the MuseScore "MS Basic" SF3.
enum class SoundProfile { Stradella, MsBasic };

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    bool init(const QString &soundFont,
              SoundProfile profile = SoundProfile::Stradella,
              QString *error = nullptr);
    // Drops the current SoundFont; init() calls it before loading a new one so
    // the settings page can switch between the two accordions at runtime.
    void shutdown();
    bool ready() const { return m_synth != nullptr; }
    SoundProfile profile() const { return m_profile; }
    QString soundFontName() const { return m_sfName; }
    bool startLive();
    void stopLive();
    void noteOn(const QString &note, float velocity = 0.9f);
    void noteOff(const QString &note);
    void bassNoteOn(const QString &kind, const QString &root, float velocity = 0.9f);
    void bassNoteOff(const QString &kind, const QString &root);
    void bassChordOn(const QStringList &notes, float velocity = 0.8f);
    void allOff();
    void process(float *out, int frames, int sampleRate);
    bool renderSong(const QVector<Theory::SongEvent> &song, int bpm,
                    const QString &wavPath, double tailSeconds = 2.0);

private:
    void releaseAudio();
    FluidApi *m_api = nullptr;
    void *m_settings = nullptr;
    void *m_synth = nullptr;
    void *m_stream = nullptr;
    int m_sfId = -1;
    SoundProfile m_profile = SoundProfile::Stradella;
    QString m_sfName;
    QHash<QString, int> m_active;
    QHash<QString, int> m_bassActive;
};
