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