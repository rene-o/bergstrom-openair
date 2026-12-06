# Wired control with an Arduino Uno

> **Read this first.** In this design the panel's key wire is **cut**, and an Arduino Uno sits between
> the panel and the main board. **If the Uno is not running** (reset, flashing, power loss, crash), the
> panel is cut off from the main board and **the AC beeps until the Uno runs again**. A watchdog restarts
> a hung sketch after 250 ms. A relay that reconnects the wire whenever the Uno is down is described
> below but **not built yet**. Keep the rollback steps at hand, and only do this if you are comfortable
> working inside the unit. Everything here is at your own risk.

## What it does

- Listens to both JP3 data lines and streams every frame (raw pulse widths) over serial at 115200 baud.
- Passes the panel's key line through to the main board, edge by edge, in well under 10 µs.
- On a serial command, sends its own key frame **in the panel's slot**, ~51 ms after an orange frame,
  instead of the panel's idle frame. To the main board it looks exactly like a panel press.
- Touches on the panel and the IR remote keep working as before.

## Diagram

```
 DISPLAY / TOUCH PANEL                                           MAIN BOARD
 (IR receiver for the remote)                                    (JP3, JP6)

 red  (JP3 pin 2, keys) ──●── splice                 Wago ────── red  (JP3 pin 2)
                          │                            │
                          └── 4.53 kΩ ──► Uno D2       └──────── Uno D5 (drives it, push-pull, no resistor)

 orange (JP3 pin 3, display) ──────●───────────────────────────── orange (JP3 pin 3)   (unchanged)
                                   └── 4.53 kΩ ──► Uno D3

 other JP3 wires (incl. GND) ──────────────────────────────────── unchanged

                                     white pins next to JP6 (5 V, GND) ──► Uno 5V, Uno GND

 Uno TX (D1) / RX (D0), 115200 baud ──► your bridge: USB, or an ESP32 through a 5 V → 3.3 V divider on TX
```

Path: panel red → Uno D2 → (Uno copies every edge) → Uno D5 → main-board red.

## Parts

- Arduino Uno (or another 5 V ATmega328P board at 16 MHz; the bit timing uses Timer1).
- 4.53 kΩ resistors for the two listening taps. Any value around 4.7 kΩ should do; keep the load on the
  red line tiny.
- A lever connector (Wago 221) or solder splice for main-board red + D5.
- Optional: an ESP32 for Wi-Fi. The Uno's 5 V TX goes to the ESP32's RX through a divider (we use
  4.53 kΩ over 9.06 kΩ to GND). ESP32 TX → Uno RX works directly.

## Serial interface (115200 baud)

The Uno prints:

| Line | Meaning |
|---|---|
| `V,<version>,...` | start-up |
| `F,<ch>,<t0_us>,<level>,<w1>,<w2>,...` | one frame: channel 0 = red (keys), 1 = orange (display); pulse widths in µs after an idle gap ≥ 2 ms. Decode with `tools/jp3_decode.py` |
| `S,<ch>,level=..,edges=..,frames=..,dropped=..` | status every 2 s |
| `I,<key>,<n>` | own key frame sent (twice per press, in consecutive slots) |
| `O,<1/0>` | own frame read back on D2 and decoded (1) or not (0) |
| `E,<reason>` | command refused: `unknown`, `busy`, `no_orange`, `panel_busy` (panel used in the last 1 s), `cooldown` (1 s after the previous press), `slot_or_safety` (slot missed) |

The Uno accepts `K,<key>\n` with key = `up`, `down`, `mode`, `power`, `power_standby`, `clock`, `light`.
Up, down, mode and power-from-standby are sent in the touch format; power, clock and light in the remote
format (see PROTOCOL.md).

**Pace presses about 2 s apart** and check the display after each one. The unit behaves like a person is
pressing: the first press wakes a sleeping display, the next opens the setpoint, and each further press
changes it by 0.5 °C. Power and light are toggles.

## What did not work (save yourself the time)

1. **Open-drain output in line:** with D5 released, the main-board side of the red line floats (no
   pull-up there) and the AC beeps.
2. **Red left joined, D5 tapped in parallel:** through 4.53 kΩ D5 could not pull the line low. Connected
   directly it could, but the main board **ignored frames outside the panel's slot** (tried +36 ms and
   +85–125 ms after orange).
3. **Push-pull output with red still joined:** D5 holds the line high and blocks the panel (~1 min in our
   test; no error stored). **Never run the in-line firmware with red still joined.**

## Rollback (about a minute; the unit must be down)

1. Pull main-board red and D5 apart. Join the panel red to the main-board red again.
2. Flash the listen-only build (`#define PARALLEL 1` and `#define OUT_OPEN_DRAIN 1`) or simply remove the
   Uno. D5 is then released and harmless.

## Fail-safe relay (not built yet)

A 5 V relay module whose **normally-closed** contact joins panel red to main-board red, with the coil
driven by an Uno pin that the sketch switches on only while it runs. Relay energised: the line goes
through the Uno. Relay off (Uno dead or unpowered): panel connected directly, as from the factory. If you
build it, please share the result.

## Bench testing

Before opening the unit, we fed fake orange and red frames into D3/D2 from a second microcontroller
through 4.53 kΩ and read D5. About 1,150 frames passed through clean; one `up` gave exactly two key
frames in consecutive slots; the panel-busy, cooldown and missed-slot refusals all worked. Do the same
before you cut anything.
