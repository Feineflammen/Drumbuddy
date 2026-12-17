"""Development validator for the neutral DrumBuddy Kit v1 contract.

Not a Recorder module or a player dependency. Requires requirements-kit-validation.txt.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys
import wave

from jsonschema import Draft202012Validator


SCHEMA_PATH = Path(__file__).resolve().parents[1] / 'schemas/drumbuddy-kit-v1.schema.json'
SCHEMA = json.loads(SCHEMA_PATH.read_text())
Draft202012Validator.check_schema(SCHEMA)
STRUCTURE = Draft202012Validator(SCHEMA)
KNOWN_FEATURES = {'velocity_layers', 'round_robin', 'choke_groups'}
ID_PATTERN = re.compile(r'[a-z0-9][a-z0-9_-]{0,63}')
PATH_PATTERN = re.compile(r'samples/(?:[a-z0-9][a-z0-9_-]*/)*[a-z0-9][a-z0-9_-]*\.wav')


def read_json(path):
    def pairs(items):
        result = {}
        for key, value in items:
            if key in result:
                raise ValueError(f'Duplicate JSON key: {key}')
            result[key] = value
        return result

    def constant(value):
        raise ValueError(f'Non-finite JSON number: {value}')

    return json.loads(Path(path).read_text(encoding='utf-8'), object_pairs_hook=pairs, parse_constant=constant)


def _nonfinite(value):
    if isinstance(value, float):
        return not math.isfinite(value)
    if isinstance(value, dict):
        return any(_nonfinite(item) for item in value.values())
    if isinstance(value, list):
        return any(_nonfinite(item) for item in value)
    return False


def validate_manifest(data):
    """Return stable error codes/locations; do not mutate or repair the manifest."""
    errors = []

    def error(code, path, message):
        errors.append({'code': code, 'path': path, 'message': message})

    if _nonfinite(data):
        error('json_number', '$', 'All JSON numbers must be finite.')
        return errors
    for issue in sorted(STRUCTURE.iter_errors(data), key=lambda item: str(list(item.absolute_path))):
        location = '/'.join(str(part) for part in issue.absolute_path)
        error('schema', '$/' + location, issue.message)
    if errors:
        return errors  # Semantic checks require a structurally valid document.

    def ident(value, path, seen):
        if not ID_PATTERN.fullmatch(value):
            error('id', path, 'ID has invalid characters or length.')
        if value in seen:
            error('duplicate_id', path, f'Duplicate ID: {value}')
        seen.add(value)

    features = set(data.get('features', []))
    for feature in sorted(features - KNOWN_FEATURES):
        error('unsupported_feature', '$/features', f'Unsupported required feature: {feature}')
    needed = set()
    group_ids = set()
    for index, group in enumerate(data.get('choke_groups', [])):
        ident(group['id'], f'$/choke_groups/{index}/id', group_ids)
    if group_ids:
        needed.add('choke_groups')

    instrument_ids, sample_ids, routes = set(), set(), {}
    ident(data['kit_id'], '$/kit_id', set())
    if 'set_id' in data:
        ident(data['set_id'], '$/set_id', set())
    for i, instrument in enumerate(data['instruments']):
        ipath = f'$/instruments/{i}'
        ident(instrument['instrument_id'], ipath + '/instrument_id', instrument_ids)
        art_ids, instrument_notes = set(), set()
        for a, art in enumerate(instrument['articulations']):
            apath = f'{ipath}/articulations/{a}'
            ident(art['articulation_id'], apath + '/articulation_id', art_ids)
            note = art['midi']['note']
            instrument_notes.add(note)
            channels = range(1, 17) if art['midi'].get('channel') is None else [art['midi']['channel']]
            for channel in channels:
                address = (channel, note)
                if address in routes:
                    error('midi_collision', apath + '/midi', f'Channel/note {address} also mapped at {routes[address]}')
                routes[address] = apath
            group = art.get('choke_group')
            if group is not None:
                if group not in group_ids:
                    error('choke_reference', apath + '/choke_group', f'Undefined choke group: {group}')
                needed.add('choke_groups')
            layers = art['velocity_layers']
            if len(layers) > 1:
                needed.add('velocity_layers')
            coverage, layer_ids = [0] * 128, set()
            for v, layer in enumerate(layers):
                vpath = f'{apath}/velocity_layers/{v}'
                ident(layer['velocity_id'], vpath + '/velocity_id', layer_ids)
                lower, upper = int(layer['velocity_min']), int(layer['velocity_max'])
                if lower > upper:
                    error('velocity_range', vpath, 'velocity_min exceeds velocity_max.')
                for velocity in range(lower, upper + 1):
                    coverage[velocity] += 1
                samples = layer['samples']
                if sorted(int(sample['round_robin']) for sample in samples) != list(range(1, len(samples) + 1)):
                    error('rr_sequence', vpath + '/samples', 'Round-robin indices must be exactly 1..N.')
                if len(samples) > 1:
                    needed.add('round_robin')
                for s, sample in enumerate(samples):
                    spath = f'{vpath}/samples/{s}'
                    ident(sample['sample_id'], spath + '/sample_id', sample_ids)
                    if not PATH_PATTERN.fullmatch(sample['file']):
                        error('sample_path', spath + '/file', 'Nonportable or unsafe relative WAV path.')
            if any(count != 1 for count in coverage[1:]):
                error('velocity_coverage', apath + '/velocity_layers', 'Every velocity 1..127 must occur in exactly one layer.')
        if 'midi' in instrument and instrument['midi']['default_note'] not in instrument_notes:
            error('default_note', ipath + '/midi/default_note', 'Default note must match an explicit articulation mapping.')
    for feature in sorted(needed - features):
        error('missing_feature', '$/features', f'Used feature must be declared: {feature}')
    return errors


def iter_samples(data):
    for instrument in data['instruments']:
        for art in instrument['articulations']:
            for layer in art['velocity_layers']:
                for sample in layer['samples']:
                    yield instrument, art, layer, sample


def inspect_pcm(path):
    """Check exact PCM bits/chunk lengths; wave rounds odd bit widths to bytes."""
    size = path.stat().st_size
    pcm, data_size = None, None
    with path.open('rb') as source:
        header = source.read(12)
        if len(header) != 12 or header[:4] != b'RIFF' or header[8:] != b'WAVE':
            raise ValueError('V1 requires RIFF/WAVE PCM (no RF64).')
        if struct.unpack('<I', header[4:8])[0] + 8 != size:
            raise ValueError('RIFF length does not match the physical file length.')
        offset = 12
        while offset < size:
            source.seek(offset)
            chunk = source.read(8)
            if len(chunk) != 8:
                raise ValueError('Truncated RIFF chunk header.')
            name, length = struct.unpack('<4sI', chunk)
            end = offset + 8 + length
            padded_end = end + (length % 2)
            if padded_end > size:
                raise ValueError('Truncated RIFF chunk or missing padding byte.')
            if name == b'fmt ':
                if pcm is not None or length < 16:
                    raise ValueError('Exactly one complete PCM fmt chunk is required.')
                encoding, channels, rate, byte_rate, alignment, bits = struct.unpack('<HHIIHH', source.read(16))
                if encoding != 1 or bits not in (16, 24, 32) or channels not in (1, 2):
                    raise ValueError('Unsupported PCM encoding, bit depth or channel count.')
                if alignment != channels * (bits // 8) or byte_rate != rate * alignment:
                    raise ValueError('PCM block alignment or byte rate is inconsistent.')
                pcm = (channels, bits, rate)
            elif name == b'data':
                if data_size is not None or pcm is None:
                    raise ValueError('Exactly one data chunk after fmt is required.')
                data_size = length
            offset = padded_end
    if pcm is None or not data_size or data_size % (pcm[0] * (pcm[1] // 8)):
        raise ValueError('Missing or non-frame-aligned PCM data.')
    return pcm


def validate_kit(path):
    manifest = Path(path)
    if manifest.is_dir():
        manifest = manifest / 'kit.json'
    try:
        data = read_json(manifest)
    except (OSError, UnicodeError, ValueError) as issue:
        return [{'code': 'json', 'path': str(manifest), 'message': str(issue)}]
    errors = validate_manifest(data)
    if errors:
        return errors
    root = manifest.resolve().parent
    for _, _, _, sample in iter_samples(data):
        relative = sample['file']
        path = root / relative
        try:
            if not path.resolve().is_relative_to(root):
                raise ValueError('WAV resolves outside the kit root.')
            if not path.is_file():
                raise ValueError('WAV file is missing.')
            expected_channels = int(sample.get('channels', data['audio']['channels']))
            if inspect_pcm(path) != (expected_channels, data['audio']['bit_depth'], data['audio']['sample_rate']):
                raise ValueError('WAV format differs from the manifest.')
            with wave.open(str(path), 'rb') as source:
                if source.getcomptype() != 'NONE':
                    raise ValueError('Compressed WAV is not supported.')
                if (source.getnchannels(), source.getsampwidth() * 8, source.getframerate()) != (
                    expected_channels, data['audio']['bit_depth'], data['audio']['sample_rate']
                ):
                    raise ValueError('WAV format differs from the manifest.')
                frames = source.getnframes()
                if not frames or frames > 9007199254740991 or ('frames' in sample and frames != sample['frames']):
                    raise ValueError('WAV frame count is invalid or differs from the manifest.')
                count = 0
                while chunk := source.readframes(65536):
                    count += len(chunk)
                if count != frames * expected_channels * source.getsampwidth():
                    raise ValueError('WAV data is truncated or not frame-aligned.')
            if 'sha256' in sample:
                digest = hashlib.sha256()
                with path.open('rb') as source:
                    while chunk := source.read(262144):
                        digest.update(chunk)
                if digest.hexdigest() != sample['sha256']:
                    raise ValueError('WAV SHA-256 differs from the manifest.')
        except (OSError, EOFError, ValueError, wave.Error) as issue:
            errors.append({'code': 'wav', 'path': relative, 'message': str(issue)})
    return errors


def main():
    parser = argparse.ArgumentParser(description='Validate DrumBuddy Kit v1 structure, semantics and WAV data.')
    parser.add_argument('kit', type=Path, help='kit.json or its containing directory')
    args = parser.parse_args()
    errors = validate_kit(args.kit)
    print(json.dumps({'valid': not errors, 'errors': errors}, indent=2, ensure_ascii=False))
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
