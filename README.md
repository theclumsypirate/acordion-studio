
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

* [Song format](docs/song-format.md) 
* [Sounds](docs/sounds.md)
* [Video export](docs/export.md) 

## Song format

```text
Melody: E3 E3 F4 G3 G3 F4 E3 D3 C3 C3 D3 E3 E3 D3 D3 E3 E3 F4 G3 G3 F4 E3 D3 C3 C3 D3 E3 D3 C3 C3
Bass: Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj
```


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

Under **Appearance → Sound presets**, you can choose between two right-hand presets:
* **Accordion MS** (MS Basic — font 1, bank 0, program 21)
* **Stradella** (font 0, bank 0, program 1)


## License

Acordion Studio is licensed under the **GNU General Public License v3.0 (GPLv3)**. Copyright (c) theclumsypirate. See [`LICENSE`](LICENSE) for full terms.

### Third-Party Assets & Dependencies
The GPLv3 applies only to the application code and documentation. Bundled assets and external libraries retain their own licenses:

* **3D Model & UI Art** (`assets/acordion-closed.glb`, `assets/accordion_front.png`): Derived from ["Accordion"](https://blendswap.com/blend/17099) by glukoz ([CC BY 3.0](third_party/accordion-model/LICENSE.md)).
* **SoundFonts** (`assets/stradella_extended.sf2`, `assets/Accordion_Samples.sf2`): Licensed for non-commercial use only under [CC BY-NC 4.0](assets/LICENSE.sf2). Builds bundling these files cannot be sold.
* **Runtime Dependencies** *(not bundled)*: Qt 6 (LGPLv3/GPLv3), PortAudio (MIT), FluidSynth (LGPL-2.1), and FFmpeg (LGPL/GPL).
* **MS Basic.sf3**  — Created by the MuseScore community and distributed under the **MIT License**. 
  * **Source:** [MuseScore SoundFonts](https://musescore.org)



