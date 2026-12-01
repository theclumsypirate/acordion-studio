# acordeon-cli-fast

Fast CLI tool for generating accordion videos with Synthesia-style key highlighting and audio via FluidSynth SF2.

## Usage

```bash
./build/src/cli_fast/acordeon-cli-fast --song song.txt --out output.mp4
```

## Song Format

Melodie: do mi sol do5 | mi sol do5 re mi re do;
Bas: C - G C | - G C G C

- **Melody**: Notes separated by spaces, `|` divides measures
- **Bass**: Chord labels (C, G, Am, C7, etc.) separated by spaces, `|` divides measures

## Controls (in GUI)

- `--song` / `-s`: Song file path (required)
- `--out` / `-o`: Output MP4 file path (default: `accordion.mp4`)
- `--bpm`: Beats per minute (default: 120)
- `--fps`: Frames per second (default: 8)
- `--width`: Video width in pixels (default: 1280)
- `--height`: Video height in pixels (default: 720)

## Bass Chord Mapping

The application maps bass chord tokens to SF2 Program 0 keys using the Stradella bass layout:

| Token | MIDI Note | Chord Type |
|-------|-----------|------------|
| `C` | 38 | Major |
| `G` | 37 | Major |
| `Am` | 69 | Minor |
| `C7` | 71 | 7th |
| `Cdim` | 74 | Dim7 |

Bass range: MIDI 28-47 (Stradella 120 buttons)

## Audio

- **SoundFont**: `assets/stradella_extended.sf2` (CC BY NC)
- **Presets**: Channel 0 = Program 1 (Accordion Melody), Channel 1 = Program 0 (Stradella 120)
- **No piano fallback**: `if (!fluidOk) return 1;` kills program on failure

## Output

- **Video**: 1280×720, 8fps, PNG-based frame sequence
- **Audio**: FluidSynth rendered, muxed with MP4 video
- **Frames**: 44 fresh frames per run (stale-frame bug fixed)
