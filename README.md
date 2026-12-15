# FractalShift

BPM-synced pitch-cascade effect (VST3 / AU) by Fractaluc.
On every grid line a slice of the input is captured and replayed as a chain of
chunks, each one pitched further than the one before.

Own code and design, inspired by the idea of ShifterMate (Psykovsky). No code was copied.
Step mode uses Signalsmith Stretch and Signalsmith Linear (MIT, see ThirdParty/).

## Controls
- **Grid** 1/32 to 1/1 (straight, triplet, dotted): slice length and restart raster
- **Mode** Tape (resampling, up = shorter) / Clean (granular, every chunk one grid long) /
  **Step** (every detected snippet one step higher) / **Roll** (kick rolls that speed up and rise)
- **Pitch** step per chunk, -12..+12 (scale degrees with Scale Lock), **Fine** in cents
- **Chunks** 1-128, **Fade Out** 0.1-50 ms per chunk
- **Scale Lock**, **Range** (±12/24/36) with Bounce or Wrap
- **Decay** dB per chunk, **Filter Drift** (darker or thinner per chunk), **Ping-Pong**
- **Trigger** Always / Hold (HOLD pad or MIDI note) / Chance
- **Mix**, **Output**, presets (factory + user), Undo/Redo, A/B

Operation everywhere: drag, Shift = fine, double-click or Cmd/Ctrl-click = default,
right-click = menu, mouse wheel on every knob and menu.

## Build
```
cmake -B build -DJUCE_DIR=/path/to/JUCE-8.0.4 -DFS_BUILD_TESTS=ON
cmake --build build --config Release --target FractalShift_All FractalShiftTests
```
GitHub Actions builds Windows and macOS (universal), runs the offline tests and
pluginval, and publishes the zips to the release `download`.
