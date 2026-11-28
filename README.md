# A-01 Generator emulation

A software version of the 8-bit CPU synth ("Generator") and 16-step sequencer in the **Roland A-01 Controller + Generator**. It builds as a standalone app (macOS .app and Windows .exe), VST3 and AU. JUCE 8.0.4, CMake. It also works as a hardware editor for a real A-01 over USB.

The synth firmware is closed, so this is a behavioural model. It's written from the A-01 Owner's Manual and the Supplementary Manual (MIDI implementation and parameter address map), and gets tuned against a real unit with the scripts in `capture/`.

## What is modelled
- **OSC**: Saw, Square, PWM, Noise (8-bit, naive, aliasing on purpose). PW, Portamento on/off, Portamento Time, Octave -3 to +3.
- **FIL**: Type 1 / Type 2 / Type 3 / Off, Cutoff, Resonance, Envelope Mod, LFO Mod. The filter is digital, with coarse coefficients and an 8-bit output. Type 1 = 2-pole, Type 2 = 4-pole, Type 3 = 2-pole with a saturating band state. Which type is which is **a guess until measured**.
- **ENV**: Envelope or Gate. Attack/Decay/Sustain/Release with an 8-bit envelope value. The envelope drives both the VCA and the filter.
- **LFO**: Sine, Square, Saw, Random. LFO Mod (pitch), Rate, LFO PWM.
- **VCA → 8-bit DAC** at the engine clock (31.25 kHz, voiced), box-filtered zero-order hold, output RC and DC block.
- **MIDI** as on the unit: note on/off, velocity, pitch bend, CC 1 (vibrato), CC 5 (portamento time), CC 64 (hold), CC 71-77 **relative** (64 = the tone's value: resonance, release, attack, cutoff, decay, vibrato rate, vibrato depth), CC 120/121/123.
- **SEQ**: 16 steps with Off/On/Tie switch, key, gate (10-90 %), per-step cutoff and resonance offsets, and velocity. Steps 1-16, shuffle, scale ([32] [16] [16T] [8T]), Off Step (Rest/Skip), and the 7 step orders (Normal, Even/Odd, Odd only, Even only, Odd > Even, Even > Odd, Random). Host sync or internal tempo (40-240).
- A display shows the 8-bit output waveform, like the unit's LCD.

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
