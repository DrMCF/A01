#!/usr/bin/env python3
"""Talk to a Roland A-01 over USB MIDI with SysEx (DT1/RQ1), to map its tone and pattern data for the emulation.

Setup
  pip3 install mido python-rtmidi
  A-01 connected by USB, powered on, in SYNTH mode. Port name contains "A-01" (run `list` to check).

Commands (run in this order the first time)
  python3 a01_sysex.py list                 # MIDI ports
  python3 a01_sysex.py dump-tone            # read the temporary tone once (checks the link + device ID)
  python3 a01_sysex.py verify-tone          # AUTOMATIC: writes test values to every guessed offset and reads them back
  python3 a01_sysex.py learn-tone           # GUIDED: you turn each control on the unit; finds its byte. Writes tonemap.json
  python3 a01_sysex.py bulk                 # run SYSTEM > Bulk Dump on the unit; records every block it sends (layout.json)
  python3 a01_sysex.py learn-pattern        # GUIDED: maps the pattern bytes (needs layout.json from `bulk`)
  python3 a01_sysex.py monitor              # print everything the unit sends
  python3 a01_sysex.py probe                # tries RQ1 with several device IDs / sizes, saves probe.json
  python3 a01_sysex.py poke cutoff 0        # writes one tone parameter (DT1) to the temporary tone
Options: --port A-01   --dev 0x10

All dumps are saved in dumps/ as .syx so they can be diffed later. Nothing is written to the unit's
user memory: tone tests only touch the temporary (edit) tone. Save on the unit by long-pressing a button.
"""
import argparse, json, os, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
DUMPS = os.path.join(HERE, 'dumps')
MODEL = [0x00, 0x00, 0x00, 0x1B]
TEMP_TONE, TONE_SIZE = 0x00200000, 0x28
TEMP_PATTERN = 0x00400000

# Offsets decoded from a bulk dump (same table as plugin/src/Params.h kToneMap): id -> (offset, bias, test value, panel instruction)
TONE_GUESS = {
    'wave':       (0x10, 0, 2,  'OSC page: press S1 (Saw), then S4 (Noise)'),
    'pw':         (0x11, 0, 100, 'OSC page: turn R1 (PW) fully left, then fully right'),
    'lfoPitch':   (0x12, 0, 100, 'LFO page: turn R1 (LFO Mod) fully left, then fully right'),
    'filterType': (0x14, 0, 2,  'FIL page: press S1 (Type1), then S4 (OFF)'),
    'cutoff':     (0x15, 0, 100, 'FIL page: turn R1 (Cutoff) fully left, then fully right'),
    'reso':       (0x16, 0, 100, 'FIL page: turn R2 (Resonance) fully left, then fully right'),
    'filterLfo':  (0x17, 0, 100, 'FIL page: turn R4 (LFO Mod) fully left, then fully right'),
    'envMod':     (0x18, 0, 100, 'FIL page: turn R3 (Envelope Mod) fully left, then fully right'),
    'attack':     (0x19, 0, 100, 'ENV page: turn R1 (Attack) fully left, then fully right'),
    'decay':      (0x1A, 0, 100, 'ENV page: turn R2 (Decay) fully left, then fully right'),
    'sustain':    (0x1B, 0, 100, 'ENV page: turn R3 (Sustain) fully left, then fully right'),
    'release':    (0x1C, 0, 100, 'ENV page: turn R4 (Release) fully left, then fully right'),
    'envMode':    (0x1D, 0, 1,  'ENV page: press S1 (Envelope), then S2 (Gate)'),
    'lfoWave':    (0x1E, 0, 2,  'LFO page: press S1 (Sine), then S4 (Random)'),
    'lfoRate':    (0x1F, 0, 100, 'LFO page: turn R2 (LFO Rate) fully left, then fully right'),
    'lfoPwm':     (0x13, 0, 100, 'LFO page: turn R3 (LFO PWM) fully left, then fully right'),
    'portaSw':    (0x20, 0, 1,  'OSC page: set R2 (Portamento) OFF, then ON'),
    'portaTime':  (0x21, 0, 100, 'OSC page: turn R3 (Portamento Time) fully left, then fully right'),
    'octave':     (0x22, 64, 66, 'OSC page: turn R4 (Octave) fully left (-3), then fully right (+3)'),
}


def checksum(b):
    return (128 - sum(b) % 128) & 0x7F


def dt1(dev, addr, data):
    a = list(addr.to_bytes(4, 'big'))
    return [0x41, dev] + MODEL + [0x12] + a + list(data) + [checksum(a + list(data))]


def rq1(dev, addr, size):
    a = list(addr.to_bytes(4, 'big')) + list(size.to_bytes(4, 'big'))
    return [0x41, dev] + MODEL + [0x11] + a + [checksum(a)]


def parse_dt1(data):
    """mido sysex data (no F0/F7) -> (addr, bytes) or None"""
    d = list(data)
    if len(d) < 13 or d[0] != 0x41 or d[2:6] != MODEL or d[6] != 0x12:
        return None
    body, cs = d[7:-1], d[-1]
    if checksum(body) != cs:
        print('  (checksum mismatch)')
    return int.from_bytes(bytes(body[:4]), 'big'), body[4:]


def pick(names, wanted, what):
    hits = [n for n in names if wanted.lower() in n.lower()]
    if not hits:
        sys.exit(f"No {what} matching '{wanted}'. Ports: {names}")
    return hits[0]


class Link:
    def __init__(self, a):
        import mido
        self.mido = mido
        self.out = mido.open_output(pick(mido.get_output_names(), a.port, 'MIDI output'))
        self.inp = mido.open_input(pick(mido.get_input_names(), a.port, 'MIDI input'))
        self.dev = a.dev

    def send(self, data):
        self.out.send(self.mido.Message('sysex', data=data))

    def drain(self):
        for _ in self.inp.iter_pending():
            pass

    def collect(self, secs):
        out, t0 = [], time.time()
        while time.time() - t0 < secs:
            for m in self.inp.iter_pending():
                if m.type == 'sysex':
                    p = parse_dt1(m.data)
                    if p:
                        out.append(p)
            time.sleep(0.005)
        return out

    def request(self, addr, size, wait=0.6):
        self.drain()
        self.send(rq1(self.dev, addr, size))
        got = self.collect(wait)
        buf = {}
        for a, b in got:
            for i, x in enumerate(b):
                buf[a + i] = x
        if not all((addr + i) in buf for i in range(size)):
            return None
        return [buf[addr + i] for i in range(size)]

    def tone(self):
        t = self.request(TEMP_TONE, TONE_SIZE)
        if t is None:
            sys.exit('No reply to RQ1 for the temporary tone. Check: SYNTH mode, port, --dev (try 0x7F), USB not in storage mode.')
        return t

    def write(self, addr, data):
        self.send(dt1(self.dev, addr, data))
        time.sleep(0.03)


def save_syx(name, msgs):
    os.makedirs(DUMPS, exist_ok=True)
    p = os.path.join(DUMPS, name)
    with open(p, 'wb') as f:
        for m in msgs:
            f.write(bytes([0xF0] + list(m) + [0xF7]))
    return p


def hexrow(b, base=0):
    return '\n'.join(f'  {base + i:02X}: ' + ' '.join(f'{x:02X}' for x in b[i:i + 16]) for i in range(0, len(b), 16))


# ------------------------------------------------------------------ commands
def cmd_list(a):
    import mido
    print('Outputs:', mido.get_output_names())
    print('Inputs: ', mido.get_input_names())


def cmd_monitor(a):
    L = Link(a)
    print('Listening (Ctrl-C to stop)...')
    for m in L.inp:
        if m.type == 'clock':
            continue
        if m.type == 'sysex':
            p = parse_dt1(m.data)
            if p:
                print(f'DT1 dev {m.data[1]:02X} {p[0]:08X} len {len(p[1])}: ' + ' '.join(f'{x:02X}' for x in p[1]), flush=True)
            else:
                print('SYSEX ' + ' '.join(f'{x:02X}' for x in m.data), flush=True)
        else:
            print(m, flush=True)


def cmd_dump_tone(a):
    L = Link(a)
    t = L.tone()
    name = ''.join(chr(c) if 32 <= c < 127 else '.' for c in t[:16])
    print(f'Temporary tone "{name}"\n' + hexrow(t))
    p = save_syx(f'tone_{time.strftime("%H%M%S")}.syx', [dt1(L.dev, TEMP_TONE, t)])
    print('saved', p)


def cmd_verify_tone(a):
    """Write a test value to each guessed offset, read the tone back, see what moved. Restores the tone after."""
    L = Link(a)
    orig = L.tone()
    print('Original tone:\n' + hexrow(orig))
    result = {}
    for pid, (off, bias, test, _) in TONE_GUESS.items():
        val = test if orig[off] != test else (test - 1)
        L.write(TEMP_TONE + off, [val])
        back = L.tone()
        changed = [i for i in range(TONE_SIZE) if back[i] != orig[i]]
        ok = back[off] == val
        result[pid] = {'offset': off, 'wrote': val, 'readback': back[off], 'changed': changed, 'accepted': ok}
        print(f'{pid:10s} @{off:02X} wrote {val:3d} read {back[off]:3d}  changed {[f"{i:02X}" for i in changed]}')
        L.write(TEMP_TONE + off, [orig[off]])
    L.write(TEMP_TONE, orig)
    json.dump(result, open(os.path.join(HERE, 'verify_tone.json'), 'w'), indent=1)
    print('\nRestored. This only shows which offsets the unit accepts (and its value limits);')
    print('`learn-tone` shows which control each byte belongs to.')


def cmd_learn_tone(a):
    L = Link(a)
    path = os.path.join(HERE, 'tonemap.json')
    result = json.load(open(path)) if (a.only and os.path.exists(path)) else {}
    todo = [k for k in TONE_GUESS if a.only is None or k in a.only]
    for k, pid in enumerate(todo, 1):
        instr = TONE_GUESS[pid][3]
        first, second = instr.split(', then ')
        input(f'\n[{k}/{len(todo)}] {pid}: {first}. Press Enter...')
        t0 = L.tone()
        input(f'      now {second}. Press Enter...')
        t1 = L.tone()
        diff = [i for i in range(16, TONE_SIZE) if t0[i] != t1[i]]
        if not diff:
            print('  no byte changed (does editing on the panel update the temporary tone?)')
            result[pid] = None
        else:
            i = diff[0]
            result[pid] = {'offset': i, 'min': t0[i], 'max': t1[i], 'others': diff[1:]}
            print(f'  byte {i:02X}: {t0[i]} -> {t1[i]}' + (f'   (also {[f"{x:02X}" for x in diff[1:]]})' if len(diff) > 1 else ''))
        json.dump(result, open(path, 'w'), indent=1)
    print(f'\nSaved {path}\n\nFor plugin/src/Params.h (kToneMap):')
    for pid, r in result.items():
        if r:
            bias = 64 if pid == 'octave' else 0
            print(f'\t{{ "{pid}", 0x{r["offset"]:02X}, {bias} }},   // {r["min"]}..{r["max"]}')


def cmd_bulk(a):
    L = Link(a)
    L.drain()
    print('On the A-01: MENU > Bulk Dump > Execute ([4] button). Recording for 20 s...')
    got = L.collect(a.secs)
    if not got:
        sys.exit('Nothing received.')
    save_syx(f'bulk_{time.strftime("%H%M%S")}.syx', [dt1(L.dev, ad, b) for ad, b in got])
    blocks = [{'addr': f'{ad:08X}', 'size': len(b)} for ad, b in got]
    for bl in blocks:
        print(f"  {bl['addr']}  {bl['size']:4d} bytes")
    json.dump({'blocks': blocks}, open(os.path.join(HERE, 'layout.json'), 'w'), indent=1)
    print(f'{len(got)} blocks. Saved layout.json')


def pattern_blocks():
    lay = json.load(open(os.path.join(HERE, 'layout.json')))['blocks']
    # User pattern 1 lives at 01 40 xx xx: the same sub-blocks exist at the temporary pattern 00 40 xx xx
    out = []
    for bl in lay:
        ad = int(bl['addr'], 16)
        if (ad & 0xFFFF0000) == 0x01400000:
            out.append((TEMP_PATTERN + (ad & 0xFFFF), bl['size']))
    if not out:
        sys.exit('layout.json has no User Pattern 1 blocks (01 40 xx xx).')
    return out


def read_pattern(L):
    buf = {}
    for ad, sz in pattern_blocks():
        r = L.request(ad, sz)
        if r is None:
            print(f'  no reply for {ad:08X} size {sz}')
            continue
        for i, x in enumerate(r):
            buf[ad + i] = x
    return buf


PATTERN_STEPS = [
    ('last step', 'SEQ mode: turn R1 (Step) to 16, then to 8'),
    ('shuffle', 'turn R2 (Shuffle) fully left, then fully right'),
    ('step order', 'set R3 (Step Order) to Normal, then to Random'),
    ('scale', 'set Scale to [16], then to [8T]'),
    ('s1 key', 'hold step 1 and set its key (R1) to C3, then to C4'),
    ('s1 gate', 'hold step 1 and set its gate (R2) to 50, then to 90'),
    ('s1 cutoff', 'hold step 1 and turn cutoff (R3) fully left, then fully right'),
    ('s1 resonance', 'hold step 1 and turn resonance (R4) fully left, then fully right'),
    ('s1 velocity', 'hold step 1 + [>] and turn R1 (velocity) fully left, then fully right'),
    ('s1 switch', 'turn step 1 off, then on'),
    ('s1 tie', 'step 1 on without tie, then tie on (hold step + INC)'),
    ('s2 key', 'hold step 2 and set its key to C3, then to C4'),
]


def cmd_learn_pattern(a):
    L = Link(a)
    res = {}
    for k, (what, instr) in enumerate(PATTERN_STEPS, 1):
        first, second = instr.split(', then ')
        input(f'\n[{k}/{len(PATTERN_STEPS)}] {what}: {first}. Press Enter...')
        p0 = read_pattern(L)
        input(f'      now {second}. Press Enter...')
        p1 = read_pattern(L)
        diff = sorted(ad for ad in p0 if p1.get(ad) != p0[ad])
        res[what] = [{'addr': f'{ad:08X}', 'from': p0[ad], 'to': p1.get(ad)} for ad in diff]
        print('  ' + (', '.join(f"{ad:08X}: {p0[ad]} -> {p1.get(ad)}" for ad in diff) or 'no change'))
        json.dump(res, open(os.path.join(HERE, 'patternmap.json'), 'w'), indent=1)
    print('Saved patternmap.json')


def cmd_probe(a):
    """Send RQ1 for the temporary tone and the system block with every device ID; log every reply (raw)."""
    L = Link(a)
    log = []
    tries = [(TEMP_TONE, TONE_SIZE, 'temp tone'), (TEMP_TONE, 0x20, 'tone x20'), (0x01200000, TONE_SIZE, 'user tn 1'),
             (0x00000000, 0x1A, 'system'), (0x00400000, 0x04, 'pat cmn')]
    for dev in ([a.dev] if a.only else [0x10, 0x11, 0x7F]):
        for addr, size, what in tries:
            L.drain()
            msg = rq1(dev, addr, size)
            L.send(msg)
            t0, got = time.time(), []
            while time.time() - t0 < 0.5:
                for m in L.inp.iter_pending():
                    if m.type != 'clock':
                        got.append(m.hex() if m.type == 'sysex' else str(m))
                time.sleep(0.005)
            line = f'dev {dev:02X} {what:9s}: ' + (f'{len(got)} replies' if got else 'nothing')
            print(line, flush=True)
            log.append({'dev': dev, 'what': what, 'sent': ' '.join(f'{x:02X}' for x in [0xF0] + msg + [0xF7]), 'replies': got})
    json.dump(log, open(os.path.join(HERE, 'probe.json'), 'w'), indent=1)
    print('Saved probe.json')


def cmd_poke(a):
    """Write one tone parameter to the temporary tone, e.g. `poke cutoff 0`. Watch the A-01's display / listen."""
    pid, val = a.args[0], int(a.args[1])
    off, bias = TONE_GUESS[pid][0], TONE_GUESS[pid][1]
    L = Link(a)
    L.write(TEMP_TONE + off, [max(0, min(127, val + bias))])
    print(f'wrote {pid} = {val} (byte {off:02X} = {val + bias})')


def latest_bulk_tone():
    """User tone 1 (40 bytes) from the newest bulk dump in dumps/, as a known-good template."""
    import glob
    files = sorted(glob.glob(os.path.join(DUMPS, 'bulk_*.syx')))
    if not files:
        sys.exit('No dumps/bulk_*.syx: run `bulk` first.')
    d = open(files[-1], 'rb').read()
    i = 0
    while i < len(d):
        j = d.index(0xF7, i)
        p = parse_dt1(d[i + 1:j])
        if p and p[0] == 0x01200000 and len(p[1]) == TONE_SIZE:
            return list(p[1])
        i = j + 1
    sys.exit('No 40-byte user tone 1 in the dump.')


def bulk_user_tones():
    """All 16 user tones (40 bytes each) from the newest bulk dump in dumps/."""
    import glob
    files = sorted(glob.glob(os.path.join(DUMPS, 'bulk_*.syx')))
    if not files:
        sys.exit('No dumps/bulk_*.syx: run `bulk` first.')
    d = open(files[-1], 'rb').read()
    tones = {}
    i = 0
    while i < len(d):
        j = d.index(0xF7, i)
        p = parse_dt1(d[i + 1:j])
        if p and (p[0] & 0xFFF0FFFF) == 0x01200000 and len(p[1]) == TONE_SIZE:
            tones[(p[0] >> 16) & 0x0F] = list(p[1])
        i = j + 1
    return [tones[k] for k in sorted(tones)]


def cmd_listen_test(a):
    """Holds a note on the A-01 and tries each way of changing the sound. Listen and note which steps change it."""
    import mido
    L = Link(a)
    tone = latest_bulk_tone()
    ch = 0
    def cc(n, v): L.out.send(mido.Message('control_change', channel=ch, control=n, value=v))
    def block(addr, t): L.send(dt1(L.dev, addr, t)); time.sleep(0.05)
    noise = list(tone); noise[0x10] = 3
    dull = list(tone); dull[0x15] = 0; dull[0x18] = 0; dull[0x14] = 0
    steps = [
        ('CC 74 (cutoff) = 0      -> should go DULL', lambda: cc(74, 0)),
        ('CC 74 (cutoff) = 127    -> should go BRIGHT', lambda: cc(74, 127)),
        ('CC 74 = 64 (back to normal)', lambda: cc(74, 64)),
        ('Whole tone block, wave = NOISE (temporary tone)', lambda: block(TEMP_TONE, noise)),
        ('Whole tone block, original wave (temporary tone)', lambda: block(TEMP_TONE, tone)),
        ('Whole tone block, cutoff 0 (temporary tone)', lambda: block(TEMP_TONE, dull)),
        ('Single byte, wave = NOISE (device ID 7F)', lambda: L.send(dt1(0x7F, TEMP_TONE + 0x10, [3]))),
        ('Whole tone block, original (device ID 7F)', lambda: L.send(dt1(0x7F, TEMP_TONE, tone))),
    ]
    print('Holding C3 on the A-01. Listen for a change at each step.\n')
    L.out.send(mido.Message('note_on', channel=ch, note=48, velocity=110))
    time.sleep(1.5)
    try:
        for k, (what, fn) in enumerate(steps, 1):
            print(f'Step {k}: {what}', flush=True)
            fn()
            time.sleep(2.0)
    finally:
        L.out.send(mido.Message('note_off', channel=ch, note=48))
        L.out.send(mido.Message('control_change', channel=ch, control=74, value=64))
    print('\nWhich step numbers changed the sound?')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('cmd', choices=['list', 'monitor', 'probe', 'poke', 'listen-test', 'dump-tone', 'verify-tone', 'learn-tone', 'bulk', 'learn-pattern'])
    ap.add_argument('args', nargs='*')
    ap.add_argument('--port', default='A-01')
    ap.add_argument('--dev', type=lambda s: int(s, 0), default=0x10)
    ap.add_argument('--only', nargs='*')
    ap.add_argument('--secs', type=float, default=20)
    a = ap.parse_args()
    {'list': cmd_list, 'monitor': cmd_monitor, 'probe': cmd_probe, 'poke': cmd_poke, 'listen-test': cmd_listen_test, 'dump-tone': cmd_dump_tone, 'verify-tone': cmd_verify_tone,
     'learn-tone': cmd_learn_tone, 'bulk': cmd_bulk, 'learn-pattern': cmd_learn_pattern}[a.cmd](a)


if __name__ == '__main__':
    main()
