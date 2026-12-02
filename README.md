
<div align="center">
  <img src="./icon.jpg" width="150px" style="border-radius: 50%;" alt="Icon">
  <h1 align="center">Acordion Studio</h1>
</div>

In Accordion Studio: write the melody and the bass line of a song,
press **Play** and watch the keys light up on the instrument. The same song can
be exported to a video with real SoundFont audio.


| GUI Interface |
| :---: |
| <img src="docs/GUI_screen.png" width="70%" style="border-radius: 8px;" alt="GUI Interface Preview"> |

</div>

## Documentation

* [Song format](docs/song-format.md) - melody and bass tokens, labels, tempo,
  bass styles.
* [Sounds](docs/sounds.md) - the two accordion sample sets and how to install
  the optional one.
* [Video export](docs/export.md) - formats, resolution, the single-export lock
  and the headless `--export` mode.

## Song format

```text
Melody: E3 E3 F4 G3 G3 F4 E3 D3 C3 C3 D3 E3 E3 D3 D3 E3 E3 F4 G3 G3 F4 E3 D3 C3 C3 D3 E3 D3 C3 C3
Bass: Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj
```

`Melody:` and `Bass:` are optional labels; the **TEMPO** field sets the speed

> [!TIP]
> Feel free to experiment with the Bass format however you like.



## Run the GUI

Dependencies: a C++17 compiler, CMake, Qt 6 (Core, Gui, Widgets, OpenGL),
PortAudio, OpenCV, EGL/GL development files, the FluidSynth runtime
(`libfluidsynth.so.3`) and FFmpeg on `PATH` for video export.

```bash
sudo apt install build-essential cmake qt6-base-dev portaudio19-dev libportaudio2 \
                 libopencv-dev libegl-dev libgl-dev libfluidsynth3 ffmpeg
cmake -B build
cmake --build build -j
./build/acordion-qt          # or: tools/run-gui.sh
```

## Sounds

The Appearance page, card *Sound presets*, offers exactly two accordions and no
list to search: **Accordion MS** (MS Basic, font 1, bank 0, program 21) and
**Stradella** (font 0, bank 0, program 1). The melody hand plays the selected
one, while the left hand always keeps the Stradella bass rows from
`assets/stradella_extended.sf2`. The SF3 is optional, 51 MB and not published:
copy it into `assets/` to enable Accordion MS (without it the button is
disabled). See [docs/sounds.md](docs/sounds.md).

## License

Acordion Studio is free software: you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation, either version 3 of the License, or (at your option) any
later version.

This program is distributed in the hope that it will be useful, but WITHOUT
ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

Copyright (c) theclumsypirate. The full text is in `LICENSE`.

### Third-party components

The GPLv3 covers the source code and documentation of this repository (the Qt
application, CMake files and helper scripts). The assets keep their own
licenses and are NOT covered by it:

* `assets/acordion-closed.glb` - the accordion 3D model "Accordion" by the
  author of <https://blendswap.com/blend/17099>, published on Blend Swap and
  released under Creative Commons Attribution 3.0 (CC BY 3.0). The credit to
  that author must be kept in copies and derivative works; the full notice is
  in `third_party/accordion-model/LICENSE.md`.
* `assets/stradella_extended.sf2` and `assets/Accordion_Samples.sf2` - the
  SoundFonts, licensed under Creative Commons Attribution-NonCommercial 4.0
  International (CC BY-NC 4.0), non-commercial use only. The notice sits next
  to the files in `assets/LICENSE.sf2`.
* `assets/accordion_front.png` (the picture the GUI plays on) is derived from
  the model above, so it carries the same CC BY 3.0 attribution.

The SoundFonts are a separate, non-commercial work, so the GPLv3 applies to the
program and not to those samples: a build that bundles them cannot be sold.

Runtime dependencies are not bundled: Qt 6 (LGPLv3 / GPLv3), PortAudio (MIT),
FluidSynth (LGPL-2.1, loaded at runtime) and FFmpeg (LGPL / GPL, called for
video export) stay under their own licenses.

