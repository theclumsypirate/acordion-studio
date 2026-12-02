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
## Key highlight

The lit keys are painted in `Renderer::drawWhiteKey` and
`Renderer::drawBlackKey` (`src/renderer.cpp`). The rules below keep the
highlight on the drawn key and nowhere else:

* A white key is cut by a raster mask, not by subtracting paths: the key
  outline, every black key that is not pressed (grown by one pixel) and the
  light parts of the artwork (`luminance >= 95`). A pressed sharp is left out
  of the cut, so its own tint is unchanged.
* No lit white key may colour any pixel of a black key that is not being
  played, its grey tip included. Every key has to stay black until it is
  pressed.
* A black key takes the dark pixels of the artwork inside its outline:
  `soft = clamp((96 - lum) * 3, 0, 255)`, `alpha = (160 + 60 * row) * soft`, a
  blur of the alpha only, then the polygon coverage. The colour is constant, so
  the glow can never darken the picture around it.

The reference implementation used to check both layers is
`/home/dani/testing_highlight/render_fixed.py`; a render of the same chord
must not differ from it by more than the antialiasing of a single pixel.
