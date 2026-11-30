# Starsky Octet

A software version of the 8-bit CPU synth ("Generator") and 16-step sequencer in the **Roland A-01 Controller + Generator**. It builds as a standalone app (macOS .app and Windows .exe), VST3 and AU. JUCE 8.0.4, CMake. It also works as a hardware editor for a real A-01 over USB.

The synth firmware is closed, so this is a behavioural model. It's written from the A-01 Owner's Manual and the Supplementary Manual (MIDI implementation and parameter address map), and gets tuned against a real unit with the scripts in `capture/`.

## What is modelled (measured on a real A-01, 67-test full suite, 29 Nov 2026)
Every constant in `engine/A01Engine.cpp` (namespace `m`) comes from recordings of the unit: `capture/a01_capture.py run --suite full` (`FullCapture.command`), analysed with `analysis/`. `a01_replay` re-renders any capture through the engine so the two can be compared.
- **OSC**: band-limited rising Saw, Square, Pulse with duty = (PW+1)/128; PW 127 is a closed pulse (no tone). The pulse keeps 0.77 of its DC offset, so note-ons on narrow pulses thump and LFO PWM pumps the low end, as on the unit; LFO PWM can close the pulse at both ends. Noise is white noise tilted by a 1-pole high-pass at 6.25 kHz and a 1-pole low-pass at 12 kHz. No aliasing on the unit despite the "8-bit" name. Output coupling: three 1-pole high-passes at 2, 4 and 2 Hz.
- **FIL** (re-measured 30 Nov at every cutoff value, LP x17 / BP x9 / HP x9 resonance values, `FilterTest.command`): one **Chamberlin state-variable filter at 48 kHz** feeds all three types, as on the unit. Coefficient F = (cutoff + 0.5 x (1 - reso/127)) / 127 - so cutoff 127 is about 7.9 kHz and the extra brightness above that comes from the filter running at 48 kHz. Damping (1/Q) from a 17-point table (Q 1.0 at 0 to ~4 at 120, self-oscillating at 127, where it locks onto a harmonic of the note just as the unit does). BP peak gain = Q. The LP output carries a little of the high-pass, inverted (0.04 at low cutoffs to ~0.01 at the top), which gives the unit's smooth slope into a high-frequency floor ~30 dB down at low cutoffs; at resonance 80+ the HP output carries a little low-pass. Cutoff 0 and 1 are silent (LP, BP, HP at resonance 0); HP with resonance passes the input flat at -6..-13 dB there. The fizz heard at cutoff 0 on the unit is output hiss, not the note. At 88.2/96/192 kHz the filter runs at the rate nearest 48 kHz, so it sounds the same at any host rate. Env Mod and Filter LFO depths = value / 4 steps (127 -> 31). vs the unit, by band power over all 4,480 settings: 1.65 dB (old filter 2.30); LP cutoffs 2-8 unbiased (old filter 4-5 dB too dark).
- **ENV**: linear attack, exponential decay and release, from tables measured every 8 steps (attack to 90%: 6 ms at 32, 50 ms at 64, 0.23 s at 96, 8.8 s at 126; decay/release to -20 dB: 0.28 s at 64, 1.1 s at 96, 8 s at 120, 126 = never). The envelope cuts to silence below about -42 dB. Gate mode is 2 dB above full sustain. Level x (velocity-1)/126.
- **LFO**: sine, square, falling saw, random; free-running (not reset by notes). Rate and depth tables every 8 steps. The mod wheel adds to LFO Mod.
- **CCs** (measured 30 Nov): 74 cutoff and 71 resonance share one register with the step values: 64 = the tone's value, above 64 moves that fraction of the way up to 127, below 64 that fraction of the way down to 0 (CC 74 = 0 silences). 72 release, 73 attack, 75 decay, 76 LFO rate, 77 LFO depth set the value absolutely until that parameter is edited or CC 121. CC 5 = portamento time.
- **Keyboard**: last-note priority; going back to a held note retriggers the envelope; portamento glides between detached notes too (from the last pitch). Portamento from a table measured every 8 steps (exponential glide). Hold pedal, bend +-2. No keyboard tracking, no velocity on the filter.
- **Hardware vs emulation (full suite)**: envelopes, portamento, sustain, velocity, PW, waves, octave, porta, legato, priority, hold, CCs within 0.1-1 dB / a few %; filter grids 0.8-1.7 dB (3-6 dB at resonance 127, where the filter self-oscillates); noise within 1 dB per octave; the unit's own 16 tones within 0.9 dB per band and 0.5 dB in level. The unit is ~9 cents sharp; the emulation is at concert pitch (Master Tune).
- Left out on purpose: at cutoff 0 the unit outputs a DC thump with no tone; the emulation is silent there.
- **SEQ**: 16 steps with Off/On/Tie, key, gate, per-step cutoff/resonance, velocity; steps, shuffle, scale, Off Step, 7 step orders; host sync or internal tempo. Measured on the unit's own sequencer: a **Tie** (Gate 101%) makes the next step a continuation of the tied note - its pitch is ignored, no retrigger, and its gate (or its own tie) ends the note; a rest after a tie ends it as the rest starts. Step cutoff/resonance use the CC 74/71 curve; a step with no value ("--", FF on the unit) keeps the previous step's value, an explicit 0 (64 on the unit) returns to the tone's value.
- **Rate** (SYSTEM/OUTPUT, plugin only - not on the unit): sample-rate reducer, sample-and-hold on the output, Off down to 250 Hz (log knob).

## Hardware editor mode (A-01 on USB)
The HARDWARE bar talks to the unit with Roland SysEx (model ID `00 00 00 1B`, device ID 10H by default):
- **Port**: pick the A-01's USB MIDI port. The plugin then reads the tone the unit is playing.
- **Send edits**: every tone edit is written to the unit's Temporary Tone (`00 20 00 xx`) as a one-byte DT1, sent every 10 ms from the UI thread.
- **Send tone / Send pattern**: DT1 of the whole temporary tone or pattern. Save on the unit by long-pressing a tone button.
- **Play notes**: forwards notes, bend and CCs, and lets the plugin's pattern play the unit. Step cutoff/resonance go out as relative CC 74/71, the same way the unit's own sequencer sends them.
- **Send clock**: MIDI clock + Start/Stop from the DAW (set the unit's SYSTEM MIDI Clock to Auto).
- **Unit tones / Unit patterns**: read from the unit's Bulk Dump (MENU > Bulk Dump, the unit never answers RQ1), kept in a library that persists between sessions; load any one, or send it back.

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
python3 a01_capture.py run                # basic audio tests -> captures/
python3 a01_capture.py run --suite full   # 67-test measurement suite (~50 min)
```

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
- The production Starsky brushed-metal panel is described in STYLING-0.3.0.md.
