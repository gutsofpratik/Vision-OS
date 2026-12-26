# Bundled alarm sounds

Original tones for Glass Clock alarms, synthesised from sine partials by
`generate_alarm_sounds.py` (stdlib only, deterministic — re-running it
reproduces these WAVs byte-for-byte). No samples and no third-party or
Apple sounds; same MIT licence as the repo.

- `glass-dawn.wav` — rising E-major arpeggio (default)
- `glass-chime.wav` — two struck-bell tones
- `glass-pulse.wav` — four gentle pulses
- `glass-ping.wav` — one 0.22 s volume-feedback ping (shell, not an alarm)

44.1 kHz, 16-bit, mono, ~3 s each. glass-alarmd repeats the selected
tone until Snooze/Dismiss (5-minute cap), so each file is one phrase.
Installed to `share/glass-clock/sounds/` by `../daemon/CMakeLists.txt`;
selection/volume live in Clock's Alarms pane (`settings.json`
`alarmSound`/`alarmVolume`, shared format in `../src/alarmstore.h`).
