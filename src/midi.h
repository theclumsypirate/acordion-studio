#pragma once
#include "theory.h"
#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QString>
#include <QVector>
#include <algorithm>

// Reading a Standard MIDI File, so a piece written for a piano can be played
// on the accordion. The file is turned into notes with absolute times in
// seconds, because a real recording has its own rhythm and tempo changes and
// the one-token-per-beat grid of the typed songs cannot describe it.
namespace Midi {

struct Note {
    double start = 0.0; // seconds
    double end = 0.0;
    int pitch = 60;
    int velocity = 100;
};

struct Song {
    QString name;
    double duration = 0.0;
    int tempo = 120; // the first tempo in the file, for the info line
    int trackCount = 0;
    int splitPoint = 60; // notes below this pitch belong to the left hand
    quint32 lastTick = 0; // the last bar of the file, in the file's own ticks
    int ppq = 0;
    QVector<Note> notes; // sorted by start time
    bool valid = false;
};

namespace detail {

struct Reader {
    const QByteArray &d;
    int pos = 0;
    bool canRead(int n) const { return pos + n <= d.size(); }
    quint8 u8() { return pos < d.size() ? (quint8)d.at(pos++) : 0; }
    quint32 u32() {
        quint32 v = 0;
        for (int i = 0; i < 4; ++i) v = (v << 8) | u8();
        return v;
    }
    quint32 vlq() {
        quint32 v = 0;
        for (int i = 0; i < 4; ++i) {
            const quint8 b = u8();
            v = (v << 7) | (b & 0x7F);
            if (!(b & 0x80)) break;
        }
        return v;
    }
};

} // namespace detail

inline bool load(const QString &path, Song *out, QString *error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QString("Cannot open %1").arg(path);
        return false;
    }
    const QByteArray d = f.readAll();
    if (d.size() < 14 || d.left(4) != "MThd") {
        if (error) *error = "That file is not a MIDI file";
        return false;
    }
    detail::Reader r{d};
    r.pos = 4;
    const quint32 headerLen = r.u32();
    const int format = (r.u8() << 8) | r.u8();
    Q_UNUSED(format)
    const int trackCount = (r.u8() << 8) | r.u8();
    const int division = (r.u8() << 8) | r.u8();
    r.pos = 8 + (int)headerLen;
    int ppq = division & 0x8000 ? 0 : division;
    // SMPTE timing counts frames, not beats: the tempo map is not used then.
    int smpteFps = 0, smpteTicks = 0;
    if (division & 0x8000) {
        smpteFps = 256 - (division >> 8);
        smpteTicks = division & 0xFF;
        if (smpteFps <= 0 || smpteTicks <= 0) smpteFps = smpteTicks = 0;
    }
    if (ppq <= 0 && smpteFps <= 0) {
        if (error) *error = "Unsupported MIDI timing";
        return false;
    }

    // Every tempo change in the file, in ticks.
    QVector<QPair<quint32, int>> tempos;
    struct Open { quint32 tick; int velocity; };
    QHash<int, QVector<Open>> open; // key is (channel << 8) | pitch
    QVector<Note> notes;
    int firstTempo = 0;

    auto closeNote = [&](int key, quint32 tick) {
        auto it = open.find(key);
        if (it == open.end() || it->isEmpty()) return;
        const Open o = it->takeFirst();
        Note n;
        n.start = o.tick;
        n.end = std::max<quint32>(tick, o.tick + 1);
        n.pitch = key & 0xFF;
        n.velocity = std::clamp(o.velocity, 1, 127);
        notes.append(n);
    };

    for (int t = 0; t < trackCount && r.canRead(8); ++t) {
        if (d.mid(r.pos, 4) != "MTrk") {
            // Skip unknown chunks instead of giving up on the whole file.
            if (!r.canRead(8)) break;
            r.pos += 4;
            const quint32 len = r.u32();
            r.pos = std::min<int>(d.size(), r.pos + (int)len);
            continue;
        }
        r.pos += 4;
        const quint32 len = r.u32();
        const int end = std::min<int>(d.size(), r.pos + (int)len);
        quint32 tick = 0;
        quint8 running = 0;
        while (r.pos < end) {
            tick += r.vlq();
            if (r.pos >= end) break;
            quint8 status = (quint8)d.at(r.pos);
            if (status & 0x80) ++r.pos;
            else status = running;
            if (status < 0x80) break; // broken stream, stop this track
            if (status == 0xFF) {
                const quint8 type = r.u8();
                const quint32 mlen = r.vlq();
                if (type == 0x51 && mlen == 3 && r.canRead(3)) {
                    const int us = (r.u8() << 16) | (r.u8() << 8) | r.u8();
                    if (us > 0) {
                        tempos.append({tick, us});
                        if (!firstTempo) firstTempo = us;
                    }
                } else {
                    r.pos = std::min<int>(end, r.pos + (int)mlen);
                }
                continue;
            }
            if (status == 0xF0 || status == 0xF7) {
                const quint32 slen = r.vlq();
                r.pos = std::min<int>(end, r.pos + (int)slen);
                continue;
            }
            running = status;
            const int cmd = status & 0xF0;
            const int chan = status & 0x0F;
            if (cmd == 0xC0 || cmd == 0xD0) {
                ++r.pos;
                continue;
            }
            if (!r.canRead(2)) break;
            const int a = r.u8();
            const int b = r.u8();
            if (cmd == 0x90 && b > 0 && chan != 9) { // channel 10 is drums
                open[(chan << 8) | a].append({tick, b});
            } else if (cmd == 0x80 || (cmd == 0x90 && b == 0)) {
                closeNote((chan << 8) | a, tick);
            }
        }
        // Notes left hanging at the end of a track are closed there, so a
        // damaged file still plays instead of dropping them.
        for (auto it = open.begin(); it != open.end(); ++it) {
            while (!it->isEmpty()) {
                const Open o = it->takeFirst();
                Note n;
                n.start = o.tick;
                n.end = tick;
                n.pitch = it.key() & 0xFF;
                n.velocity = std::clamp(o.velocity, 1, 127);
                notes.append(n);
            }
        }
        r.pos = end;
        out->lastTick = std::max(out->lastTick, (quint32)tick);
    }

    if (notes.isEmpty()) {
        if (error) *error = "No notes in that MIDI file";
        return false;
    }

    std::sort(tempos.begin(), tempos.end(),
              [](const QPair<quint32, int> &a, const QPair<quint32, int> &b) {
                  return a.first < b.first;
              });
    const double smpteRate = smpteFps > 0 ? double(smpteFps * smpteTicks) : 0.0;
    auto secondsAt = [&](quint32 tick) {
        if (smpteRate > 0) return tick / smpteRate;
        double sec = 0.0;
        quint32 last = 0;
        int us = 500000;
        for (const auto &tempo : tempos) {
            if (tempo.first > tick) break;
            sec += double(tempo.first - last) * us / 1e6 / ppq;
            last = tempo.first;
            us = tempo.second;
        }
        // The difference is widened before the multiply: 32-bit unsigned math
        // overflows on a long file and folds the whole piece into a few seconds.
        sec += double(tick - last) * us / 1e6 / ppq;
        return sec;
    };

    QVector<Note> timed;
    timed.reserve(notes.size());
    for (const Note &n : notes) {
        Note out = n;
        out.start = secondsAt((quint32)n.start);
        out.end = std::max(out.start + 0.03, secondsAt((quint32)n.end));
        timed.append(out);
    }
    std::sort(timed.begin(), timed.end(), [](const Note &a, const Note &b) {
        if (a.start != b.start) return a.start < b.start;
        return a.pitch < b.pitch;
    });

    out->name = QFileInfo(path).completeBaseName();
    out->notes = timed;
    out->trackCount = trackCount;
    out->ppq = ppq;
    out->tempo = firstTempo > 0 ? qRound(60000000.0 / firstTempo) : 120;
    double end = 0.0;
    for (const Note &n : timed) end = std::max(end, n.end);
    out->duration = end;
    out->valid = true;
    return true;
}

// The pitch class as a note name without an octave ("D", "F#"), which is what
// a Stradella row is addressed by.
inline QString pitchClassName(int midi) {
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F",
                                  "F#", "G", "G#", "A", "A#", "B"};
    return QString::fromLatin1(names[((midi % 12) + 12) % 12]);
}

// One thing the left hand plays: a bass note or a Stradella chord button.
struct BassHit {
    double start = 0.0;
    double end = 0.0;
    QString kind; // "bass" or a chord quality the Stradella rows have
    QString root; // note name without the octave
    int velocity = 100;
};

// The chord a set of pitch classes spells, so a left hand that plays D F A
// gets the D minor button instead of three separate notes.
inline QString chordKindFor(const QSet<int> &pcs, int rootPc) {
    static const QVector<QPair<QString, QVector<int>>> kinds = {
        {QStringLiteral("maj"), {0, 4, 7}},
        {QStringLiteral("min"), {0, 3, 7}},
        {QStringLiteral("7"), {0, 4, 7, 10}},
        {QStringLiteral("min7"), {0, 3, 7, 10}},
        {QStringLiteral("dim7"), {0, 3, 6, 9}},
        {QStringLiteral("dim"), {0, 3, 6}},
        {QStringLiteral("aug"), {0, 4, 8}},
    };
    QSet<int> rel;
    for (int pc : pcs) rel.insert(((pc - rootPc) % 12 + 12) % 12);
    for (const auto &k : kinds) {
        QSet<int> want;
        for (int iv : k.second) want.insert(iv % 12);
        if (want == rel) return k.first;
    }
    return QString();
}

// Gathers the left hand: notes that start together are one button.
inline QVector<BassHit> leftHand(const Song &song) {
    QVector<BassHit> hits;
    QVector<const Note *> low;
    for (const Note &n : song.notes)
        if (n.pitch < song.splitPoint) low.append(&n);
    int i = 0;
    while (i < low.size()) {
        QVector<const Note *> group;
        const double start = low[i]->start;
        double end = low[i]->end;
        int j = i;
        while (j < low.size() && low[j]->start - start <= 0.045) {
            group.append(low[j]);
            end = std::max(end, low[j]->end);
            ++j;
        }
        QSet<int> pcs;
        int lowest = 127;
        int velocity = 90;
        for (const Note *n : group) {
            pcs.insert(n->pitch % 12);
            lowest = std::min(lowest, n->pitch);
            velocity = std::max(velocity, n->velocity);
        }
        BassHit hit;
        hit.start = start;
        // A button keeps sounding while the keys of the left hand are still
        // down, but not for a whole bar: the hand releases as it moves.
        hit.end = std::min(end, start + 1.6);
        hit.root = pitchClassName(lowest);
        hit.kind = pcs.size() > 1 ? chordKindFor(pcs, lowest % 12) : QString("bass");
        if (hit.kind.isEmpty()) hit.kind = "bass"; // a voicing no button spells
        hit.velocity = velocity;
        hits.append(hit);
        i = j;
    }
    return hits;
}

} // namespace Midi