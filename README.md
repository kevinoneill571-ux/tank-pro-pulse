# Pulse Lab

An independent, offline macOS control simulator for the M-VAVE TANK PRO. The portable C core replays timestamped events and renders a 320 × 240 diagnostic display. The AppKit panel shows button gestures, encoder values and LEDs.

## Build and test

Use macOS with Apple Clang and the macOS SDK. From the repository root run

```sh
sh test.sh
sh build-panel.sh
open "Pulse Lab.app"
```

Close the app before rebuilding. Tests cover timing, tick wrap, block boundaries, deterministic panel replay and offscreen drawing.

## Try the controls

- Drag knobs vertically or scroll. Press the center of PARA or use Space.
- Use H and S for HOME and SAVE, 1 through 0 for the ten modules, and A through D for the footswitches.
- Hold a key for 600 ms or press two keys together. HOME + SAVE and A + D are reserved and display a message only.

The layout and timing are simulator choices. The app has no live audio, MIDI or pedal connection. No firmware is included or required.
