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
