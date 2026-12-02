#include "midiplayer.h"
#include "audio.h"
#include "theory.h"
#include <algorithm>

MidiPlayer::MidiPlayer(AudioEngine *audio, QObject *parent)
    : QObject(parent), m_audio(audio) {
    // Five milliseconds is well under the shortest note anyone writes, and
    // every tick re-reads the clock, so a busy frame cannot make the rhythm
    // drift: the next tick catches up on whatever is already due.
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(5);
    connect(&m_timer, &QTimer::timeout, this, &MidiPlayer::tick);
}

bool MidiPlayer::load(const QString &path, QString *error) {
    stop();
    Midi::Song song;
    if (!Midi::load(path, &song, error)) return false;
    m_song = song;
    m_left = Midi::leftHand(m_song);

    QVector<Action> actions;
    actions.reserve(m_song.notes.size() * 2 + m_left.size() * 2);
    for (const Midi::Note &n : m_song.notes) {
        if (n.pitch < m_song.splitPoint) continue;
        Action on;
        on.time = n.start;
        on.type = 0;
        on.pitch = n.pitch;
        on.velocity = n.velocity;
        actions.append(on);
        Action off;
        off.time = n.end;
        off.type = 1;
        off.pitch = n.pitch;
        actions.append(off);
    }
    for (int i = 0; i < m_left.size(); ++i) {
        const Midi::BassHit &hit = m_left[i];
        if (Theory::stradellaId(hit.kind, hit.root) < 0) continue;
        Action on;
        on.time = hit.start;
        on.type = 2;
        on.velocity = hit.velocity;
        on.left = i;
        actions.append(on);
        Action off;
        off.time = hit.end;
        off.type = 3;
        off.left = i;
        actions.append(off);
    }
    std::stable_sort(actions.begin(), actions.end(), [](const Action &a, const Action &b) {
        if (a.time != b.time) return a.time < b.time;
        // A release comes before the next attack of the same key, so a
        // repeated note is heard twice instead of being cancelled.
        return (a.type & 1) > (b.type & 1);
    });
    // The speed is baked into the schedule once, so starts and ends stay in
    // step: scaling only the starts would pile every note on top of the next.
    const double factor = std::clamp(speed, 0.25, 8.0);
    if (factor != 1.0)
        for (Action &a : actions) a.time /= factor;
    m_duration = m_song.duration / factor;
    m_actions = actions;
    m_cursor = 0;
    return true;
}

void MidiPlayer::clear() {
    stop();
    m_song = Midi::Song();
    m_left.clear();
    m_actions.clear();
    m_cursor = 0;
}

double MidiPlayer::position() const {
    if (!m_timer.isActive()) return m_cursor >= m_actions.size() ? duration() : 0.0;
    return m_clock.nsecsElapsed() / 1e9;
}

void MidiPlayer::play() {
    if (m_actions.isEmpty() || !m_audio || !m_audio->ready()) return;
    stop();
    m_cursor = 0;
    m_clock.start();
    m_timer.start();
}

void MidiPlayer::stop() {
    const bool wasPlaying = m_timer.isActive();
    m_timer.stop();
    if (!wasPlaying) return;
    releaseAll();
}

void MidiPlayer::releaseAll() {
    for (const QString &note : m_sounding) m_audio->noteOff(note);
    // Every button that is down comes up; a release for a button that never
    // sounded is harmless to the synth.
    for (const Midi::BassHit &hit : m_left) m_audio->bassNoteOff(hit.kind, hit.root);
    m_sounding.clear();
    const QSet<int> wasBass = m_bassIds;
    m_bassIds.clear();
    if (!wasBass.isEmpty()) emit soundingChanged(m_sounding, m_bassIds);
    m_cursor = m_actions.size();
}

void MidiPlayer::tick() {
    if (!m_audio || !m_audio->ready()) return;
    const double now = m_clock.nsecsElapsed() / 1e9;
    bool changed = false;
    while (m_cursor < m_actions.size() && m_actions[m_cursor].time <= now) {
        const Action &a = m_actions[m_cursor];
        switch (a.type) {
        case 0: {
            const QString note = Theory::midiToNote(a.pitch);
            m_audio->noteOn(note, std::clamp(a.velocity, 1, 127) / 127.0f);
            m_sounding.insert(note);
            changed = true;
            break;
        }
        case 1: {
            const QString note = Theory::midiToNote(a.pitch);
            m_audio->noteOff(note);
            m_sounding.remove(note);
            changed = true;
            break;
        }
        case 2: {
            const Midi::BassHit &hit = m_left[a.left];
            m_audio->bassNoteOn(hit.kind, hit.root, std::clamp(a.velocity, 1, 127) / 127.0f);
            const int id = Theory::stradellaId(hit.kind, hit.root);
            if (id >= 0) m_bassIds.insert(id);
            changed = true;
            break;
        }
        case 3: {
            const Midi::BassHit &hit = m_left[a.left];
            m_audio->bassNoteOff(hit.kind, hit.root);
            const int id = Theory::stradellaId(hit.kind, hit.root);
            if (id >= 0) m_bassIds.remove(id);
            changed = true;
            break;
        }
        default:
            break;
        }
        ++m_cursor;
    }
    if (changed) emit soundingChanged(m_sounding, m_bassIds);
    if (m_cursor >= m_actions.size()) {
        m_timer.stop();
        releaseAll();
        emit finished();
    }
}