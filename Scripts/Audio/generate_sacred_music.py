"""Procedural DSP Sacred Sci-Fi Background Music Generator for EbbingRainbow (UE 5.8).

Generates 10 commercially compliant, 100% original 48 kHz 16-bit PCM stereo WAV stems
in unified D Dorian (D-E-F-G-A-B-C) using deterministic mathematical acoustic models:
  - Stereo cathedral convolution reverb (asymmetric early reflections + multi-band decay)
  - 6-voice choral formant synthesis (vowel morphing Oo <-> Oh/Ah, delayed vibrato)
  - Additive pipe organ ranks (16' Subbass, 8' Principal, 4' Octave) + cold analog pad
  - Sculpted northern snowline pine-forest wind
  - Bowed metal / glass harmonica & distant minor-third sanctum bells

Usage:
    uv run --no-project --with numpy --with scipy python Scripts/Audio/generate_sacred_music.py
"""

from __future__ import annotations

import os
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, List, Tuple

import numpy as np
from scipy import signal
from scipy.io import wavfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Common"))
from _project_paths import proj_path

SR = 48000
SEED = 20261202
OUT_DIR = proj_path("Content", "Audio", "Music", "Source")

# D Dorian pitch table (A4 = 440 Hz)
NOTE_MIDI = {
    "D1": 26, "A1": 33,
    "D2": 38, "Eb2": 39, "E2": 40, "F2": 41, "G2": 43, "Ab2": 44, "A2": 45, "B2": 47,
    "C3": 48, "D3": 50, "E3": 52, "F3": 53, "G3": 55, "A3": 57, "B3": 59,
    "C4": 60, "D4": 62, "E4": 64, "F4": 65, "G4": 67, "A4": 69, "B4": 71,
    "C5": 72, "D5": 74, "E5": 76, "F5": 77, "G5": 79, "A5": 81, "B5": 83,
    "C6": 84, "D6": 86, "E6": 88,
}


def midi_to_hz(midi: float) -> float:
    return 440.0 * (2.0 ** ((midi - 69.0) / 12.0))


def note_hz(name: str) -> float:
    return midi_to_hz(NOTE_MIDI[name])


def db_to_lin(db: float) -> float:
    return 10.0 ** (db / 20.0)


def lin_to_db(lin: float) -> float:
    return 20.0 * np.log10(max(float(lin), 1e-12))


def make_cathedral_ir(rt60: float, rng: np.random.Generator) -> np.ndarray:
    """Generate an asymmetric stereo cathedral impulse response with multi-band decay."""
    ir_len = int(SR * min(rt60 * 1.15, 7.5))
    t = np.arange(ir_len, dtype=np.float64) / SR
    ir = np.zeros((ir_len, 2), dtype=np.float64)

    # Direct pre-delay + discrete early reflections (15 - 95 ms), asymmetric L/R
    early_times_ms = [16.0, 23.5, 31.2, 41.8, 53.4, 64.1, 77.3, 91.5]
    for i, ms in enumerate(early_times_ms):
        for ch in range(2):
            jitter = rng.uniform(-2.0, 2.0) + (1.7 if ch == 1 else 0.0)
            idx = int(((ms + jitter) * 0.001) * SR)
            if 0 <= idx < ir_len:
                sign = 1.0 if (i + ch) % 2 == 0 else -1.0
                ir[idx, ch] += sign * (0.28 / (1.0 + 0.35 * i))

    # Late diffuse tail split into low, mid, and high frequency bands with distinct decay times
    # Low decays slowest (cathedral stone warmth), high dampens faster (air absorption)
    noise = rng.standard_normal((ir_len, 2))
    tau_low = (rt60 * 1.10) / np.log(1000.0)
    tau_mid = (rt60 * 0.78) / np.log(1000.0)
    tau_high = (rt60 * 0.36) / np.log(1000.0)

    # Smooth fade-in of late tail over first 45 ms
    onset = np.clip((t - 0.018) / 0.045, 0.0, 1.0) ** 2

    sos_low = signal.butter(2, 450.0, btype="low", fs=SR, output="sos")
    sos_mid = signal.butter(2, [450.0, 2800.0], btype="bandpass", fs=SR, output="sos")
    sos_high = signal.butter(2, 2800.0, btype="high", fs=SR, output="sos")

    for ch in range(2):
        n_low = signal.sosfilt(sos_low, noise[:, ch]) * np.exp(-t / tau_low) * 0.55
        n_mid = signal.sosfilt(sos_mid, noise[:, ch]) * np.exp(-t / tau_mid) * 0.38
        n_high = signal.sosfilt(sos_high, noise[:, ch]) * np.exp(-t / tau_high) * 0.14
        ir[:, ch] += onset * (n_low + n_mid + n_high)

    # Gentle high-cut for air absorption and remove DC
    sos_air = signal.butter(2, 5800.0, btype="low", fs=SR, output="sos")
    for ch in range(2):
        ir[:, ch] = signal.sosfilt(sos_air, ir[:, ch])
        ir[:, ch] -= np.mean(ir[:, ch])

    # Normalize IR energy so wet level stays predictable
    rms = np.sqrt(np.mean(ir ** 2))
    if rms > 0:
        ir /= (rms * 18.0)
    return ir


def convolve_reverb_oneshot(dry: np.ndarray, ir: np.ndarray, wet: float, dry_mix: float) -> np.ndarray:
    """Convolve a stereo one-shot buffer with stereo IR; pads out to full reverb tail."""
    n = dry.shape[0]
    m = ir.shape[0]
    out_len = n + m - 1
    wet_sig = np.zeros((out_len, 2), dtype=np.float64)
    for ch in range(2):
        wet_sig[:, ch] = signal.fftconvolve(dry[:, ch], ir[:, ch], mode="full")
    out = wet * wet_sig
    out[:n, :] += dry_mix * dry
    return out


def convolve_reverb_loop(dry: np.ndarray, ir: np.ndarray, wet: float, dry_mix: float) -> np.ndarray:
    """Convolve a periodic stereo loop of length N and wrap-add reverb tail modulo N."""
    n = dry.shape[0]
    out = dry_mix * dry.copy()
    for ch in range(2):
        conv = signal.fftconvolve(dry[:, ch], ir[:, ch], mode="full")
        # Wrap-add entire convolved signal modulo n for exact circular convolution
        wrapped = np.zeros(n, dtype=np.float64)
        pos = 0
        while pos < conv.shape[0]:
            chunk = min(n, conv.shape[0] - pos)
            wrapped[:chunk] += conv[pos : pos + chunk]
            pos += n
        out[:, ch] += wet * wrapped
    return out


def apply_cosine_envelope(n: int, fade_in_s: float, fade_out_s: float) -> np.ndarray:
    env = np.ones(n, dtype=np.float64)
    fi = min(int(fade_in_s * SR), n // 2)
    fo = min(int(fade_out_s * SR), n // 2)
    if fi > 0:
        env[:fi] = 0.5 * (1.0 - np.cos(np.pi * np.arange(fi) / fi))
    if fo > 0:
        env[-fo:] = 0.5 * (1.0 + np.cos(np.pi * np.arange(fo) / fo))
    return env


def pink_noise_loop(n: int, rng: np.random.Generator) -> np.ndarray:
    """Generate a seamless circular pink-ish noise buffer of exact length n via spectral shaping."""
    freqs = np.fft.rfftfreq(n, d=1.0 / SR)
    mag = np.where(freqs > 0.0, 1.0 / np.maximum(freqs, 18.0) ** 0.58, 0.0)
    # Zero very low sub-rumble < 24 Hz
    mag[freqs < 24.0] = 0.0
    phases = rng.uniform(0.0, 2.0 * np.pi, size=freqs.shape[0])
    phases[0] = 0.0
    if n % 2 == 0:
        phases[-1] = 0.0
    spec = mag * np.exp(1j * phases)
    buf = np.fft.irfft(spec, n=n)
    buf /= (np.std(buf) + 1e-12)
    return buf


def pink_noise_buf(n: int, rng: np.random.Generator) -> np.ndarray:
    return pink_noise_loop(n, rng)


def synth_choir_note(
    freq: float,
    dur_s: float,
    rng: np.random.Generator,
    amp: float = 1.0,
    brightness: float = 1.0,
    vowel_morph: float = 0.5,
) -> np.ndarray:
    """Synthesize a 6-voice choral note with delayed vibrato and 3-formant Oo->Oh/Ah filter."""
    n = int(dur_s * SR)
    t = np.arange(n, dtype=np.float64) / SR
    out = np.zeros((n, 2), dtype=np.float64)

    detune_cents = [-7.2, -3.8, -1.3, 1.5, 4.1, 7.0]
    pans = [0.15, 0.35, 0.45, 0.55, 0.65, 0.85]  # L..R stereo spread

    # Smooth S-curve note envelope (slow choral bloom)
    env = apply_cosine_envelope(n, min(1.8, dur_s * 0.32), min(2.4, dur_s * 0.38))

    max_harm = min(22, int(4200.0 / max(freq, 40.0)))
    for v_idx, (cents, pan) in enumerate(zip(detune_cents, pans)):
        f0 = freq * (2.0 ** (cents / 1200.0))
        vib_rate = rng.uniform(4.7, 5.6)
        vib_phase = rng.uniform(0.0, 2.0 * np.pi)
        vib_onset = np.clip((t - 0.9) / 1.4, 0.0, 1.0)
        vib_cents = 9.5 * vib_onset * np.sin(2.0 * np.pi * vib_rate * t + vib_phase)
        inst_freq = f0 * (2.0 ** (vib_cents / 1200.0))
        phase = 2.0 * np.pi * np.cumsum(inst_freq) / SR + rng.uniform(0.0, 2.0 * np.pi)

        # Soft glottal pulse train
        glottal = np.zeros(n, dtype=np.float64)
        for k in range(1, max_harm + 1):
            weight = 1.0 / (k ** 1.45)
            glottal += weight * np.sin(k * phase)

        # Subtle airy vocal breath
        breath = pink_noise_buf(n, rng) * 0.06
        src = (glottal * 0.35 + breath) * env

        # Formant bank: morph between "Oo" (320, 800, 2400) and "Oh/Ah" (500, 950, 2550)
        # Split into 2 overlapping time windows and crossfade for organic vowel drift
        f_oo = [320.0, 800.0, 2400.0]
        f_oh = [500.0, 950.0, 2550.0]
        g_formant = [1.0, 0.42, 0.16 * brightness]
        bw_formant = [75.0, 110.0, 210.0]

        def apply_formants(x: np.ndarray, freqs_hz: List[float]) -> np.ndarray:
            acc = np.zeros_like(x)
            for fc, bw, gf in zip(freqs_hz, bw_formant, g_formant):
                lo = max(40.0, fc - bw * 0.5)
                hi = min(SR * 0.45, fc + bw * 0.5)
                sos = signal.butter(2, [lo, hi], btype="bandpass", fs=SR, output="sos")
                acc += gf * signal.sosfilt(sos, x)
            return acc

        v_oo = apply_formants(src, f_oo)
        v_oh = apply_formants(src, f_oh)
        morph_curve = 0.5 * (1.0 - np.cos(np.pi * t / max(dur_s, 1e-3))) * vowel_morph
        voiced = (1.0 - morph_curve) * v_oo + morph_curve * v_oh

        # Equal-power stereo pan
        theta = pan * np.pi * 0.5
        out[:, 0] += voiced * np.cos(theta)
        out[:, 1] += voiced * np.sin(theta)

    # Warm vocal low-pass at 4.2 kHz
    sos_lp = signal.butter(2, 4200.0, btype="low", fs=SR, output="sos")
    for ch in range(2):
        out[:, ch] = signal.sosfilt(sos_lp, out[:, ch])

    return out * (amp / 6.0)


def synth_organ_note_loop(freq: float, n: int, rng: np.random.Generator, amp: float = 1.0) -> np.ndarray:
    """Synthesize a periodic loopable pipe organ chord note (16'+8'+4' ranks + wind breath)."""
    t = np.arange(n, dtype=np.float64) / SR
    dur_s = n / SR
    out = np.zeros((n, 2), dtype=np.float64)

    # Lock frequencies slightly or use integer-cycle LFOs, plus subtle circular crossfade for beating
    ranks = [
        (0.5, 0.55, [1.0, 0.35, 0.14, 0.05]),         # 16' Subbass
        (1.0, 0.70, [1.0, 0.55, 0.32, 0.18, 0.09]),   # 8' Principal
        (2.0, 0.25, [1.0, 0.40, 0.16, 0.06]),         # 4' Octave
    ]
    # Use integer cycles over dur_s for every rank + detune so the buffer wraps seamlessly!
    for mult, r_gain, harms in ranks:
        for ch_idx, cents in enumerate([-2.0, 2.2]):
            raw_f = freq * mult * (2.0 ** (cents / 1200.0))
            cycles = max(1, round(raw_f * dur_s))
            f_exact = cycles / dur_s
            phase = 2.0 * np.pi * f_exact * t + rng.uniform(0.0, 2.0 * np.pi)
            sig = np.zeros(n, dtype=np.float64)
            for k, hw in enumerate(harms, start=1):
                if f_exact * k < 5500.0:
                    sig += hw * np.sin(k * phase)
            # Slow breathing integer-cycle modulation (2 cycles over loop)
            breath_lfo = 0.88 + 0.12 * np.sin(2.0 * np.pi * (2.0 / dur_s) * t + ch_idx * 1.1)
            out[:, ch_idx] += r_gain * sig * breath_lfo

    # Subtle wind-chest air hiss (bandlimited circular pink noise)
    air = np.column_stack([pink_noise_loop(n, rng), pink_noise_loop(n, rng)])
    sos_air = signal.butter(2, [300.0, 1400.0], btype="bandpass", fs=SR, output="sos")
    for ch in range(2):
        # Double-pass on repeated buffer for seamless boundary
        rep = np.concatenate([air[:, ch], air[:, ch]])
        filt = signal.sosfilt(sos_air, rep)
        air[:, ch] = filt[n:]
    out += air * 0.018

    return out * amp


def synth_cold_pad_loop(freqs: List[float], n: int, rng: np.random.Generator, amp: float = 1.0) -> np.ndarray:
    """Synthesize a cold, slowly breathing analog synth pad locked to exact loop integer cycles."""
    t = np.arange(n, dtype=np.float64) / SR
    dur_s = n / SR
    raw = np.zeros((n, 2), dtype=np.float64)

    for f in freqs:
        for detune, pan in [(-5.5, 0.25), (0.0, 0.5), (5.8, 0.75)]:
            f_target = f * (2.0 ** (detune / 1200.0))
            cycles = max(1, round(f_target * dur_s))
            f_exact = cycles / dur_s
            phase = 2.0 * np.pi * f_exact * t + rng.uniform(0.0, 2.0 * np.pi)
            # Soft saw/triangle blend (up to 10 harmonics)
            sig = np.zeros(n, dtype=np.float64)
            for k in range(1, 11):
                if f_exact * k < 4000.0:
                    sig += ((-1.0) ** (k + 1)) * (1.0 / (k ** 1.35)) * np.sin(k * phase)
            theta = pan * np.pi * 0.5
            raw[:, 0] += sig * np.cos(theta)
            raw[:, 1] += sig * np.sin(theta)

    # Time-varying low-pass effect via crossfading two integer-cycle filtered bands (240 Hz <-> 540 Hz)
    sos_dark = signal.butter(2, 240.0, btype="low", fs=SR, output="sos")
    sos_bright = signal.butter(2, 540.0, btype="low", fs=SR, output="sos")
    lfo = 0.5 * (1.0 - np.cos(2.0 * np.pi * (3.0 / dur_s) * t))  # 3 slow breath cycles

    out = np.zeros_like(raw)
    for ch in range(2):
        rep = np.concatenate([raw[:, ch], raw[:, ch]])
        d = signal.sosfilt(sos_dark, rep)[n:]
        b = signal.sosfilt(sos_bright, rep)[n:]
        out[:, ch] = (1.0 - lfo) * d + lfo * b

    return out * (amp / max(len(freqs), 1))


def synth_bowed_cello(freq: float, dur_s: float, rng: np.random.Generator, amp: float = 1.0) -> np.ndarray:
    """Synthesize a solemn bowed solo cello line with warm body resonance."""
    n = int(dur_s * SR)
    t = np.arange(n, dtype=np.float64) / SR
    env = apply_cosine_envelope(n, min(0.85, dur_s * 0.25), min(1.4, dur_s * 0.35))

    vib = 6.0 * np.clip((t - 0.6) / 0.8, 0.0, 1.0) * np.sin(2.0 * np.pi * 4.9 * t + rng.uniform(0, 6.28))
    inst_f = freq * (2.0 ** (vib / 1200.0))
    phase = 2.0 * np.pi * np.cumsum(inst_f) / SR

    sig = np.zeros(n, dtype=np.float64)
    for k in range(1, 16):
        if freq * k < 3600.0:
            sig += (1.0 / (k ** 1.28)) * np.sin(k * phase)
    # Bow rosin friction texture
    rosin = pink_noise_buf(n, rng) * 0.04
    body_in = (sig * 0.4 + rosin) * env

    sos_body = signal.butter(2, [130.0, 1450.0], btype="bandpass", fs=SR, output="sos")
    cello = 0.65 * signal.sosfilt(sos_body, body_in) + 0.35 * signal.sosfilt(
        signal.butter(2, 650.0, btype="low", fs=SR, output="sos"), body_in
    )
    # Slightly off-center left-warm placement
    return np.column_stack([cello * 0.74, cello * 0.67]) * amp


def synth_bowed_glass(freq: float, dur_s: float, rng: np.random.Generator, amp: float = 1.0, pan: float = 0.5) -> np.ndarray:
    """Synthesize crystalline bowed glass / metal harmonics."""
    n = int(dur_s * SR)
    t = np.arange(n, dtype=np.float64) / SR
    env = apply_cosine_envelope(n, min(1.6, dur_s * 0.3), min(3.2, dur_s * 0.45))

    # Inharmonic bowed glass/metal partial ratios
    partials = [(1.0, 1.0, 0.0), (2.0, 0.35, 0.1), (2.756, 0.18, 0.35), (4.98, 0.08, 0.6)]
    sig = np.zeros(n, dtype=np.float64)
    for ratio, weight, delay_s in partials:
        f = freq * ratio
        if f < SR * 0.42:
            bloom = np.clip((t - delay_s) / 1.1, 0.0, 1.0)
            shimmer = 1.0 + 0.0012 * np.sin(2.0 * np.pi * 0.35 * t + ratio)
            sig += weight * bloom * np.sin(2.0 * np.pi * f * shimmer * t + rng.uniform(0, 6.28))

    sig *= env * amp
    theta = pan * np.pi * 0.5
    return np.column_stack([sig * np.cos(theta), sig * np.sin(theta)])


def synth_sanctum_bell(freq: float, dur_s: float, rng: np.random.Generator, amp: float = 1.0, pan: float = 0.5) -> np.ndarray:
    """Synthesize a distant minor-third church / sanctum bell strike (soft mallet attack)."""
    n = int(dur_s * SR)
    t = np.arange(n, dtype=np.float64) / SR
    # Classic minor-third church bell partial series
    partials = [
        (0.5, 0.70, 5.2),   # Hum
        (1.0, 1.00, 4.4),   # Prime
        (1.183, 0.55, 3.6), # Tierce (minor 3rd)
        (1.506, 0.40, 3.0), # Quint
        (2.0, 0.32, 2.3),   # Nominal
        (2.514, 0.14, 1.7),
        (3.011, 0.08, 1.2),
    ]
    # Soft velvet mallet onset (25 ms) so it sounds distant and solemn, not harsh
    attack = np.clip(t / 0.028, 0.0, 1.0) ** 1.5
    tail_fade = apply_cosine_envelope(n, 0.005, min(1.5, dur_s * 0.25))

    sig = np.zeros(n, dtype=np.float64)
    for ratio, weight, tau in partials:
        f = freq * ratio
        if f < 4500.0:
            beat = 1.0 + 0.0008 * np.sin(2.0 * np.pi * 0.9 * t)
            sig += weight * np.exp(-t / tau) * np.sin(2.0 * np.pi * f * beat * t + rng.uniform(0, 6.28))

    sig *= attack * tail_fade * amp
    sos_lp = signal.butter(2, 2800.0, btype="low", fs=SR, output="sos")
    sig = signal.sosfilt(sos_lp, sig)
    theta = pan * np.pi * 0.5
    return np.column_stack([sig * np.cos(theta), sig * np.sin(theta)])


def place_event(buf: np.ndarray, event: np.ndarray, start_s: float) -> None:
    idx = int(start_s * SR)
    end = min(buf.shape[0], idx + event.shape[0])
    if end > idx:
        buf[idx:end, :] += event[: end - idx, :]


def finalize_and_qc(
    name: str,
    audio: np.ndarray,
    is_loop: bool,
    expected_dur_s: float,
    target_peak_db: float,
) -> Tuple[np.ndarray, dict]:
    """Normalize headroom, apply gentle soft-limit safety, run strict QC assertions."""
    # Remove any residual DC offset per channel
    audio = audio.copy()
    for ch in range(2):
        audio[:, ch] -= np.mean(audio[:, ch])

    # Gentle soft-saturation safety before peak scaling
    peak = float(np.max(np.abs(audio)))
    if peak < 1e-9:
        raise AssertionError(f"{name}: generated audio is silent!")

    target_lin = db_to_lin(target_peak_db)
    audio = audio * (target_lin / peak)

    # Soft-clip safety margin if any sample exceeded 0.95
    if np.max(np.abs(audio)) > 0.95:
        audio = np.tanh(audio) * target_lin

    if not is_loop:
        # Guarantee ultra-clean fade-in and fade-out to silence
        env = apply_cosine_envelope(audio.shape[0], 0.10, 0.35)
        audio[:, 0] *= env
        audio[:, 1] *= env

    # Strict QC checks
    assert np.all(np.isfinite(audio)), f"{name}: contains NaN or Inf"
    actual_dur = audio.shape[0] / SR
    assert abs(actual_dur - expected_dur_s) <= 0.1, (
        f"{name}: duration {actual_dur:.2f}s != expected {expected_dur_s:.2f}s"
    )
    rms = float(np.sqrt(np.mean(audio ** 2)))
    rms_db = lin_to_db(rms)
    peak_db = lin_to_db(np.max(np.abs(audio)))
    dc_max = float(np.max(np.abs(np.mean(audio, axis=0))))

    assert -42.0 <= rms_db <= -10.0, f"{name}: RMS {rms_db:.2f} dBFS out of range"
    assert dc_max < 1e-3, f"{name}: DC offset {dc_max:.6f} too high"

    extra = {}
    if is_loop:
        wrap_diff = float(np.max(np.abs(audio[-1, :] - audio[0, :])))
        assert wrap_diff < 0.005, f"{name}: loop wrap discontinuity {wrap_diff:.6f} >= 0.005"
        extra["wrap_diff"] = wrap_diff
    else:
        win = int(0.05 * SR)
        start_rms_db = lin_to_db(np.sqrt(np.mean(audio[:win, :] ** 2)))
        end_rms_db = lin_to_db(np.sqrt(np.mean(audio[-win:, :] ** 2)))
        assert start_rms_db < -65.0, f"{name}: start not silent ({start_rms_db:.1f} dBFS)"
        assert end_rms_db < -65.0, f"{name}: end not silent ({end_rms_db:.1f} dBFS)"
        extra["start_db"] = start_rms_db
        extra["end_db"] = end_rms_db

    pcm = np.clip(np.round(audio * 32767.0), -32768, 32767).astype(np.int16)
    qc = {
        "name": name,
        "type": "Loop" if is_loop else "OneShot",
        "dur_s": actual_dur,
        "peak_db": peak_db,
        "rms_db": rms_db,
        **extra,
    }
    return pcm, qc


def trim_or_pad_oneshot(audio: np.ndarray, target_dur_s: float) -> np.ndarray:
    target_n = int(target_dur_s * SR)
    if audio.shape[0] >= target_n:
        out = audio[:target_n, :].copy()
        fade = apply_cosine_envelope(target_n, 0.02, 2.2)
        out[:, 0] *= fade
        out[:, 1] *= fade
        return out
    out = np.zeros((target_n, 2), dtype=np.float64)
    out[: audio.shape[0], :] = audio
    return out


# ---------------------------------------------------------------------------
# Stem Builders
# ---------------------------------------------------------------------------

def build_drone_base(ir_loop: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    dur_s = 48.0
    n = int(dur_s * SR)
    dry = np.zeros((n, 2), dtype=np.float64)
    dry += synth_organ_note_loop(note_hz("D1"), n, rng, amp=0.45)
    dry += synth_organ_note_loop(note_hz("D2"), n, rng, amp=0.55)
    dry += synth_organ_note_loop(note_hz("A2"), n, rng, amp=0.35)
    dry += synth_organ_note_loop(note_hz("D3"), n, rng, amp=0.22)
    dry += synth_cold_pad_loop([note_hz("D2"), note_hz("A2"), note_hz("E3")], n, rng, amp=0.42)
    wet = convolve_reverb_loop(dry, ir_loop, wet=0.65, dry_mix=0.50)
    return wet, True, dur_s, -6.0


def build_wind_north(ir_loop: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    dur_s = 36.0
    n = int(dur_s * SR)
    t = np.arange(n, dtype=np.float64) / SR
    out = np.zeros((n, 2), dtype=np.float64)

    # Three sculpted wind bands drifting across integer-cycle LFOs
    bands = [
        (160.0, 290.0, 1, 0.45, 0.35),
        (360.0, 620.0, 2, 0.40, 0.65),
        (750.0, 1250.0, 3, 0.18, 0.50),
    ]
    for lo, hi, cycles, gain, pan_bias in bands:
        noise_l = pink_noise_loop(n, rng)
        noise_r = pink_noise_loop(n, rng)
        sos_a = signal.butter(2, [lo * 0.75, lo * 1.35], btype="bandpass", fs=SR, output="sos")
        sos_b = signal.butter(2, [hi * 0.75, hi * 1.35], btype="bandpass", fs=SR, output="sos")
        lfo_l = 0.5 * (1.0 - np.cos(2.0 * np.pi * (cycles / dur_s) * t))
        lfo_r = 0.5 * (1.0 - np.cos(2.0 * np.pi * (cycles / dur_s) * t + 0.9))
        for ch, (nz, lfo, p_w) in enumerate([(noise_l, lfo_l, 1.0 - pan_bias * 0.3), (noise_r, lfo_r, 0.7 + pan_bias * 0.3)]):
            rep = np.concatenate([nz, nz])
            ba = signal.sosfilt(sos_a, rep)[n:]
            bb = signal.sosfilt(sos_b, rep)[n:]
            sway = 0.65 + 0.35 * np.sin(2.0 * np.pi * (cycles / dur_s) * t + ch * 1.2)
            out[:, ch] += gain * p_w * sway * ((1.0 - lfo) * ba + lfo * bb)

    wet = convolve_reverb_loop(out, ir_loop, wet=0.35, dry_mix=0.75)
    return wet, True, dur_s, -9.0


def build_choir_phrase_01(ir_phrase: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    """Sanctuary: Dm9 -> C6/D -> Dm(add9)"""
    dur_s = 18.0
    dry = np.zeros((int(12.5 * SR), 2), dtype=np.float64)
    chords = [
        (0.3, 4.2, ["D3", "A3", "E4", "F4"], 0.45),
        (4.0, 4.2, ["D3", "G3", "C4", "E4"], 0.50),
        (7.7, 4.5, ["D3", "A3", "E4", "D4"], 0.60),
    ]
    for start, d, notes, morph in chords:
        for note in notes:
            place_event(dry, synth_choir_note(note_hz(note), d, rng, amp=0.55, vowel_morph=morph), start)
    wet = convolve_reverb_oneshot(dry, ir_phrase, wet=0.90, dry_mix=0.35)
    return trim_or_pad_oneshot(wet, dur_s), False, dur_s, -3.0


def build_choir_phrase_02(ir_phrase: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    """Monolith: D3-A3-D4 -> Fmaj7 -> Am7 with soft organ foundation."""
    dur_s = 20.0
    dry = np.zeros((int(14.0 * SR), 2), dtype=np.float64)
    chords = [
        (0.3, 4.5, ["D3", "A3", "D4"], 0.35),
        (4.3, 4.5, ["F3", "A3", "C4", "E4"], 0.60),
        (8.4, 5.0, ["A2", "E3", "G3", "C4"], 0.40),
    ]
    for start, d, notes, morph in chords:
        for note in notes:
            place_event(dry, synth_choir_note(note_hz(note), d, rng, amp=0.52, vowel_morph=morph), start)
    # Subtle soft low organ pedal underneath
    n_ped = int(12.5 * SR)
    ped = synth_organ_note_loop(note_hz("D2"), n_ped, rng, amp=0.14)
    env = apply_cosine_envelope(n_ped, 1.5, 3.0)
    ped[:, 0] *= env
    ped[:, 1] *= env
    place_event(dry, ped, 0.4)

    wet = convolve_reverb_oneshot(dry, ir_phrase, wet=0.92, dry_mix=0.34)
    return trim_or_pad_oneshot(wet, dur_s), False, dur_s, -3.0


def build_choir_phrase_03(ir_phrase: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    """Ebbing Light: luminous D Dorian raised-6th G6/9 -> Am -> Dm(sus2)."""
    dur_s = 18.0
    dry = np.zeros((int(12.5 * SR), 2), dtype=np.float64)
    chords = [
        (0.3, 4.3, ["G3", "B3", "D4", "A4"], 0.65),
        (4.1, 4.0, ["A3", "C4", "E4"], 0.50),
        (7.6, 4.6, ["D3", "E3", "A3", "D4"], 0.30),
    ]
    for start, d, notes, morph in chords:
        for note in notes:
            place_event(dry, synth_choir_note(note_hz(note), d, rng, amp=0.50, brightness=1.15, vowel_morph=morph), start)
    wet = convolve_reverb_oneshot(dry, ir_phrase, wet=0.95, dry_mix=0.32)
    return trim_or_pad_oneshot(wet, dur_s), False, dur_s, -3.0


def build_choir_phrase_04(ir_phrase: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    """North Elegy: solo bowed cello D2->F2->E2->D2 under whispered high A4-D5 choir halo."""
    dur_s = 20.0
    dry = np.zeros((int(14.0 * SR), 2), dtype=np.float64)
    cello_line = [
        (0.4, 3.4, "D2"),
        (3.5, 3.2, "F2"),
        (6.4, 3.2, "E2"),
        (9.3, 4.3, "D2"),
    ]
    for start, d, note in cello_line:
        place_event(dry, synth_bowed_cello(note_hz(note), d, rng, amp=0.58), start)

    place_event(dry, synth_choir_note(note_hz("A4"), 9.5, rng, amp=0.30, brightness=0.8, vowel_morph=0.25), 1.5)
    place_event(dry, synth_choir_note(note_hz("D5"), 8.5, rng, amp=0.25, brightness=0.75, vowel_morph=0.20), 4.2)

    wet = convolve_reverb_oneshot(dry, ir_phrase, wet=0.90, dry_mix=0.40)
    return trim_or_pad_oneshot(wet, dur_s), False, dur_s, -3.0


def build_harmonics_01(ir_phrase: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    """Crystalline bowed glass D5-A5-E6 shimmer + single distant D3 sanctum bell."""
    dur_s = 15.0
    dry = np.zeros((int(10.0 * SR), 2), dtype=np.float64)
    place_event(dry, synth_sanctum_bell(note_hz("D3"), 9.0, rng, amp=0.55, pan=0.46), 0.35)
    place_event(dry, synth_bowed_glass(note_hz("D5"), 7.5, rng, amp=0.38, pan=0.30), 1.1)
    place_event(dry, synth_bowed_glass(note_hz("A5"), 7.0, rng, amp=0.34, pan=0.72), 2.1)
    place_event(dry, synth_bowed_glass(note_hz("E6"), 6.0, rng, amp=0.22, pan=0.52), 3.2)
    wet = convolve_reverb_oneshot(dry, ir_phrase, wet=0.95, dry_mix=0.30)
    return trim_or_pad_oneshot(wet, dur_s), False, dur_s, -4.0


def build_harmonics_02(ir_phrase: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    """Bowed metal Dorian halo A4-B4-D5 + distant hollow A2 bell resonance."""
    dur_s = 15.0
    dry = np.zeros((int(10.0 * SR), 2), dtype=np.float64)
    place_event(dry, synth_sanctum_bell(note_hz("A2"), 9.0, rng, amp=0.48, pan=0.54), 0.40)
    place_event(dry, synth_bowed_glass(note_hz("A4"), 7.2, rng, amp=0.36, pan=0.68), 1.0)
    place_event(dry, synth_bowed_glass(note_hz("B4"), 6.8, rng, amp=0.30, pan=0.28), 2.3)
    place_event(dry, synth_bowed_glass(note_hz("D5"), 6.5, rng, amp=0.34, pan=0.50), 3.4)
    wet = convolve_reverb_oneshot(dry, ir_phrase, wet=0.95, dry_mix=0.30)
    return trim_or_pad_oneshot(wet, dur_s), False, dur_s, -4.0


def build_threat_layer(ir_loop: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    """Control-style ominous low string tremolo on D2 + eerie Eb2/Ab2 tension rub + 2s sub-swell."""
    dur_s = 24.0
    n = int(dur_s * SR)
    t = np.arange(n, dtype=np.float64) / SR
    dry = np.zeros((n, 2), dtype=np.float64)

    # Low tension voices locked to exact integer cycles over 24.0s
    # Slow 2.0s pulsing sub-swell (12 cycles in 24s)
    pulse_swell = 0.58 + 0.42 * np.sin(2.0 * np.pi * (12.0 / dur_s) * t)
    # Rapid cello-section tremolo flutter (7 Hz -> 168 cycles in 24s)
    trem = 0.80 + 0.20 * np.sin(2.0 * np.pi * (168.0 / dur_s) * t)

    tension_notes = [
        ("D2", 0.55, 0.50, 1.0),
        ("Eb2", 0.24, 0.25, 0.5 + 0.5 * np.sin(2.0 * np.pi * (2.0 / dur_s) * t)),
        ("Ab2", 0.20, 0.75, 0.5 + 0.5 * np.cos(2.0 * np.pi * (2.0 / dur_s) * t)),
    ]
    for name, amp, pan, mod in tension_notes:
        base_f = note_hz(name)
        for det in [-4.5, 4.8]:
            cycles = max(1, round(base_f * (2.0 ** (det / 1200.0)) * dur_s))
            f_ex = cycles / dur_s
            ph = 2.0 * np.pi * f_ex * t + rng.uniform(0.0, 6.28)
            sig = np.zeros(n, dtype=np.float64)
            for k in range(1, 13):
                if f_ex * k < 1800.0:
                    sig += (1.0 / (k ** 1.25)) * np.sin(k * ph)
            sig *= amp * trem * pulse_swell * mod
            theta = pan * np.pi * 0.5
            dry[:, 0] += sig * np.cos(theta)
            dry[:, 1] += sig * np.sin(theta)

    # Subtle eerie dark metallic shimmer around A4/Bb4
    dry += synth_cold_pad_loop([note_hz("D3"), note_hz("Ab2")], n, rng, amp=0.22) * pulse_swell[:, None]

    wet = convolve_reverb_loop(dry, ir_loop, wet=0.60, dry_mix=0.52)
    return wet, True, dur_s, -6.0


def build_extract_pulse(ir_loop: np.ndarray, rng: np.random.Generator) -> Tuple[np.ndarray, bool, float, float]:
    """Solemn distant sanctum bell pulse every 2.0s over swelling pipe organ pedal."""
    dur_s = 16.0
    n = int(dur_s * SR)
    t = np.arange(n, dtype=np.float64) / SR
    dry = np.zeros((n, 2), dtype=np.float64)

    # Swelling solemn pipe organ pedal (D1+D2+A2+D3+F3)
    swell = 0.65 + 0.35 * np.sin(2.0 * np.pi * (4.0 / dur_s) * t)
    organ = (
        synth_organ_note_loop(note_hz("D1"), n, rng, amp=0.38)
        + synth_organ_note_loop(note_hz("D2"), n, rng, amp=0.45)
        + synth_organ_note_loop(note_hz("A2"), n, rng, amp=0.35)
        + synth_organ_note_loop(note_hz("D3"), n, rng, amp=0.28)
        + synth_organ_note_loop(note_hz("F3"), n, rng, amp=0.20)
    )
    dry += organ * swell[:, None]

    # 8 bell tolls at exact 2.0s intervals; wrap any tail across loop boundary
    bell_notes = ["D3", "D3", "A3", "D3", "F3", "D3", "A3", "E3"]
    for idx_b, b_note in enumerate(bell_notes):
        bell = synth_sanctum_bell(note_hz(b_note), 7.0, rng, amp=0.52, pan=0.45 + 0.10 * ((idx_b % 2) * 2 - 1))
        start_idx = int(idx_b * 2.0 * SR)
        m = bell.shape[0]
        # Circularly add bell into dry so t=14s tolls wrap seamlessly into t=0..5s
        end1 = min(n, start_idx + m)
        dry[start_idx:end1, :] += bell[: end1 - start_idx, :]
        if start_idx + m > n:
            rem = (start_idx + m) - n
            dry[:rem, :] += bell[end1 - start_idx :, :]

    wet = convolve_reverb_loop(dry, ir_loop, wet=0.70, dry_mix=0.45)
    return wet, True, dur_s, -5.0


def main() -> None:
    os.makedirs(OUT_DIR, exist_ok=True)
    rng = np.random.default_rng(SEED)

    print("Generating stereo cathedral impulse responses...")
    ir_loop = make_cathedral_ir(rt60=4.5, rng=rng)
    ir_phrase = make_cathedral_ir(rt60=6.5, rng=rng)

    specs: List[Tuple[str, Callable]] = [
        ("SW_Sacred_Drone_Base", lambda: build_drone_base(ir_loop, rng)),
        ("SW_Sacred_Wind_North", lambda: build_wind_north(ir_loop, rng)),
        ("SW_Sacred_Choir_Phrase_01", lambda: build_choir_phrase_01(ir_phrase, rng)),
        ("SW_Sacred_Choir_Phrase_02", lambda: build_choir_phrase_02(ir_phrase, rng)),
        ("SW_Sacred_Choir_Phrase_03", lambda: build_choir_phrase_03(ir_phrase, rng)),
        ("SW_Sacred_Choir_Phrase_04", lambda: build_choir_phrase_04(ir_phrase, rng)),
        ("SW_Sacred_Harmonics_01", lambda: build_harmonics_01(ir_phrase, rng)),
        ("SW_Sacred_Harmonics_02", lambda: build_harmonics_02(ir_phrase, rng)),
        ("SW_Sacred_Threat_Layer", lambda: build_threat_layer(ir_loop, rng)),
        ("SW_Sacred_Extract_Pulse", lambda: build_extract_pulse(ir_loop, rng)),
    ]

    qc_rows = []
    for name, builder in specs:
        print(f"Synthesizing {name}...")
        buf, is_loop, expected_dur, peak_db = builder()
        pcm, qc = finalize_and_qc(name, buf, is_loop, expected_dur, peak_db)
        out_path = os.path.join(OUT_DIR, f"{name}.wav")
        wavfile.write(out_path, SR, pcm)
        qc_rows.append(qc)

    print("\n=== Acoustic QC Summary ===")
    print(f"{'Stem':<28} {'Type':<8} {'Dur(s)':>7} {'Peak(dB)':>9} {'RMS(dB)':>9} {'Boundary'}")
    print("-" * 80)
    for r in qc_rows:
        if r["type"] == "Loop":
            b_str = f"wrap_diff={r['wrap_diff']:.6f}"
        else:
            b_str = f"start={r['start_db']:.1f}dB end={r['end_db']:.1f}dB"
        print(f"{r['name']:<28} {r['type']:<8} {r['dur_s']:>7.2f} {r['peak_db']:>9.2f} {r['rms_db']:>9.2f} {b_str}")
    print(f"\nSuccessfully wrote {len(qc_rows)} WAV stems to {OUT_DIR}")


if __name__ == "__main__":
    main()
