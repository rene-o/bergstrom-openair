#!/usr/bin/env python3
"""Bergstrom OpenAir JP3 link decoder (touch panel <-> main board). See docs/PROTOCOL.md.

  jp3_decode.py LOG                 replay a capture: print keys and display changes
  jp3_decode.py --serial /dev/ttyACM0   follow the Uno live (needs pyserial)
  jp3_decode.py --tcp HOST:PORT     follow a bridge that relays the Uno's lines over TCP

LOG lines are the Uno's output (F,<ch>,<t0>,<level>,<widths...>), optionally prefixed by a timestamp and a space.
"""
import sys, socket, datetime
BIT = 1e6 / 9600

def uart(level0, widths):
    """Pulse widths (us) of one frame -> bytes, UART 9600 8N1, idle high."""
    edges, t = [0.0], 0.0
    for w in widths: t += w; edges.append(t)
    def level(x):
        lo, hi = 0, len(edges) - 1
        if x >= edges[-1]: return 1
        while lo < hi - 1:
            mid = (lo + hi) // 2
            if edges[mid] <= x: lo = mid
            else: hi = mid
        return level0 if lo % 2 == 0 else 1 - level0
    out, t = [], 0.0
    while True:
        s = next((e for e in edges if e >= t - 1 and level(e + 1) == 0), None)
        if s is None: return bytes(out)
        if not level(s + 9.5 * BIT): return None  # framing error
        out.append(sum(1 << i for i in range(8) if level(s + (1.5 + i) * BIT)))
        t = s + 9.6 * BIT

def crc16_modbus(d):
    c = 0xFFFF
    for x in d:
        c ^= x
        for _ in range(8): c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c

def valid(b): return b is not None and len(b) >= 3 and crc16_modbus(b[:-2]) == b[-2] | b[-1] << 8

# 7-segment byte -> character. Segment bits: e=0, d=1, c=2, g=3, b=4, f=5, a=6.
# No decimal point bit seen; "23.0" arrives as digits 2,3,0.
SEG = {0x00: ' ', 0x77: '0', 0x14: '1', 0x5B: '2', 0x5E: '3', 0x3C: '4', 0x6E: '5', 0x6F: '6',
       0x54: '7', 0x7F: '8', 0x7E: '9', 0x08: '-', 0x23: 'L', 0x01: 'i', 0x2F: 'b', 0x63: 'C',
       0x78: '°', 0x79: 'P', 0x69: 'F'}
TOUCH = {0x01: 'up', 0x02: 'down', 0x04: 'mode', 0x03: 'power (in standby)'}
KEYS = {0x60: 'up', 0x90: 'down', 0x20: 'mode', 0x48: 'power', 0xE0: 'clock', 0x78: 'light'}
MODES = {0x04: 'auto', 0x10: 'eco', 0x40: 'fan'}

def panel_key(p):
    """Red line (panel -> mainboard), 4-byte payload. 00 00 00 00 = no key."""
    if p == b'\0\0\0\0': return None
    if p[0] in TOUCH and p[1:] == b'\0\0\0': return TOUCH[p[0]] + ' (touch format)'
    if p[0] ^ p[1] == 0xFF and p[2:] == b'\xfe\x01': return KEYS.get(p[1], f'key{p[1]:02X}')
    return 'raw ' + p.hex(' ')

def display(p):
    """Orange line (mainboard -> panel), 11-byte payload."""
    digits = ''.join(SEG.get(x, '?') for x in p[0:3])
    m, lit, flags = p[8], p[9], p[10]
    s = {'digits': digits, 'on': bool(m & 0x02), 'mode': next((v for k, v in MODES.items() if m & k), None),
         'editing': bool(m & 0x01), 'mode_pending': next((v for k, v in {0x20: 'eco', 0x80: 'fan'}.items() if m & k), None),
         'digits_colour': {0x08: 'white', 0x04: 'blue'}.get(lit), 'dimmed': bool(flags & 0x08),
         'asleep': bool(flags & 0x10), 'flag01': bool(flags & 0x01)}
    # Warning digit: 9 = unit tilt; 0x2F (with byte 6 = 0x14) = "Lb" low battery (seen 2026-10-26 while cooking).
    if p[7]: s['error'] = 'Lb' if p[7] == 0x2F else SEG.get(p[7], f'?{p[7]:02X}').strip()
    s['warning_icon'] = bool(lit & 0x02)
    # Auto-off (2026-10-26): byte 9 bit 0x80 = timer being set (digits 0-2 then show H:MM, not a set point);
    # bit 0x40/0x20 with bytes 3-5 = time left as H,M,M ("045" = 0 h 45 min).
    s['timer_setting'] = bool(lit & 0x80)
    left = ''.join(SEG.get(x, '?') for x in p[3:6])
    if lit & 0x60 and left.isdigit():
        s['auto_off_min'] = int(left[0]) * 60 + int(left[1:])
    elif p[3:7] != b'\0' * 4:
        s['unknown_3_6'] = p[3:7].hex(' ')
    if s['timer_setting']:
        return s
    if s['mode'] in ('auto', 'eco') and digits.strip().isdigit() and len(digits.strip()) == 3:
        s['setpoint_c'] = int(digits) / 10
    if s['mode'] == 'fan' and digits.strip().isdigit():
        s['fan_speed'] = int(digits)
    return s

def frame(line):
    f = line.strip().split(',')
    b = uart(int(f[3]), [int(x) for x in f[4:]])
    return int(f[1]), b if valid(b) else None

def summary(s):
    if s.get('timer_setting'):
        return f"auto-off being set: {s['digits'].strip()}"
    if s['on'] and not s['mode'] and not s['mode_pending'] and s['digits'].strip() and (s['digits'][0] == ' ' or not s['digits'].strip().isdigit()):
        return f"screen '{s['digits']}'"   # e.g. the power-up setup questions: ' 12', ' Li', ' °C'
    if s.get('error'): return f"ERROR {s['error']}" + (' (dim)' if s['dimmed'] else '')
    if s['asleep']: return 'display off (unit on, state as last shown)'
    if not s['on']: return 'standby' + (' (dim)' if s['dimmed'] else '')
    r = s['mode'] or f"→{s['mode_pending']}"
    if 'setpoint_c' in s: r += f" {s['setpoint_c']:.1f} °C"
    if 'fan_speed' in s: r += f" speed {s['fan_speed']}"
    if s['editing']: r += ' [editing]'
    if s['dimmed']: r += ' (dim)'
    if s['flag01']: r += ' [flag01]'
    return r

def run(lines):
    last, bad = None, 0
    for ts, line in lines:
        line = line.strip()
        if not line.startswith('F,'): continue
        ch, b = frame(line)
        if b is None: bad += 1; continue
        if ch == 0:
            k = panel_key(b[:-2])
            if k: print(ts, 'KEY', k)
        else:
            s = summary(display(b[:-2]))
            if s != last: print(ts, s); last = s
    print('frames with bad CRC/framing:', bad)

def stamped(f):
    for l in f:
        yield datetime.datetime.now().strftime('%H:%M:%S.%f')[:-3], l


def from_file(path):
    for n, l in enumerate(open(path, errors='replace')):
        if l.startswith('F,') or l.startswith('S,'):
            yield f'#{n + 1}', l                      # raw Uno line: use the line number as the time
        else:
            ts, _, rest = l.partition(' ')
            yield ts, rest


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    if sys.argv[1] == '--tcp':
        host, port = sys.argv[2].rsplit(':', 1)
        run(stamped(socket.create_connection((host, int(port))).makefile('r', errors='replace')))
    elif sys.argv[1] == '--serial':
        import serial
        run(stamped(b.decode('ascii', 'replace') for b in serial.Serial(sys.argv[2], 115200)))
    else:
        run(from_file(sys.argv[1]))
