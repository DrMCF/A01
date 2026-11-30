#!/usr/bin/env python3
"""Record a Roland A-01's synth for tuning the emulation. Tone settings are sent as SysEx (byte map in
a01_sysex.py, confirmed on the unit 29 Nov), notes over the same USB MIDI port, audio recorded from the PHONES jack.

Setup
  pip3 install mido python-rtmidi sounddevice soundfile numpy
  A-01 USB -> Mac (MIDI). A-01 PHONES (stereo) -> Scarlett inputs 5 + 6 (the default; change with --in 5,6). A-01 volume at ~3 o'clock,
  Scarlett gain so the loudest test peaks around -6 dBFS (run `level` first).
  A-01 in SYNTH mode, SYSTEM Synth Ctrl Src = ALL (or MIDI ch 1).

  python3 a01_capture.py list                         # audio devices + MIDI ports + tests
  python3 a01_capture.py level
  python3 a01_capture.py run [--tests 'filter_*']

Writes captures/<test>.wav (stereo float32, 48 kHz: input 5 = L, 6 = R) + captures/<test>.json (tone and the events sent).
The temporary tone is overwritten during the run. The A-01 can't be asked for its tone, so at the end it is set to
user tone 1 from the last bulk dump (reselect your tone on the unit afterwards).
"""
import argparse, fnmatch, json, os, sys, time, threading
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import a01_sysex as sx  # noqa: E402

SR = 48000
BASE = {'wave': 0, 'pw': 64, 'lfoPitch': 0, 'filterType': 3, 'cutoff': 127, 'reso': 0, 'filterLfo': 0, 'envMod': 0,
        'attack': 0, 'decay': 64, 'sustain': 127, 'release': 0, 'envMode': 0, 'lfoWave': 0, 'lfoRate': 64, 'lfoPwm': 0,
        'portaSw': 0, 'portaTime': 1, 'octave': 0}


def N(t, note, dur, vel=100):
    return [(t, [0x90, note, vel]), (t + dur, [0x80, note, 0])]


def tests():
    T = {}
    # pitch / tuning / engine sample rate (aliasing of a high saw)
    T['pitch_saw'] = [({}, sum((N(0.1 + i * 1.1, n, 1.0) for i, n in enumerate([24, 36, 48, 60, 72, 84, 96])), []))]
    for w, name in enumerate(['saw', 'square', 'pwm', 'noise']):
        T[f'wave_{name}'] = [({'wave': w}, N(0.1, 48, 1.5) + N(1.8, 72, 1.0))]
    T['pwm_width'] = [({'wave': 2, 'pw': pw}, N(0.1, 48, 0.8)) for pw in (0, 32, 64, 96, 127)]
    T['noise_pitch'] = [({'wave': 3}, sum((N(0.1 + i * 0.9, n, 0.8) for i, n in enumerate([24, 48, 72, 96])), []))]
    # filters: static cutoff ladder per type, without and with resonance
    for ft in range(3):
        for r in (0, 64, 127):
            T[f'filter_t{ft + 1}_r{r}'] = [({'filterType': ft, 'cutoff': c, 'reso': r}, N(0.05, 36, 0.6)) for c in range(0, 128, 16)] + \
                                          [({'filterType': ft, 'cutoff': 127, 'reso': r}, N(0.05, 36, 0.6))]
    T['filter_envmod'] = [({'filterType': 0, 'cutoff': 0, 'envMod': e, 'decay': 70, 'sustain': 0}, N(0.05, 36, 1.5)) for e in (0, 32, 64, 96, 127)]
    T['filter_lfo'] = [({'filterType': 0, 'cutoff': 64, 'filterLfo': d, 'lfoRate': 40}, N(0.05, 36, 3.0)) for d in (32, 127)]
    # envelope times
    T['env_attack'] = [({'attack': v, 'decay': 0, 'sustain': 127}, N(0.05, 48, 9.0 if v > 100 else 3.0)) for v in (0, 32, 64, 96, 126)]
    T['env_decay'] = [({'decay': v, 'sustain': 0}, N(0.05, 48, 12.0 if v > 100 else 3.0)) for v in (0, 32, 64, 96, 126)]
    T['env_release'] = [({'release': v}, N(0.05, 48, 0.5)) for v in (0, 32, 64, 96, 126)]
    T['env_sustain'] = [({'decay': 20, 'sustain': v}, N(0.05, 48, 1.0)) for v in (0, 32, 64, 96, 127)]
    T['env_gate'] = [({'envMode': 1, 'attack': 100, 'release': 100}, N(0.05, 48, 0.6))]
    # LFO
    T['lfo_rate'] = [({'lfoPitch': 64, 'lfoRate': v}, N(0.05, 60, 5.0 if v < 40 else 2.5)) for v in (0, 32, 64, 96, 127)]
    T['lfo_depth'] = [({'lfoPitch': v, 'lfoRate': 50}, N(0.05, 60, 2.0)) for v in (16, 32, 64, 96, 127)]
    T['lfo_waves'] = [({'lfoPitch': 64, 'lfoRate': 40, 'lfoWave': w}, N(0.05, 60, 3.0)) for w in range(4)]
    T['lfo_pwm'] = [({'wave': 2, 'pw': 64, 'lfoPwm': v, 'lfoRate': 40}, N(0.05, 48, 2.5)) for v in (32, 127)]
    # portamento, octave, velocity
    T['porta'] = [({'portaSw': 1, 'portaTime': v}, [(0.05, [0x90, 36, 100]), (0.8, [0x90, 60, 100]), (0.81, [0x80, 36, 0]), (2.8, [0x80, 60, 0])])
                  for v in (1, 32, 64, 96, 126)]
    T['octave'] = [({'octave': o}, N(0.05, 48, 0.6)) for o in range(-3, 4)]
    T['velocity'] = [({}, N(0.05, 48, 0.5, v)) for v in (1, 32, 64, 100, 127)]
    T['bend'] = [({}, [(0.05, [0x90, 60, 100]), (0.6, [0xE0, 0x7F, 0x7F]), (1.2, [0xE0, 0x00, 0x00]), (1.8, [0xE0, 0x00, 0x40]), (2.3, [0x80, 60, 0])])]
    # filter envelope at several cutoffs: decaying env (sustain 0) and steady env = 1 (sustain 127, decay 0)
    T['envgrid'] = [({'filterType': 0, 'cutoff': c, 'envMod': e, 'attack': 0, 'decay': 90, 'sustain': 0}, N(0.05, 36, 2.0))
                    for c in (16, 48, 80) for e in (0, 64, 127)]
    T['envgrid_s'] = [({'filterType': 0, 'cutoff': c, 'envMod': e, 'attack': 0, 'decay': 0, 'sustain': 127}, N(0.05, 36, 1.2))
                      for c in (0, 16, 48, 80) for e in (32, 64, 127)]
    # the unit's own 16 tones (from the last bulk dump), one C3 note each
    try:
        T['tones'] = [({'_raw': t}, N(0.05, 48, 1.5)) for t in sx.bulk_user_tones()]
    except SystemExit:
        pass
    T['modwheel'] = [({}, [(0.05, [0x90, 60, 100]), (0.6, [0xB0, 1, 127]), (3.0, [0xB0, 1, 0]), (3.3, [0x80, 60, 0])])]
    return T


def tests_full():
    """Dense measurement suite (~50 min). Every part: (settings, events[, tail seconds])."""
    T = {}
    def P(settings, events, tail=0.25):
        st = dict(settings); st['_tail'] = tail; return (st, events)
    def CC(t, n, v): return (t, [0xB0, n, v])
    # --- oscillator
    T['F_tuning'] = [P({'wave': 0}, N(0.05, n, 0.5)) for n in range(12, 109, 12)]
    T['F_pw'] = [P({'wave': 2, 'pw': v}, N(0.05, 48, 0.5)) for v in list(range(0, 128, 8)) + [127]]
    T['F_waves'] = [P({'wave': w}, N(0.05, n, 0.6)) for w in range(4) for n in (36, 60, 84)]
    T['F_octave'] = [P({'octave': o}, N(0.05, 48, 0.5)) for o in range(-3, 4)]
    # --- filter: every type x resonance x cutoff (saw C2)
    cuts = [0, 2, 4, 6, 8, 12, 16, 20, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120, 127]
    for ft in range(3):
        for r in (0, 16, 32, 48, 64, 80, 96, 112, 127):
            T[f'F_filt_t{ft + 1}_r{r}'] = [P({'filterType': ft, 'cutoff': c, 'reso': r}, N(0.05, 36, 0.45), 0.1) for c in cuts]
    # --- keyboard tracking / velocity on the filter
    T['F_keytrack'] = [P({'filterType': 0, 'cutoff': c, 'reso': 64}, N(0.05, n, 0.5)) for c in (32, 64) for n in (24, 36, 48, 60, 72, 84)]
    T['F_velfilt'] = [P({'filterType': 0, 'cutoff': 32, 'envMod': e}, N(0.05, 36, 0.5, v)) for e in (0, 96) for v in (16, 64, 127)]
    # --- env mod: steady env = 1 (sustain 127, decay 0) on a cutoff x envMod grid; plus sustain level; plus decaying
    T['F_envmod_grid'] = [P({'filterType': 0, 'cutoff': c, 'envMod': e, 'decay': 0, 'sustain': 127}, N(0.05, 36, 0.6))
                          for c in (0, 8, 16, 32, 48, 64, 80, 96, 112) for e in (0, 16, 32, 48, 64, 80, 96, 112, 127)]
    T['F_envmod_sus'] = [P({'filterType': 0, 'cutoff': 16, 'envMod': 127, 'decay': 0, 'sustain': sv}, N(0.05, 36, 0.6)) for sv in (0, 16, 32, 64, 96, 127)]
    T['F_envmod_decay'] = [P({'filterType': 0, 'cutoff': c, 'envMod': e, 'decay': 90, 'sustain': 0}, N(0.05, 36, 2.0), 0.3)
                           for c in (16, 64) for e in (64, 127)]
    T['F_envmod_types'] = [P({'filterType': ft, 'cutoff': 32, 'envMod': e, 'decay': 0, 'sustain': 127}, N(0.05, 36, 0.6)) for ft in (1, 2) for e in (0, 64, 127)]
    T['F_envmod_gate'] = [P({'filterType': 0, 'cutoff': 16, 'envMod': 127, 'decay': 90, 'sustain': 0, 'envMode': 1}, N(0.05, 36, 2.0), 0.3)]
    T['F_envmod_attack'] = [P({'filterType': 0, 'cutoff': 16, 'envMod': 127, 'attack': 96, 'decay': 0, 'sustain': 127}, N(0.05, 36, 1.5))]
    # --- filter LFO: square LFO gives two steady states -> exact +- offset
    T['F_filtlfo'] = [P({'filterType': 0, 'cutoff': c, 'filterLfo': d, 'lfoWave': 1, 'lfoRate': 24}, N(0.05, 36, 3.0))
                      for c in (32, 64, 96) for d in (16, 32, 64, 96, 127)]
    # --- envelope grids (note lengths from the current model, generous)
    def att_s(v): return [0.001, 0.018, 0.072, 0.255, 8.9][min(4, v // 32)] * (4 if v > 100 else 1)
    T['F_attack'] = [P({'attack': v, 'decay': 0, 'sustain': 127}, N(0.05, 48, min(10.0, 0.4 + 1.3 * att_s(v) + (8 if v >= 112 else 0))))
                     for v in list(range(0, 127, 8)) + [126]]
    def tau(v): return 0.008 * 2 ** (v / 16)
    T['F_decay'] = [P({'decay': v, 'sustain': 0}, N(0.05, 48, min(12.0, 0.3 + 7 * tau(v))), 0.2) for v in list(range(0, 127, 8)) + [126]]
    T['F_release'] = [P({'release': v}, N(0.05, 48, 0.4), min(12.0, 0.3 + 7 * tau(v))) for v in list(range(0, 127, 8)) + [126]]
    T['F_sustain'] = [P({'decay': 16, 'sustain': v}, N(0.05, 48, 0.8)) for v in list(range(0, 128, 8)) + [127]]
    T['F_gate'] = [P({'envMode': 1, 'attack': 64, 'release': 64, 'sustain': sv}, N(0.05, 48, 0.6), 0.5) for sv in (0, 127)]
    # --- LFO
    def lfo_hz(v): return 0.12 * 2 ** (v / 16)
    T['F_lforate'] = [P({'lfoPitch': 64, 'lfoRate': v}, N(0.05, 60, max(2.0, min(10.0, 4.0 / max(lfo_hz(v), 0.05))))) for v in range(0, 128, 8)] + \
                     [P({'lfoPitch': 64, 'lfoRate': 127}, N(0.05, 60, 2.0))]
    T['F_lfodepth'] = [P({'lfoPitch': v, 'lfoRate': 40}, N(0.05, 60, 2.0)) for v in list(range(0, 128, 8)) + [127]]
    T['F_lfowaves'] = [P({'lfoPitch': 64, 'lfoRate': r, 'lfoWave': w}, N(0.05, 60, 3.0)) for r in (24, 48) for w in range(4)]
    T['F_lfopwm'] = [P({'wave': 2, 'pw': p, 'lfoPwm': d, 'lfoRate': 24, 'lfoWave': 1}, N(0.05, 48, 3.0)) for p in (32, 64) for d in (16, 32, 64, 127)]
    T['F_lforetrig'] = [P({'lfoPitch': 64, 'lfoRate': 16, 'lfoWave': 2}, N(0.05, 60, 0.6) + N(1.0, 60, 0.6) + N(1.95, 60, 0.6))]
    # --- portamento: up and down, and with/without legato
    T['F_porta'] = [P({'portaSw': 1, 'portaTime': v}, [(0.05, [0x90, 36, 100]), (1.2, [0x90, 60, 100]), (1.21, [0x80, 36, 0]),
                                                       (4.2, [0x90, 36, 100]), (4.21, [0x80, 60, 0]), (7.2, [0x80, 36, 0])])
                    for v in [1] + list(range(8, 127, 8)) + [126]]
    T['F_porta_nonlegato'] = [P({'portaSw': 1, 'portaTime': 64}, N(0.05, 36, 0.8) + N(1.2, 60, 1.5))]
    # --- note handling: legato retrigger, priority, hold pedal, velocity on amp
    T['F_legato'] = [P({'decay': 64, 'sustain': 0}, [(0.05, [0x90, 48, 100]), (0.8, [0x90, 55, 100]), (1.6, [0x80, 55, 0]), (2.4, [0x80, 48, 0])], 0.5)]
    T['F_priority'] = [P({}, [(0.05, [0x90, 48, 100]), (0.5, [0x90, 36, 100]), (1.0, [0x90, 60, 100]), (1.5, [0x80, 60, 0]), (2.0, [0x80, 36, 0]), (2.5, [0x80, 48, 0])], 0.5)]
    T['F_hold'] = [P({'release': 32}, [CC(0.02, 64, 127), (0.05, [0x90, 48, 100]), (0.5, [0x80, 48, 0]), CC(1.5, 64, 0)], 1.0)]
    T['F_velocity'] = [P({}, N(0.05, 48, 0.4, v)) for v in (1, 8, 16, 32, 48, 64, 80, 96, 112, 127)]
    # --- relative CCs 71-77 and CC 1 / 5 (each reset with CC 121 after)
    T['F_cc74'] = [P({'filterType': 0, 'cutoff': 64}, [CC(0.02, 74, v)] + N(0.05, 36, 0.5) + [CC(0.7, 74, 64)]) for v in (0, 16, 32, 48, 64, 80, 96, 112, 127)]
    T['F_cc71'] = [P({'filterType': 0, 'cutoff': 48, 'reso': 64}, [CC(0.02, 71, v)] + N(0.05, 36, 0.5) + [CC(0.7, 71, 64)]) for v in (0, 32, 64, 96, 127)]
    T['F_cc73'] = [P({'attack': 64, 'decay': 0, 'sustain': 127}, [CC(0.02, 73, v)] + N(0.05, 48, 1.0) + [CC(1.2, 73, 64)]) for v in (0, 32, 64, 96)]
    T['F_cc75'] = [P({'decay': 64, 'sustain': 0}, [CC(0.02, 75, v)] + N(0.05, 48, 1.5) + [CC(1.7, 75, 64)]) for v in (32, 64, 96)]
    T['F_cc72'] = [P({'release': 64}, [CC(0.02, 72, v)] + N(0.05, 48, 0.4), 2.0) for v in (32, 64, 96)]
    T['F_cc72_reset'] = [P({}, [CC(0.02, 72, 64)] + N(0.05, 48, 0.2))]
    T['F_cc76_77'] = [P({'lfoPitch': 32, 'lfoRate': 48}, [CC(0.02, n, v)] + N(0.05, 60, 2.0) + [CC(2.2, n, 64)]) for n in (76, 77) for v in (32, 96)]
    T['F_cc1'] = [P({'lfoPitch': lp, 'lfoRate': 48}, [CC(0.02, 1, v)] + N(0.05, 60, 2.0) + [CC(2.2, 1, 0)]) for lp in (0, 64) for v in (32, 64, 127)]
    T['F_cc5'] = [P({'portaSw': 1, 'portaTime': 1}, [CC(0.02, 5, v), (0.05, [0x90, 36, 100]), (0.8, [0x90, 60, 100]), (0.81, [0x80, 36, 0]), (2.8, [0x80, 60, 0]), CC(2.9, 5, 1)]) for v in (32, 64)]
    # --- noise through the filter types
    T['F_noise'] = [P({'wave': 3, 'filterType': ft, 'cutoff': c, 'reso': 64}, N(0.05, 60, 0.6)) for ft in (3, 0, 1, 2) for c in (32, 64, 96)]
    # --- the unit's own 16 tones at C2, C3, C4 (full release tail)
    try:
        T['F_tones'] = [P({'_raw': t}, N(0.05, n, 1.5), 2.5) for t in sx.bulk_user_tones() for n in (36, 48, 60)]
    except SystemExit:
        pass
    return T


def tests_check():
    """Short check (~2 min): ties on the unit's own sequencer, and whether CC 71/73/74/75 are absolute or relative."""
    T = {}
    def P(settings, events, tail=0.3):
        st = dict(settings); st['_tail'] = tail; return (st, events)
    def CCp(cc, v, settings):   # reset controllers, send the CC, then play a note
        ev = [(0.0, [0xB0, 121, 0])]
        if cc is not None: ev.append((0.03, [0xB0, cc, v]))
        return P(settings, ev + N(0.15, 48, 0.8))
    lp = {'filterType': 0}
    T['K_cc74'] = [CCp(None, 0, {**lp, 'cutoff': 20}), CCp(74, 64, {**lp, 'cutoff': 20}), CCp(74, 84, {**lp, 'cutoff': 20}),
                   CCp(None, 0, {**lp, 'cutoff': 100}), CCp(74, 64, {**lp, 'cutoff': 100})]
    T['K_cc71'] = [CCp(None, 0, {**lp, 'cutoff': 40, 'reso': 0}), CCp(71, 64, {**lp, 'cutoff': 40, 'reso': 0}), CCp(71, 110, {**lp, 'cutoff': 40, 'reso': 0})]
    T['K_cc73'] = [CCp(None, 0, {'attack': 0}), CCp(73, 64, {'attack': 0}), CCp(73, 96, {'attack': 0})]
    T['K_cc75'] = [CCp(None, 0, {'decay': 0, 'sustain': 0}), CCp(75, 64, {'decay': 0, 'sustain': 0}), CCp(75, 96, {'decay': 0, 'sustain': 0})]
    # ties: the unit's own sequencer, 16ths at 120 bpm, started with MIDI Start + clock (unit: SYSTEM MIDI Clock = Auto)
    #        1   2    3   4    5    6    7   8    9   10   11   12  13-16
    sw   = [1,  2,   1,  2,   0,   2,   1,  0,   1,  2,   2,   1,  0, 0, 0, 0]
    note = [48, 50,  52, 53,  55,  57,  57, 60,  60, 60,  62,  64, 48, 48, 48, 48]
    pat = {'sw': sw, 'note': note, 'gate': [50] * 16, 'vel': [100] * 16}
    clock = [(0.0, [0xFA])] + [(i * 60 / 120 / 24, [0xF8]) for i in range(1, 24 * 9)] + [(9 * 0.5, [0xFC])]
    T['K_ties'] = [P({'attack': 64, 'decay': 72, 'sustain': 40, 'release': 16, '_pattern': pat}, clock, 0.6)]
    return T


def tests_check2():
    """CC 74 and step-cutoff scaling (~1 min), measured against a static cutoff sweep on the unit itself."""
    T = {}
    def P(settings, events, tail=0.3):
        st = dict(settings); st['_tail'] = tail; return (st, events)
    def CCp(v, settings):
        ev = [(0.0, [0xB0, 121, 0])] + ([(0.03, [0xB0, 74, v])] if v is not None else [])
        return P(settings, ev + N(0.15, 48, 0.6))
    lp = {'filterType': 0}
    T['K2_static'] = [CCp(None, {**lp, 'cutoff': c}) for c in list(range(0, 128, 8)) + [127]]
    T['K2_cc74'] = [CCp(v, {**lp, 'cutoff': 20}) for v in (0, 32, 48, 56, 72, 84, 96, 112, 127)] + \
                   [CCp(v, {**lp, 'cutoff': 64}) for v in (16, 32, 48, 80, 96, 112)]
    cut = [255, 0, 16, 32, 48, 56, 64, 72, 80, 96, 112, 127, 255, 64, 255, 255]
    pat = {'sw': [1] * 16, 'note': [48] * 16, 'gate': [95] * 16, 'vel': [100] * 16, 'cut': cut}
    clock = [(0.0, [0xFA])] + [(i * 60 / 120 / 24, [0xF8]) for i in range(1, 24 * 9)] + [(9 * 0.5, [0xFC])]
    T['K2_stepcut'] = [P({**lp, 'cutoff': 40, '_pattern': pat}, clock, 0.6)]
    return T


def tests_filter():
    """Every cutoff value, ~28 min, hands off. A saw on C2 is held while the cutoff steps 0..127 by SysEx, 0.35 s each.
    LP at 17 resonance values, BP and HP at 9; plus a fast up/down sweep. One file per run (FF_*)."""
    T = {}
    CUT = sx.TEMP_TONE + 0x15
    def cut(t, v): return (t, [0xF0] + sx.dt1(0x10, CUT, [v]) + [0xF7])
    def steps(ft, reso):
        ev = [(0.0, [0xB0, 121, 0]), (0.05, [0x90, 36, 100])]
        ev += [cut(0.40 + (k - 1) * 0.35, k) for k in range(1, 128)]
        end = 0.40 + 127 * 0.35
        ev.append((end, [0x80, 36, 0]))
        return ({'filterType': ft, 'cutoff': 0, 'reso': reso, '_tail': 0.3}, ev)
    for r in list(range(0, 127, 8)) + [127]:
        T[f'FF_t1_r{r:03d}'] = [steps(0, r)]
    for ft in (1, 2):
        for r in (0, 16, 32, 48, 64, 80, 96, 112, 127):
            T[f'FF_t{ft + 1}_r{r:03d}'] = [steps(ft, r)]
    # moving cutoff: up and down every 25 ms, LP reso 0 and 96
    for r in (0, 96):
        ev = [(0.0, [0xB0, 121, 0]), (0.05, [0x90, 36, 100])]
        vals = list(range(0, 128)) + list(range(126, -1, -1))
        ev += [cut(0.30 + i * 0.025, v) for i, v in enumerate(vals)]
        ev.append((0.30 + len(vals) * 0.025 + 0.2, [0x80, 36, 0]))
        T[f'FF_sweep_r{r:03d}'] = [({'filterType': 0, 'cutoff': 0, 'reso': r, '_tail': 0.3}, ev)]
    return T


def write_pattern(L, pat):
    """Temporary pattern: 16 steps of 16ths, Off Step = rest, no step cutoff/resonance."""
    B = sx.TEMP_PATTERN
    L.write(B + 0x0000, [2, 15, 0, 0])
    L.write(B + 0x1000, pat['sw'])
    L.write(B + 0x1100, [x for n in pat['note'] for x in (n >> 4, n & 15)])
    L.write(B + 0x1200, pat['vel'])
    L.write(B + 0x1300, pat['gate'])
    L.write(B + 0x1400, [x for v in pat.get('cut', [255] * 16) for x in (v >> 4, v & 15)])
    L.write(B + 0x1500, [0x0F] * 32)
    time.sleep(0.2)


def restore_temp_pattern(L):
    """Re-send the temporary pattern from the newest bulk dump."""
    import glob
    files = sorted(glob.glob(os.path.join(sx.DUMPS, 'bulk_*.syx')))
    if not files: return
    d = open(files[-1], 'rb').read(); i = 0
    while i < len(d):
        j = d.index(0xF7, i)
        p = sx.parse_dt1(d[i + 1:j])
        if p and (p[0] >> 16) == 0x0040:
            L.write(p[0], list(p[1]))
        i = j + 1


def pick_audio(name):
    import sounddevice as sd
    for i, d in enumerate(sd.query_devices()):
        if name.lower() in d['name'].lower() and d['max_input_channels'] > 0:
            return i, d
    sys.exit(f"No audio input matching '{name}'. Run `list`.")


def record(dev, chans, secs, play):
    """chans: 1-based input numbers, e.g. [5, 6]. Returns (frames, len(chans))."""
    import sounddevice as sd
    buf = sd.rec(int(secs * SR), samplerate=SR, channels=max(chans), device=dev, dtype='float32')
    t = threading.Thread(target=play)
    t.start(); sd.wait(); t.join()
    return buf[:, [c - 1 for c in chans]].copy()


def cmd_list(a):
    import sounddevice as sd, mido
    print(sd.query_devices())
    print('MIDI out:', mido.get_output_names())
    print('Tests:', ' '.join(tests()))


def apply_tone(L, tmpl, mapping, settings):
    if '_raw' in settings:
        L.write(sx.TEMP_TONE, list(settings['_raw'])[:sx.TONE_SIZE])
        time.sleep(0.15)
        return settings['_raw']
    t = list(tmpl)
    for pid, v in {**BASE, **settings}.items():
        m = mapping.get(pid)
        if m:
            t[m['offset']] = max(0, min(127, v + (64 if pid == 'octave' else 0)))
    L.write(sx.TEMP_TONE, t[:sx.TONE_SIZE])
    time.sleep(0.15)
    return t


def cmd_level(a):
    L = sx.Link(a)
    dev, d = pick_audio(a.audio)
    mapping = {k: {'offset': v[0]} for k, v in sx.TONE_GUESS.items()}
    orig = sx.latest_bulk_tone()
    apply_tone(L, orig, mapping, {'wave': 1})
    import mido
    x = record(dev, a.inp, 1.5, lambda: (time.sleep(0.2), L.out.send(mido.Message('note_on', note=48, velocity=127)),
                                         time.sleep(1.0), L.out.send(mido.Message('note_off', note=48))))
    L.write(sx.TEMP_TONE, orig)
    for k, c in enumerate(a.inp):
        pk = float(np.max(np.abs(x[:, k])))
        print(f'input {c}: peak {20 * np.log10(pk + 1e-9):.1f} dBFS (aim for about -6)')


def cmd_run(a):
    import mido, soundfile as sf
    L = sx.Link(a)
    dev, d = pick_audio(a.audio)
    mapping = {k: {'offset': v[0]} for k, v in sx.TONE_GUESS.items()}
    os.makedirs(os.path.join(HERE, 'captures'), exist_ok=True)
    orig = sx.latest_bulk_tone()
    used_pattern = False
    L.out.send(mido.Message('control_change', control=121, value=0))
    try:
        suite = {'full': tests_full, 'check': tests_check, 'check2': tests_check2, 'filter': tests_filter}.get(a.suite, tests)()
        t_start = time.time()
        for name, parts in suite.items():
            if a.tests and not any(fnmatch.fnmatch(name, p) for p in a.tests):
                continue
            print(f'{time.strftime("%H:%M:%S")} {name} ({len(parts)} parts)', flush=True)
            L.out.send(mido.Message('control_change', control=121, value=0))
            audio, meta = [], []
            for settings, events in parts:
                if '_pattern' in settings:
                    write_pattern(L, settings['_pattern']); used_pattern = True
                apply_tone(L, orig, mapping, {k: v for k, v in settings.items() if k != '_pattern'})
                if '_tail' in settings:
                    dur = max(t for t, _ in events) + settings['_tail']
                else:
                    dur = max(t for t, _ in events) + 1.0 + 12.0 * (settings.get('release', 0) / 126.0) ** 2

                def play(ev=events):
                    t0 = time.perf_counter()
                    for t, msg in sorted(ev, key=lambda e: e[0]):
                        while time.perf_counter() - t0 < t:
                            time.sleep(0.0005)
                        L.out.send(mido.Message.from_bytes(msg))
                x = record(dev, a.inp, dur, play)
                audio.append(x); audio.append(np.zeros((int(0.1 * SR), x.shape[1]), np.float32))
                if '_raw' in settings:
                    raw = settings['_raw']
                    dec = {k: raw[v[0]] - v[1] for k, v in sx.TONE_GUESS.items()}
                    meta.append({'settings': dec, 'events': events, 'seconds': dur})
                else:
                    meta.append({'settings': {**BASE, **{k: v for k, v in settings.items() if k != '_tail'}}, 'events': events, 'seconds': dur})
                if '_pattern' in settings and float(np.max(np.abs(x))) < 1e-3:
                    print('   NOTE: no sound - the unit did not start from MIDI Start/clock', flush=True)
            sf.write(os.path.join(HERE, 'captures', f'{name}.wav'), np.concatenate(audio), SR, subtype='FLOAT')
            json.dump(meta, open(os.path.join(HERE, 'captures', f'{name}.json'), 'w'), indent=1)
    finally:
        L.out.send(mido.Message.from_bytes([0xFC]))
        L.out.send(mido.Message('control_change', control=121, value=0))
        L.out.send(mido.Message('control_change', control=123, value=0))
        if used_pattern:
            restore_temp_pattern(L); print('temporary pattern set back from the last bulk dump')
        L.write(sx.TEMP_TONE, orig)
        print('temporary tone set back to user tone 1')


def cmd_writetest(a):
    """Does the A-01 play MIDI notes, and does it accept SysEx writes? Plays a held note, records it,
    writes cutoff 0 / cutoff 127 / wave Noise / back, and measures level + brightness of each part."""
    import mido, soundfile as sf
    L = sx.Link(a)
    dev, d = pick_audio(a.audio)
    off = {k: v[0] for k, v in sx.TONE_GUESS.items()}
    steps = [('note only', None), ('cutoff 0', ('cutoff', 0)), ('cutoff 127', ('cutoff', 127)),
             ('wave noise', ('wave', 3)), ('wave saw', ('wave', 0))]
    seg = 0.8
    marks = []

    def play():
        t0 = time.perf_counter()
        L.out.send(mido.Message('note_on', note=48, velocity=110))
        for i, (name, w) in enumerate(steps):
            while time.perf_counter() - t0 < 0.2 + i * seg:
                time.sleep(0.001)
            if w:
                L.write(sx.TEMP_TONE + off[w[0]], [w[1]])
            marks.append(time.perf_counter() - t0)
        while time.perf_counter() - t0 < 0.2 + len(steps) * seg:
            time.sleep(0.001)
        L.out.send(mido.Message('note_off', note=48))
    x = record(dev, a.inp, 0.6 + len(steps) * seg, play)
    os.makedirs(os.path.join(HERE, 'captures'), exist_ok=True)
    sf.write(os.path.join(HERE, 'captures', 'writetest.wav'), x, SR, subtype='FLOAT')
    mono = x.mean(axis=1)
    res = []
    print(f'{"part":12s} {"level dBFS":>10s} {"brightness Hz":>14s}')
    for i, (name, _) in enumerate(steps):
        a0 = int((0.2 + i * seg + 0.2) * SR); b0 = int((0.2 + (i + 1) * seg) * SR)
        y = mono[a0:b0]
        rms = float(np.sqrt(np.mean(y ** 2)) + 1e-12)
        sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))); f = np.fft.rfftfreq(len(y), 1 / SR)
        cen = float((sp * f).sum() / (sp.sum() + 1e-12))
        res.append({'part': name, 'dbfs': 20 * np.log10(rms), 'centroid': cen})
        print(f'{name:12s} {20 * np.log10(rms):10.1f} {cen:14.0f}')
    json.dump(res, open(os.path.join(HERE, 'captures', 'writetest.json'), 'w'), indent=1)
    if res[0]['dbfs'] < -60:
        print('\nNo sound recorded for the note: check Synth Ctrl Src (ALL), SYNTH mode, A-01 volume, and Scarlett inputs 5/6.')


def cmd_autotest(a):
    """One run, no listening: holds a note on the A-01 and tries every way of changing its sound
    (CC 74, single-byte SysEx, whole-tone SysEx, device 10H and 7FH), recording Scarlett inputs while it does.
    Saves captures/autotest.wav + autotest.json (level and brightness per step)."""
    import mido, soundfile as sf
    L = sx.Link(a)
    dev, d = pick_audio(a.audio)
    tone = sx.latest_bulk_tone()
    noise = list(tone); noise[0x10] = 3
    dull = list(tone); dull[0x15] = 0; dull[0x18] = 0
    def cc(n, v): L.out.send(mido.Message('control_change', channel=0, control=n, value=v))
    def blk(dv, addr, data): L.send(sx.dt1(dv, addr, data))
    steps = [
        ('note only', lambda: None),
        ('cc74 0', lambda: cc(74, 0)),
        ('cc74 127', lambda: cc(74, 127)),
        ('cc74 64', lambda: cc(74, 64)),
        ('byte dev10 cutoff 0', lambda: blk(0x10, sx.TEMP_TONE + 0x15, [0])),
        ('byte dev10 wave noise', lambda: blk(0x10, sx.TEMP_TONE + 0x10, [3])),
        ('block dev10 original', lambda: blk(0x10, sx.TEMP_TONE, tone)),
        ('block dev10 noise', lambda: blk(0x10, sx.TEMP_TONE, noise)),
        ('block dev10 dull', lambda: blk(0x10, sx.TEMP_TONE, dull)),
        ('block dev10 original', lambda: blk(0x10, sx.TEMP_TONE, tone)),
        ('byte dev7F wave noise', lambda: blk(0x7F, sx.TEMP_TONE + 0x10, [3])),
        ('block dev7F noise', lambda: blk(0x7F, sx.TEMP_TONE, noise)),
        ('block dev7F original', lambda: blk(0x7F, sx.TEMP_TONE, tone)),
    ]
    seg = 1.0

    def play():
        t0 = time.perf_counter()
        L.out.send(mido.Message('note_on', channel=0, note=48, velocity=110))
        for i, (_, fn) in enumerate(steps):
            while time.perf_counter() - t0 < 0.2 + i * seg:
                time.sleep(0.001)
            fn()
        while time.perf_counter() - t0 < 0.2 + len(steps) * seg:
            time.sleep(0.001)
        L.out.send(mido.Message('note_off', channel=0, note=48))
        cc(74, 64)
    print('Running (about 15 s)...', flush=True)
    x = record(dev, a.inp, 0.6 + len(steps) * seg, play)
    os.makedirs(os.path.join(HERE, 'captures'), exist_ok=True)
    sf.write(os.path.join(HERE, 'captures', 'autotest.wav'), x, SR, subtype='FLOAT')
    mono = x.mean(axis=1)
    res = []
    for i, (name, _) in enumerate(steps):
        y = mono[int((0.2 + i * seg + 0.3) * SR):int((0.2 + (i + 1) * seg) * SR)]
        rms = float(np.sqrt(np.mean(y ** 2)) + 1e-12)
        sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))); f = np.fft.rfftfreq(len(y), 1 / SR)
        res.append({'step': name, 'dbfs': round(20 * np.log10(rms), 1), 'brightness_hz': round(float((sp * f).sum() / (sp.sum() + 1e-12)))})
    json.dump(res, open(os.path.join(HERE, 'captures', 'autotest.json'), 'w'), indent=1)
    print('Done. Saved captures/autotest.json')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('cmd', choices=['list', 'level', 'run', 'writetest', 'autotest'])
    ap.add_argument('--port', default='A-01')
    ap.add_argument('--dev', type=lambda s: int(s, 0), default=0x10)
    ap.add_argument('--audio', default='Scarlett')
    ap.add_argument('--in', dest='inp', type=lambda s: [int(x) for x in s.split(',')], default=[5, 6],
                    help='Scarlett inputs the PHONES jack goes into, e.g. 5,6 (L,R)')
    ap.add_argument('--tests', nargs='*')
    ap.add_argument('--suite', default='basic', choices=['basic', 'full', 'check', 'check2', 'filter'])
    a = ap.parse_args()
    {'list': cmd_list, 'level': cmd_level, 'run': cmd_run, 'writetest': cmd_writetest, 'autotest': cmd_autotest}[a.cmd](a)


if __name__ == '__main__':
    main()
