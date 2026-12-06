# Contributing

Findings from other units are the most valuable thing: open an issue with your unit (model, voltage,
year, display/panel version if visible), what you saw and how (capture, photo of the display, manual page).

Especially wanted:
- error codes other than 9 and their orange bytes;
- MANUAL mode (long up/down in AUTO), Fahrenheit, setpoints outside 23.0–25.5 °C, fan speeds in AUTO;
- the clock key and light-ring state;
- a built fail-safe relay for the wired control (docs/WIRING.md), or an ESPHome component.

Captures: the Uno's raw `F,` lines are fine as they are. They contain nothing personal.

Pull requests: keep the refusals in the Uno sketch (no fresh orange frame, panel busy, cooldown, missed slot).
