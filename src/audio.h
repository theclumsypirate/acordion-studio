#pragma once
#include <QString>
#include <QVector>
#include <QHash>
#include <vector>

struct Sample {
    QString name;
    int midi = 0;
    std::vector<float> data;
};

struct Voice {
    int sample = -1;
    double pos = 0.0;
    double rate = 1.0;
    float gain = 0.f;
    float velocity = 1.f;
    bool on = false;
    bool released = false;
    double releasePos = 0.0;
    QString note;
};

class AudioEngine {
public:
    ~AudioEngine();
    bool loadSamples(const QString &dir, QString *error = nullptr);
    bool startLive();
    void stopLive();
    void noteOn(const QString &note, float velocity = 1.f);
    void noteOff(const QString &note);
    void allOff();
    void process(float *out, int frames, int sampleRate);
    bool renderWav(const QString &path, int sampleRate, double seconds);
    bool hasSamples() const { return !m_samples.isEmpty(); }
    int sampleCount() const { return m_samples.size(); }

private:
    QVector<Sample> m_samples;
    QVector<Voice> m_voices;
    QHash<QString, int> m_active;
    void *m_stream = nullptr;
};
