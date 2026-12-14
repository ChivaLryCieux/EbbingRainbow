"""Procedural DSP Soundscape & Mechanical SFX Generator for Lvl_Recycle (UE 5.8).

Generates 26 original 48 kHz 16-bit PCM WAV stems:
  Stereo 2D / Ambience:
    1. SW_Recycle_Wind_Bed.wav       (24s seamless loop)
    2. SW_Recycle_Wind_Gust.wav      (16s seamless loop)
    3. SW_Recycle_Distant_Mech.wav   (6.5s one-shot)
    4. SW_Recycle_Command_Confirm.wav (0.45s one-shot)
    5. SW_Recycle_Command_Reject.wav  (0.35s one-shot)
  Mono 3D Spatialized:
    6. SW_Recycle_Drone_Rotor.wav    (4.0s seamless loop)
    7. SW_Recycle_Winch_Spool.wav    (3.0s seamless loop)
    8. SW_Recycle_Hook_Latch.wav     (0.9s one-shot)
    9. SW_Recycle_Hook_Release.wav   (0.7s one-shot)
   10. SW_Recycle_Cargo_Impact.wav   (0.8s one-shot)
   11. SW_Recycle_Beacon_Pulse.wav   (4.0s seamless loop)
   12. SW_Recycle_Scan_Pulse.wav     (1.4s one-shot, stereo)
   13. SW_Recycle_Enemy_Lock.wav     (1.2s one-shot, mono 3D)
   14. SW_Recycle_Enemy_Fire.wav     (0.55s one-shot, mono 3D)
   15. SW_Recycle_Enemy_Explode.wav  (1.4s one-shot, mono 3D)
   16. SW_Recycle_Extract_Alarm.wav  (3.0s one-shot, stereo)
  Cold Bleak BGM & Stealth 3D Stems:
   17. SW_Recycle_BGM_Desolation.wav (32.0s seamless loop, stereo)
   18. SW_Recycle_BGM_Dread.wav      (16.0s seamless loop, stereo)
   19. SW_Recycle_BGM_Elegy.wav      (14.0s one-shot, stereo)
   20. SW_Recycle_Portal_Hum.wav     (12.0s seamless loop, mono 3D)
   21. SW_Recycle_Enemy_Hum.wav      (6.0s seamless loop, mono 3D)
   22. SW_Recycle_Spotted_Sting.wav  (2.4s one-shot, stereo)
   23–26. SW_Field_{Vane,Relay,Reel,Arc}.wav (spatial mono, --field-only)

Usage:
    uv run --no-project --with numpy --with scipy python Scripts/Recycle/generate_recycle_sfx.py
"""

from __future__ import annotations

import os
import sys
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Common"))
from _project_paths import proj_path

SR = 48000
SEED = 20261209
OUT_DIR = proj_path("Content", "Audio", "Recycle", "Source")


def _butter_bandpass(data: np.ndarray, low: float, high: float, order: int = 3) -> np.ndarray:
    nyq = 0.5 * SR
    lo = max(10.0, low) / nyq
    hi = min(nyq - 50.0, high) / nyq
    sos = signal.butter(order, [lo, hi], btype="bandpass", output="sos")
    return signal.sosfilt(sos, data)


def _butter_lowpass(data: np.ndarray, cutoff: float, order: int = 3) -> np.ndarray:
    nyq = 0.5 * SR
    sos = signal.butter(order, min(nyq - 50.0, cutoff) / nyq, btype="lowpass", output="sos")
    return signal.sosfilt(sos, data)


def _loop_crossfade(arr: np.ndarray, fade_sec: float = 1.5) -> np.ndarray:
    """Wrap-crossfade tail into head for click-free seamless loops."""
    n_fade = min(int(fade_sec * SR), arr.shape[0] // 3)
    if n_fade <= 0:
        return arr
    t = np.linspace(0.0, 1.0, n_fade, dtype=np.float64)
    fade_in = np.sin(0.5 * np.pi * t)
    fade_out = np.cos(0.5 * np.pi * t)
    if arr.ndim == 2:
        fade_in = fade_in[:, None]
        fade_out = fade_out[:, None]
    out = arr.copy()
    head = arr[:n_fade]
    tail = arr[-n_fade:]
    out[:n_fade] = head * fade_in + tail * fade_out
    return out[:-n_fade]


def _normalize_and_save(path: str, data: np.ndarray, peak: float = 0.72) -> None:
    arr = np.asarray(data, dtype=np.float64)
    max_val = float(np.max(np.abs(arr)))
    if max_val > 1e-9:
        arr = arr / max_val * peak
    arr = np.tanh(arr * 1.05) / np.tanh(1.05) * peak
    pcm = np.clip(arr * 32767.0, -32768.0, 32767.0).astype(np.int16)
    wavfile.write(path, SR, pcm)
    ch = 1 if pcm.ndim == 1 else pcm.shape[1]
    dur = pcm.shape[0] / float(SR)
    print(f"[RecycleSFX] wrote {os.path.basename(path)} ({ch}ch, {dur:.2f}s)")


def make_wind_bed(rng: np.random.Generator) -> np.ndarray:
    dur = 25.5
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Stereo uncorrelated noise bases
    noise_l = rng.standard_normal(n)
    noise_r = rng.standard_normal(n)

    # Layer 1: Deep brownian valley floor rumble (35-140 Hz)
    rumble_l = _butter_bandpass(noise_l, 35.0, 140.0, order=2)
    rumble_r = _butter_bandpass(noise_r, 35.0, 140.0, order=2)

    # Layer 2: Moving mid-band valley air rush (190-680 Hz) with slow stereo pan swell
    air_l = _butter_bandpass(noise_l, 190.0, 680.0, order=3)
    air_r = _butter_bandpass(noise_r, 200.0, 720.0, order=3)
    swell_l = 0.65 + 0.35 * np.sin(2.0 * np.pi * (t / 8.0) + 0.3)
    swell_r = 0.65 + 0.35 * np.sin(2.0 * np.pi * (t / 8.0) + 1.9)

    # Layer 3: Pine needle rustle (1600-5200 Hz) gently modulated
    pine_l = _butter_bandpass(noise_l, 1600.0, 5200.0, order=2) * (0.45 + 0.55 * (0.5 + 0.5 * np.sin(2.0 * np.pi * t / 6.0)))
    pine_r = _butter_bandpass(noise_r, 1700.0, 5400.0, order=2) * (0.45 + 0.55 * (0.5 + 0.5 * np.sin(2.0 * np.pi * t / 6.0 + 1.1)))

    left = rumble_l * 2.2 + air_l * swell_l * 1.15 + pine_l * 0.22
    right = rumble_r * 2.2 + air_r * swell_r * 1.15 + pine_r * 0.22
    stereo = np.stack([left, right], axis=1)
    return _loop_crossfade(stereo, fade_sec=1.5)


def make_wind_gust(rng: np.random.Generator) -> np.ndarray:
    dur = 17.5
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR
    noise_l = rng.standard_normal(n)
    noise_r = rng.standard_normal(n)

    # Sweeping ridge whistle (3 bands blended dynamically)
    b1_l = _butter_bandpass(noise_l, 320.0, 560.0, order=4)
    b1_r = _butter_bandpass(noise_r, 340.0, 580.0, order=4)
    b2_l = _butter_bandpass(noise_l, 620.0, 1150.0, order=4)
    b2_r = _butter_bandpass(noise_r, 640.0, 1180.0, order=4)
    b3_l = _butter_bandpass(noise_l, 1800.0, 4800.0, order=2)
    b3_r = _butter_bandpass(noise_r, 1800.0, 4800.0, order=2)

    mod1 = 0.5 + 0.5 * np.sin(2.0 * np.pi * t / 5.3 + 0.2)
    mod2 = 0.5 + 0.5 * np.sin(2.0 * np.pi * t / 3.9 + 1.8)
    left = b1_l * (1.2 + 0.9 * mod1) + b2_l * (0.4 + 1.1 * mod2) + b3_l * 0.35
    right = b1_r * (1.2 + 0.9 * mod2) + b2_r * (0.4 + 1.1 * mod1) + b3_r * 0.35
    stereo = np.stack([left, right], axis=1)
    return _loop_crossfade(stereo, fade_sec=1.5)


def make_distant_mech(rng: np.random.Generator) -> np.ndarray:
    dur = 6.5
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Distant industrial horn / orbital structural groan (D1 = 36.7 Hz, A1 = 55 Hz, F2 = 87.3 Hz)
    env = np.exp(-0.5 * ((t - 1.6) / 0.95) ** 2) * (1.0 - np.exp(-t * 2.5))
    pitch_sag = 1.0 - 0.035 * (t / dur)
    f0 = 55.0 * pitch_sag
    phase = 2.0 * np.pi * np.cumsum(f0) / SR
    tone = (
        0.55 * np.sin(phase)
        + 0.35 * np.sin(2.0 * phase + 0.4)
        + 0.22 * np.sin(3.0 * phase + 0.9)
        + 0.16 * np.sin(1.498 * phase)  # fifth
    )
    grit = _butter_bandpass(rng.standard_normal(n), 90.0, 420.0, order=2) * 0.35
    dry = (tone + grit) * env

    # Valley slapback echo
    echo1 = np.zeros_like(dry)
    echo2 = np.zeros_like(dry)
    d1, d2 = int(0.42 * SR), int(1.05 * SR)
    echo1[d1:] = _butter_lowpass(dry[:-d1], 550.0) * 0.42
    echo2[d2:] = _butter_lowpass(dry[:-d2], 320.0) * 0.24

    left = dry * 0.9 + echo1 * 0.45 + echo2 * 0.85
    right = dry * 0.75 + echo1 * 0.85 + echo2 * 0.45
    fade = np.minimum(1.0, (dur - t) / 0.5)
    return np.stack([left * fade, right * fade], axis=1)


def make_command_confirm(rng: np.random.Generator) -> np.ndarray:
    dur = 0.45
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Crisp two-step telemetry chirp (880 Hz -> 1320 Hz) + radio click
    sig = np.zeros(n, dtype=np.float64)
    p1 = (t < 0.085)
    sig[p1] += np.sin(2.0 * np.pi * 880.0 * t[p1]) * np.exp(-t[p1] * 28.0) * 0.65
    p2 = (t >= 0.075) & (t < 0.28)
    t2 = t[p2] - 0.075
    sig[p2] += (np.sin(2.0 * np.pi * 1318.5 * t2) + 0.3 * np.sin(2.0 * np.pi * 2637.0 * t2)) * np.exp(-t2 * 18.0) * 0.75

    squelch = _butter_bandpass(rng.standard_normal(n), 1800.0, 5200.0, order=2) * np.exp(-t * 24.0) * 0.22
    mono = (sig + squelch) * np.minimum(1.0, (dur - t) / 0.04)
    return np.stack([mono, mono], axis=1)


def make_command_reject(rng: np.random.Generator) -> np.ndarray:
    dur = 0.35
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR
    sig = np.zeros(n, dtype=np.float64)

    for start in (0.0, 0.13):
        mask = (t >= start) & (t < start + 0.10)
        tl = t[mask] - start
        pulse = (np.sin(2.0 * np.pi * 220.0 * tl) + 0.5 * np.sin(2.0 * np.pi * 311.0 * tl)) * np.exp(-tl * 22.0)
        sig[mask] += pulse * 0.7

    noise = _butter_bandpass(rng.standard_normal(n), 400.0, 1400.0, order=2) * np.exp(-t * 16.0) * 0.15
    mono = (sig + noise) * np.minimum(1.0, (dur - t) / 0.03)
    return np.stack([mono, mono], axis=1)


def make_drone_rotor(rng: np.random.Generator) -> np.ndarray:
    # Exact harmonic loop over 4.0s (multiples of 0.25 Hz)
    dur = 4.5
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Ducted quad-rotor fundamental 112 Hz + slight blade beat 4 Hz
    beat = 1.0 + 0.12 * np.sin(2.0 * np.pi * 3.5 * t)
    hum = (
        0.55 * np.sin(2.0 * np.pi * 112.0 * t)
        + 0.35 * np.sin(2.0 * np.pi * 224.0 * t + 0.3)
        + 0.18 * np.sin(2.0 * np.pi * 336.0 * t + 0.7)
        + 0.08 * np.sin(2.0 * np.pi * 448.0 * t)
    ) * beat

    air = _butter_bandpass(rng.standard_normal(n), 280.0, 1450.0, order=2) * (0.45 + 0.15 * beat)
    mono = hum * 0.65 + air * 0.55
    return _loop_crossfade(mono, fade_sec=0.5)


def make_winch_spool(rng: np.random.Generator) -> np.ndarray:
    dur = 3.5
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Electric servo whine (520 Hz + 1040 Hz)
    servo = 0.45 * np.sin(2.0 * np.pi * 520.0 * t) + 0.22 * np.sin(2.0 * np.pi * 1040.0 * t)

    # Mechanical ratchet clicks at 12 Hz
    ratchet_env = np.maximum(0.0, np.sin(2.0 * np.pi * 12.0 * t)) ** 12
    click_noise = _butter_bandpass(rng.standard_normal(n), 1400.0, 4200.0, order=2) * ratchet_env * 1.4

    # Cable steel friction
    cable_hiss = _butter_bandpass(rng.standard_normal(n), 700.0, 2600.0, order=2) * 0.45
    mono = servo * 0.55 + click_noise + cable_hiss
    return _loop_crossfade(mono, fade_sec=0.5)


def make_hook_latch(rng: np.random.Generator) -> np.ndarray:
    dur = 0.90
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Heavy metallic magnetic clamp clank + resonant body thud
    thud = np.sin(2.0 * np.pi * (145.0 - 55.0 * np.minimum(1.0, t * 8.0)) * t) * np.exp(-t * 18.0) * 0.9
    clank = (
        0.5 * np.sin(2.0 * np.pi * 740.0 * t)
        + 0.4 * np.sin(2.0 * np.pi * 1190.0 * t)
        + 0.3 * np.sin(2.0 * np.pi * 1840.0 * t)
    ) * np.exp(-t * 22.0)
    transient = _butter_bandpass(rng.standard_normal(n), 900.0, 5500.0, order=2) * np.exp(-t * 35.0) * 0.8

    # Lock chirp at t=0.14s
    chirp = np.zeros(n, dtype=np.float64)
    mask = t >= 0.14
    tc = t[mask] - 0.14
    chirp[mask] = np.sin(2.0 * np.pi * 1560.0 * tc) * np.exp(-tc * 16.0) * 0.35

    mono = (thud + clank + transient + chirp) * np.minimum(1.0, (dur - t) / 0.05)
    return mono


def make_hook_release(rng: np.random.Generator) -> np.ndarray:
    dur = 0.70
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Pneumatic hiss + metallic unlatch click
    hiss = _butter_bandpass(rng.standard_normal(n), 1800.0, 7200.0, order=2) * np.exp(-t * 8.5) * 0.75
    clack = (0.5 * np.sin(2.0 * np.pi * 520.0 * t) + 0.4 * np.sin(2.0 * np.pi * 980.0 * t)) * np.exp(-t * 32.0) * 0.8
    mono = (hiss + clack) * np.minimum(1.0, (dur - t) / 0.05)
    return mono


def make_cargo_impact(rng: np.random.Generator) -> np.ndarray:
    dur = 0.80
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Heavy low thud + damped steel container ring
    freq = 95.0 - 45.0 * np.minimum(1.0, t * 10.0)
    thud = np.sin(2.0 * np.pi * freq * t) * np.exp(-t * 14.0) * 1.0
    ring = (
        0.4 * np.sin(2.0 * np.pi * 310.0 * t)
        + 0.25 * np.sin(2.0 * np.pi * 695.0 * t)
    ) * np.exp(-t * 12.0)
    crunch = _butter_bandpass(rng.standard_normal(n), 250.0, 2800.0, order=2) * np.exp(-t * 24.0) * 0.7
    mono = (thud + ring + crunch) * np.minimum(1.0, (dur - t) / 0.06)
    return mono


def make_beacon_pulse(rng: np.random.Generator) -> np.ndarray:
    # Exactly 4.0s loop with 2.0s sonar interval (ping at t=0.15s and t=2.15s)
    dur = 4.0
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Subtle sub-harmonic generator hum (D2 = 73.416 Hz -> integer cycles over 4s: 293.66 -> use 73.5 Hz = 294 cycles)
    hum = 0.28 * np.sin(2.0 * np.pi * 73.5 * t) + 0.14 * np.sin(2.0 * np.pi * 147.0 * t)
    air = _butter_bandpass(rng.standard_normal(n), 140.0, 520.0, order=2) * 0.08

    ping = np.zeros(n, dtype=np.float64)
    for center in (0.15, 2.15):
        mask = t >= center
        tp = t[mask] - center
        # Clean D5 (587.33 Hz) + A5 (880 Hz) extraction sonar ping
        p = (0.75 * np.sin(2.0 * np.pi * 587.33 * tp) + 0.30 * np.sin(2.0 * np.pi * 880.0 * tp)) * np.exp(-tp * 3.8)
        attack = np.minimum(1.0, tp / 0.012)
        ping[mask] += p * attack

    mono = hum + air + ping * 0.85
    # Gentle edge smoothing at t=0/4s (hum is exact integer cycles)
    edge = int(0.01 * SR)
    fade = np.linspace(0.0, 1.0, edge)
    mono[:edge] *= fade
    mono[-edge:] *= fade[::-1]
    return mono


def make_scan_pulse(rng: np.random.Generator) -> np.ndarray:
    dur = 1.4
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Low sub-bass sonar thump + rising resonant telemetry sweep
    thump_freq = 120.0 * np.exp(-t * 6.0) + 42.0
    thump = np.sin(2.0 * np.pi * np.cumsum(thump_freq) / SR) * np.exp(-t * 5.2) * 0.9

    sweep_freq = 360.0 + 1350.0 * (t / dur) ** 1.3
    sweep = np.sin(2.0 * np.pi * np.cumsum(sweep_freq) / SR) * np.exp(-t * 2.1) * (1.0 - np.exp(-t * 40.0)) * 0.45

    echo = np.zeros_like(sweep)
    d = int(0.32 * SR)
    echo[d:] = _butter_lowpass(sweep[:-d], 1400.0) * 0.38

    air = _butter_bandpass(rng.standard_normal(n), 800.0, 3400.0, order=2) * np.exp(-t * 7.0) * 0.25
    left = thump + sweep * 0.9 + echo * 0.55 + air
    right = thump + sweep * 0.8 + echo * 0.85 + air
    fade = np.minimum(1.0, (dur - t) / 0.08)
    return np.stack([left * fade, right * fade], axis=1)


def make_enemy_lock(rng: np.random.Generator) -> np.ndarray:
    dur = 1.2
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Accelerating rising-pitch mechanical lock whine (500 -> 1800 Hz)
    u = t / dur
    freq = 500.0 + 1300.0 * (u ** 1.65)
    phase = 2.0 * np.pi * np.cumsum(freq) / SR
    pulse_rate = 6.0 + 18.0 * u
    gate = 0.55 + 0.45 * np.sin(2.0 * np.pi * np.cumsum(pulse_rate) / SR)
    tone = (0.65 * np.sin(phase) + 0.25 * np.sin(2.0 * phase)) * gate
    env = (0.35 + 0.65 * u) * np.minimum(1.0, (dur - t) / 0.04) * np.minimum(1.0, t / 0.02)
    return tone * env


def make_enemy_fire(rng: np.random.Generator) -> np.ndarray:
    dur = 0.55
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Crisp rail/plasma crack + punch
    freq = 680.0 * np.exp(-t * 24.0) + 115.0
    zap = np.sin(2.0 * np.pi * np.cumsum(freq) / SR) * np.exp(-t * 11.0) * 0.9
    crack = _butter_bandpass(rng.standard_normal(n), 900.0, 6200.0, order=2) * np.exp(-t * 26.0) * 0.95
    tail = _butter_bandpass(rng.standard_normal(n), 220.0, 900.0, order=2) * np.exp(-t * 9.0) * 0.45
    return (zap + crack + tail) * np.minimum(1.0, (dur - t) / 0.04)


def make_enemy_explode(rng: np.random.Generator) -> np.ndarray:
    dur = 1.4
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Heavy sub detonation + metallic debris crackle
    boom_freq = 140.0 * np.exp(-t * 6.5) + 38.0
    boom = np.sin(2.0 * np.pi * np.cumsum(boom_freq) / SR) * np.exp(-t * 3.8) * 1.1
    blast = _butter_lowpass(rng.standard_normal(n), 650.0, order=2) * np.exp(-t * 4.2) * 1.0
    shrapnel = _butter_bandpass(rng.standard_normal(n), 1400.0, 5800.0, order=2) * np.exp(-t * 6.0) * 0.65
    spark = np.sin(2.0 * np.pi * 880.0 * t) * np.exp(-t * 14.0) * 0.25
    return (boom + blast + shrapnel + spark) * np.minimum(1.0, (dur - t) / 0.08)


def make_extract_alarm(rng: np.random.Generator) -> np.ndarray:
    dur = 3.0
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Deep industrial orbital klaxon (two slow heavy horn swells with canyon reverb)
    dry = np.zeros(n, dtype=np.float64)
    for start in (0.05, 1.35):
        mask = (t >= start) & (t < start + 0.95)
        tl = t[mask] - start
        env = np.minimum(1.0, tl / 0.08) * np.minimum(1.0, (0.95 - tl) / 0.22)
        f0 = 146.83 * (1.0 - 0.06 * tl)  # D3 dropping slightly
        ph = 2.0 * np.pi * np.cumsum(f0) / SR
        horn = 0.55 * np.sin(ph) + 0.35 * np.sin(2.0 * ph) + 0.22 * np.sin(3.0 * ph) + 0.14 * np.sin(1.498 * ph)
        dry[mask] += horn * env

    echo1 = np.zeros_like(dry)
    d1 = int(0.38 * SR)
    echo1[d1:] = _butter_lowpass(dry[:-d1], 750.0) * 0.42
    left = dry * 0.9 + echo1 * 0.45
    right = dry * 0.8 + echo1 * 0.85
    fade = np.minimum(1.0, (dur - t) / 0.10)
    return np.stack([left * fade, right * fade], axis=1)


def _cold_reverb(stereo: np.ndarray, decay: float = 0.72) -> np.ndarray:
    """Multi-tap dark canyon / frozen hall reverb for stereo signals."""
    n = stereo.shape[0]
    wet = np.zeros_like(stereo, dtype=np.float64)
    taps = [
        (0.067, 0.36, 0.22),
        (0.113, 0.20, 0.34),
        (0.181, 0.28, 0.25),
        (0.277, 0.16, 0.26),
        (0.419, 0.21, 0.14),
        (0.613, 0.12, 0.19),
    ]
    for delay_sec, g_l, g_r in taps:
        d = int(delay_sec * SR)
        if d < n:
            wet[d:, 0] += stereo[:-d, 0] * g_l * decay + stereo[:-d, 1] * (g_r * 0.45 * decay)
            wet[d:, 1] += stereo[:-d, 1] * g_r * decay + stereo[:-d, 0] * (g_l * 0.45 * decay)
    wet[:, 0] = _butter_lowpass(wet[:, 0], 1450.0, order=2)
    wet[:, 1] = _butter_lowpass(wet[:, 1], 1450.0, order=2)
    return stereo * 0.72 + wet * 0.58


def _bowed_note(rng: np.random.Generator, t: np.ndarray, freq: float, vib_rate: float = 3.8, vib_depth: float = 0.004) -> np.ndarray:
    """Warm dark bowed contrabass/cello timbre using damped harmonics + bow rosin texture."""
    inst_freq = freq * (1.0 + vib_depth * np.sin(2.0 * np.pi * vib_rate * t))
    ph = 2.0 * np.pi * np.cumsum(inst_freq) / SR
    body = (
        0.72 * np.sin(ph)
        + 0.34 * np.sin(2.0 * ph + 0.3)
        + 0.18 * np.sin(3.0 * ph + 0.7)
        + 0.09 * np.sin(4.0 * ph)
        + 0.04 * np.sin(5.0 * ph)
    )
    rosin = _butter_bandpass(rng.standard_normal(t.shape[0]), max(140.0, freq * 1.4), min(3200.0, freq * 6.5), order=2)
    return _butter_lowpass(body + rosin * 0.06, min(1900.0, freq * 7.5), order=2)


def make_bgm_desolation(rng: np.random.Generator) -> np.ndarray:
    """32s seamless loop: deep D-Phrygian sub-bass drone, frozen cello swells & icy solitude."""
    dur = 33.5
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # D1 (36.71 Hz) sub foundation + D2 (73.42 Hz) & A2 (110.0 Hz) bowed strings
    d1 = (0.75 * np.sin(2.0 * np.pi * 36.71 * t) + 0.25 * np.sin(2.0 * np.pi * 73.42 * t)) * (0.82 + 0.18 * np.sin(2.0 * np.pi * t / 11.0))
    d2_l = _bowed_note(rng, t, 73.42, 3.2, 0.003) * (0.55 + 0.45 * np.sin(2.0 * np.pi * t / 16.0))
    d2_r = _bowed_note(rng, t, 73.49, 3.5, 0.0035) * (0.55 + 0.45 * np.sin(2.0 * np.pi * t / 16.0 + 0.9))

    # A2 fifth bed + haunting Eb2 (77.78 Hz) Phrygian tension swell in middle
    a2 = _bowed_note(rng, t, 110.0, 4.1, 0.004) * (0.28 + 0.35 * np.maximum(0.0, np.sin(2.0 * np.pi * t / 21.0 + 0.6)))
    eb2 = _bowed_note(rng, t, 77.78, 2.9, 0.0045) * (0.38 * np.exp(-((t - 16.5) ** 2) / 36.0))

    # Sparse high crystalline D4/F4 icy breath
    ice_l = _butter_bandpass(rng.standard_normal(n), 540.0, 920.0, order=3) * 0.14 * (0.5 + 0.5 * np.sin(2.0 * np.pi * t / 13.0))
    ice_r = _butter_bandpass(rng.standard_normal(n), 560.0, 960.0, order=3) * 0.14 * (0.5 + 0.5 * np.sin(2.0 * np.pi * t / 13.0 + 1.4))

    left = d1 * 0.65 + d2_l * 0.55 + a2 * 0.42 + eb2 * 0.40 + ice_l
    right = d1 * 0.65 + d2_r * 0.55 + a2 * 0.38 + eb2 * 0.45 + ice_r
    stereo = _cold_reverb(np.stack([left, right], axis=1), decay=0.80)
    return _loop_crossfade(stereo, fade_sec=1.5)


def make_bgm_dread(rng: np.random.Generator) -> np.ndarray:
    """16s seamless loop: oppressive heartbeat sub-thumps, dissonant cello tremolo & stalker pressure."""
    dur = 17.5
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # ~52 BPM double-thump pulse (every ~1.15s)
    beat = np.zeros(n, dtype=np.float64)
    period = 1.1538
    pos = 0.08
    while pos < dur - 0.5:
        for sub_off, amp in ((0.0, 1.0), (0.24, 0.58)):
            idx0 = int((pos + sub_off) * SR)
            len_p = min(int(0.45 * SR), n - idx0)
            if len_p > 10:
                tl = np.arange(len_p, dtype=np.float64) / SR
                f_drop = 62.0 * np.exp(-tl * 16.0) + 34.0
                ph = 2.0 * np.pi * np.cumsum(f_drop) / SR
                thump = np.sin(ph) * np.exp(-tl * 8.5) * (1.0 - np.exp(-tl * 120.0)) * amp
                beat[idx0:idx0 + len_p] += thump
        pos += period

    # Scraping dissonant cello cluster (Eb2 77.78 + Ab2 103.83 + rapid bow tremolo)
    trem = 0.55 + 0.45 * np.sin(2.0 * np.pi * 6.8 * t) * (0.6 + 0.4 * np.sin(2.0 * np.pi * 0.5 * t))
    c_l = (_bowed_note(rng, t, 77.78, 5.2, 0.008) * 0.65 + _bowed_note(rng, t, 103.83, 4.9, 0.007) * 0.48) * trem
    c_r = (_bowed_note(rng, t, 77.95, 5.5, 0.008) * 0.65 + _bowed_note(rng, t, 103.55, 5.1, 0.007) * 0.48) * trem

    # Cold high metallic tension sheen
    sheen = np.sin(2.0 * np.pi * 932.33 * t) * 0.045 * (0.4 + 0.6 * np.sin(2.0 * np.pi * t / 4.2))
    scrape = _butter_bandpass(rng.standard_normal(n), 240.0, 820.0, order=2) * 0.16 * trem

    left = beat * 0.85 + c_l * 0.52 + scrape * 0.7 + sheen
    right = beat * 0.85 + c_r * 0.52 + scrape * 0.85 - sheen * 0.7
    stereo = _cold_reverb(np.stack([left, right], axis=1), decay=0.68)
    return _loop_crossfade(stereo, fade_sec=1.5)


def make_bgm_elegy(rng: np.random.Generator) -> np.ndarray:
    """14s stereo one-shot: sparse bleak solo low cello lament in D Phrygian."""
    dur = 14.0
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # F3 (174.61) -> Eb3 (155.56) -> D3 (146.83) -> A2 (110.0)
    notes = [
        (0.4, 3.6, 174.61, 0.72),
        (3.1, 3.8, 155.56, 0.68),
        (6.0, 4.4, 146.83, 0.85),
        (9.1, 4.4, 110.00, 0.78),
    ]
    left = np.zeros(n, dtype=np.float64)
    right = np.zeros(n, dtype=np.float64)
    for start, ndur, freq, gain in notes:
        mask = (t >= start) & (t < start + ndur)
        tl = t[mask] - start
        env = np.minimum(1.0, tl / 0.85) * np.exp(-tl * 0.55) * np.minimum(1.0, (ndur - tl) / 0.65)
        sig = _bowed_note(rng, tl, freq, 4.4, 0.0065) * env * gain
        left[mask] += sig * 0.92
        right[mask] += sig * 1.00

    # Subtle sub D1 support beneath the lament
    sub = np.sin(2.0 * np.pi * 36.71 * t) * 0.22 * np.minimum(1.0, t / 1.8) * np.minimum(1.0, (dur - t) / 2.2)
    left += sub
    right += sub
    stereo = _cold_reverb(np.stack([left, right], axis=1), decay=0.92)
    tail_fade = np.minimum(1.0, (dur - t) / 1.4)[:, None]
    return stereo * tail_fade


def make_portal_hum(rng: np.random.Generator) -> np.ndarray:
    """12s seamless mono 3D loop: monumental obsidian rift resonance (D minor chord + icy shimmer)."""
    dur = 13.2
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Deep monolith resonant chord: D2 + A2 + F3 + slow-beating D4 crystal harmonic
    f_d2 = np.sin(2.0 * np.pi * 73.42 * t) * 0.78
    f_a2 = np.sin(2.0 * np.pi * 110.00 * t + 0.5) * 0.52
    f_f3 = np.sin(2.0 * np.pi * 174.61 * t) * 0.30 * (0.6 + 0.4 * np.sin(2.0 * np.pi * t / 5.5))
    f_d4 = (np.sin(2.0 * np.pi * 293.66 * t) + np.sin(2.0 * np.pi * 294.40 * t)) * 0.14
    sub = np.sin(2.0 * np.pi * 36.71 * t) * 0.65

    rift_air = _butter_bandpass(rng.standard_normal(n), 280.0, 1200.0, order=3) * 0.24 * (0.65 + 0.35 * np.sin(2.0 * np.pi * t / 3.8))
    mono = _butter_lowpass(sub + f_d2 + f_a2 + f_f3 + f_d4 + rift_air, 1800.0, order=2)
    return _loop_crossfade(mono, fade_sec=1.2)


def make_enemy_hum(rng: np.random.Generator) -> np.ndarray:
    """6s seamless mono 3D loop: menacing cold hunter-drone turbine throb + faint sonar sweep."""
    dur = 7.0
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Dual rotor beat + cold metallic turbine + subtle 0.5 Hz scan sweep
    throb = 0.65 + 0.35 * np.sin(2.0 * np.pi * 5.2 * t)
    turbine = (0.72 * np.sin(2.0 * np.pi * 82.0 * t) + 0.35 * np.sin(2.0 * np.pi * 164.5 * t) + 0.14 * np.sin(2.0 * np.pi * 247.0 * t)) * throb
    scan_ping = np.sin(2.0 * np.pi * 620.0 * t) * np.power(0.5 + 0.5 * np.sin(2.0 * np.pi * 0.5 * t), 6.0) * 0.22
    air = _butter_bandpass(rng.standard_normal(n), 180.0, 950.0, order=2) * 0.28 * throb
    mono = turbine + scan_ping + air
    return _loop_crossfade(mono, fade_sec=1.0)


def make_spotted_sting(rng: np.random.Generator) -> np.ndarray:
    """2.4s stereo one-shot: sudden cold dissonant sting when caught in searchlight."""
    dur = 2.4
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR

    # Sudden drop impact + dissonant D2/Eb2/Ab2 dark brass stab
    drop_f = 130.0 * np.exp(-t * 14.0) + 36.71
    drop = np.sin(2.0 * np.pi * np.cumsum(drop_f) / SR) * np.exp(-t * 3.0) * (1.0 - np.exp(-t * 80.0)) * 1.15
    stab = (
        _bowed_note(rng, t, 73.42, 6.0, 0.01) * 0.55
        + _bowed_note(rng, t, 77.78, 6.4, 0.01) * 0.55
        + _bowed_note(rng, t, 155.56, 5.5, 0.008) * 0.35
    ) * np.exp(-t * 2.2) * (1.0 - np.exp(-t * 60.0))
    metallic = np.sin(2.0 * np.pi * 880.0 * t) * np.exp(-t * 2.6) * 0.12
    hiss = _butter_bandpass(rng.standard_normal(n), 450.0, 2600.0, order=2) * np.exp(-t * 6.5) * 0.35

    left = drop + stab * 0.95 + metallic + hiss * 0.8
    right = drop + stab * 1.05 - metallic * 0.8 + hiss
    stereo = _cold_reverb(np.stack([left, right], axis=1), decay=0.85)
    fade = np.minimum(1.0, (dur - t) / 0.25)[:, None]
    return stereo * fade


def write_field_sounds() -> None:
    """Independent random stream so edits here cannot change the rest of the mix."""
    rng = np.random.default_rng(70131)
    t = np.arange(4 * SR) / SR
    tau = 2 * np.pi
    noise = rng.standard_normal(t.size)
    friction = _butter_bandpass(noise, 480, 3600)
    air = _butter_bandpass(noise, 150, 800)

    def gate(start, length, fade):
        return np.sin(np.pi / 2 * np.clip(np.minimum(t-start, start+length-t) / fade, 0, 1))**2

    def strike(start, fundamental, tail):
        dt = np.maximum(t-start, 0)
        ring = sum(amp * np.sin(tau * freq * fundamental * dt) * np.exp(-dt * decay / tail)
                   for freq, amp, decay in [(1, 1, 1), (1.009, .46, 1.4), (2.71, .32, 2), (4.19, .19, 4)])
        return (ring + 3 * friction * np.exp(-dt*118)) * (1 - np.exp(-dt*810))

    def save(name, duration, samples):
        pcm = (samples * gate(0, duration, .015))[:round(SR*duration)]
        _normalize_and_save(os.path.join(OUT_DIR, 'SW_Field_' + name + '.wav'), pcm, peak=.68)

    # The cups turn faster as a gust goes by, then coast back down.
    vane = air * gate(.02, 3.49, 1.2) * .58
    for i, onset in enumerate([.21, .66, 1, 1.28, 1.54, 1.82, 2.18, 2.65]):
        vane += [.23, .42, .27][i % 3] * strike(onset, [584, 876, 587][i % 3], .31)
    save('Vane', 3.65, vane)

    radio = _butter_bandpass(noise, 630, 2700) * (.7 + .24 * np.sin(tau*7*t))
    packet = radio * (gate(.08, .94, .035) + .61*gate(1.33, .69, .065))
    for onset, length, hz in [(.18, .13, 880), (.39, .3, 659), (.78, .09, 880), (1.48, .32, 440)]:
        packet += .21 * np.sin(tau*hz*t + .47*np.sin(tau*13*t)) * gate(onset, length, .025)
    save('Relay', 2.26, packet + .21*strike(.065, 340, .05) + .15*strike(2, 312, .05))

    speed = gate(.15, 2.56, .41)
    shaft = tau * np.cumsum(28 * speed * (1 + .018*np.sin(tau*4*t))) / SR
    reel = speed * (.23*np.sin(shaft*4) + .12*np.sin(shaft*8) + air + .12*friction)
    for onset, hz in [(.06, 131), (.15, 283), (2.62, 143), (2.69, 218)]:
        reel += .66*strike(onset, hz, .14)
    save('Reel', 3.3, reel)

    # Secondary discharges follow the two smaller flashes of the 2.1 s light cycle.
    arc = .16 * strike(.022, 191, .22)
    for onset, amp in [(.02, 1), (.066, .66), (.092, .35), (.209, .46), (.356, .32)]:
        arc += amp * (2*friction + air + .2*np.sin(tau*100*t)) * gate(onset, .041, .003)
    save('Arc', .82, arc)


def main() -> None:
    os.makedirs(OUT_DIR, exist_ok=True)
    write_field_sounds()
    if "--field-only" in sys.argv:
        return
    rng = np.random.default_rng(SEED)

    stems = [
        ("SW_Recycle_Wind_Bed.wav", make_wind_bed(rng), 0.72),
        ("SW_Recycle_Wind_Gust.wav", make_wind_gust(rng), 0.70),
        ("SW_Recycle_Distant_Mech.wav", make_distant_mech(rng), 0.74),
        ("SW_Recycle_Command_Confirm.wav", make_command_confirm(rng), 0.72),
        ("SW_Recycle_Command_Reject.wav", make_command_reject(rng), 0.70),
        ("SW_Recycle_Drone_Rotor.wav", make_drone_rotor(rng), 0.68),
        ("SW_Recycle_Winch_Spool.wav", make_winch_spool(rng), 0.68),
        ("SW_Recycle_Hook_Latch.wav", make_hook_latch(rng), 0.75),
        ("SW_Recycle_Hook_Release.wav", make_hook_release(rng), 0.72),
        ("SW_Recycle_Cargo_Impact.wav", make_cargo_impact(rng), 0.78),
        ("SW_Recycle_Beacon_Pulse.wav", make_beacon_pulse(rng), 0.72),
        ("SW_Recycle_Scan_Pulse.wav", make_scan_pulse(rng), 0.74),
        ("SW_Recycle_Enemy_Lock.wav", make_enemy_lock(rng), 0.70),
        ("SW_Recycle_Enemy_Fire.wav", make_enemy_fire(rng), 0.78),
        ("SW_Recycle_Enemy_Explode.wav", make_enemy_explode(rng), 0.80),
        ("SW_Recycle_Extract_Alarm.wav", make_extract_alarm(rng), 0.74),
        ("SW_Recycle_BGM_Desolation.wav", make_bgm_desolation(rng), 0.70),
        ("SW_Recycle_BGM_Dread.wav", make_bgm_dread(rng), 0.74),
        ("SW_Recycle_BGM_Elegy.wav", make_bgm_elegy(rng), 0.72),
        ("SW_Recycle_Portal_Hum.wav", make_portal_hum(rng), 0.70),
        ("SW_Recycle_Enemy_Hum.wav", make_enemy_hum(rng), 0.68),
        ("SW_Recycle_Spotted_Sting.wav", make_spotted_sting(rng), 0.78),
    ]

    for fname, data, peak in stems:
        _normalize_and_save(os.path.join(OUT_DIR, fname), data, peak=peak)

    print(f"[RecycleSFX] Generated {len(stems)} WAV stems in {OUT_DIR}")


if __name__ == "__main__":
    main()
