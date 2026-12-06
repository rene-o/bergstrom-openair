# Bergstrom OpenAir — open control and protocol

Reverse-engineered control of the **Bergstrom OpenAir** 12 V roof air conditioner (campervans, trucks):

- **The JP3 link** between the touch panel and the main board, decoded: 9600 baud UART with CRC-16/MODBUS;
  keys, display digits, mode, setpoint, fan speed, auto-off timer, error 9 and the "Lb" low-battery
  warning, the power-up setup screens. As far as we know, this was not published anywhere before.
- **Wired control with an Arduino Uno**, live in our van since October 2026: the Uno passes the panel's
  keys through and adds its own in the panel's time slot, so presses arrive reliably and you can read
  back what the display shows.
- **The IR remote codes** (NEC) and the button behaviour you need to automate them.

Found on a 2018 Citroën Jumper campervan. Built for Home Assistant, but nothing here depends on it.

| Path | What |
|---|---|
| [docs/PROTOCOL.md](docs/PROTOCOL.md) | JP3 physical layer, framing, key and display bytes, 7-segment map, setup screens |
| [docs/WIRING.md](docs/WIRING.md) | Wired control with an Uno: diagram, serial interface, what failed, rollback, fail-safe idea |
| [docs/IR_REMOTE.md](docs/IR_REMOTE.md) | NEC codes and button behaviour (wake press, two presses for off, 0.5 °C steps) |
| `firmware/jp3_uno/` | Arduino Uno sketch: capture both lines, inject keys |
| `tools/jp3_decode.py` | Decode captures or the live Uno stream into keys and display states |
| `samples/` | Three real captures with notes (power-up setup, error 9, modes, setpoint, fan, auto-off timer) |

## Quick start

```sh
python3 tools/jp3_decode.py samples/2026-10-25-stream.log
```

```
12:54:58.602 KEY power (in standby) (touch format)
12:54:59.057 auto 23.0 °C [flag01]
12:56:35.831 auto 23.5 °C [editing] [flag01]
12:56:39.843 eco 23.5 °C [flag01]
...
```

## Three levels of integration

1. **IR only** (no opening): an ESP32 + IR LED sends the remote codes. Cheap, but no feedback.
2. **Listen only** (open the unit once): tap both JP3 lines through 4.53 kΩ into a 5 V input and decode.
   You see exactly what the display shows. Combine with IR for control with feedback.
3. **Wired control** (cut one wire): the Uno sits in the key line and presses keys itself. Most reliable,
   but **if the Uno stops, the panel is cut off and the AC beeps** until it runs again. Read the warning in
   [docs/WIRING.md](docs/WIRING.md) first.

## Safety and disclaimer

Independent work, not affiliated with or endorsed by Bergstrom. Opening the unit may affect your warranty.
Disconnect 12 V power before working inside it. The red key line is weakly driven: never load it
(13.6 kΩ to GND was enough to make the unit beep). Everything is observed on one unit and may differ on
yours. Use at your own risk.

## Contributing

Other OpenAir units, firmware versions, error codes, MANUAL mode, Fahrenheit, a built fail-safe relay or an
ESPHome component are all very welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Code: MIT ([LICENSE](LICENSE)). Documentation and captures: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
