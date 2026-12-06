# Bergstrom OpenAir — IR remote

The simplest way to control the unit: an ESP32 with an IR LED, no opening of the unit. The drawback is
that IR gives no feedback. You don't know whether a press arrived or what the unit shows. Combine it with
the JP3 listening tap (PROTOCOL.md) if you want state.

## Codes

Standard **NEC** protocol, address **0x80**.

| Button | Command |
|---|---|
| power (ON/OFF) | `0x12` |
| mode | `0x04` |
| up | `0x06` |
| down | `0x09` |
| light (LED ring) | `0x1E` |
| clock (auto-off timer) | `0x07` (not tested by us) |

There is no swing command: the air direction on this unit is manual.

## Behaviour that matters for automation

- **The first press on a sleeping display only wakes it.** The display dims ~10 s after the last press
  and switches off after ~35 s.
- **Up/down:** after the wake press, the next press opens the setpoint (digits turn blue), and each
  further press changes it by **0.5 °C**. The value is taken over after a few seconds (blue → white).
- **Off takes two presses** (wake, then off). From standby, a **single** press switches on. An extra
  "wake" press then switches it straight back off.
- **Power and light are toggles**, so you need to know the current state.
- **Mode cycles** AUTO → ECO → FAN (ventilation) → AUTO. Ranges: AUTO 16.0–31.0 °C, ECO 22.0–31.0 °C,
  FAN speed 1–5. Temperatures move in 0.5 °C steps.
- Long press up/down in AUTO = MANUAL mode; long press ON/OFF = LED brightness (from the user manual).
- **Send presses on ~1.5 s ticks.** 0.5 s spacing lost presses.
- **One beep = one received press.** Useful when testing by ear.
- Our misses came from the IR receiver's position (in the panel): with no direct line of sight, it relies
  on a reflection, and a shower curtain drawn in front of the unit made every press arrive. Place the
  IR LED where the panel can see it.

## Example sequence

From OFF, ECO, 24 °C, light off, to ON, AUTO, 21 °C, light on:
power, mode × 3, down × 7, light. Check the result on the display.
