# Previews

Short local renders used while checking the left hand and the sound presets.
They are not published: `*.mp4` is in `.gitignore`, so the folder stays empty
in a fresh clone.

| File | What it shows |
| --- | --- |
| `preview-head.mp4` | First 16 beats of `acordion_test`. |
| `preview-mid.mp4` | Beats 64-80, the middle section. |
| `preview-end.mp4` | The last 16 beats and the ending. |
| `preset-stradella.mp4` | The Stradella preset pair. |
| `preset-ms-basic.mp4` | The same song with both hands on `MS Basic.sf3`. |
| `short-test.mp4` | The 8-beat smoke test. |

Regenerate any of them with a short export:

```bash
./acordion-qt --export preview.mp4 --song song.txt --bpm 100
```
