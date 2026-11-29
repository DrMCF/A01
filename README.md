# A-01 Generator emulation

A software version of the 8-bit CPU synth ("Generator") and 16-step sequencer in the **Roland A-01 Controller + Generator**. It builds as a standalone app (macOS .app and Windows .exe), VST3 and AU. JUCE 8.0.4, CMake. It also works as a hardware editor for a real A-01 over USB.

The synth firmware is closed, so this is a behavioural model. It's written from the A-01 Owner's Manual and the Supplementary Manual (MIDI implementation and parameter address map), and gets tuned against a real unit with the scripts in `capture/`.

## What is modelled (measured on a real A-01, 29 Nov 2026)
Every constant in `engine/A01Engine.cpp` (namespace `m`) comes from recordings of the unit: `capture/a01_capture.py run`, analysed with `analysis/`. `a01_replay` re-renders any capture through the engine so the two can be compared (`analysis/compare.py`).
- **OSC**: band-limited rising Saw, Square, Pulse with duty = (PW+1)/128 (PW 127 = silent), white Noise (not pitch-dependent). The A-01's synth is clean: no aliasing, despite the "8-bit" name.
- **FIL**: one 2-pole state-variable filter. Type 1 = low-pass, Type 2 = band-pass (peak gain = Q), Type 3 = high-pass, Off. Cutoff 0 = closed; about 0.9 / 4.4 / 11.8 kHz at 16 / 64 / 127, and resonance pulls the top down (8 kHz at reso 127). Q 0.75 / 1.9 / ~16 at reso 0 / 64 / 127. Env Mod adds up to 47 cutoff steps; filter LFO +-22.
- **ENV**: linear attack (1 ms / 18 ms / 72 ms / 0.26 s / 8.9 s at 0 / 32 / 64 / 96 / 126), exponential decay and release (time constant 127 ms at 64, x2 per 16 steps, 126 = never), linear sustain, gate mode instant. Level x (velocity-1)/126.
- **LFO**: sine, square, falling saw, random. Rate 2 Hz at 32, 7.8 Hz at 64 (x2 per 16 steps, 0 = stopped); pitch depth +-0.99 st at 64 (x2 per 16 steps); LFO PWM 127 sweeps the full width. The mod wheel adds to LFO Mod (vibrato uses the same LFO); CC 76/77 offset rate/depth.
- **Portamento**: exponential, time constant 58 ms at 32, x2 per 16 steps. Bend +-2.
- Hardware vs emulation (mean difference): LP filter 1.2-1.8 dB, BP 1.9-3.3 dB, HP 2.9-3.2 dB (6.7 at max resonance), envelope times within a few %, LFO rate/depth within 1-4 %, sustain/velocity/PWM/wave levels within 0.2 dB.
- **SEQ**: 16 steps with Off/On/Tie, key, gate, per-step cutoff/resonance offsets, velocity; steps, shuffle, scale, Off Step, 7 step orders; host sync or internal tempo.

## Hardware editor mode (A-01 on USB)
The HARDWARE bar talks to the unit with Roland SysEx (model ID `00 00 00 1B`, device ID 10H by default):
- **Port**: pick the A-01's USB MIDI port. The plugin then reads the tone the unit is playing.
- **Send edits**: every tone edit is written to the unit's Temporary Tone (`00 20 00 xx`) as a one-byte DT1, sent every 10 ms from the UI thread.
- **Get tone / Send tone**: RQ1 / DT1 of the whole 28H-byte temporary tone. The unit's tone name and any unmapped bytes are kept. Save on the unit by long-pressing a tone button.
- **Play notes**: forwards notes, bend and CCs, and lets the plugin's pattern play the unit. Step cutoff/resonance go out as relative CC 74/71, the same way the unit's own sequencer sends them.
- **Send clock**: MIDI clock + Start/Stop from the DAW (set the unit's SYSTEM MIDI Clock to Auto).
- **The tone byte map (`kToneMap` in `plugin/src/Params.h`) is a guess until `a01_sysex.py learn-tone` has been run on the unit.**

## Measuring the unit (`capture/`)
```
pip3 install mido python-rtmidi sounddevice soundfile numpy
python3 a01_sysex.py list            # find the A-01 port
python3 a01_sysex.py dump-tone       # proves the link + device ID
python3 a01_sysex.py verify-tone     # automatic: which offsets the unit accepts
python3 a01_sysex.py learn-tone      # guided: maps each control to its byte, prints kToneMap
python3 a01_sysex.py bulk            # records SYSTEM > Bulk Dump: every block address/size
python3 a01_sysex.py learn-pattern   # guided: maps the pattern bytes
python3 a01_capture.py level        # PHONES (stereo) -> Scarlett inputs 5+6
python3 a01_capture.py run          # 32 audio tests -> captures/
```

## Estimates to check against the unit
These are the constants at the top of `engine/A01Engine.cpp`:
- engine/DAC clock (31.25 kHz)
- envelope, portamento and LFO time ranges; LFO depths; vibrato
- cutoff range and curve, resonance, filter types 1-3, envelope mod range
- PW range, saw direction, whether noise is pitch-clocked
- velocity response (the Vel Sens knob), output level
- sequencer shuffle range; whether step cutoff/resonance are offsets

## Build
```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release          # fetches JUCE 8.0.4
cmake --build build --target A01_Standalone A01_VST3         # + A01_AU on macOS
```
`.github/workflows/build.yml` builds macOS (universal, ad-hoc signed) and Windows on every push, like the Der OTO and Atmegatron repos.

Tools: `a01_render out.wav [scale|waves|filter|types|env|lfo|porta|seq|order]` renders the engine without JUCE. `A01HostTest` (Linux) runs the plugin headlessly and self-checks the SysEx encoding. Set `PROGRAM=n`, `SEQ=1` or `SNAP=ui.png` to choose a preset, run the sequencer or save a screenshot.

## Before release
- "Roland" and "A-01" are Roland's names: get permission or rename the product. The factory presets here are original patches, not Roland's tones.
- JUCE needs a GPL/AGPL source release or a commercial licence.
- The panel graphics are placeholders.
