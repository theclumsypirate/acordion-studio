#include "midiplayer.h"
#include "arrange.h"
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
    m_source = song;
    rebuild();
    return true;
}

// Turning the option on or off has to show on the file that is already open,
// so both hands are worked out again from the file as it was read.
void MidiPlayer::setArrange(bool on) {
    if (m_arrange == on) return;
    m_arrange = on;
    if (!m_source.valid) return;
    const double was = position();
    rebuild();
    seek(std::min(was, duration()));
}

// The schedule holds the speed, so the file has to be walked again: the second
// the transport was at is a musical one, kept across the change, otherwise a
// faster tempo would jump the playhead to the wrong bar.
void MidiPlayer::setSpeed(double value) {
    const double wanted = std::clamp(value, 0.25, 8.0);
    const double old = std::clamp(speed, 0.25, 8.0);
    if (qFuzzyCompare(wanted, old)) return;
    const double musical = position() * old;
    const bool wasPlaying = playing();
    speed = wanted;
    rebuild();
    if (m_actions.isEmpty()) return;
    seek(std::min(musical / wanted, duration()));
    if (wasPlaying) play();
}

// Works out the two hands of the loaded file: exactly as written, or arranged
// for the accordion when the player asked for that in the settings.
void MidiPlayer::rebuild() {
    stop();
    m_keyName.clear();
    m_keyGap = 0;
    if (!m_source.valid) {
        m_song = Midi::Song();
        m_left.clear();
        m_stradella.clear();
        m_actions.clear();
        m_cursor = 0;
        m_base = 0.0;
        m_duration = 0.0;
        return;
    }
    if (m_arrange) {
        const Arrange::Result arranged = Arrange::simplify(m_source);
        m_song = arranged.song;
        m_left = arranged.left;
        m_keyName = arranged.key.name;
        m_keyGap = qRound(arranged.key.gap * 100);
    } else {
        const Arrange::Key key = Arrange::detectKey(m_source);
        m_song = m_source;
        m_left = Midi::leftHand(m_song);
        m_keyName = key.name;
        m_keyGap = qRound(key.gap * 100);
    }
    // The export needs the same button names the stage lights up, so the
    // mapping is worked out once here instead of being guessed again later.
    m_stradella.clear();
    m_stradella.reserve(m_left.size());
    for (const Midi::BassHit &hit : m_left) {
        const int id = Theory::stradellaId(hit.kind, hit.root);
        m_stradella.append(id < 0 || hit.kind.isEmpty() ? QString("-") : hit.kind + "/" + hit.root);
    }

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
    m_base = 0.0;
}

void MidiPlayer::clear() {
    stop();
    m_source = Midi::Song();
    m_song = Midi::Song();
    m_keyName.clear();
    m_keyGap = 0;
    m_left.clear();
    m_stradella.clear();
    m_actions.clear();
    m_cursor = 0;
    m_base = 0.0;
}


double MidiPlayer::position() const {
    if (!m_timer.isActive()) return m_base;
    return std::min(duration(), m_base + m_clock.nsecsElapsed() / 1e9);
}

void MidiPlayer::play() {
    if (m_actions.isEmpty() || !m_audio || !m_audio->ready()) return;
    if (m_timer.isActive()) return;
    // Playing from the end starts the file again, the way a transport does.
    if (m_base >= duration() - 1e-3) m_base = 0.0;
    m_clock.start();
    m_timer.start();
    retrigger();
}

// Keeps the position, so a scrub in the middle of a run continues from the
// second the user left the playhead at.
void MidiPlayer::pause() {
    if (!m_timer.isActive()) return;
    const double now = std::min(duration(), m_base + m_clock.nsecsElapsed() / 1e9);
    m_timer.stop();
    releaseAll();
    seek(now);
}

void MidiPlayer::stop() {
    const bool wasPlaying = m_timer.isActive();
    m_timer.stop();
    if (wasPlaying) releaseAll();
    m_base = 0.0;
    m_cursor = 0;
    const bool hadSounds = !m_sounding.isEmpty() || !m_bassIds.isEmpty();
    m_sounding.clear();
    m_bassIds.clear();
    if (hadSounds) emit soundingChanged(m_sounding, m_bassIds);
}

// Sounds everything the score holds at the stored position. Used when playback
// starts somewhere other than the first bar.
void MidiPlayer::retrigger() {
    if (!m_audio || !m_audio->ready()) return;
    for (const QString &note : m_sounding) m_audio->noteOn(note, 0.75f);
    for (int i = 0; i < m_left.size(); ++i) {
        const Midi::BassHit &hit = m_left[i];
        if (Theory::stradellaId(hit.kind, hit.root) < 0) continue;
        if (hit.start > m_base || hit.end <= m_base) continue;
        m_audio->bassNoteOn(hit.kind, hit.root, std::clamp(hit.velocity, 1, 127) / 127.0f);
    }
}

// Walks the schedule up to a second and keeps every note that is still down,
// so a chord shows all of its keys and not only the last one triggered.
void MidiPlayer::handsAt(double seconds, QSet<QString> *notes, QSet<int> *bass) const {
    if (notes) notes->clear();
    if (bass) bass->clear();
    for (const Action &a : m_actions) {
        if (a.time > seconds) break;
        if (a.type == 0 || a.type == 1) {
            if (!notes) continue;
            const QString note = Theory::midiToNote(a.pitch);
            if (a.type == 0) notes->insert(note);
            else notes->remove(note);
        } else {
            const int id = Theory::stradellaId(m_left[a.left].kind, m_left[a.left].root);
            if (id < 0 || !bass) continue;
            if (a.type == 2) bass->insert(id);
            else bass->remove(id);
        }
    }
}

void MidiPlayer::seek(double seconds) {
    if (m_actions.isEmpty()) return;
    const bool wasPlaying = m_timer.isActive();
    if (wasPlaying) {
        m_timer.stop();
        releaseAll();
    }
    m_base = std::clamp(seconds, 0.0, duration());
    handsAt(m_base, &m_sounding, &m_bassIds);
    // The cursor is where the walk stopped: the next tick continues from here.
    m_cursor = 0;
    while (m_cursor < m_actions.size() && m_actions[m_cursor].time <= m_base) ++m_cursor;
    emit soundingChanged(m_sounding, m_bassIds);
    if (wasPlaying) {
        m_clock.start();
        m_timer.start();
        retrigger();
    }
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
    const double now = m_base + m_clock.nsecsElapsed() / 1e9;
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
        m_base = duration();
        emit finished();
    }
}