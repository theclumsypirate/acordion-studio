# Video export

**Export** (or `Ctrl+E`) writes the current song to a video: the accordion is
rendered frame by frame and the song audio is rendered from the same
SoundFont, then both are muxed by FFmpeg.

* **MP4** - H.264 video and AAC audio, `-movflags +faststart`.
* **WebM** - VP9 video and Opus audio.
* The picture is always 1600x900 at 30 fps, the resolution the artwork was
  drawn for, whatever the window size is.
* A progress card shows the audio render and then the frames. **Cancel** (or
  `Esc`) stops either stage, kills the encoder and deletes the partial file.
* Whatever is loaded is what gets exported: the typed song, or the MIDI file
  when one is open.

## Picking the part that goes into the video

**Export** opens a sheet before anything is rendered. It names the source and
shows a range bar over the whole file:

* drag either end of the bar to pick the first and the last second; the label
  under it reads `From 0:12 to 0:47 · 0:35 of 3:21`
* the arrows move the selected end, one second at a time and a tenth of a
  second with `Shift`; `Tab` switches between the two ends
* **Whole file** puts the bar back to the full length
* a selection is never shorter than half a second, which is what the encoder
  needs to write a frame

The audio is rendered whole and then cut down to the picked span, so the sound
and the picture always cover the same seconds. The range is not remembered
between exports: each one starts on the whole file.

## Requirements

FFmpeg on `PATH` (`ffmpeg` and, for checking output, `ffprobe`).

## How the frames reach FFmpeg

Raw RGBA frames are streamed into the encoder's standard input. Nothing is
written to disk, so an export does not need temporary space and does not fill
the RAM-backed `/tmp` of most distributions. When the encoder is slower than
the renderer the writer waits for it to drain, which keeps memory bounded
instead of queueing the whole song.

## One export at a time

A lock file in the cache directory (`~/.cache/Acordion Studio/export.lock`)
allows a single export per user, across windows and processes. A second
attempt reports *An export is already running* and leaves the running export
alone.

## Headless export

```bash
./acordion-qt --export song.mp4 --song song.txt --bpm 120 [--sound msbasic]
```

`--song` takes a file with the `Melody:` / `Bass:` lines (see
[song-format.md](song-format.md)). The command runs the same encoder path as
the Export button and exits with a non-zero status when the export fails.
