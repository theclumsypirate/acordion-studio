#pragma once
#include <QString>
#include <QVector>
#include <QHash>
#include <QSet>
#include "theory.h"

struct FluidApi;

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    bool init(const QString &soundFont, QString *error = nullptr);
    bool ready() const { return m_synth != nullptr; }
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
    FluidApi *m_api = nullptr;
    void *m_settings = nullptr;
    void *m_synth = nullptr;
    void *m_stream = nullptr;
    int m_sfId = -1;
    QString m_sfName;
    QHash<QString, int> m_active;
    QHash<QString, int> m_bassActive;
};
