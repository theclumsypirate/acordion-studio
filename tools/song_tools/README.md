# Song tools

Helpers used to turn a MIDI performance into an Acordion Studio song file and to
check the renders afterwards. They are not part of the build; run them with
python3 from the repository root.

Requirements: python3, numpy for the audio checks, and ffmpeg on PATH to read
the audio track of an MP4.

## From a MIDI file to a song

| script | what it does |
| --- | --- |
| `analyze_midi.py FILE.mid` | Prints tempo, meta data, note count, pitch range, histogram and chord sizes. |
| `arrange_chords_dp.py FILE.mid` | First try at one chord per bar with a dynamic program (kept for reference; it parks on one chord). |
| `arrange_chords_dp_v2.py FILE.mid` | Second try, triads only and normalised bar scores (still repeats too much). |
| `vote_chords_per_bar.py SONG.txt` | Prints the chord most beats of each bar already use. |
| `build_left_hand_song.py IN.txt OUT.txt` | Keeps the melody, replaces the bass with one chord per bar, turns leading dominants into seventh chords and closes on a single bass note. |
| `make_segments.py SONG.txt PREFIX BEATS START ...` | Writes short excerpts for quick renders, e.g. `PREFIX_0.txt`. |

The accompaniment itself is played by `leftHandPattern()` in `src/theory.h`:
beat one and three get a bass note (root, then counterbass or fifth on the next
bar), beats two and four get a short chord. That is why the bass line in a song
only has to say which chord each bar is on.

Typical run for `acordion_test.mid`:

    python3 tools/song_tools/analyze_midi.py ~/Downloads/acordion_test.mid
    python3 tools/song_tools/vote_chords_per_bar.py ~/Downloads/acordion_test_song.txt
    python3 tools/song_tools/build_left_hand_song.py \
        ~/Downloads/acordion_test_song.txt ~/Downloads/acordion_test_real.txt
    python3 tools/song_tools/make_segments.py \
        ~/Downloads/acordion_test_real.txt /tmp/ac 16 0 64 113

## Checking a render

| script | what it does |
| --- | --- |
| `check_render_audio.py FILE.mp4 BEAT_SECONDS [SECONDS]` | Overall RMS, per-beat RMS and a 50 ms attack envelope. |
| `check_bass_notes.py FILE.mp4 [BEAT_SECONDS]` | Dominant pitch classes of a left-hand-only render (melody line all dashes). |
| `summarize_render.py FILE.mp4 ... [--beat 0.6]` | Duration and per-beat RMS for several clips. |

Both `check_*` scripts accept a WAV as well as an MP4.

## SoundFont presets

`tools/probe_sf2_presets.py FILE.sf2 [FILE.sf3 ...]` lists every bank and
preset in a SoundFont, which is how the Stradella rows and MS Basic program 21
were checked.
