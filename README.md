# Acordion Studio

A small Qt 6 accordion studio: write the melody and the bass line of a song,
press **Play** and watch the keys light up on the instrument. The same song can
be exported to a video with real SoundFont audio.

<img src="docs/GUI_screen.png" alt="GUI Interface Preview" width="70%">

## Documentation

* [Song format](docs/song-format.md) - melody and bass tokens, labels, tempo,
  bass styles.
* [Sounds](docs/sounds.md) - the two accordion sample sets and how to install
  the optional one.
* [Video export](docs/export.md) - formats, resolution, the single-export lock
  and the headless `--export` mode.

## Song format

One token per beat. `|` only separates measures and is ignored.

```text
Melody: E3 E3 F3 G3 G3 F3 E3 D3 C3 C3 D3 E3 E3 D3 D3 E3 E3 F3 G3 G3 F3 E3 D3 C3 C3 D3 E3 D3 C3 C3
Bass: Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj
```

`Melody:` and `Bass:` are optional labels; the **TEMPO** field sets the speed
(default 120 BPM). The full reference is in
[docs/song-format.md](docs/song-format.md).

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

The Appearance page has two preset pickers, one for the melody and one for the
bass, listing every preset of the loaded SoundFonts: **Stradella 120**
(`assets/stradella_extended.sf2`, the default), **Accordion Melody**, and all
the General MIDI presets of `assets/MS Basic.sf3`. The SF3 is optional, 51 MB
and not published: copy it into `assets/` to enable those presets. See
[docs/sounds.md](docs/sounds.md).

## License

The code and documentation are licensed under Creative Commons
Attribution-NonCommercial 4.0 International (CC BY-NC 4.0), (c) theclumsypirate
- non-commercial use only. The full legal text is in `LICENSE`.

The 3D model is CC BY 3.0 and must keep the credit to the author of
<https://blendswap.com/blend/17099>; the SoundFonts are also CC BY-NC 4.0.
Details in `third_party/accordion-model/LICENSE.md` and
`assets/LICENSE.sf2`.

