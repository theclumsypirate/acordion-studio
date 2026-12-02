# ARCHITECTURE_LOCKS

## Bass column mapping

The 20 Stradella columns are fixed, in this order, from the top of the
picture to the bottom (same as the printed 120-bass chart and as the
SoundFont sample rows, which store the same cycle in reverse):

```text
A# D# G# C# F# B E A D G C F Bb Eb Ab Db Gb Cb Fb Bbb
```

Rows of one column, outermost to bellows:

```text
dim  7  min  maj  bass  cb
```

Button id is `row * 20 + column` (0..119), so column 0 is `A#` and
column 10 is `C`, the middle of the board.

Rules that must not change:

* Do not renumber, rotate or mirror the columns. `C` stays on column 10,
  `G#` on column 2, `C#` on column 3, `A` on column 7, `D` on column 8.
* `A#` and `Bb`, `Cb` and `B`, `Fb` and `E`, `Bbb` and `A` are different
  buttons that sound one pitch. The spelling used by the song decides the
  button; never fold both spellings onto one button.
* Counterbass labels print the note they sound (column root + 4 semitones).
* The audio wheel index and the tricky spellings live in `src/theory.h`
  (`stradellaRoots`, `stradellaKinds`, `bassLabel`, `stradellaId`) and in
  `tools/map_controls.py`, which must stay in sync with it.

The reference figure used to check the whole board:

```text
Melody:
Bass: D Dm D Dm D Dm A A
```

`D` lights the bass row on column 8, `Dm` the minor row on column 8, and
`A` the bass row on column 7; the chords of `A` land on column 7 of the
major row. Any highlight on another button means the column order above
was changed.
