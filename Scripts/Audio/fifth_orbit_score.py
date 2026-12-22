"""A Letter from the Fifth Orbit / 第五轨道的回信. Concert pitches, 6/8, eighth-note units."""
from dataclasses import dataclass

import mido
import numpy as np

BARS = 96
# Dotted quarters per minute. Let the players breathe at the ends of phrases.
TEMPO = {0: 59, 4: 63, 7: 58, 8: 65, 14: 67, 15: 61, 16: 66, 21: 69, 23: 61,
         24: 68, 29: 71, 31: 65, 32: 71, 37: 73, 39: 56, 40: 58, 43: 60, 47: 66,
         48: 71, 54: 74, 55: 70, 56: 74, 61: 78, 62: 74, 63: 57, 64: 69, 69: 72,
         71: 67, 72: 73, 77: 74, 79: 65, 80: 69, 84: 64, 86: 60, 87: 49,
         88: 58, 91: 56, 93: 49, 95: 45}
BPM = np.interp(np.arange(BARS * 6) / 6, list(TEMPO), list(TEMPO.values()))
SECONDS = np.r_[0., np.cumsum(20 / BPM)]
# Bass, cello, viola, second and first desks.
VOICES = {
    'd': 'D2 A2 F3 A3 E4', 'D': 'D2 A2 F3 A3 D4', 'ds': 'D2 A2 D3 A3 E4',
    'b': 'B1 G2 D3 G3 D4', 'g': 'G1 D3 G3 B3 D4', 'G': 'G2 D3 B3 D4 A4',
    'f': 'A1 F2 C3 A3 E4', 'F': 'F2 C3 A3 C4 F4', 'fc': 'C2 F2 A3 C4 E4',
    'c': 'C2 G2 E3 G3 D4', 'C': 'C2 G2 E3 C4 G4', 'e': 'E2 G2 C3 G3 E4',
    'a': 'A1 E2 C3 G3 E4', 'A': 'A1 E2 A3 C4 E4', 'sus': 'A1 E2 G3 D4 E4',
    'bb': 'Bb1 F2 D3 A3 F4', 'm': 'E2 B2 G3 B3 D4', 'gd': 'D2 G2 D3 B3 G4',
    'cd': 'D2 G2 E3 C4 G4', 'end': 'D2 A2 D3 A3 E4',
}
CHANGES = """
ds ds gd gd d cd gd ds
d b f a D g C A
F e b g d c g sus
D c G D F c g A
bb C d f g m sus A
ds ds gd gd d c b a
D c b a F e G sus
bb C D f g bb sus A
D b f a D g C A
F e b G bb C g sus
bb C D f g c gd ds
ds ds gd gd d ds end end
""".split()
assert len(CHANGES) == BARS
LEVEL = [0.12, .28, .44, .38, .54, .64, .49, .55, .65, .82, .58, .27,
         .68, .66, .73, .83, .9, .82, .94, .95, .94, .62, .25, .10]
PROGRAM = dict(solo=40, violins=48, strings=49, celli=42, bass=43, horn=60, brass=61,
               bone=57, keys=0, glass=10, pulse=45, sky=89, drum=47, cymbal=119)


@dataclass(frozen=True)
class Note:
    part: str
    beat: float
    length: float
    pitch: int
    gain: float
    slur: int = 0  # incoming interval in semitones


def pitch(name):
    return 12 * (1 + int(name[-1])) + 'C D EF G A B'.index(name[0]) - ('b' in name)


def compose():
    notes = []

    def put(part, bar, offset, duration, key, gain, slur=0):
        notes.append(Note(part, bar * 6 + offset, duration, key, gain, slur))

    def line(part, bar, gain, music, shift=0):
        # e.g. D53 = D5 for three eighths. Upper accents and breaths are written in.
        offset, prev = 0., None
        for word in music.split():
            if word == '|':
                assert offset % 6 == 0, (part, bar, offset)
                continue
            accent = 1.14 if '*' in word else .76 if '~' in word else 1.
            word = word.strip('*~')
            rest = word.startswith('-')
            size = 3 if 'b' in word else 2
            duration = float(word[1:] if rest else word[size:])
            key = None if rest else pitch(word[:size]) + shift
            if key is not None:
                weight = 1 if offset % 6 == 0 else .94 if offset % 3 == 0 else .85
                put(part, bar, offset, duration, key, gain * weight * accent, key - prev if prev else 0)
            prev = key
            offset += duration
        assert offset % 6 == 0, (part, bar, offset)

    # Four-note signature. The last note is the characteristic natural sixth.
    call = 'D53 A42 C51 | B43 G42 A41 | F43 E41 D41 E41 | A44 -1 A41'
    answer = 'D53 A42 C51 | B42 C51 D52 E51 | G53* E52 D51 | C54 A41 G41~'
    arch = 'A53* G51 F51 C51 | G53 E52 C51 | D54 B41 A41 | G43 -1 A41 B41'
    home = 'D53 A42 F41 | G42 A41 E42 G41 | B43 A41 G41 E41 | A44 -2'
    line('glass', 0, .53, '-1 D53 A41 C51 | -6 | B45 -1 | -6')
    line('horn', 4, .31, 'A34 D42 | G34 E32 | B35 -1 | A34 -2')
    line('solo', 7, .56, '-4 A41~ C51')
    line('solo', 8, .64, call)
    line('solo', 12, .71, answer)
    line('solo', 16, .75, arch)
    line('solo', 20, .62, home)
    line('celli', 14, .33, 'E33 G33 | A35 -1 | C44 A32 | G33 E33 | G35 -1 | D34 -2')
    line('horn', 20, .32, '-3 D32 F31 | E34 -2 | D33 G33 | E34 -2')

    # The answer crosses the desks, then the two lines meet on the dominant.
    horizon = 'F43* E41 D41 A31 | C44 G32 | B32 D41 G43* | F44 D42'
    line('horn', 23, .60, '-4 A31 D41')
    line('horn', 24, .77, horizon)
    line('horn', 28, .82, 'A45* G41 | E42 D41 C42 G31 | D43 B33 | C44 -2')
    line('solo', 25, .47, '-3 E51 G51 C61 | B52 A51 G52 E51 | A54 -2')
    line('solo', 29, .56, '-2 C51 D51 E51 G51 | B54 A51 G51 | E54 -2')
    line('violins', 32, .72, 'F55 D51 | G54 E52 | A53* A42 C51 | F54 E51 D51')
    line('horn', 32, .68, 'D44 A32 | E43 G43 | F43 E41 D42 | C44 -2')
    line('violins', 36, .82, 'B42 D51 G52 A51 | B53* A52 G51 | E52 D51 A43 | C55~ -1')
    line('horn', 36, .64, 'D43 G43 | G44 E42 | D45 -1 | C43 -3')
    line('solo', 40, .47, '-1 D53~ A41 C51 | -6 | B44 A41 G41 | D44 -2')
    line('celli', 43, .48, '-5 A21 | D33 A22 C31 | E34 G32 | D33 B22 D31 | E34 -2')
    line('glass', 44, .42, 'A53 -2 E51 | G53 -3 | D54 -2 | -6')

    line('horn', 48, .59, 'D45 -1 | C43 G33 | B35 D41 | E44 -2')
    line('violins', 48, .54, '-3 A41 D51 F51 | E53 G43 | D55 A41 | C52 B41 A42 E51')
    line('violins', 52, .69, 'F52 C51 A42 C51 | G52 E51 C52 E51 | B52 A51 G52 D51 | E55 -1')
    line('horn', 52, .67, 'A33 C43 | G33 C43 | D43 G43 | E44 -2')
    line('violins', 56, .82, 'F53 D52 F51 | G53 E52 G51 | A53 F52 E51 | C55 A41')
    line('horn', 56, .73, 'D43 F43 | E43 G43 | A45* G41 | F44 -2')
    line('violins', 60, .86, 'B42 D51 G53 | A53 F52 D51 | E53 A53* | E52 -2 A41 C51')
    line('horn', 60, .76, 'D43 G43 | F43 D43 | E45* -1 | -4 A31 C41')

    # Full return. The higher strings break out above the horns in the last eight bars.
    line('horn', 64, 1.02, call, -12)
    line('violins', 64, .87, call)
    line('horn', 68, 1.03, answer, -12)
    line('violins', 68, .91, answer)
    line('brass', 64, .53, 'A34 D32 | G34 -2 | C43 A33 | E34 -2')
    line('brass', 68, .53, 'F43 E41 D42 | G44 -2 | E43 C43 | E45 -1')
    line('horn', 72, 1.04, arch, -12)
    line('violins', 72, .92, 'A55* C61 | B53 G52 E51 | G54 F51 E51 | D53 G52 A51')
    line('horn', 76, 1.05, 'F43 D42 F41 | G43 E42 G41 | B43* A41 G41 D41 | E45 -1')
    line('violins', 76, .96, 'A53* F52 D51 | E52 G51 C63* | B54 A51 G51 | A55 E51')
    line('brass', 76, .63, 'D44 F42 | C44 E42 | G45 -1 | A44 -2')
    line('horn', 80, .97, 'F43 D42 F41 | G43 C42 E41 | A45* G41 | F44 -2')
    line('violins', 80, .91, 'D66* | C64 G52 | A53 F52 E51 | C54 A42')
    line('horn', 84, .68, 'D43 G43 | E44 C42 | B35 -1 | A34 -2')
    line('violins', 84, .67, 'B43 D52 G51 | E54 C52 | D58~ -4')
    line('solo', 87, .49, '-5 A41~ | D53 A42 C51 | -6 | B43 G42 A41 | D45 -1')
    line('glass', 92, .43, 'D53 A42 C51 | -3 A42 -1 | D55 -1 | -6')

    for bar, chord in enumerate(CHANGES):
        b, c, v, s, t = map(pitch, VOICES[chord].split())
        power = LEVEL[bar // 4]
        if bar in (40, 41, 88, 89, 95):
            continue
        gate = 2.2 if bar == 63 else 5.75
        if bar < 4 or bar in (42, 43, 90, 91, 92, 93, 94):
            put('sky', bar, 0, gate, b, .38)
            put('sky', bar, 0, gate, c + 12, .25)
        else:
            put('bass', bar, 0, gate, b, .73 * power)
            put('sky', bar, 0, gate, b if b < 40 else b - 12, .41 * power)
            for i, key in enumerate((c, v, s, t)):
                put('strings', bar, 0, gate, key, power * (.41, .37, .32, .23)[i])
        if (32 <= bar < 39 or 56 <= bar < 63 or 64 <= bar < 85):
            put('bone', bar, 0, 4.8, b + 12, .53 * power)
            put('bone', bar, 0, 4.7, c + 12, .31 * power)
        # Piano hammers and the little high echoes alternate hands.
        arp = (b + 12, c + 12, s + 12, v + 12, t + 12, s + 12)
        if bar < 24 or 42 <= bar < 48 or bar >= 84:
            pattern = [(0, 0), (1, 1), (2, 3), (3, 2), (5, 1)]
            if bar % 2:
                pattern = [(0, 0), (1.5, 3), (3, 1), (4, 2)]
            if bar in (0, 2, 7, 15, 23, 87, 90, 92, 93, 94):
                pattern = [(0, 0), (.09, 1)]
            for off, i in pattern:
                put('keys', bar, off, 3, arp[i], .41 if i == 0 else .29)
        elif bar != 63:
            for off in range(6):
                idx = (0, 1, 3, 2, 4, 2)[off if bar % 2 == 0 else (6 - off) % 6]
                put('keys', bar, off, 2.1, arp[idx], .31 if off % 3 == 0 else .235)
        if 24 <= bar <= 38 or 48 <= bar < 84:
            pattern = (0, 2, 3, 5) if bar < 48 else (0, 1, 2, 3, 4, 5)
            for off in pattern:
                if off > gate:
                    break
                key = (b + 12, c + 12, v, b + 12, v, c + 12)[off]
                put('pulse', bar, off, .82, key, power * (.52 if off % 3 == 0 else .31))
        if bar in (12, 20, 28, 35, 52, 60, 68, 74, 81, 85):
            put('glass', bar, 3, 2, s + 24, .27)
        if bar in (8, 16, 24, 28, 32, 36, 40, 48, 52, 56, 58, 60, 62, 63,
                   64, 66, 68, 70, 72, 74, 76, 78, 80, 82, 84, 88):
            put('drum', bar, 0, 3, b, .43 if bar in (40, 88) else 1.5 * power)
        if 56 <= bar < 83 and bar != 63:
            put('drum', bar, 3, 2, b + 5, .47)
            if bar % 2:
                put('drum', bar, 5, 1, b + 7, .56)
        if bar in (16, 24, 32, 40, 48, 56, 62, 64, 72, 76, 80, 88):
            put('cymbal', bar, 0, 5, 49, .27 if bar in (40, 88) else .44 * power)
    return sorted(notes, key=lambda n: n.beat)


def save_midi(notes, path):
    midi = mido.MidiFile(ticks_per_beat=480)
    conductor = midi.add_track('Fifth Orbit - D Dorian')
    conductor.append(mido.MetaMessage('time_signature', numerator=6, denominator=8, clocks_per_click=36))
    for i, bpm in enumerate(BPM):
        conductor.append(mido.MetaMessage('set_tempo', tempo=round(40000000 / bpm), time=240 if i else 0))
    conductor.append(mido.MetaMessage('end_of_track', time=240))
    for channel, (part, program) in zip([*range(9), *range(10, 16)], PROGRAM.items()):
        track = midi.add_track(part)
        if part in ('cymbal', 'drum'):
            channel = 9
        else:
            track.append(mido.Message('program_change', channel=channel, program=program))
        events = []
        next_hit = {}
        for n in reversed(notes):
            if n.part != part:
                continue
            key = 36 if part == 'drum' else n.pitch
            start = round(n.beat * 240)
            stop = round((n.beat + n.length) * 240)
            # A piano key must lift before the next strike, even with pedal-like decay.
            stop = min(stop, next_hit.get(key, stop))
            next_hit[key] = start
            events.append((start, 1, key, min(122, round(34 + n.gain * 78))))
            events.append((stop, 0, key, 0))
        last = 0
        for tick, on, key, vel in sorted(events):
            track.append(mido.Message('note_on' if on else 'note_off', channel=channel,
                                      note=key, velocity=vel, time=tick - last))
            last = tick
    midi.save(path)

