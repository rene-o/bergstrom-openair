# Captures

Raw output of the listen-only tap (one `F,` line per frame: channel 0 = red/keys, 1 = orange/display, then
pulse widths in µs), decoded with `tools/jp3_decode.py`. Times in the `.notes` files are UTC.

| File | What happens |
|---|---|
| `2026-10-25-presses.log` (+ `.notes`) | Unit tilted (error 9), power-up setup screens 12 / Li / °C, then IR-remote presses: fan speeds, mode changes, setpoint steps, off |
| `2026-10-25-stream.log` (+ `.notes`) | Touch-panel presses: power on, setpoint, AUTO → ECO → FAN, fan speed, off |
| `2026-10-26-clock-light.log` | Auto-off timer being set with the remote's CLOCK key (0, 15, 30, 45 min …); no timestamps, line numbers instead |
