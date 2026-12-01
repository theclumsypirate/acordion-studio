# Session snapshots

These are the one-off scripts written while arranging `acordion_test`, kept so
the analysis is not lost. They are snapshots: each one has the input and output
paths of that session (`/tmp/...`) hard-coded, so edit the paths before running
one.

The maintained, argument-driven versions of the same ideas live one level up:

| Snapshot | Maintained tool |
| --- | --- |
| `preview_midi_header.py` | `../analyze_midi.py` |
| `arrange_chords.py`, `arrange_chords_v2.py` | `../arrange_chords_dp.py`, `../arrange_chords_dp_v2.py` |
| `check_envelope.py`, `envelope_preview.py` | `../check_render_audio.py` |
| `vote_chords_preview.py` | `../vote_chords_per_bar.py` |
| `build_song_from_votes.py` | `../vote_chords_per_bar.py` + `../build_left_hand_song.py` |
| `make_segments_preview.py`, `make_three_segments.py` | `../make_segments.py` |
| `probe_sf2_header.py` | `../../probe_sf2_presets.py` |
| `bass_onset_check.py`, `bass_pitch_check.py`, `verify_left_hand.py`, `verify_segment.py` | `../check_bass_notes.py` |
