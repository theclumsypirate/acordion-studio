# Sounds

The instrument can play through two sample sets. The choice lives in the
**Appearance** page, card *Sound presets*, and is just two buttons:
**Accordion MS** (MS Basic, font 1, bank 0, program 21) and **Stradella**
(font 0, bank 0, program 1). There is no preset list: the melody hand plays the
selected accordion, while the left hand always keeps the Stradella bass rows.
The choice is remembered between runs (`audio/sound` in
`~/.config/Acordion/Studio.conf`).

`./acordion-qt --list-presets` prints every preset in a terminal.

## Stradella 120 (bass rows)

`assets/stradella_extended.sf2` - the dedicated instrument with real Stradella
rows: 120 bass buttons in the layout the bass chart draws. The treble samples
are stored one octave low, so the melody channel is transposed up twelve
semitones and the keyboard plays at written pitch.

License: CC BY-NC 4.0, non-commercial use only (see `LICENSE` and
`assets/LICENSE.sf2`).

## MS Basic (GM 21)

The full General MIDI bank of MuseScore's `MS Basic.sf3`. The melody hand uses
bank 0, program 21 (*Accordion*), shown as *Accordion MS* in the settings page.
The left hand keeps the Stradella bass, so only the melody changes.

The file is 51 MB, so it is kept in Git LFS at
`third_party/accordion-model/MS Basic.sf3` and copied into the AppImage while
it is built: *Accordion MS* is there out of the box. A local build still has to
put it next to the other assets, which needs `git lfs` pulled once:

```bash
git lfs pull
cp 'third_party/accordion-model/MS Basic.sf3' assets/
```

When the file is missing the option is unavailable, and the app falls back to
the Stradella set instead of starting silent.

## What changes with the sound

* **Pitch mapping.** A melody that plays the Stradella SF2 needs the
  octave/coarse-tune workaround described above; any other preset plays at
  written pitch.
* **Bass row.** While the bass plays `stradella_extended.sf2`, the app presses
  Stradella rows, so a chord label maps to one button. A General MIDI bass
  (only reachable through `--sound msbasic` in headless mode) has no rows, so
  the chord notes themselves are played, an octave below the written chord.

## Headless use

`--list-presets` prints every preset with its SoundFont, bank and program.

`--sound stradella|msbasic` selects a ready-made pair for a headless export:

```bash
./acordion-qt --export out.mp4 --song song.txt --bpm 120 --sound msbasic
```
