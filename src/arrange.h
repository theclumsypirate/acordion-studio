#pragma once
#include "midi.h"
#include "theory.h"
#include <algorithm>
#include <cmath>

// Playing a piano file on the accordion.
//
// A written piano piece often puts a chord and the melody under the same hand,
// which on stage would ask for a third hand: the left hand of an accordion can
// play that chord as one Stradella button instead. Everything here runs only
// when the player ticks the option in the settings; with the option off the
// file is played exactly as written.
namespace Arrange {

struct Key {
    int pc = 0; // tonic, 0 = C
    bool minor = false;
    bool flats = false; // the key spells its notes with flats
    double score = 0.0; // correlation with the profile of that key
    double gap = 0.0; // how far the runner-up is, for the confidence
    QString name; // "D minor"
    QVector<int> scale; // pitch classes of the scale, tonic first
};

namespace detail {

// The two profiles of Krumhansl and Schmuckler, from the original paper: a
// major key leans on its tonic and its fifth, a minor key also on its third.
static const double kMajorProfile[12] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09,
                                         2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
static const double kMinorProfile[12] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53,
                                         2.54, 4.75, 3.98, 2.69, 3.34, 3.17};

inline double pearson(const double *a, const double *b) {
    double ma = 0.0, mb = 0.0;
    for (int i = 0; i < 12; ++i) {
        ma += a[i];
        mb += b[i];
    }
    ma /= 12.0;
    mb /= 12.0;
    double cov = 0.0, va = 0.0, vb = 0.0;
    for (int i = 0; i < 12; ++i) {
        const double da = a[i] - ma;
        const double db = b[i] - mb;
        cov += da * db;
        va += da * da;
        vb += db * db;
    }
    if (va <= 0.0 || vb <= 0.0) return 0.0;
    return cov / std::sqrt(va * vb);
}

inline QVector<int> scalePcs(int pc, bool minor) {
    static const int major[7] = {0, 2, 4, 5, 7, 9, 11};
    static const int natural[7] = {0, 2, 3, 5, 7, 8, 10};
    QVector<int> out;
    for (int i = 0; i < 7; ++i)
        out << ((pc + (minor ? natural[i] : major[i])) % 12 + 12) % 12;
    return out;
}

// The spelling each key really uses: Bb major has a Bb and not an A#, D major
// has an F# and not a Gb. Keeping it makes the button labels read like a chart.
inline QString noteName(int pc, bool flats) {
    static const char *sharp[] = {"C", "C#", "D", "D#", "E", "F", "F#",
                                  "G", "G#", "A", "A#", "B"};
    static const char *flat[] = {"C", "Db", "D", "Eb", "E", "F", "Gb",
                                 "G", "Ab", "A", "Bb", "B"};
    return QString::fromLatin1(flats ? flat[pc] : sharp[pc]);
}

inline Key keyFrom(int pc, bool minor, double score) {
    Key k;
    k.pc = pc;
    k.minor = minor;
    k.score = score;
    // A key name is flat when it is written with flats; the minor keys with a
    // sharp leading note (C#, G#, D#) stay sharp instead.
    static const bool majorFlats[12] = {false, true, false, true, false, false,
                                        false, false, true, false, true, false};
    static const bool minorFlats[12] = {false, false, false, true, false, false,
                                        false, false, false, false, true, false};
    k.flats = minor ? minorFlats[pc] : majorFlats[pc];
    k.scale = scalePcs(pc, minor);
    k.name = noteName(pc, k.flats) + (minor ? " minor" : " major");
    return k;
}

// How far the hand travels between two buttons: columns are a fifth apart and
// sit next to each other, so one column of movement is cheap while changing
// row is a real stretch.
inline int buttonDistance(const QString &kindA, const QString &rootA, const QString &kindB,
                          const QString &rootB) {
    const int a = Theory::stradellaId(kindA, rootA);
    const int b = Theory::stradellaId(kindB, rootB);
    if (a < 0 || b < 0) return 99;
    return std::abs(a % 20 - b % 20) + 2 * std::abs(a / 20 - b / 20);
}

} // namespace detail

// Krumhansl-Schmuckler, weighted by how long each pitch class sounds and closed
// by the last note, the way the reference detector in the solfège tools does
// it. Coverage of the scale decides ties, so a piece that stays inside one
// scale cannot be dragged out of it by a stray accidental.
inline Key detectKey(const Midi::Song &song) {
    double hist[12] = {0};
    double total = 0.0;
    for (const Midi::Note &n : song.notes) {
        const double len = std::clamp(n.end - n.start, 0.05, 2.5);
        hist[((n.pitch % 12) + 12) % 12] += len;
        total += len;
    }
    Key fallback = detail::keyFrom(0, false, 0.0);
    if (total <= 0.0) return fallback;
    const double unit = total / std::max<qsizetype>(1, song.notes.size());
    const Midi::Note *first = nullptr;
    const Midi::Note *last = nullptr;
    for (const Midi::Note &n : song.notes) {
        if (!first || n.start < first->start) first = &n;
        if (!last || n.end > last->end) last = &n;
    }
    // The finalis closes the phrase on the tonic, so it counts double; the
    // opening note is a weaker hint.
    if (last) hist[((last->pitch % 12) + 12) % 12] += 2.0 * unit;
    if (first) hist[((first->pitch % 12) + 12) % 12] += 0.5 * unit;

    // Two numbers per candidate: how much of the piece sits inside that scale
    // (coverage) and how much it looks like that key (correlation). A piece
    // that never leaves one scale has to win on coverage, otherwise a stray
    // accidental would drag it into a key it does not use.
    Key best;
    double scores[24] = {0};
    int bestIndex = 0;
    double bestCover = -1.0;
    for (int i = 0; i < 24; ++i) {
        const int pc = i % 12;
        const bool minor = i >= 12;
        const double *profile = minor ? detail::kMinorProfile : detail::kMajorProfile;
        double rolled[12];
        for (int j = 0; j < 12; ++j) rolled[j] = profile[(j - pc + 24) % 12];
        const double score = detail::pearson(hist, rolled);
        const Key candidate = detail::keyFrom(pc, minor, score);
        double inside = 0.0;
        for (int j = 0; j < 12; ++j)
            if (candidate.scale.contains(j)) inside += hist[j];
        const double cover = inside / total;
        scores[i] = score;
        if (cover > bestCover || (cover == bestCover && score > best.score)) {
            bestCover = cover;
            bestIndex = i;
            best = candidate;
        }
    }
    // The margin over the runner-up is the confidence: a piece that could be in
    // either of two related keys (the relative minor, say) ends up near zero,
    // and the window says so instead of guessing out loud.
    double secondScore = -2.0;
    for (int i = 0; i < 24; ++i)
        if (i != bestIndex) secondScore = std::max(secondScore, scores[i]);
    best.score = scores[bestIndex];
    best.gap = best.score - secondScore;
    return best;
}

struct Result {
    Midi::Song song; // the melody the right hand plays
    QVector<Midi::BassHit> left;
    Key key;
};

// The right hand of an accordion plays one line. A piano part that holds a
// chord and sings on top of it is folded into that line (the top note is the
// melody), while the chord itself moves to the left hand as a Stradella button.
inline Result simplify(const Midi::Song &song) {
    Result out;
    out.key = detectKey(song);
    out.song = song;
    const int split = song.splitPoint > 0 ? song.splitPoint : 60;

    // Melody: one onset group, the highest note wins. Everything under it was
    // harmony, and the left hand plays that.
    QVector<Midi::Note> sorted = song.notes;
    std::sort(sorted.begin(), sorted.end(), [](const Midi::Note &a, const Midi::Note &b) {
        if (a.start != b.start) return a.start < b.start;
        return a.pitch > b.pitch;
    });
    QVector<Midi::Note> melody;
    double group = -1.0;
    int bestPitch = -1;
    for (const Midi::Note &n : sorted) {
        if (n.pitch < split) continue;
        if (group < 0.0 || n.start - group > 0.045) {
            group = n.start;
            bestPitch = -1;
        }
        if (n.pitch <= bestPitch) continue;
        bestPitch = n.pitch;
        Midi::Note top = n;
        // A repeated note of the same pitch right behind the previous one is
        // one arm movement, not two: the second press would only clip the
        // first, so the line keeps the longer of the two.
        if (!melody.isEmpty() && melody.last().pitch == top.pitch
            && top.start - melody.last().start < 0.06) {
            melody.last().end = std::max(melody.last().end, top.end);
            continue;
        }
        melody.append(top);
    }
    std::sort(melody.begin(), melody.end(), [](const Midi::Note &a, const Midi::Note &b) {
        return a.start < b.start;
    });
    out.song.notes = melody;

    // Harmony: one button per window, chosen from the scale of the key and as
    // close to the last button as the harmony allows, so the left arm never
    // jumps across the board for a chord it already has under the hand.
    const double beat = 60.0 / std::clamp(song.tempo, 30, 300);
    const double window = std::max(0.45, 2.0 * beat);
    double begin = 0.0;
    double end = song.duration;
    if (!song.notes.isEmpty()) {
        begin = song.notes.first().start;
        end = std::max(end, song.notes.last().end);
    }
    struct Choice {
        double start = 0.0;
        double end = 0.0;
        QString kind;
        QString root;
    };
    QVector<Choice> choices;
    QString lastKind = "bass";
    QString lastRoot;
    for (double t = begin; t + 1e-6 < end; t += window) {
        const double t1 = std::min(end, t + window);
        double hist[12] = {0};
        double weight = 0.0;
        int lowest = 127;
        for (const Midi::Note &n : song.notes) {
            const double overlap = std::min(n.end, t1) - std::max(n.start, t);
            if (overlap <= 0.0) continue;
            hist[n.pitch % 12] += overlap;
            weight += overlap;
            lowest = std::min(lowest, n.pitch);
        }
        if (weight <= 0.0) continue;
        const int lowPc = lowest % 12;
        QString pickKind = "bass";
        QString pickRoot = detail::noteName(lowPc, out.key.flats);
        double pickScore = -1e9;
        for (int root = 0; root < 12; ++root) {
            for (const QString &kind : {QString("maj"), QString("min")}) {
                const int third = (root + (kind == "maj" ? 4 : 3)) % 12;
                const int fifth = (root + 7) % 12;
                double fit = 0.0;
                // The root has to be there: a chord nobody plays over that
                // window is not a choice, however cheap the button is.
                if (hist[root] <= 0.0) continue;
                fit += hist[root];
                if (hist[third] > 0.0) fit += hist[third];
                if (hist[fifth] > 0.0) fit += hist[fifth];
                double score = fit / weight;
                // A chord the key does not contain is possible, but has to be
                // clearly better supported than the diatonic one next to it.
                if (!out.key.scale.contains(root)) score -= 0.30;
                if (!out.key.scale.contains(third)) score -= 0.15;
                if (root == lowPc) score += 0.22;
                if (root == out.key.pc) score += 0.05;
                const QString name = detail::noteName(root, out.key.flats);
                // The travel counts double on purpose: an accordionist would
                // rather hold the chord they have than reach for a button far
                // up the board, and the arm stays over one part of the rows.
                score -= 0.40 * detail::buttonDistance(lastKind, lastRoot, kind, name);
                if (score > pickScore) {
                    pickScore = score;
                    pickKind = kind;
                    pickRoot = name;
                }
            }
        }
        // A window with one sounding pitch is a bass note, not a chord.
        int distinct = 0;
        for (int j = 0; j < 12; ++j)
            if (hist[j] > 0.0) ++distinct;
        if (distinct <= 1) pickKind = "bass";
        if (!choices.isEmpty() && choices.last().kind == pickKind
            && choices.last().root == pickRoot) {
            choices.last().end = t1;
        } else {
            Choice c;
            c.start = t;
            c.end = t1;
            c.kind = pickKind;
            c.root = pickRoot;
            choices.append(c);
        }
        lastKind = pickKind;
        lastRoot = pickRoot;
    }

    // The left hand of an accordion alternates: the bass button on the beat and
    // the chord off it, which is what makes the instrument walk. A short window
    // only has room for the chord.
    for (const Choice &c : choices) {
        const double length = c.end - c.start;
        Midi::BassHit bass;
        bass.root = c.root;
        bass.kind = c.kind;
        bass.velocity = 92;
        if (length >= 0.75 && c.kind != "bass") {
            Midi::BassHit walk;
            walk.root = c.root;
            walk.kind = "bass";
            walk.start = c.start;
            walk.end = c.start + std::min(0.7, length * 0.45);
            walk.velocity = 88;
            bass.start = c.start + length * 0.5;
            bass.end = c.start + length * 0.92;
            out.left.append(walk);
            out.left.append(bass);
        } else {
            bass.start = c.start;
            bass.end = std::min(c.end, c.start + 1.2);
            out.left.append(bass);
        }
    }
    return out;
}

} // namespace Arrange