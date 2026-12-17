"""Generate dependency-free SMF-0 demos using the actual exported Olli mapping.

Reads kit.json only. Writes MIDI/checklists to the project MIDI directory.
The separate reader below verifies the written bytes and simulates neutral RR.
"""
from __future__ import annotations

from collections import Counter
import csv
import json
from pathlib import Path
import random
import struct

ROOT = Path(__file__).resolve().parents[2]
KIT = ROOT / 'sample-automat/Exports/olli_spielset/e29c4ebd8caf4e039bd852e0eac6e235/kit.json'
OUT = ROOT / 'MIDI'
PPQ = 480
BAR = PPQ * 4
TEMPO = 400_000  # 150 BPM; also set 150 manually if an importer ignores tempo.


def vlq(number: int) -> bytes:
    assert 0 <= number <= 0x0fffffff
    result = [number & 127]
    while number >> 7:
        number >>= 7
        result.insert(0, 128 | (number & 127))
    return bytes(result)


def meta(kind: int, payload: bytes) -> bytes:
    return bytes((255, kind)) + vlq(len(payload)) + payload


class Score:
    def __init__(self, name: str, routes: dict[str, dict]):
        self.name = name
        self.routes = routes
        self.hits: dict[tuple[int, int, int], int] = {}
        self.markers: list[tuple[int, str]] = []
        self.rng = random.Random(20261115)
        self.end = 0

    def hit(self, bar: int, beat: float, key: str, velocity: int, *, human=False):
        art = self.routes[key]
        tick = round(bar * BAR + beat * PPQ)
        if human:
            tick = max(bar * BAR, tick + self.rng.randint(-3, 3))
        channel = art['midi'].get('channel') or 10
        key_at_tick = tick, channel, art['midi']['note']
        # A single physical hit per route/frame, even when two patterns meet.
        self.hits[key_at_tick] = max(self.hits.get(key_at_tick, 0), max(1, min(127, velocity)))

    def mark(self, bar: int, label: str, beat=0):
        self.markers.append((round(bar * BAR + beat * PPQ), label))

    def write(self, path: Path):
        events = [
            (0, 0, meta(3, self.name.encode('ascii'))),
            (0, 0, meta(0x51, TEMPO.to_bytes(3, 'big'))),
            (0, 0, meta(0x58, bytes((4, 2, 24, 8)))),
            (0, 0, meta(1, b'DrumBuddy Olli kit | channel 10 | LINEAR velocity | no GM remapping')),
        ]
        for tick, label in self.markers:
            events.append((tick, 1, meta(6, label.encode('ascii'))))
        by_route: dict[tuple[int, int], list[tuple[int, int]]] = {}
        for (tick, channel, note), velocity in sorted(self.hits.items()):
            by_route.setdefault((channel, note), []).append((tick, velocity))
        for (channel, note), notes in by_route.items():
            for index, (tick, velocity) in enumerate(notes):
                next_tick = notes[index + 1][0] if index + 1 < len(notes) else tick + 48
                length = min(48, next_tick - tick)
                assert length > 0
                events.append((tick, 3, bytes((0x90 | (channel - 1), note, velocity))))
                events.append((tick + length, 2, bytes((0x80 | (channel - 1), note, 0))))
        events.append((self.end, 4, meta(0x2f, b'')))
        events.sort(key=lambda item: (item[0], item[1], item[2]))
        track = bytearray()
        previous = 0
        for tick, _, payload in events:
            assert tick >= previous
            track += vlq(tick - previous) + payload
            previous = tick
        path.write_bytes(b'MThd' + struct.pack('>IHHH', 6, 0, 1, PPQ) + b'MTrk' + struct.pack('>I', len(track)) + track)


def solo(routes: dict[str, dict]) -> Score:
    s = Score('DrumBuddy - Fettes Drumsolo - Olli', routes)
    kick, snare, rim, edge, stick = 'BD/Normal', 'SD/Center', 'SD/Rimshot', 'SD/Edge', 'SD/Sidestick'
    hats = ['HH/Closed', 'HH/Half Open', 'HH/Open', 'HH/Pedal']
    toms = ['TH/Center', 'TM/Center', 'TL/Center', 'TH/Edge', 'TM/Edge', 'TL/Edge']
    cymbals = ['Crash 1/Normal', 'Crash 2/Normal', 'Splash/Normal', 'China/Normal', 'Crash 1/Edge', 'Crash 2/Edge', 'China/Edge']

    s.mark(0, '01 Count-in: four sidesticks')
    for beat in range(4):
        s.hit(0, beat, stick, 58 if beat == 0 else 42)

    s.mark(1, '02 Heavy groove / ghost notes / double kick')
    for b in range(1, 9):
        for step in range(16):
            s.hit(b, step / 4, hats[0] if step != 14 else hats[2], (91, 45, 70, 39)[step % 4], human=True)
        for beat in (0, .75, 1.5, 2, 2.75, 3.5):
            s.hit(b, beat, kick, 108 if beat in (0, 2) else 91)
        for beat in (1, 3):
            s.hit(b, beat, rim if b % 4 == 0 else snare, 117)
        for beat in (.5, 1.75, 2.5, 3.75):
            s.hit(b, beat, snare, 21 + (b * 7 + int(beat * 8)) % 28, human=True)
        s.hit(b, 0, cymbals[(b // 2) % len(cymbals)], 112) if b % 2 else None
        if b % 4 == 0:
            for step in range(8):
                s.hit(b, 3 + step / 8, toms[(step // 2) % 3], 75 + step * 7)

    s.mark(9, '03 Snare solo: center / edge / rimshot / sidestick')
    for b in range(9, 17):
        for step in range(24):
            key = (snare, edge, snare, stick, snare, rim)[(step + b) % 6]
            velocity = 116 if step % 6 == 0 else (24, 47, 76, 101)[(step // 2 + b) % 4]
            s.hit(b, step / 6, key, velocity, human=True)
        for beat in (0, 1.5, 2.75):
            s.hit(b, beat, kick, 104)
        s.hit(b, 1, hats[3], 76)
        s.hit(b, 3, hats[3], 86)
        if b % 4 == 0:
            s.hit(b, 3.5, cymbals[(b // 4) % len(cymbals)], 122)

    s.mark(17, '04 Tom avalanche: all three toms, center and edge')
    for b in range(17, 25):
        for step in range(24 if b % 2 else 32):
            count = 24 if b % 2 else 32
            key = toms[(step // 2 + (b - 17)) % len(toms)]
            s.hit(b, step * 4 / count, key, (115, 55, 84, 28)[(step + b) % 4], human=True)
            if step % 4 in (0, 3):
                s.hit(b, step * 4 / count, kick, 97 + step % 25)
        s.hit(b, 0, cymbals[(b - 17) % len(cymbals)], 110)

    s.mark(25, '05 Hi-hat choke / ride bow bell edge / cowbell')
    for b in range(25, 33):
        for step in range(16):
            ride = ['Ride/Bow', 'Ride/Bell', 'Ride/Edge'][((step // 4) + b) % 3]
            s.hit(b, step / 4, ride if b % 2 else hats[(step // 2) % 4], (106, 34, 74, 53)[step % 4], human=True)
        for beat in (0, 1.25, 2, 3.5):
            s.hit(b, beat, kick, 107)
        for beat in (1, 3):
            s.hit(b, beat, snare, 113)
        for beat in (.5, 1.5, 2.5, 3.5):
            s.hit(b, beat, 'Kuhglocke/Normal', (47, 81, 118, 25)[int(beat) % 4])
        if b % 2:
            # Deliberate open -> closed -> open -> pedal, including reverse choke.
            for beat, hat in ((0, hats[2]), (.5, hats[0]), (2, hats[2]), (2.5, hats[3])):
                s.hit(b, beat, hat, 95)

    s.mark(33, '06 Full-kit spotlights: all articulations / layers / RR takes')
    for offset, (key, art) in enumerate(routes.items()):
        b = 33 + offset
        label = key.replace('Kuhglocke', 'Cowbell')
        s.mark(b, f'Spotlight {offset + 1:02d}: {label} | note {art["midi"]["note"]}')
        layers = sorted(art['velocity_layers'], key=lambda layer: layer['velocity_min'])
        # Twenty positions per bar; an ascending dynamic roll with five hits
        # in every actual layer cycles every RR regardless of initial counter.
        hit_index = 0
        for layer in layers:
            count = len(layer['samples'])
            for rr in range(count):
                velocity = round(layer['velocity_min'] + rr * (layer['velocity_max'] - layer['velocity_min']) / max(1, count - 1))
                s.hit(b, hit_index / 6, key, velocity)
                hit_index += 1
        if key != kick:
            for beat in (0, 1.5, 3.5):
                s.hit(b, beat, kick, 89)
        s.hit(b, 3.5, hats[3] if not key.startswith('HH/') else kick, 81)

    s.mark(59, '07 Finale: blast / triplets / double kick / cymbal accents')
    for b in range(59, 67):
        for step in range(32):
            beat = step / 8
            if step % 2 == 0:
                s.hit(b, beat, kick, 105 if step % 4 else 124)
            key = (snare if step % 4 in (0, 2) else toms[(step // 4 + b) % 3])
            s.hit(b, beat, key, 117 if step % 4 == 0 else 62 + step % 52, human=True)
            if step % 4 == 0:
                s.hit(b, beat, 'Ride/Bell' if b % 2 else hats[1], 102)
        s.hit(b, 0, cymbals[(b - 59) % len(cymbals)], 127)
    s.mark(67, '08 Final crash - let the kit ring')
    for key in (kick, rim, 'Crash 1/Normal', 'Crash 2/Normal', 'China/Normal'):
        s.hit(67, 0, key, 127)
    s.end = 71 * BAR  # 6.4 seconds for cymbal tails; no premature panic CC.
    return s


def check_score(routes: dict[str, dict]) -> Score:
    s = Score('DrumBuddy - Alles Test - Olli', routes)
    s.mark(0, 'Every articulation, every velocity layer, every RR take - 150 BPM')
    b = 0
    for key, art in routes.items():
        s.mark(b, f'{key.replace("Kuhglocke", "Cowbell")} | note {art["midi"]["note"]}')
        for layer in sorted(art['velocity_layers'], key=lambda item: item['velocity_min']):
            label = f'{layer["velocity_id"]} V{layer["velocity_min"]}-{layer["velocity_max"]}'
            s.mark(b, label)
            # One bar per layer: five eighth-note hits, then space to listen.
            for rr in range(len(layer['samples'])):
                velocity = (layer['velocity_min'] + layer['velocity_max']) // 2
                s.hit(b, rr / 2, key, velocity)
            b += 1
        b += 1  # separate articulations audibly
    s.mark(b, 'End of test - cymbal tails')
    s.end = (b + 4) * BAR
    return s


def inspect_midi(path: Path, kit: dict) -> dict:
    """Independent parse of bytes on disk; check pairing, routing and coverage."""
    raw = path.read_bytes()
    assert raw[:4] == b'MThd'
    length, fmt, tracks, division = struct.unpack('>IHHH', raw[4:14])
    assert (length, fmt, tracks, division) == (6, 0, 1, PPQ)
    assert raw[14:18] == b'MTrk'
    track_len = struct.unpack('>I', raw[18:22])[0]
    assert track_len == len(raw) - 22
    p, tick, count, end = 22, 0, 0, None
    active, counters, covered = set(), Counter(), set()
    coverage_counts, velocities = Counter(), set()
    routing = {}
    for inst in kit['instruments']:
        for art in inst['articulations']:
            for ch in ([art['midi']['channel']] if art['midi'].get('channel') else range(1, 17)):
                route = ch, art['midi']['note']
                assert route not in routing
                routing[route] = inst, art

    def read_vlq():
        nonlocal p
        n = 0
        for _ in range(4):
            value = raw[p]
            p += 1
            n = (n << 7) | (value & 127)
            if not value & 128:
                return n
        raise AssertionError('Invalid VLQ')

    while p < len(raw):
        tick += read_vlq()
        status = raw[p]
        p += 1
        if status == 255:
            kind = raw[p]
            p += 1
            size = read_vlq()
            payload = raw[p:p + size]
            assert len(payload) == size
            p += size
            if kind == 0x51:
                assert payload == TEMPO.to_bytes(3, 'big')
            if kind == 0x2f:
                assert size == 0 and p == len(raw)
                end = tick
            continue
        assert status & 0xf0 in (0x80, 0x90), f'Unexpected event {status:x}'
        note, velocity = raw[p:p + 2]
        p += 2
        assert note < 128 and velocity < 128
        channel = (status & 15) + 1
        route = channel, note
        if status & 0xf0 == 0x80:
            assert route in active, 'Unmatched note off'
            active.remove(route)
            continue
        assert velocity > 0 and route not in active
        active.add(route)
        assert route in routing, f'Unmapped note {route}'
        inst, art = routing[route]
        layers = [l for l in art['velocity_layers'] if l['velocity_min'] <= velocity <= l['velocity_max']]
        assert len(layers) == 1
        layer = layers[0]
        key = inst['instrument_id'], art['articulation_id'], layer['velocity_id']
        samples = sorted(layer['samples'], key=lambda sample: sample['round_robin'])
        selected = samples[counters[key] % len(samples)]
        counters[key] += 1
        covered.add(selected['sample_id'])
        coverage_counts[key] += 1
        velocities.add(velocity)
        count += 1
    assert end is not None and not active
    all_samples = {s['sample_id'] for i in kit['instruments'] for a in i['articulations'] for l in a['velocity_layers'] for s in l['samples']}
    all_layers = {(i['instrument_id'], a['articulation_id'], l['velocity_id']) for i in kit['instruments'] for a in i['articulations'] for l in a['velocity_layers']}
    assert covered == all_samples, f'Missing {len(all_samples - covered)} samples'
    assert set(coverage_counts) == all_layers
    return {'file': path.name, 'smf_format': fmt, 'tracks': tracks, 'ppq': PPQ, 'bpm': 150,
            'duration_seconds': end / PPQ * TEMPO / 1_000_000, 'note_on_count': count,
            'instrument_count': len(kit['instruments']), 'articulation_count': len({(i, a) for i, a, _ in all_layers}),
            'velocity_layers': len(all_layers), 'rr_sample_coverage': len(covered), 'total_samples': len(all_samples),
            'velocity_min': min(velocities), 'velocity_max': max(velocities), 'all_notes_paired': True,
            'unmapped_notes': 0, 'neutral_curve_required': 'LINEAR'}


def main():
    kit = json.loads(KIT.read_text(encoding='utf-8'))
    routes = {i['display_name'] + '/' + a['display_name']: a for i in kit['instruments'] for a in i['articulations']}
    assert len(routes) == sum(len(i['articulations']) for i in kit['instruments'])
    OUT.mkdir(exist_ok=True)
    report = []
    for score, filename in ((solo(routes), 'DrumBuddy_Fettes_Drumsolo.mid'),
                            (check_score(routes), 'DrumBuddy_Alles_Test.mid')):
        path = OUT / filename
        score.write(path)
        checked = inspect_midi(path, kit)
        report.append(checked)
        print(json.dumps(checked, ensure_ascii=False))
    with (OUT / 'Olli_Notenzuordnung.csv').open('w', encoding='utf-8-sig', newline='') as file:
        writer = csv.writer(file, delimiter=';')
        writer.writerow(['Instrument', 'Artikulation', 'MIDI-Note', 'Kanal', 'Velocity-Layer / RR-Anzahl'])
        for key, art in routes.items():
            writer.writerow([*key.split('/'), art['midi']['note'], art['midi'].get('channel') or 10,
                             ' | '.join(f'{l["velocity_id"]}: {l["velocity_min"]}-{l["velocity_max"]}, {len(l["samples"])} RR' for l in art['velocity_layers'])])
    (OUT / 'Pruefbericht.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    (OUT / 'LIESMICH.txt').write_text(
        'DRUMBUDDY - OLLI MIDI-TEST\n\n'
        'DrumBuddy_Fettes_Drumsolo.mid: ca. 1:54, Groove, Ghostnotes, Snare-/Tomsoli,\n'
        'Hi-Hat-Chokes, Ride/Bell, Kuhglocke, Becken, Instrument-Spotlights und Finale.\n'
        'DrumBuddy_Alles_Test.mid: systematischer Einzeltest, ein Takt pro Velocity-Layer\n'
        'und ein Takt Pause zwischen Artikulationen. Marker benennen die Sounds.\n\n'
        'Beide Dateien: Standard-MIDI Typ 0, eine Spur, Kanal 10, 150 BPM, 4/4, 480 PPQ.\n'
        'Falls die DAW das Tempo nicht importiert: 150 BPM einstellen. Keine GM-Umbelegung.\n'
        'Spur an DrumBuddy VST3 schicken; KIT LADEN und das exportierte Olli-Set waehlen:\n'
        f'{KIT}\n\n'
        'Velocity auf LINEAR, Mute/Solo aus; Master zum Start -12 dB.\n'
        'Jede Datei deckt alle 12 Instrumente, 26 Artikulationen, 90 Velocity-Layer\n'
        'und 449 vorhandenen RR-Samples ab. Die Notenbelegung stammt direkt aus kit.json.\n'
        'Die Deckungspruefung gilt bei neutraler Velocity-Auswahl; sie ist keine\n'
        'musikalische Hoerfreigabe. Recorderdateien und Kitdateien wurden nicht veraendert.\n'
        'CSV: vollstaendige Notenzuordnung. JSON: unabhaengige Pruefung der MIDI-Dateibytes.\n',
        encoding='utf-8')


if __name__ == '__main__':
    main()
