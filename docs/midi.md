# MIDI files

**Open MIDI** in the header takes a Standard MIDI File (`.mid`, `.midi`) and
plays it on the instrument. The typed song is left untouched: **Play** plays
the file while one is loaded, **Close** unloads it and the typed song plays
again.

## What happens to the notes

A piano file has both hands on one staff, an accordion has two keyboards. The
file is split at middle C (MIDI 60):

* **right hand, the treble keyboard** — every note from middle C up is struck
  at the pitch that was written, with the velocity of the file. The file is
  polyphonic, so several keys can sound at once, exactly as many as the piano
  played.
* **left hand, the Stradella buttons** — the notes below middle C. Keys that
  start together are read as one button: `D F A` is the D minor button, `D F#
  A` the D7 button, a single low note the bass row of that note. A voicing no
  button spells falls back to a single bass note on its lowest key, so it is
  still heard.

Each file plays at its own speed, note by note, so the rhythm is the one that
was written, tempo changes and rubato included. Nothing is quantised to beats.

## The optional, experimental arrangement

This arrangement is marked experimental in the settings: it is still being
tuned, and on some pieces it can differ from what an accordionist would
choose. It is off by default and changes nothing until it is switched on.

A piano piece often asks for three hands on an accordion: the same hand holds
a chord and carries the melody over it. **Settings > MIDI files > Arrange for
the accordion** is off by default; with it on, a loaded file is folded into
what one player can really do, and the line under the stage says the key the
piece was found in.

* **the key is detected first**, with the Krumhansl-Schmuckler profiles: the
  histogram of the piece is weighted by how long each pitch class sounds, the
  last note counts double as the finalis, and the scale that covers the most of
  the piece wins, with the correlation deciding between neighbours. The name is
  written under the stage (`D minor`) before the first bar is heard, next to the
  name, the length and the number of notes, so a wrong reading is caught early.
* **the right hand plays one line.** Notes that start together are one gesture,
  so the hand keeps the top note (the melody) and lets the rest go.
* **the left hand takes over the harmony.** Every two beats of the file are read
  as one chord, and the chord is picked from the buttons the instrument has,
  preferring the ones that lie in the detected scale and the one whose root is
  the lowest note sounding there.
* **the hand does not jump.** A button that costs more travel has to sound
  clearly better to win, so the left hand walks between neighbouring columns
  instead of leaping across the board; on the reference files nine out of ten
  moves stay within two columns, and a single step across a column is the usual
  one.
* **the left hand walks**: a chord held long enough gets the bass button on the
  beat and the chord off it, the alternation an accordionist plays, instead of
  one button held for the whole bar.

Switching the option while a file is open rebuilds both hands at once and keeps
the play position. With it off, the file plays exactly as written.

The line under the transport names the file, its length, how many notes and
left-hand buttons it has, and the key found in it, so the state of the loaded
file is always readable; the pill in the header keeps only the short status and
the experimental notice.

## Playing a part of the file

A bar under the stage follows the file while it plays, with the position on the
left and the length on the right. Drag it to jump anywhere:

* the file pauses while the bar moves and the keys that are held at that second
  light up, so a chord is shown whole and not half triggered
* letting go continues from where it was dropped if the file was playing
  before the drag, and stays put if it was stopped
* **Play** starts from the bar, **Stop** puts it back to the beginning
* the arrows on a focused bar nudge the position by a second, or a tenth of a
  second with `Shift`

## Exporting a MIDI file

**Export** works with a loaded file too, and opens the same range sheet as for
a typed song (see [export.md](export.md)). The frame that is drawn at each
second is the stage at that second, and the sound comes from the same file, so
a single phrase can be exported without unloading anything.

## What is read from the file

* all tracks and all formats (0, 1 and 2), running status, every track chunk
  size
* the tempo map (`FF 51`), so accelerando and ritardando are kept
* both PPQ and SMPTE timing
* channel 10, the drum channel, is skipped: drums are not an accordion
* notes that are never released are closed at the end of their track, so a
  damaged file still plays

## What is not read yet

* the program change: every file is played with the accordion sample set
  picked in Settings, which is the point of the app
* controllers such as the sustain pedal or the sostenuto pedal
* pitch bend