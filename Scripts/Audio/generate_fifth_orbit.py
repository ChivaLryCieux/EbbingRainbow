"""Render 第五轨道的回信 without samples, external scores or audio models.

uv run --no-project --with numpy --with scipy --with mido python Scripts/Audio/generate_fifth_orbit.py
"""
import math
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'Common'))
from _project_paths import PROJECT_ROOT
from fifth_orbit_score import SECONDS, compose, save_midi

SR = 48000
TAU = math.tau
OUT = PROJECT_ROOT / 'Art' / 'Audio' / 'FifthOrbit'
# Players, stage centre (-1 left), width, mix trim, hall send.
DESKS = {
    'solo': (1, -.14, 0., .92, .47), 'violins': (8, -.21, .55, 1., .49),
    'strings': (5, .05, .65, .72, .60), 'celli': (3, .32, .23, .93, .45),
    'bass': (3, .08, .2, .87, .33), 'horn': (4, .19, .34, 1.17, .43),
    'brass': (3, -.24, .34, .89, .52), 'bone': (3, .08, .28, .79, .43),
    'pulse': (3, .14, .52, 1.05, .31), 'keys': (1, -.20, .22, .92, .54),
    'glass': (1, .26, .22, .80, .86), 'sky': (2, 0., .52, .77, .71),
    'drum': (1, 0., 0., 1.42, .38), 'cymbal': (2, 0., .77, .45, .52),
}


def time_at(beat):
    return np.interp(beat, np.arange(len(SECONDS)), SECONDS)


def smooth(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def noise(rng, length, lo, hi):
    band = signal.butter(2, [lo, hi], btype='bandpass', fs=SR, output='sos')
    x = signal.sosfilt(band, rng.standard_normal(length)).astype('f')
    return x / (np.std(x) + 1e-8)


def colour(freq, part, rng, force):
    # Complex partials of string + body, or lip reed + flared bell.
    k = np.arange(1, min(116, int(14600 / freq)) + 1)
    hz = k * freq

    def resonance(centre, width):
        return 1 / np.sqrt(1 + ((hz - centre) / width)**2)

    if part in ('horn', 'brass', 'bone'):
        edge = dict(horn=1., brass=1.27, bone=.87)[part]
        cutoff = (590 + 1860 * force**2) * edge
        amp = (1 + .48 * resonance(520, 180) + .66 * resonance(930 * edge, 275))
        amp *= k**(-.64 + .36 * force) * (1 + (hz / cutoff)**4)**(-.67)
        amp *= .96 ** (k - 1)
        phase = -.46 * np.arctan((hz - 650) / 280) + .05 * k**1.36
    elif part == 'sky':
        amp = k**(-2.4) * np.exp(-hz / 900)
        phase = k * .42
    else:
        scale = np.clip((freq / 295)**.59, .35, 1.) * rng.uniform(.973, 1.028)
        body = (.18 + 1.04 * resonance(281 * scale, 21 * scale)
                + .90 * resonance(451 * scale, 35 * scale)
                + 1.31 * resonance(535 * scale, 36 * scale)
                + .74 * resonance(920 * scale, 95 * scale)
                + .50 * resonance(1290 * scale, 145 * scale)
                + 1.17 * resonance(2570 * scale**.48, 505 * scale)
                + .41 * resonance(3670 * scale**.48, 337))
        slope = -.75 if part in ('solo', 'celli') else -.93
        amp = body * k**slope * (1 + (hz / (2850 + 2500 * force))**6)**(-.55)
        if part == 'solo':
            amp *= 1 + .52 * resonance(2900, 890)
        amp *= (.5 + .5 * abs(np.cos(k * rng.uniform(.13, .28))))
        phase = rng.normal(0, .77, len(k))
    amp *= np.exp(rng.normal(0, .13, len(k)))
    spectrum = amp * np.exp(1j * phase)
    # Bow pressure and brass dynamics change the overtone balance through the note.
    soft = spectrum * (1 + (hz / (freq + 540))**2)**(-.75)
    tables = []
    for spec in (soft, spectrum):
        wave = np.fft.irfft(np.r_[0., spec], n=2048)
        tables.append(np.r_[wave, wave[0]] * (.707 / wave.std()))
    return np.asarray(tables, 'f')


def sustained(n, f, duration, rng):
    part = n.part
    brass = part in ('horn', 'brass', 'bone')
    legato = n.slur and abs(n.slur) < 9
    attack, release = (.125, .16) if brass else (.108, .115)
    if legato:
        attack *= .53
        release *= .75
    if part in ('strings', 'bass', 'sky'):
        attack, release = (.39, .36) if part != 'sky' else (.52, .62)
    if part == 'pulse':
        attack, release = .038, .105
        duration *= .72
    attack = min(attack, duration * .46) * rng.uniform(.8, 1.18)
    t = np.arange(int(SR * (duration + release)), dtype='f') / SR
    x = t / duration
    env = smooth(t / attack) * smooth((duration + release - t) / (release + .04))
    if part == 'pulse':
        env *= np.exp(-t * 8.7) * 1.43
    else:
        peak = rng.uniform(.48, .78)
        env *= np.interp(x, [0, .18, peak, .91, 1.1], [.69, .82, 1.04, .87, .64]).astype('f')
    # Low-rate performance controls include an interval-dependent shift of position.
    u = np.arange(0., t[-1] + .011, .01)
    vibrato = 0 if part == 'sky' else 3 if brass else 23 if part == 'solo' else 15
    rate = rng.uniform(4.95, 5.95) + .26 * np.sin(7 * u)
    width = (.78 + .24 * np.sin(9.1 * u + rng.uniform(0, TAU))) * vibrato
    cents = width * np.sin(TAU * .01 * np.cumsum(rate)) * smooth((u - .075) / .24)
    cents += np.interp(u, u[::6], rng.normal(0, 2.8, len(u[::6])))
    bend = np.clip(n.slur * (7 if brass else 14), -88, 88) if legato else (22 if brass else 13)
    cents -= bend * np.exp(-(u / (.046 if brass else .058))**2)
    inst = f * np.exp2(cents / 1200)
    phase = np.cumsum(np.interp(t, u, inst)) / SR + rng.random()
    addr = (phase - np.floor(phase)) * 2048
    index = addr.astype('i')
    frac = (addr - index).astype('f')
    force = min(1., n.gain + (.08 if brass else .32))
    tables = colour(f, part, rng, force)
    a, b = [tab[index] + frac * (tab[index + 1] - tab[index]) for tab in tables]
    pressure = np.interp(t, u, rng.normal(0, .052, len(u))).astype('f')
    bright = np.clip((.23 + .77 * force) * env + pressure, 0, 1)
    tone = a + (b - a) * bright
    if part != 'sky':
        breath = noise(rng, len(t), 900 if brass else 1350, 4900 if brass else 7300)
        tone += breath * (.006 if brass else .019) * (1 + 3.6 * np.exp(-t * 20))
        tone *= 1 + pressure * .47
    return tone * env


def struck(part, f, duration, rng):
    glass = part == 'glass'
    length = 4.6 if glass else duration + 1.26
    t = np.arange(round(SR * length), dtype='f') / SR
    y = np.zeros_like(t)
    modes = [1., 2.003, 3.011, 4.147, 5.43, 6.797] if glass else range(1, 12)
    for i, k in enumerate(modes):
        if k * f > 16000:
            break
        stretch = 1 if glass else math.sqrt(1 + .000165 * (k * k - 1))
        amp = [.92, .21, .13, .085, .030, .017][i] if glass else (1 - .34 * np.cos(1.26 * k)) / k**1.44
        decay = (1.21 if glass else .94) / (k**.57) * (380 / f)**.22
        phase = TAU * k * f * stretch * t
        y += amp * np.exp(-t / decay) * (np.sin(phase) + .47 * np.sin(phase * 1.00135))
    if not glass:
        y += .064 * noise(rng, len(t), 420, 3400) * np.exp(-t * 46)
    if glass:
        # The bell leaves a quiet, wavering octave behind after its attack.
        halo = np.sin(TAU * f * 2 * t + .73 * np.sin(4.1 * t))
        y += .185 * halo * smooth(t / .53) * np.exp(-t * .61)
    return y * smooth(t / (.008 if glass else .003)) * smooth((length - t) / .54)


def percussion(part, f, rng):
    if part == 'cymbal':
        t = np.arange(-int(1.62 * SR), 4 * SR, dtype='f') / SR
        wash = noise(rng, len(t), 5400, 13700) + .46 * noise(rng, len(t), 1700, 5200)
        return .22 * wash * np.exp(-np.abs(t) * 2) * smooth((t + 1.62) / 1.4) * smooth(4 - t)
    t = np.arange(int(3.3 * SR), dtype='f') / SR
    f = f * .5 if f > 85 else f
    phase = TAU * f * (t + .021 * (1 - np.exp(-t * 28)))
    y = (.92 * np.sin(phase) * np.exp(-3.5 * t) + .53 * np.sin(1.503 * phase) * np.exp(-5 * t)
         + .24 * np.sin(2.017 * phase) * np.exp(-7 * t) + .20 * noise(rng, len(t), 65, 240) * np.exp(-9 * t)
         + .065 * noise(rng, len(t), 450, 2700) * np.exp(-34 * t))
    return y * smooth(t / .009) * smooth(3.3 - t)


def play(item):
    i, n = item
    rng = np.random.default_rng(51700 + i)
    players, centre, width, gain, send = DESKS[n.part]
    start = time_at(n.beat)
    duration = time_at(n.beat + n.length) - start
    if n.part == 'cymbal':
        start -= 1.62
    takes = []
    for j in range(players):
        pos = j / (players - 1) * 2 - 1 if players > 1 else rng.uniform(-1, 1)
        pan = centre + pos * width
        drift = rng.normal(0, 4.2) + 5 * pos if players > 1 else rng.normal(0, 1.3)
        f = 440 * 2**((n.pitch - 69 + drift / 100) / 12)
        onset = start + rng.normal(0, .014 if players > 1 else .007)
        if n.part in ('glass', 'keys'):
            y = struck(n.part, f, duration, rng)
        elif n.part in ('cymbal', 'drum'):
            y = percussion(n.part, f, rng)
        else:
            onset -= .046 if n.part != 'pulse' else .018
            y = sustained(n, f, duration, rng)
        level = n.gain * gain * rng.uniform(.92, 1.08) / math.sqrt(players)
        takes.append((round(max(0, onset) * SR), y * level, pan, send))
    return takes


def hall(dry, send):
    """Different diffuse tails on either side, with a shared centre image."""
    rng = np.random.default_rng(614)
    size = int(SR * 4.5)
    t = np.arange(size, dtype='f') / SR
    for side in range(2):
        ir = np.zeros_like(t)
        for lo, hi, decay, weight in [(105, 490, 3.6, .38), (440, 3100, 3.25, .73),
                                      (3000, 10900, 2.13, .51)]:
            ir += noise(rng, size, lo, hi) * np.exp(-6.91 * t / decay) * weight
        ir *= smooth((t - .033) / .073)
        ir *= 1.22 / np.linalg.norm(ir)
        for delay, amount in zip([.026, .037, .049, .068, .093, .129], [.35, -.29, .24, -.19, .16, .12]):
            ir[int((delay + rng.uniform(-.004, .004)) * SR)] += amount
        feed = .68 * send[side] + .42 * send[1 - side]
        dry[side] += signal.oaconvolve(feed, ir)[:len(feed)]


def master(dry, loop=False):
    from scipy.ndimage import gaussian_filter1d, maximum_filter1d
    # Keep the low strings and timpani centred while preserving the hall above them.
    side_signal = (dry[0] - dry[1]) * .5
    low = signal.sosfilt(signal.butter(1, 158, fs=SR, btype='lowpass', output='sos'), side_signal)
    trim = .24 * side_signal + .62 * low
    dry[0] -= trim
    dry[1] += trim
    del side_signal, low, trim
    for side in range(2):
        dry[side] = signal.sosfilt(signal.butter(2, 32, fs=SR, btype='highpass', output='sos'), dry[side])
    # Smooth stereo-linked gain at 100 Hz, preserving the attacks of the piano and timpani.
    step = SR // 100
    chunks = np.pad(dry, ((0, 0), (0, -dry.shape[1] % step))).reshape(2, -1, step)
    rms = np.sqrt(gaussian_filter1d(np.mean(chunks**2, axis=(0, 2)), 38))
    gain = .146 / (.79 + rms)**.49
    # Shape the long arc independently of the mix bus compressor.
    gain *= np.interp(np.arange(len(gain)) / 100, SECONDS[np.array(
        [0, 8, 16, 23, 26, 36, 40, 46, 49, 56, 62, 63, 64, 72, 80, 87, 88, 96]) * 6],
        [.73, .89, .97, .88, .98, 1.05, .76, .85, .92, 1.02, 1.09, .81, 1.14, 1.14, 1.2, .89, .74, .72])
    peaks = np.max(np.abs(chunks), axis=(0, 2))
    bound = .82 / np.maximum(.1, maximum_filter1d(peaks, 19))
    gain = gaussian_filter1d(np.minimum(gain, bound), 2.2)
    dry *= np.interp(np.arange(dry.shape[1]) / step, np.arange(len(gain)), gain).astype('f')
    dry[:, :240] *= smooth(np.arange(240) / 240)
    dry[:, -SR:] *= smooth(np.arange(SR)[::-1] / SR)
    if loop:
        # Replace the final cadence with the opening downbeat. Fold the whole
        # reverberating tail back over it before quantizing to integer samples.
        cut = round(SECONDS[94 * 6] * SR)
        dry[:, :dry.shape[1] - cut] += dry[:, cut:]
        dry = dry[:, :cut]
    dry *= .862 / np.max(abs(dry))
    return np.round(dry.T * 32767).astype('<i2')


def render(notes):
    frames = round(SR * SECONDS[-1])
    dry = np.zeros((2, frames), 'f')
    send = np.zeros_like(dry)
    loop_mix = None
    with ThreadPoolExecutor(5) as pool:
        for k in range(0, len(notes), 90):
            print('Bar', int(notes[k].beat // 6 + 1), flush=True)
            batch = notes[k:k + 90]
            for note, takes in zip(batch, pool.map(play, enumerate(batch, k))):
                if note.beat >= 94 * 6 and loop_mix is None:
                    loop_dry = dry.copy()
                    hall(loop_dry, send)
                    loop_mix = master(loop_dry, loop=True)
                    del loop_dry
                for start, y, pan, wet in takes:
                    for side, position in enumerate((-pan, pan)):
                        # Interaural delay on the far ear.
                        a = start + round(26 * max(0, -position))
                        b = min(frames, a + len(y))
                        if a < b:
                            part = y[:b - a] * math.sqrt(.5 + .5 * position)
                            dry[side, a:b] += part
                            send[side, a:b] += part * wet
                            if note.part == 'glass':
                                for j, delay in enumerate((.66, 1.31, 2.01)):
                                    start_echo = a + round(delay * SR)
                                    end_echo = min(frames, start_echo + len(part))
                                    if end_echo > start_echo:
                                        echo = part[:end_echo - start_echo] * (.24 * .57**j)
                                        send[1 - side, start_echo:end_echo] += echo
                                        dry[1 - side, start_echo:end_echo] += .55 * echo
    hall(dry, send)
    return master(dry), loop_mix


def export(filename, audio, bars):
    path = OUT / filename
    wavfile.write(path, SR, audio)
    rate, recovered = wavfile.read(path)
    assert rate == SR and recovered.shape == (round(SR * SECONDS[bars * 6]), 2)
    assert np.array_equal(recovered, audio) and np.max(abs(audio)) < 30000
    assert np.max(abs(audio[0].astype(int) - audio[-1])) < 64
    print(f'PASS {path.name} / {len(audio) / SR:.3f}s / {SR} Hz / stereo PCM16')


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    notes = compose()
    save_midi(notes, OUT / 'FifthOrbit.mid')
    full, loop = render(notes)
    export('SW_FifthOrbit.wav', full, 96)
    export('SW_FifthOrbit_Loop.wav', loop, 94)


if __name__ == '__main__':
    main()

