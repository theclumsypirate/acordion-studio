# Acordion Studio

A small Qt 6 accordion studio: write the melody and the bass line of a song,
press **Play** and watch the keys light up on the instrument. The same song can
be exported to a video with real SoundFont audio.

## Song format

One token per beat. `|` only separates measures and is ignored.

```text
Melody: E3 E3 F3 G3 G3 F3 E3 D3 C3 C3 D3 E3 E3 D3 D3 E3 E3 F3 G3 G3 F3 E3 D3 C3 C3 D3 E3 D3 C3 C3
Bass: Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj
```

* `Melody:` starts the melody line and `Bass:` the bass line; both labels are
  optional, the two boxes in the app already know which is which.
* **Melody** - one note per beat: `C3`, `F#4`, `Bb2` or the solfege names
  `do re mi fa sol la si`, with an optional octave (`do5`).
* **Bass** - one Stradella chord label per beat: `C`, `Am`, `G7`, `Cmaj`,
  `Dmin`, `Fdim`, `Bbmin7`; `-` keeps the beat silent.
* **TEMPO** in the app sets the speed (default 120 BPM).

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

## License

The code is MIT licensed, (c) theclumsypirate. The 3D model is CC BY 3.0 and
must keep the credit to the author of <https://blendswap.com/blend/17099>; the
SoundFonts are CC BY-NC 4.0 (non-commercial only). Details in `LICENSE` and
`third_party/accordion-model/LICENSE.md`.

