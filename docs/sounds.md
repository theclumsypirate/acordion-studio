# Sounds

The instrument can play through two sample sets. The choice lives in the
**Appearance** page, card *Sound presets*: the melody and the bass each pick
their own preset from every preset of the loaded SoundFonts. Both choices are
remembered between runs (`audio/melodyPreset` and `audio/bassPreset` in
`~/.config/Acordion/Studio.conf`).

`./acordion-qt --list-presets` prints the same list in a terminal.

## Stradella 120 (default)

`assets/stradella_extended.sf2` - the dedicated instrument with real Stradella
rows: 120 bass buttons in the layout the bass chart draws. The treble samples
are stored one octave low, so the melody channel is transposed up twelve
semitones and the keyboard plays at written pitch.

License: CC BY-NC 4.0, non-commercial use only (see `LICENSE` and
`assets/LICENSE.sf2`).

## MS Basic (GM 21)

The full General MIDI bank of MuseScore's `MS Basic.sf3`. The default pick is
bank 0, program 21 (*Accordion*), but every preset of the file is offered in the
settings page.

The file is **not** published with the repository: it is 51 MB and is
git-ignored (`*.sf3`). To enable the option, copy it next to the other assets:

```bash
cp '/path/to/MS Basic.sf3' assets/
```

When the file is missing the option is unavailable, and the app falls back to
the Stradella set instead of starting silent.

## What changes with the sound

* **Pitch mapping.** A melody that plays the Stradella SF2 needs the
  octave/coarse-tune workaround described above; any other preset plays at
  written pitch.
* **Bass row.** While the bass plays `stradella_extended.sf2`, the app presses
  Stradella rows, so a chord label maps to one button. With any other preset
  there are no rows, so the chord notes themselves are played, an octave below
  the written chord.

## Headless use

`--list-presets` prints every preset with its SoundFont, bank and program.

`--sound stradella|msbasic` selects a ready-made pair for a headless export:

```bash
./acordion-qt --export out.mp4 --song song.txt --bpm 120 --sound msbasic
```
