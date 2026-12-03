#pragma once
#include "midi.h"
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVector>

class AudioEngine;

// Plays a MIDI file on the accordion: everything above the split point goes to
// the treble keyboard at the pitch that was written, everything below it is
// turned into Stradella buttons the way a left hand would press them. Times
// come from the file itself, so the rhythm is the composed one and not a beat
// grid, and the keys on stage light exactly while they sound.
class MidiPlayer : public QObject {
    Q_OBJECT
public:
    explicit MidiPlayer(AudioEngine *audio, QObject *parent = nullptr);

    // arrange turns a piano file into something an accordionist could really
    // play: the melody alone in the right hand and the harmony as bass buttons
    // under it. Right after loading the file is kept as written, so the option
    // can be switched on and off without opening the file again.
    bool load(const QString &path, QString *error = nullptr);
    void setArrange(bool on);
    bool arranged() const { return m_arrange; }
    // The key the arranger found, so the window can say what it plays in.
    QString keyName() const { return m_keyName; }
    int keyGap() const { return m_keyGap; }
    void clear();
    bool hasSong() const { return !m_actions.isEmpty(); }
    const Midi::Song &song() const { return m_song; }
    double duration() const { return m_duration > 0.0 ? m_duration : m_song.duration; }
    int noteCount() const { return m_song.notes.size(); }
    int leftCount() const { return m_left.size(); }
    bool playing() const { return m_timer.isActive(); }
    double position() const; // seconds since the start of the file
    // Index into m_left -> "kind/root", or "-" when the hit maps to no button.
    QStringList leftButtons() const { return m_stradella; }
    const QVector<Midi::BassHit> &leftHand() const { return m_left; }
    // What the hands hold at that second, for the export and the transport.
    void handsAt(double seconds, QSet<QString> *notes, QSet<int> *bass) const;
    // Playback speed, applied while the file is loaded: 1.0 follows the tempo
    // map exactly, and a larger number squeezes every gap and note by the same
    // factor so a rehearsal run keeps the rhythm it would have on stage.
    double speed = 1.0;
    // Moves the factor on the file that is already open, keeping the bar the
    // transport was at, so a tempo typed in the window is heard at once.
    void setSpeed(double value);

public slots:
    void play();
    void pause();
    void stop();
    // Moves the play position without playing the notes in between: the hands
    // are set to what the score looks like at that second, so the stage shows
    // the whole chord instead of a half triggered one.
    void seek(double seconds);

signals:
    void soundingChanged(const QSet<QString> &notes, const QSet<int> &bassIds);
    void finished();

private:
    struct Action {
        double time = 0.0;
        int type = 0; // 0 melody on, 1 melody off, 2 left hand on, 3 left hand off
        int pitch = 60;
        int velocity = 90;
        int left = -1; // index into m_left
    };
    void rebuild();
    void tick();
    void releaseAll();
    void retrigger();


    AudioEngine *m_audio = nullptr;
    Midi::Song m_song;
    Midi::Song m_source; // the file exactly as written
    bool m_arrange = false;
    QString m_keyName;
    int m_keyGap = 0;
    QVector<Midi::BassHit> m_left;
    QStringList m_stradella; // "kind/root" for every left-hand hit, "-" when silent
    QVector<Action> m_actions; // sorted by time
    int m_cursor = 0;
    double m_base = 0.0; // seconds already behind the cursor when the clock started
    QElapsedTimer m_clock;
    QTimer m_timer;
    QSet<QString> m_sounding;
    QSet<int> m_bassIds;
    double m_duration = 0.0;
};