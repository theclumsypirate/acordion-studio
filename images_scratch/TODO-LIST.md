# acordeon-cli-fast - TODO List

## License
- Update license to CC BY NC for the SF2 file
- Add attribution: "Accordion model by Blend Swap user, CC BY 3.0" at https://blendswap.com/blend/17099
- LICENSE file for SF2 soundfont with CC BY NC

## Code Structure
- Rename all "acordeon" to "acordion" (Romanian spelling) throughout codebase
- Remove GLB from GUI - use only PNG base image (accordion_front.png)
- Remove F3D/GLB code paths from main.cpp/mainwindow.cpp
- Consolidate duplicate scalePoly/highlightPoly/highlightBass definitions

## Audio Integration
- Integrate fluidsynth binary with stradella_extended.sf2
- Add SF2 license (CC BY NC) alongside the file (no embedded)
- Ensure no piano fallback - `if (!fluidOk) return 1;` kills on failure
- bassTokenToSf2Key() maps to correct SF2 Program 0 keys

## GUI Improvements
- Full English language throughout GUI
- Remove Romanian locale if present
- Add BPM control in GUI
- User-friendly MP4 save location dialog
- Add "accordion-closed.glb" to repo but don't use in GUI/CLI
- Fix bass button highlighting to match correct chord types (Maj/min/7/dim)

## MIDI/Bass Mapping
- Fix bassTokenToSf2Key() to map C→MIDI 38, G→MIDI 37 using SF2 README layout
- bassRootToSf2Key() with correct SF2 key mapping
- Circle of fifths matching both image layout and SF2 binary structure

## Documentation
- Write README.md with:
  - Code block showing song format
  - Schema for writing bass/melody
  - BPM input in GUI
  - Usage examples
- Reference: https://github.com/theclumsypirate/acordion-studio

## Build System
- CMakeLists.txt: Add ../../src/audio.cpp as source
- Link portaudio
- Qt include paths
- Add ASSET_DIR definition

## Testing
- Verify 44 frames per run (stale-frame bug fixed)
- Verify fluidsynth SF2 audio ok=1
- Verify bass mapping correctness
- Verify MP4 generates with full audio duration
