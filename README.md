
<div align="center">
  <img src="./icon.jpg" width="150px" style="border-radius: 50%;" alt="Icon">
  <h1 align="center">Acordion Studio</h1>
</div>

In Accordion Studio: write the melody and the bass line of a song,
press **Play** and watch the keys light up on the instrument. The same song can
be exported to a video with real SoundFont audio. A piano piece saved as a
`.mid` file plays too: **Open MIDI** splits it into the treble keys and the
Stradella buttons and keeps its own rhythm.


| GUI Interface |
| :---: |
| <img src="docs/GUI_screen.png" width="70%" style="border-radius: 8px;" alt="GUI Interface Preview"> |

</div>

<p align="center">
  <table>
    <tr>
      <td align="center" style="border: none; font-size: 1.5em; font-weight: bold;">
        Watch it on
      </td>
      <td align="center" style="border: none;">
        <a href="https://youtu.be/KHauhS7-ZN8" target="_blank">
          <img src="docs/youtube-logo.webp" alt="Watch on YouTube" width="30%">
        </a>
      </td>
    </tr>
  </table>
</p>

## Documentation

* [Song format](docs/song-format.md)
* [MIDI files](docs/midi.md) 
* [Sounds](docs/sounds.md)
* [Video export](docs/export.md) 

## Song format

```text
Melody: E3 E3 F4 G3 G3 F4 E3 D3 C3 C3 D3 E3 E3 D3 D3 E3 E3 F4 G3 G3 F4 E3 D3 C3 C3 D3 E3 D3 C3 C3
Bass: Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj Cmaj Gmaj
```


> [!TIP]
> Feel free to experiment with the Bass format however you like.



## Install it from here

Grab the latest AppImage from [GitHub Releases](https://github.com/theclumsypirate/acordion-studio/releases/latest)

or build it yourself with the **AppImage** workflow in the Actions tab: it runs
on GitHub's machines, and the file it produces already carries Qt, the artwork
and the sound font, FluidSynth and ffmpeg, so it opens with nothing installed.
On a machine without FUSE, run it with `--appimage-extract-and-run`.

## Sounds

Under **Appearance → Sound presets**, you can choose between two right-hand presets:
* **Accordion MS** (MS Basic — font 1, bank 0, program 21)
* **Stradella** (font 0, bank 0, program 1)


## License

Acordion Studio is licensed under the **GNU General Public License v3.0 (GPLv3)**. Copyright (c) theclumsypirate. See [`LICENSE`](LICENSE) for full terms.

### Third-Party Assets & Dependencies
The GPLv3 applies only to the application code and documentation. Bundled assets and external libraries retain their own licenses:

* **3D Model & UI Art** (`assets/acordion-closed.glb`, `assets/accordion_front.png`): Derived from ["Accordion"](https://blendswap.com/blend/17099) by glukoz ([CC BY 3.0](third_party/accordion-model/LICENSE.md)).
* **SoundFonts** (`assets/stradella_extended.sf2`): dedicated to the public domain under [CC0 1.0 Universal](https://creativecommons.org).
* **Runtime Dependencies** Qt 6 (LGPLv3/GPLv3), PortAudio (MIT), FluidSynth (LGPL-2.1), and FFmpeg (LGPL/GPL).
* **MS Basic.sf3**  — Created by the MuseScore community and distributed under the **MIT License**. 
  * **Source:** [MuseScore SoundFonts](https://musescore.org)



