# Song format

A song is two lines of tokens, one token per beat. The `|` character only
separates measures and is ignored, so a measure can be as long or as short as
the writer likes.

```text
Melody: E3 E3 F3 G3 G3 F3 E3 D3 C3 C3 D3 E3 E3 D3 D3
Bass:   Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj
```

## For the style Bass Chord you could use this format
```text
Bass: C Cmaj G Gmaj C Cmaj G Gmaj C Cmaj G Gmaj C Cmaj G Gmaj C Cmaj G Gmaj C Cmaj G Gmaj C Cmaj G Gmaj C Cmaj G Gmaj C Cmaj
```

## Labels

`Melody:` starts the melody line and `Bass:` the bass line. Both labels are
optional: the two boxes in the app already know which line is which. The
editor shows them as box titles, and the parser accepts the text with or
without them.

## Melody line

One note per beat:

* Letter names with an optional accidental and octave: `C3`, `F#4`, `Bb2`.
  `E3` is the E below middle C.
* Solfege names `do re mi fa sol la si`, optionally with an accidental and an
  octave: `do`, `do#5`, `sib2`.
* `-` keeps the beat silent.

Tokens are split on whitespace, so there is one note per beat. Trailing
punctuation (`,`, `.`, `;`) is ignored, which keeps hand-typed lines readable.

A note can be held for more than one beat: put the length in brackets
right after it. The line still moves one beat per token, so the held note
rings over the tokens that follow it.

```
Melody: D3[2] E3[2] F3 G3[4]
```

`D3[2]` sounds D3 for two beats, `G3[4]` for four. Any length from 1 to 32
beats is accepted (32 is the longest note value written in music, the
maxima, an octuple whole note); a larger number is capped there and `[0]`
counts as 1. A token without a length keeps the old one-beat length.

A star does the same and is easier to type: `D3*2`, `G3*4`. Both forms
cannot be mixed in one token.

Two tokens of the same pitch where the second carries a length are one
note held on: `D3 D3*2` is D3 for three beats, not a second attack. Two
plain tokens are still two separate notes, so a repeated line keeps its
pulse.

## Bass line

One Stradella chord (or single note) per beat:

* Chord labels: `C`, `Am`, `Cm7`, `G7`, `Cmaj`, `Dmin`, `Fdim`, `Bbmin7`,
  `Cmaj7`. The long spellings (`Cmaj`, `Amin`) and the short ones (`C`, `Am`,
  `Cm`) mean the same chord. The diminished button sounds the four-note
  diminished seventh (`Cdim` = C, Eb, Gb, Bbb), the same chord `Cdim7` names.
* A single bass note: `C2`, `G2`.
* `-` keeps the beat silent.

The two lines do not need the same length: the longer one decides how many
beats the song has, and a missing token on the other side is a rest.

## Left hand

A chord token says which chord the bar is on; by default the app plays it the
way a Stradella player would. Beat one is the bass root, beat three walks to
the counterbass (a major third up) or to the fifth, and beats two and four
answer with a short chord. Under a minor chord the counterbass is left out, because it
would clash with the right hand, and the fifth is used instead.

Every style follows the usual advice for the left hand: the bass button is
kept short and the chords shorter still, so the accompaniment does not cover
the melody, and the first beat of the bar carries a little more weight than
the answering chords. The walk in the default style alternates bar by bar, so
a repeated chord does not sit on the same row forever.

The alternate bass style keeps the chord on two and four but walks the bass
between the fundamental and the counterbass (a major third up) on every bar,
the steady `C - CM - E - CM` alternation the bass charts show (R. Stradling,
*Fingering the Bass*; Accordion Love, *Alternate Bass Technique*). A minor
chord still walks to the fifth, because the counterbass would clash with the
right hand.

The bass chord style is the plain oom-pah without the fifth: the fundamental of
the column on one and three with the chord on two and four, so the left hand
never leaves the two buttons that belong together: root, chord, root, chord
(Accordion Love, "Oom-Pah Bass Line").

Single notes (`C2`) are held as one bass note and get no chord, which is handy
for the last beat of a piece.

The **Bass style** picker on the Perform page rewrites that figure without
touching the song:

| Style | What the left hand plays |
| --- | --- |
| Stradella | Bass, chord, counterbass or fifth, chord. |
| Alternate bass | Fundamental on one, counterbass on three, the chord on two and four. |
| Bass chord | The fundamental on one and three, the chord on two and four. |
| Oom-pah | Bass, chord, fifth, chord. |
| Waltz | Three beats per bar: bass, chord, chord. |
| March | Bass on one and three, a chord on two and four. |
| Bass only | One bass note per beat, no chords. |
| Chords only | A short chord on every beat. |

The choice is saved by name as `song/bassStyle` and applies to playback and to
the exported video. A headless export can set it directly:

```bash
./acordion-qt --export out.mp4 --song song.txt --bpm 120 --bass-style "Oom-pah"
```

## Tempo

The **TEMPO** field in the app sets the beats per minute (default 120). It
applies to playback and to the exported video.

## Example

```text
Melody: E3 E3 F3 G3 G3 F3 E3 D3 C3 C3 D3 E3 E3 D3 D3 E3 E3 F3 G3
Bass: Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj



```
