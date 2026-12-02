#pragma once
#include <QString>
#include <QStringList>
#include <QVector>
#include <QHash>
#include <QRegularExpression>
#include <algorithm>

namespace Theory {

inline int noteToMidi(const QString &n) {
    if (n.isEmpty()) return -1;
    const QString s = n.trimmed();
    const QChar letter = s.at(0).toUpper();
    int base = -1;
    if (letter == 'C') base = 0; else if (letter == 'D') base = 2;
    else if (letter == 'E') base = 4; else if (letter == 'F') base = 5;
    else if (letter == 'G') base = 7; else if (letter == 'A') base = 9;
    else if (letter == 'B') base = 11;
    if (base < 0) return -1;
    // Any number of accidentals, so the theoretical column names of a
    // 120-bass chart (Cb, Fb, Bbb, Cx) still resolve to a real pitch class
    // instead of dropping the chord.
    int i = 1;
    int acc = 0;
    while (i < s.size() && (s.at(i) == '#' || s.at(i) == 'b' || s.at(i) == 's')) {
        if (s.at(i) == 'b') --acc; else ++acc;
        ++i;
        if (acc > 2 || acc < -2) return -1;
    }
    bool ok = false;
    const int oct = s.mid(i).toInt(&ok);
    return 12 * ((ok ? oct : 4) + 1) + base + acc;
}

inline QString midiToNote(int midi) {
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (midi < 0) return QString();
    return QString("%1%2").arg(names[midi % 12]).arg(midi / 12 - 1);
}

inline QVector<int> intervals(const QString &quality) {
    QString q = quality.toLower();
    if (q == "maj" || q.isEmpty()) return {0, 4, 7};
    if (q == "min" || q == "m" || q == "minor") return {0, 3, 7};
    if (q == "7" || q == "dom7") return {0, 4, 7, 10};
    if (q == "min7" || q == "m7") return {0, 3, 7, 10};
    if (q == "maj7") return {0, 4, 7, 11};
    // The Stradella diminished button sounds a four-note diminished seventh,
    // not a triad: C dim = C Eb Gb Bbb (0, 3, 6, 9), the layout shipped with
    // the 120-bass chart in 120-bass/mapping.py.
    if (q == "dim" || q == "dim7") return {0, 3, 6, 9};
    if (q == "aug") return {0, 4, 8};
    if (q == "sus4") return {0, 5, 7};
    return {0, 4, 7};
}

inline QStringList chordNotes(const QString &root, const QString &quality = "maj") {
    int r = noteToMidi(root);
    QStringList out;
    if (r < 0) return out;
    for (int iv : intervals(quality)) out << midiToNote(r + iv);
    return out;
}

// Chord qualities as a musician writes them, and as the tonal library spells
// them: "Cmaj7", "F#m7b5", "Bb13", "Csus4", "Cmaj9#11". The melody line
// reads a chord only when it is written between brackets, so [Dm] can never
// be mistaken for the note D with a suffix.
inline QVector<int> melodyChordIntervals(QString q) {
    q = q.trimmed();
    // "CM7" is a major seventh while "Cm7" is a minor seventh, so the
    // capital M is spelled out before the rest is compared without case.
    if (q.startsWith('M')) q.replace(0, 1, "maj");
    if (q.startsWith('-')) q.replace(0, 1, "m");
    q = q.toLower();
    q.replace(QString::fromUtf8("\u00b0"), "dim");
    q.replace(QString::fromUtf8("\u00f8"), "m7b5");
    q.replace(QString::fromUtf8("\u0394"), "maj7");
    q.replace("+", "aug");
    static const QHash<QString, QVector<int>> table = {
        {"", {0, 4, 7}}, {"maj", {0, 4, 7}}, {"major", {0, 4, 7}},
        {"5", {0, 7}},
        {"m", {0, 3, 7}}, {"min", {0, 3, 7}}, {"minor", {0, 3, 7}},
        {"6", {0, 4, 7, 9}}, {"maj6", {0, 4, 7, 9}}, {"add6", {0, 4, 7, 9}},
        {"m6", {0, 3, 7, 9}}, {"min6", {0, 3, 7, 9}},
        {"69", {0, 4, 7, 9, 14}}, {"6/9", {0, 4, 7, 9, 14}},
        {"m69", {0, 3, 7, 9, 14}}, {"m6/9", {0, 3, 7, 9, 14}},
        {"7", {0, 4, 7, 10}}, {"dom7", {0, 4, 7, 10}},
        {"maj7", {0, 4, 7, 11}}, {"ma7", {0, 4, 7, 11}},
        {"m7", {0, 3, 7, 10}}, {"min7", {0, 3, 7, 10}},
        {"mmaj7", {0, 3, 7, 11}}, {"mm7", {0, 3, 7, 11}},
        {"minmaj7", {0, 3, 7, 11}},
        {"dim", {0, 3, 6}}, {"o", {0, 3, 6}},
        {"dim7", {0, 3, 6, 9}}, {"o7", {0, 3, 6, 9}},
        {"m7b5", {0, 3, 6, 10}}, {"min7b5", {0, 3, 6, 10}},
        {"halfdim", {0, 3, 6, 10}}, {"halfdim7", {0, 3, 6, 10}},
        {"hdim7", {0, 3, 6, 10}},
        {"aug", {0, 4, 8}}, {"aug5", {0, 4, 8}},
        {"sus", {0, 5, 7}}, {"sus4", {0, 5, 7}},
        {"sus2", {0, 2, 7}},
        {"7sus4", {0, 5, 7, 10}}, {"7sus", {0, 5, 7, 10}},
        {"9", {0, 4, 7, 10, 14}}, {"dom9", {0, 4, 7, 10, 14}},
        {"maj9", {0, 4, 7, 11, 14}}, {"ma9", {0, 4, 7, 11, 14}},
        {"m9", {0, 3, 7, 10, 14}}, {"min9", {0, 3, 7, 10, 14}},
        {"add9", {0, 4, 7, 14}}, {"madd9", {0, 3, 7, 14}},
        {"11", {0, 4, 7, 10, 14, 17}},
        {"maj11", {0, 4, 7, 11, 14, 17}},
        {"m11", {0, 3, 7, 10, 14, 17}}, {"min11", {0, 3, 7, 10, 14, 17}},
        {"13", {0, 4, 7, 10, 14, 21}},
        {"maj13", {0, 4, 7, 11, 14, 21}},
        {"m13", {0, 3, 7, 10, 14, 21}}, {"min13", {0, 3, 7, 10, 14, 21}},
        {"7b9", {0, 4, 7, 10, 13}}, {"7#9", {0, 4, 7, 10, 15}},
        {"7#11", {0, 4, 7, 10, 18}}, {"7b5", {0, 4, 6, 10}},
        {"7#5", {0, 4, 8, 10}}, {"aug7", {0, 4, 8, 10}},
        {"9#11", {0, 4, 7, 10, 14, 18}},
        {"alt", {0, 4, 8, 10, 13}}, {"7alt", {0, 4, 8, 10, 13}},
    };
    return table.value(q);
}

// A chord written in the melody line: the root, the quality and an optional
// slash bass, so "C/E" puts the E under the chord.
struct ChordSpec {
    int root = -1;
    int bass = -1; // the slash note, placed below the chord
    QVector<int> intervals;
    bool valid = false;
};

inline ChordSpec parseChordSymbol(const QString &symbol) {
    ChordSpec spec;
    const QString s = symbol.trimmed();
    if (s.isEmpty()) return spec;
    const QChar letter = s.at(0).toUpper();
    if (!QStringLiteral("ABCDEFG").contains(letter)) return spec;
    QString root(letter);
    int i = 1;
    while (i < s.size() && (s.at(i) == '#' || s.at(i) == 'b')) root += s.at(i++);
    int slash = -1;
    for (int j = i; j < s.size(); ++j)
        if (s.at(j) == '/') { slash = j; break; }
    const QString quality = slash < 0 ? s.mid(i) : s.mid(i, slash - i);
    const QVector<int> iv = melodyChordIntervals(quality);
    if (iv.isEmpty()) return spec;
    spec.root = noteToMidi(root);
    if (spec.root < 0) return spec;
    spec.intervals = iv;
    spec.valid = true;
    if (slash >= 0) {
        int bass = noteToMidi(s.mid(slash + 1));
        if (bass < 0) return spec;
        while (bass > spec.root) bass -= 12; // the slash note sits underneath
        spec.bass = bass;
    }
    return spec;
}

inline QStringList chordNoteNames(const ChordSpec &spec) {
    QStringList out;
    if (!spec.valid) return out;
    int root = spec.root;
    QVector<int> iv = spec.intervals;
    // A right hand plays four notes, not six: when a chord carries more, the
    // fifth is dropped and the root, the third, the seventh and the colour
    // note are kept, which is how a thirteenth is voiced on a keyboard.
    if (iv.size() > 4) {
        QVector<int> kept{iv[0], iv[1]};
        int seventh = iv[2];
        for (int i = 2; i + 1 < iv.size(); ++i)
            if (iv[i] == 10 || iv[i] == 11) seventh = iv[i];
        kept << seventh << iv.last();
        iv = kept;
    }
    // Keep the whole chord inside the keyboard: the octave moves, never a
    // single note, so the written voicing stays the written voicing.
    while (*std::max_element(iv.begin(), iv.end()) + root > 84) {
        root -= 12;
        if (root < 36) break;
    }
    if (spec.bass >= 0 && spec.bass < root) out << midiToNote(spec.bass);
    for (int s : iv) out << midiToNote(root + s);
    return out;
}
// Solfege / letter note parser used by the song editor
inline int parseNoteToken(QString t) {
    t = t.trimmed().toLower();
    if (t.isEmpty() || t == "-") return -1;
    static const QHash<QString, int> solf = {{"do",0},{"re",2},{"mi",4},{"fa",5},{"sol",7},{"la",9},{"si",11}};
    QString base;
    int i = 0;
    // "sol" has three letters, so it has to be matched before the two-letter
    // solfège names: t.left(2) == "so" is not in the table and "s" is not a
    // note letter, which silently dropped every sol from the song.
    if (t.startsWith("sol")) { base = "sol"; i = 3; }
    else if (t.size() >= 2 && solf.contains(t.left(2))) { base = t.left(2); i = 2; }
    else if (t.size() >= 1 && t[0] >= 'a' && t[0] <= 'g') { base = t.left(1); i = 1; }
    else return -1;
    int accidental = 0;
    if (i < t.size() && t[i] == QChar('#')) { accidental = 1; ++i; }
    else if (i < t.size() && t[i] == QChar('b')) { accidental = -1; ++i; }
    int oct = 4;
    if (i < t.size()) {
        bool ok = false;
        int o = t.mid(i).toInt(&ok);
        if (ok) oct = o;
    }
    int pc = 0;
    if (base == "c") pc = 0; else if (base == "d") pc = 2; else if (base == "e") pc = 4;
    else if (base == "f") pc = 5; else if (base == "g") pc = 7; else if (base == "a") pc = 9;
    else if (base == "b") pc = 11;
    else if (base == "do") pc = 0; else if (base == "re") pc = 2; else if (base == "mi") pc = 4;
    else if (base == "fa") pc = 5; else if (base == "sol") pc = 7; else if (base == "la") pc = 9;
    else if (base == "si") pc = 11;
    return 12 * (oct + 1) + pc + accidental;
}

// A song token only counts as a note when the *whole* token is one.  Without
// this test any word that happens to start with A-G becomes a note, so a label
// ("Bass:") or a stray word in the text made a random note start mid-song.
// How long one note may be held, in beats. Written music tops out at the
// maxima (an octuple whole note: eight whole notes, so 32 beats in 4/4), and
// holding a single key for longer than that is not a note any more, so the
// bracket length stops at the same place.
inline int maxNoteBeats() { return 32; }

// "D3[3]" means the D is held for three beats. The length lives in brackets at
// the very end of the token and is taken out here, so the rest of the parser
// sees a plain note. Returns 0 when the token carries no length.
inline double takeNoteBeats(QString *token) {
    static const QRegularExpression re(QStringLiteral("(?:\\[|[*])(\\d{1,2})\\]?$"));
    const QRegularExpressionMatch m = re.match(*token);
    if (!m.hasMatch()) return 0.0;
    token->chop(m.capturedLength(0));
    return std::clamp(m.captured(1).toInt(), 1, maxNoteBeats());
}

// A song token only counts as a note when the *whole* token is one. Without
// this test any word that happens to start with A-G becomes a note, so a label
// ("Bass:") or a stray word in the text made a random note start mid-song.
inline bool isMelodyToken(const QString &t) {
    static const QRegularExpression re(
        QStringLiteral("^(?:do|re|mi|fa|sol|la|si|[a-g])(?:#|b)?\\d{0,2}[.,;]?$"),
        QRegularExpression::CaseInsensitiveOption);
    QString tok = t.trimmed();
    takeNoteBeats(&tok); // "D3[4]" is still the note D3
    if (tok.endsWith('*')) tok.chop(1);
    // A chord between brackets is a melody token too, so the line can mix
    // plain notes and chords: "C4 [Dm] E4 [G7]".
    if (tok.startsWith('[') && tok.endsWith(']'))
        return parseChordSymbol(tok.mid(1, tok.size() - 2)).valid;
    return re.match(tok).hasMatch();
}

inline bool isBassToken(const QString &t) {
    static const QRegularExpression re(
        QStringLiteral("^[a-g](?:#|b)?(?:min7|maj7|dim7|dim|min|maj|m7|m|7)?\\d?[.,;]?$"),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(t.trimmed()).hasMatch();
}

struct SongEvent {
    double beat;
    QStringList melody;
    // Beats the melody is held, from "D3[3]". A plain token is one beat.
    double length = 1.0;
    // Easier to type than the brackets: "D3*3" holds the note for three beats.
    bool held = false;
    // The melody of this beat is a chord ("[Dm]"), so the notes sound as one
    // left-hand-style stab instead of separate melody keys.
    bool chord = false;
    QStringList bass;
    QString bassToken;   // the chord or bass note as written, e.g. "Cmaj" or "G2"
};

// One action of the left hand.  A Stradella player does not hold a chord for a
// whole beat: the bass note lands on the beat and a short chord answers on the
// off-beat, with the bass walking between the root, the counterbass (a third
// above) and the fifth.
struct LeftHandHit {
    QString kind;      // "bass", "cb" or a chord quality (maj/min/7/dim...)
    QString root;      // note name without octave
    double offset;     // beats from the start of the beat
    double length;     // beats the note is held
    float velocity;
};

// Splits a bass token the same way parseSong() does: root, quality, and
// whether the token is a single bass note ("C2").
inline bool splitBassToken(const QString &token, QString *root, QString *quality, bool *single) {
    QString tok = token.trimmed();
    *quality = QString();
    *single = false;
    if (tok.isEmpty() || tok == "-") return false;
    static const char *suffixes[] = {"min7", "maj7", "dim7", "dim", "min", "maj", nullptr};
    for (int i = 0; suffixes[i]; ++i) {
        const QString s = QString::fromLatin1(suffixes[i]);
        if (tok.endsWith(s, Qt::CaseInsensitive)) {
            tok.chop(s.size());
            *quality = s;
            *root = tok;
            return !tok.isEmpty();
        }
    }
    if (tok.endsWith("m7", Qt::CaseInsensitive)) { tok.chop(2); *quality = "min7"; *root = tok; return !tok.isEmpty(); }
    if (tok.endsWith('m', Qt::CaseInsensitive)) { tok.chop(1); *quality = "min"; *root = tok; return !tok.isEmpty(); }
    if (tok.endsWith('7')) { tok.chop(1); *quality = "7"; *root = tok; return !tok.isEmpty(); }
    if (tok.size() >= 2 && tok.at(tok.size() - 1).isDigit()) {
        tok.chop(1);
        *single = true;
    }
    *root = tok;
    return !tok.isEmpty();
}

inline QString noteNameOf(const QString &note) {
    int m = noteToMidi(note);
    if (m < 0) return note;
    QString n = midiToNote(m);
    while (!n.isEmpty() && n.back().isDigit()) n.chop(1);
    return n;
}

inline QString fifthOf(const QString &root) {
    int m = noteToMidi(root);
    if (m < 0) return root;
    return noteNameOf(midiToNote(m + 7));
}

// Which left-hand figure the player wants.  The song only names the chord; the
// style decides how the bass row and the chord rows are used.
enum class BassStyle { Stradella, AlternateBass, BassChord, OomPah, Waltz, March, BassOnly, ChordsOnly };

inline QStringList bassStyleNames() {
    return {"Stradella", "Alternate bass", "Bass chord", "Oom-pah", "Waltz",
            "March", "Bass only", "Chords only"};
}

inline QString bassStyleHint(BassStyle style) {
    switch (style) {
    case BassStyle::AlternateBass:
        return "The fundamental on one, the counterbass on three, the chord between.";
    case BassStyle::BassChord:
        return "The fundamental on one and three, the chord on two and four.";
    case BassStyle::OomPah:
        return "Root on one, chord on two, fifth on three, chord on four.";
    case BassStyle::Waltz:
        return "Three beats per bar: a long bass, then two short chords.";
    case BassStyle::March:
        return "Bass on one and three, a chord on two and four.";
    case BassStyle::BassOnly:
        return "One bass note per beat, no chords.";
    case BassStyle::ChordsOnly:
        return "A short chord on every beat.";
    case BassStyle::Stradella:
    default:
        return "Bass, chord, counterbass or fifth, chord.";
    }
}

// Left hand for one beat of a song.
//
// The figures follow how Stradella players actually accompany: the bass stays
// short and each hit stops just before the next beat, so the buttons
// re-articulate instead of blurring into one another (Accordion Life Academy,
// "7 Bass Patterns", and Accordion Love, left hand waltz rhythm).
//
// Stradella: root on one, a short chord on two, the counterbass (or the fifth)
// on three, a short chord on four. The counterbass row is a major third above
// the root, so it only belongs under a major or dominant chord; under a minor
// chord the player walks to the fifth instead, otherwise the left hand fights
// the right one. The walk alternates bar by bar, as most players do, so a
// repeated chord does not stay on one row forever.
// Alternate bass: the fundamental on one, the counterbass (a major third up)
// on three and a short chord on two and four, the steady C - CM - E - CM
// figure the bass charts show. A minor chord cannot take the major third of
// its own column, so it walks to the fifth on the bass row instead
// (Wikipedia, "Stradella bass system"; Accordion Love, "Alternate Bass
// Technique").
inline QVector<LeftHandHit> leftHandPattern(const QString &token, int beatIndex,
                                            BassStyle style = BassStyle::Stradella) { 
    QVector<LeftHandHit> hits;
    QString root, quality;
    bool single = false;
    if (!splitBassToken(token, &root, &quality, &single)) return hits;
    if (noteToMidi(root) < 0) return hits;
    const int pos = ((beatIndex % 4) + 4) % 4;
    const int bar = (beatIndex >= 0 ? beatIndex : 0) / 4;
    const QString chordKind = quality.isEmpty() ? QString("maj") : quality;
    const bool majorish = quality.isEmpty() || quality == "maj" || quality == "7" ||
                          quality == "maj7" || quality == "aug";
    const float wobble = ((beatIndex * 37 + 11) % 17 - 8) * 0.006f;

    if (quality.isEmpty() && single) {
        // A "G2" token is one sustained bass note, nothing else.
        hits.append({"bass", root, 0.0, 0.55, 0.95f});
        return hits;
    }
    switch (style) {
    case BassStyle::AlternateBass:
    // Alternate bass: the fundamental on one, the counterbass (a major third
    // up) on three, a short chord on two and four, as the bass charts show it
    // (C - CM - E - CM). A minor chord cannot take the major third of its own
    // column, so it walks to the fifth on the bass row instead.
    if (pos == 0) {
        hits.append({"bass", root, 0.0, 0.58, 1.0f + wobble});
    } else if (pos == 2) {
        hits.append({majorish ? "cb" : "bass", majorish ? root : fifthOf(root), 0.0, 0.58,
                     0.9f + wobble});
    } else {
        hits.append({chordKind, root, 0.0, 0.45, 0.82f + wobble});
    }
    return hits;
    case BassStyle::BassChord:
        // The plainest left hand there is: the fundamental of the column on
        // one and three, the chord the song writes on two and four. No
        // counterbass and no fifth, so the seeds stay on the same two rows
        // as the downbeat and the highlight never walks away from the chord.
        if (pos % 2 == 0) {
            hits.append({"bass", root, 0.0, 0.58, (pos == 0 ? 1.0f : 0.9f) + wobble});
        } else {
            hits.append({chordKind, root, 0.0, 0.45, 0.82f + wobble});
        }
        return hits;
    case BassStyle::BassOnly:
        // One bass per beat; the fifth keeps the line moving.
        hits.append({"bass", pos == 2 ? fifthOf(root) : root, 0.0, 0.5,
                     (pos == 2 ? 0.9f : 0.98f) + wobble});
        return hits;
    case BassStyle::ChordsOnly:
        // Short, even taps: a long chord smothers the melody.
        hits.append({chordKind, root, 0.0, 0.28,
                     (pos == 0 ? 0.84f : 0.78f) + wobble});
        return hits;
    case BassStyle::Waltz: {
        // Bass, chord, chord. The bass sounds through the bar and the two
        // chords stay light, as waltz players are taught.
        const int w = ((beatIndex % 3) + 3) % 3;
        if (w == 0) hits.append({"bass", root, 0.0, 0.86, 1.0f + wobble});
        else hits.append({chordKind, root, 0.0, 0.62, (w == 1 ? 0.86f : 0.78f) + wobble});
        return hits;
    }
    case BassStyle::March:
        // Bass on one and three, a chord on two and four; the first beat is
        // the accent and the bass pair moves root - fifth.
        if (pos % 2 == 0)
            hits.append({"bass", pos == 2 ? fifthOf(root) : root, 0.0, 0.62,
                         (pos == 0 ? 1.0f : 0.9f) + wobble});
        else
            hits.append({chordKind, root, 0.0, 0.55,
                         (pos == 1 ? 0.82f : 0.76f) + wobble});
        return hits;
    case BassStyle::OomPah:
        // The polka triangle: root, chord, fifth, chord.
        if (pos == 0) hits.append({"bass", root, 0.0, 0.58, 1.0f + wobble});
        else if (pos == 2) hits.append({"bass", fifthOf(root), 0.0, 0.58, 0.92f + wobble});
        else hits.append({chordKind, root, 0.0, 0.45, 0.82f + wobble});
        return hits;
    case BassStyle::Stradella:
    default:
        break;
    }
    if (pos == 1 || pos == 3) {
        // Beats two and four answer the bass with a short chord.
        hits.append({chordKind, root, 0.0, 0.45, (pos == 1 ? 0.84f : 0.78f) + wobble});
        return hits;
    }
    if (pos == 0) {
        hits.append({"bass", root, 0.0, 0.58, 1.0f + wobble});
        return hits;
    }
    // The counterbass row is a major third above the root, so it only belongs
    // under a major or dominant chord. Under a minor chord the player walks to
    // the fifth instead, otherwise the left hand fights the right one.
    QString kind = "bass";
    QString bassRoot = root;
    if (majorish && bar % 2 == 0) kind = "cb";
    else bassRoot = fifthOf(root);
    hits.append({kind, bassRoot, 0.0, 0.58, 0.9f + wobble});
    return hits;
}

inline QVector<SongEvent> parseSong(const QString &melodyLine, const QString &bassLine, double bpm = 120) {
    Q_UNUSED(bpm)
    // The song may be written with the labels shown in the README ("Melody:" /
    // "Bass:"), so drop a leading label before the tokens are read instead of
    // turning it into a rest.
    static const QRegularExpression labelRe(
        QStringLiteral("^(?:melody|bass)\\s*:"),
        QRegularExpression::CaseInsensitiveOption);
    QString melLine = melodyLine.trimmed();
    QString basLine = bassLine.trimmed();
    melLine.remove(labelRe);
    basLine.remove(labelRe);
    QStringList m = melLine.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    QStringList b = basLine.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    // Remove bar-line separators so they don't create empty/unplayable steps
    m.removeAll("|");
    b.removeAll("|");
    // "do, mi sol." is ordinary typing: drop trailing punctuation so the token
    // still reads as one note.
    auto clean = [](QString t) {
        t = t.trimmed();
        while (!t.isEmpty() && QStringLiteral(",.;").contains(t.back())) t.chop(1);
        return t;
    };
    QVector<SongEvent> out;
    int n = std::max(m.size(), b.size());
    for (int i = 0; i < n; ++i) {
        SongEvent e;
        e.beat = i;
        if (i < m.size()) {
            QString tok = m[i];
            // The old "note:3" spelling is still read so songs typed before
            // the brackets existed keep working.
            double beats = 1.0;
            int colon = tok.indexOf(':');
            if (colon > 0) { beats = tok.mid(colon + 1).toDouble(); tok = tok.left(colon); }
            tok = clean(tok);
            const double marked = takeNoteBeats(&tok);
            if (marked > 0) beats = marked;
            // "D3*3" is the star form, which reads better with a beamed note
            // than the C array brackets do.
            if (tok.endsWith('*')) tok.chop(1);
            // "[Dm]" or "[Dm]*2" is a chord: every note of it is struck on
            // the beat, and a bracket without a length is held like a key
            // that is kept down for the beat.
            QString chordTok = tok;
            if (chordTok.startsWith('[') && chordTok.endsWith(']')) {
                const ChordSpec spec =
                    parseChordSymbol(chordTok.mid(1, chordTok.size() - 2));
                if (spec.valid) {
                    e.melody = chordNoteNames(spec);
                    e.chord = true;
                    e.length = marked > 0
                        ? std::clamp(marked, 1.0, (double)maxNoteBeats())
                        : (beats > 1.0 ? std::clamp(beats, 1.0, (double)maxNoteBeats())
                                       : 1.0);
                    e.held = e.length > 1.0;
                }
            }
            int midi = e.melody.isEmpty() && isMelodyToken(tok) ? parseNoteToken(tok) : -1;
            if (midi >= 0) {
                e.melody = {midiToNote(midi)};
                e.length = std::clamp(beats, 1.0, (double)maxNoteBeats());
                e.held = e.length > 1.0 || beats > 1.0;
            }
        }
        if (i < b.size()) {
            QString tok = clean(b[i]);
        if (tok != "-" && isBassToken(tok)) {
            // C = major chord, Am = minor, G7 = dominant, Cdim = diminished,
            // Am7 = minor seventh, C2 = single bass note. One parser splits the
            // token for both the notes here and the left hand figure, so the
            // two can never disagree about "Cm7" or "G7".
            QString root, quality;
            bool single = false;
            if (splitBassToken(tok, &root, &quality, &single)) {
                e.bassToken = tok;
                if (!quality.isEmpty()) {
                    e.bass = chordNotes(root, quality);
                } else if (single) {
                    // A single bass note keeps the octave the player typed:
                    // "G2" means the G in octave 2, not a whole chord.
                    const QChar oct = tok.at(tok.size() - 1);
                    if (oct.isDigit()) e.bass = {root + oct};
                } else {
                    e.bass = chordNotes(root, "maj");
                }
            }
        }
        }
        out.append(e);
    }
    return out;
}

// 120-bass Stradella layout: 6 rows x 20 buttons, in the order they sit on a
// real instrument from the outermost row towards the bellows: diminished,
// 7th, minor, major, fundamental bass (single notes) and counterbass.
// The 20 columns run down the instrument along the circle of fifths: the
// topmost button is D flat, C sits five columns further down (the sixth
// column, where the marked C bass button feels under the finger) and the
// sequence keeps climbing in fifths until the bottom column, D.
inline QStringList stradellaRoots() {
    // Columns top to bottom on the instrument, each one a fourth above the
    // last, so the row of buttons walks the circle of fifths the way the
    // printed 120-bass charts draw it (A#, D#, G#, C#, ... and Gb, Cb, Fb,
    // Bbb at the far end). The chart in 120-bass/mapping.py is the reference.
    static const QStringList roots = {"A#","D#","G#","C#","F#","B","E","A","D","G",
                                      "C","F","Bb","Eb","Ab","Db","Gb","Cb","Fb","Bbb"};
    return roots;
}

inline QStringList stradellaKinds() {
    return {"dim","7","min","maj","bass","cb"};
}

// Counterbass buttons are single notes a major third above the column root,
// so their label is the note they actually sound (C column -> E). Chord
// labels keep the spelling the row prints (Bb, Eb, ... Cb, Fb, Bbb): two
// columns can share a pitch class, but they are different buttons.
inline QString bassLabel(const QString &kind, const QString &root) {
 const QString r = root;
 if (kind == "bass") return r + "2";
 if (kind == "cb") {
 static const char *names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
 int m = noteToMidi(noteNameOf(root));
 if (m < 0) return r;
 return QString(names[(m + 4) % 12]);
 }
 return r + kind;
}

inline QStringList stradellaLabels() {
    QStringList out;
    for (const QString &kind : stradellaKinds())
        for (const QString &r : stradellaRoots())
            out << bassLabel(kind, r);
    return out;
}

// Find the bass buttons that correspond to a set of sounding notes.
inline QStringList bassLabelsForNotes(const QStringList &notes) {
    auto stripOct = [](const QString &n) {
        QString s = n;
        while (!s.isEmpty() && s.at(s.size() - 1).isDigit()) s.chop(1);
        return s;
    };
    QStringList out;
    if (notes.isEmpty()) return out;
    QStringList labels = stradellaLabels();
    if (notes.size() == 1) {
        QString root = stripOct(notes[0]);
        for (const QString &l : labels) if (l.endsWith('2') && l.left(l.size() - 1) == root) out << l;
        return out;
    }
    QSet<QString> want(notes.begin(), notes.end());
    for (const QString &l : labels) {
        QStringList ns;
        if (l.endsWith("min7")) ns = chordNotes(l.left(l.size() - 4), "min7");
        else if (l.endsWith("maj")) ns = chordNotes(l.left(l.size() - 3), "maj");
        else if (l.endsWith("min")) ns = chordNotes(l.left(l.size() - 3), "min");
        else if (l.endsWith("dim")) ns = chordNotes(l.left(l.size() - 3), "dim");
        else if (l.endsWith('7')) ns = chordNotes(l.left(l.size() - 1), "7");
        if (QSet<QString>(ns.begin(), ns.end()) == want) out << l;
    }
    return out;
}

// Button index used by the on-screen keyboard and the model: six rows of twenty,
// laid out exactly like stradellaKinds() and stradellaRoots().  The label lookup
// is ambiguous because the first twelve columns repeat, so highlight the button
// from the row and column instead.
inline int stradellaId(const QString &kind, const QString &root) {
    // The button rows only carry the plain chord names, so a seventh has to
    // map onto the row that really sounds it: the diminished row is a
    // diminished seventh and the minor row takes the minor seventh too.
    QString rowKind = kind;
    if (rowKind == "maj7") rowKind = "maj";
    else if (rowKind == "min7") rowKind = "min";
    else if (rowKind == "dom7") rowKind = "7";
    else if (rowKind == "dim7") rowKind = "dim";
    else if (rowKind == "aug") rowKind = "maj";
    const int row = stradellaKinds().indexOf(rowKind);
    // A# and Bb are two different buttons sounding the same pitch, so the
    // spelling the song uses wins; only an unknown spelling falls back to
    // the pitch class.
    const QStringList roots = stradellaRoots();
    int col = roots.indexOf(root);
    if (col < 0) col = roots.indexOf(noteNameOf(root));
    if (col < 0) {
        const int pc = noteToMidi(root) % 12;
        for (int i = 0; i < roots.size(); ++i) {
            if (noteToMidi(roots.at(i)) % 12 == pc) { col = i; break; }
        }
    }
    if (row < 0 || col < 0) return -1;
    return row * stradellaRoots().size() + col;
}

} // namespace Theory
