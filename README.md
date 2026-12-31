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

## Offline test bench

From the project root, use Python 3.9 or newer and the same Mac compiler tools. Each invocation creates a new output directory. Use a fresh name for each run.

```sh
sh bench.sh fixtures/ramp.json private/ramp
sh bench.sh fixtures/ramp.json private/playback --wav private/ramp/capture.wav
sh bench.sh fixtures/steady.json private/left --source left
```

The terminal displays tick, frame and MIDI byte, then per-channel absolute peak in 24-bit counts and normalized RMS. Inspect capture.wav and monitor.json for stereo PCM24, timing, fault markers, LCD hashes, button bits and RGB values. The default source is two distinct diagnostic impulse trains. Choose left or right for isolation. Keep these full-scale test signals away from speakers. Playback consumes a matching stereo PCM16/24 WAV offline for exactly the fixture length, rejecting short input and ignoring surplus frames. No audio device, resampling or MIDI connection is involved.

### Fixture v1

Start from either JSON example. The rate pair is numerator and denominator. The WAV header rounds to the nearest integer Hz while scheduling uses the exact fraction. Blocks repeat, including empty calls. The stop event's frame is included. The runner accepts up to two million frames in memory.

Controls are [tick, order, kind, logical ID, value]. For ties, Start and Stop use order 0 and clock uses 100000. Keys must be unique. Kinds are button, encoder, adc and midi. Input state starts at zero. The offline clock emits at 24 pulses per quarter with pulse periods interpolated between endpoint tempos. Pulse indices start at zero. Jitter is a seeded offset in ticks on interior pulses only. Drop omits specific indices. Disconnect suppresses pulses from the first index up to but excluding the second. Fault markers stay separate from received MIDI bytes.

Update expected frames, clock count, final clock frame and synthetic stereo peaks when changing the scenario. The instrumented passthrough checks sample identity and event positions on each run. The benchmark models input faults only. Clock following and recovery behavior belong to later phases.

## Internal metronome

The panel previews a 4/4 clock visually. It starts stopped and muted at 120 BPM. Short footswitch releases perform these actions. Holds and chords remain reserved for the control monitor.

| Switch | Action |
| --- | --- |
| A | Start on beat one or stop |
| B | Tap twice to set tempo from the last interval |
| C | Toggle the click independently of beat phase |
| D | Make the current sample beat one while running |

Knob 1 adjusts 30–300 BPM. Drag vertically for whole BPM or Shift-drag or scroll for tenths. Knobs 2 and 3 set downbeat accent and click level from 0–127. Master remains independent. Press C to unmute and choose **4 BARS WAV** for a fresh mono PCM24 export at 44100 Hz with the current settings. The panel does not send sound to a device. A preview stall over ten seconds resets the clock to stopped, muted defaults.

For independent instrument and click files run

```sh
sh bench.sh fixtures/click.json private/click-run
```

The default capture.wav contains the bench's full-scale synthetic test impulses. **Audition click.wav only.** Use --wav with a matching stereo instrument file to substitute your own input. The click is generated separately from the stereo passthrough. monitor.json includes [frame, beat] markers even while muted. With internal_click enabled, set clock to null. The fixture explicitly unmutes and starts on the first frame, then stops before the next bar at four seconds. Input IDs 12–15 are A–D. Encoder 1 deltas are tenths of a BPM. Scheduling uses exact rational sample rates and centi-BPM. A four-bar panel export starts from beat one independently of the current position.

## External clock bench

Phase 2B runs in the offline command-line bench. The AppKit preview remains on the internal clock. No device is opened. Run each scenario with a fresh output directory.

```sh
sh bench.sh fixtures/external.json private/clock-100
sh bench.sh fixtures/external-manual.json private/clock-manual
sh bench.sh fixtures/external-loss.json private/clock-loss
```

Each scenario writes a mono click.wav and monitor.json. The report contains direct and forwarded [tick, order, byte] records, beat positions, a simulated downstream receiver, local states, estimated centi-BPM, fault markers and queue counters. Input order numbers are shifted by one to reserve a slot for link changes. See the columns field for event row order. The final poll includes the end frame. The virtual limit is 12 million frames.

Use the external settings object to select timeout_ticks and opt into virtual thru (default off). Set clock_only to suppress generated Start and Stop or set clock to null to supply every MIDI byte as a control. Set echoes to an array of [tick, order, byte] records for tagged return traffic. An optional stall_until tick delays output service. Timing is simulated in two passes, with forwarding independent of display and audio blocks.

- Start resets position. Continue preserves it. Both arm the next received F8. Stop disarms while forwarding continues. The first running pulse and every 24th thereafter mark a beat in 4/4.
- A silences locally. B and tempo changes cannot override the source. C toggles click mute. D aligns the next pulse to beat one for clock-only input or explicit loss recovery. All actions use short releases. The click boots muted.
- A gap at least as long as the configured timeout during armed or running state, or a disconnect, enters LOST. Reconnection and incoming clocks alone cannot restart the click. Resume explicitly with Start, Continue or permitted D alignment.
- No missing pulses are generated. The beat grid follows actual received clocks. The smoothed tempo is diagnostic only. The relay rejects tagged echoes and repeated F8 at an identical tick. Untagged late echoes cannot reliably be distinguished from new pulses.
- The 64-byte virtual FIFO aborts on overflow, counts pending and later drops and requires a new run. Raw SysEx is inert fixture data. Do not route the test stream to hardware.

Run sh test.sh for the previous regression suites and the new sync checks. Zero simulated delay means the scheduled timestamps match. The bench does not measure physical timing.
