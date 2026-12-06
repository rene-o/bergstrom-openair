# Bergstrom OpenAir — JP3 link between touch panel and main board

Decoded from listen-only captures of a 12 V Bergstrom OpenAir roof unit (Citroën Jumper campervan),
October 2026. Every frame in the captures passes the CRC check. Captures and their notes are in `samples/`.

## Physical

The display/touch panel (which also holds the IR receiver for the remote) connects to the main board at
connector **JP3**. Two of its wires carry data:

| JP3 pin | Wire colour (our unit) | Direction | Content |
|---|---|---|---|
| 2 | red | panel → main board | keys |
| 3 | orange | main board → panel | display content |

- 5 V logic, UART **9600 8N1**, idle high, LSB first.
- Each line sends one frame about every **160 ms** (~6/s), also in standby.
- The panel's red frame follows the main board's orange frame by about **51 ms**. The main board only
  accepts a key frame in that slot (frames sent 36 ms or 85–125 ms after orange were ignored).
- The red line is **weakly driven**: a 13.6 kΩ load to GND was enough to make the AC beep. Tap it only
  through a high series resistor (we use 4.53 kΩ into a 5 V AVR input) and never load it.

## Framing

Frame = payload + **CRC-16/MODBUS** (polynomial 0x8005 reflected = 0xA001, init 0xFFFF), low byte first.

- Red (keys): 4-byte payload (6 bytes on the wire).
- Orange (display): 11-byte payload (13 bytes on the wire).

## Red line — keys (panel → main board)

`00 00 00 00` = no key (sent continuously). A press is sent in about two consecutive frames.

Two key formats appear, and the main board accepts both in the panel's slot:

**Touch format:** `kk 00 00 00`

| kk | key |
|---|---|
| `01` | up |
| `02` | down |
| `04` | mode |
| `03` | power (seen when switching on from standby) |

**Remote format:** `~k k FE 01` (first byte = bitwise NOT of the key byte). This is how the panel forwards
IR-remote presses. Some touch presses were also logged in this form, so which form the panel uses is not
fully settled.

| k | key |
|---|---|
| `0x60` | up |
| `0x90` | down |
| `0x20` | mode |
| `0x48` | power (seen when switching off) |
| `0xE0` | clock (auto-off timer; remote only) |
| `0x78` | light ring (remote only) |

## Orange line — display (main board → panel), 11 bytes

| Byte | Meaning |
|---|---|
| 0–2 | Display digits, 7-segment. AUTO/ECO: set temperature without the point (`2 3 0` = 23.0 °C). FAN: fan speed in byte 1. While the auto-off timer is being set: H:MM |
| 3–5 | Auto-off time left, H M M as 7-segment (`0 4 5` = 0 h 45 min), when byte 9 has 0x60 |
| 6 | `0x14` together with the "Lb" warning |
| 7 | Warning digit, 7-segment: `0x7E` = **9** (unit tilted, error 9); `0x2F` = **b**, with byte 6 = `0x14` shown as **Lb** (low battery: voltage sag under a big load) |
| 8 | State: `0x02` on, `0x04` AUTO, `0x10` ECO, `0x40` FAN, `0x01` value being edited; `0x20` / `0x80` = change to ECO / FAN pending (~1.5 s) |
| 9 | Digit colour: `0x08` white, `0x04` blue (editing); `00` in FAN and standby; `0x02` with an error (warning icon?); `0x80` auto-off being set; `0x60` auto-off running |
| 10 | `0x08` dimmed (~10 s after the last touch), `0x10` display off (~65 s; digits and state then read 00); `0x01` set in AUTO and ECO but not FAN (compressor allowed? unverified) |

**Standby:** all zero except byte 10 = `0x08` (dimmed).
**Display off while running:** byte 10 = `0x18`, and the frame carries no mode or setpoint. Remember the
last state you saw.
**Light ring:** the orange frame has no light flag, so the ring state can only be tracked by counting toggles.

### 7-segment encoding

Bits: e = 0, d = 1, c = 2, g = 3, b = 4, f = 5, a = 6.

| Character | Byte | | Character | Byte |
|---|---|---|---|---|
| 0 | `77` | | 9 | `7E` |
| 1 | `14` | | L | `23` |
| 2 | `5B` | | b | `2F` |
| 3 | `5E` | | C | `63` |
| 4 | `3C` | | ° | `78` |
| 5 | `6E` | | P | `79` |
| 6 | `6F` | | F | `69` |
| 7 | `54` | | i | `01` |
| 8 | `7F` | | − | `08` |

Seen on the unit: 0–5, 9, L, i, b, C, °. The others follow from the bit map.

## Power-up setup screens

After every loss of 12 V power the unit asks three questions (User Manual p. 18). Up/down choose,
ON/OFF confirms. Orange bytes 0–2, with byte 8 = `0x02` only:

| Screen | Bytes 0–2 | Seen |
|---|---|---|
| max power " 12" (1.2 kW) | `00 14 5B` | yes |
| max power "2.0" (2.0 kW) | `00 5B 77` | from the segment map |
| battery " Li" | `00 23 01` | yes |
| battery " Pb" | `00 79 2F` | from the segment map |
| scale " °C" | `00 78 63` | yes |
| scale " °F" | `00 78 69` | from the segment map |

An automation that recognises these screens can answer them by itself after a power cut.

## Not seen yet

Error codes other than 9, MANUAL mode (long up/down in AUTO), Fahrenheit operation, setpoints outside
23.0–25.5 °C in the captures (the unit allows 16.0–31.0 °C in AUTO and 22.0–31.0 °C in ECO).
