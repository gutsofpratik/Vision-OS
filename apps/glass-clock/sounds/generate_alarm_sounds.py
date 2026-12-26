#!/usr/bin/env python3
"""Generate the bundled Glass Clock alarm sounds.

All three tones are original compositions synthesised here from sine
partials -- no samples, no third-party or Apple sounds. Deterministic:
re-running reproduces byte-identical WAV files (44.1 kHz, 16-bit, mono).

  glass-dawn.wav   rising E-major arpeggio, soft glassy attack (default)
  glass-chime.wav  two struck-bell tones (inharmonic partials)
  glass-pulse.wav  four gentle pulses for a less melodic wake-up
  glass-ping.wav   one short volume-feedback ping (not an alarm)

The daemon repeats the file until Snooze/Dismiss (capped), so each file
is one short phrase with a clean fade in/out, not a full-length track.
"""
import math
import struct
import wave
from pathlib import Path

RATE = 44100
HERE = Path(__file__).resolve().parent


def render(seconds):
    return [0.0] * int(seconds * RATE)


def add_tone(buf, start, freq, dur, gain, partials=((1.0, 1.0),),
             attack=0.01, decay=3.0):
    """Add one enveloped tone: fast-ish attack, exponential decay."""
    n0 = int(start * RATE)
    n = int(dur * RATE)
    for i in range(n):
        idx = n0 + i
        if idx >= len(buf):
            break
        t = i / RATE
        env = min(1.0, t / attack) * math.exp(-decay * t / dur)
        # Short release so the phrase never clicks at the loop point.
        remain = dur - t
        if remain < 0.05:
            env *= remain / 0.05
        sample = 0.0
        for mult, amp in partials:
            sample += amp * math.sin(2.0 * math.pi * freq * mult * t)
        buf[idx] += gain * env * sample


def write_wav(name, buf, peak=0.72):
    loudest = max(abs(s) for s in buf) or 1.0
    scale = peak / loudest
    frames = b"".join(
        struct.pack("<h", int(max(-1.0, min(1.0, s * scale)) * 32767))
        for s in buf)
    with wave.open(str(HERE / name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(frames)
    print(f"{name}: {len(buf) / RATE:.2f}s")


def glass_dawn():
    buf = render(3.4)
    # E5 G#5 B5 E6, then a soft E5+B5 bed underneath the tail.
    notes = [(0.00, 659.25), (0.42, 830.61), (0.84, 987.77), (1.26, 1318.51)]
    for start, freq in notes:
        add_tone(buf, start, freq, 2.0, 0.55,
                 partials=((1.0, 1.0), (2.0, 0.35), (3.0, 0.10)),
                 attack=0.015, decay=2.6)
    add_tone(buf, 1.26, 329.63, 2.1, 0.18,
             partials=((1.0, 1.0), (2.0, 0.25)), attack=0.08, decay=2.0)
    return buf


def glass_chime():
    buf = render(3.8)
    # Struck bell: inharmonic partials, long decay. A5 then E6.
    partials = ((1.0, 1.0), (2.76, 0.55), (5.40, 0.28), (8.93, 0.12))
    add_tone(buf, 0.00, 880.00, 2.4, 0.50, partials=partials,
             attack=0.004, decay=2.2)
    add_tone(buf, 0.90, 1318.51, 2.6, 0.45, partials=partials,
             attack=0.004, decay=2.2)
    return buf


def glass_pulse():
    buf = render(2.6)
    for i in range(4):
        add_tone(buf, i * 0.55, 880.00, 0.45, 0.55,
                 partials=((1.0, 1.0), (2.0, 0.20)),
                 attack=0.02, decay=1.6)
    return buf


def glass_ping():
    # Single 0.22 s blip for volume feedback (shell playEarcon
    # "volume"): one struck tone, fast decay, no repeats.
    buf = render(0.22)
    add_tone(buf, 0.0, 1046.50, 0.22, 0.55,
             partials=((1.0, 1.0), (2.0, 0.18)), attack=0.004,
             decay=3.2)
    return buf


if __name__ == "__main__":
    write_wav("glass-dawn.wav", glass_dawn())
    write_wav("glass-chime.wav", glass_chime())
    write_wav("glass-pulse.wav", glass_pulse())
    write_wav("glass-ping.wav", glass_ping())
