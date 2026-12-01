# Sounds

The instrument can play through two sample sets. The choice lives in the
**Appearance** page, card *Accordion sound*, and is remembered between runs
(`audio/sound` in `~/.config/Acordion/Studio.conf`).

## Stradella 120 (default)

`assets/stradella_extended.sf2` - the dedicated instrument with real Stradella
rows: 120 bass buttons in the layout the bass chart draws. The treble samples
are stored one octave low, so the melody channel is transposed up twelve
semitones and the keyboard plays at written pitch.

License: CC BY-NC 4.0, non-commercial use only (see `LICENSE` and
`assets/LICENSE.sf2`).

## MS Basic (GM 21)

Bank 0, program 21 (*Accordion*) of MuseScore's `MS Basic.sf3`. Only that
preset is selected; the rest of the General MIDI bank is unused.

The file is **not** published with the repository: it is 51 MB and is
git-ignored (`*.sf3`). To enable the option, copy it next to the other assets:

```bash
cp '/path/to/MS Basic.sf3' assets/
```

When the file is missing the option is unavailable, and the app falls back to
the Stradella set instead of starting silent.

## What changes with the sound

* **Pitch mapping.** The Stradella SF2 needs the octave/coarse-tune workaround
  described above; MS Basic is a normal General MIDI preset and plays at
  written pitch.
* **Bass row.** With the SF2 the app presses Stradella rows, so a chord label
  maps to one button. A GM accordion has no Stradella rows, so the chord notes
  themselves are played, an octave below the written chord.

## Headless use

`--sound stradella|msbasic` selects the set for a headless export:

```bash
./acordion-qt --export out.mp4 --song song.txt --bpm 120 --sound msbasic
```
