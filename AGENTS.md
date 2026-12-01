NEVER TRY TO CAPTURE GUI
NEVER RUN xvfb-run -a

# PROCESS HYGIENE (CRITICAL)
NEVER RUN ANYTHING until every old process from a previous render/build is killed first.
Before every command that can spawn a renderer, viewer or heavy tool (f3d, blender,
python3 tools/render_pressed.py, acordeon-capture, acordeon-qt, ffmpeg, gwenview),
you MUST kill ALL stale instances of those processes, e.g.:

  pkill -9 -f '/usr/bin/f3d|/home/dani/test_123/acordeon-qt/bin/f3d|blender|render_pressed.py|acordeon-capture|acordeon-qt' || true

Then verify nothing is left running:

  ps -eo pid,args | grep -E 'f3d|blender|render_pressed|acordeon' | grep -v grep

Only if that output is empty may you start the new command.
After each render, kill the F3D process again so it does not linger and eat RAM/CPU.
Never leave an f3d, blender or render_pressed.py process running in the background.
If a command is interrupted or times out, kill its child processes immediately
before doing anything else.

# FILE EDITING (CRITICAL)
NEVER REWRITE ANY FILE. NEVER overwrite/replace the full content of a file with the write tool.
ALWAYS use targeted edits only (edit tool). Edit the existing file in place, line by line,
until there are no bugs. Rewriting files is strictly forbidden.
