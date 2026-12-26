"""The portable shader observations required by source and packaged builds.

Keep this outside games/: that folder also holds private dumps and is ignored by
Git. The checked manifest makes an incomplete source archive a build failure.
"""
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import struct


def directory(root):
    return Path(root) / 'tools/shader_observations'


def validate(root):
    catalog = directory(root)
    try:
        manifest = json.loads((catalog / 'manifest.json').read_text(encoding='utf-8'))
    except (OSError, ValueError) as exc:
        raise ValueError('Shader observation inventory is missing or invalid; restore tools/shader_observations from this release') from exc
    if manifest.get('version') != 1 or not isinstance(manifest.get('files'), dict) or not manifest['files']:
        raise ValueError('Invalid shader observation inventory')
    for name, expected in manifest['files'].items():
        parts = PurePosixPath(name).parts
        if (len(parts) != 4 or parts[0] != 'games' or parts[2] != 'shader_logs'
                or any(p in ('.', '..') for p in parts) or '\\' in name
                or Path(name).suffix not in {'.bin', '.vsf', '.vsr', '.json'}):
            raise ValueError('Invalid shader observation path: ' + name)
        path = catalog / name
        if (not path.is_file() or any((catalog.joinpath(*parts[:i])).is_symlink() for i in range(1, len(parts) + 1))
                or path.stat().st_size != expected.get('bytes')
                or hashlib.sha256(path.read_bytes()).hexdigest() != expected.get('sha256')):
            raise ValueError('Shader observation missing or changed: ' + name + '; restore the catalog or deliberately update its inventory')
    return manifest


def remove_legacy_copy(source, previous):
    """Discard an obsolete staged duplicate without touching distinct data."""
    source, previous = Path(source), Path(previous)
    if previous.is_symlink() or not previous.is_file() or source.with_name(source.name.removeprefix('compile_only_')).exists():
        return
    try:
        if previous.read_bytes() == source.read_bytes():
            previous.unlink(missing_ok=True)
    except FileNotFoundError:
        pass


def stage_own(root, slug, logs):
    """Keep shipped data separate from private learned files and predictions."""
    source = directory(root) / 'games' / slug / 'shader_logs'
    destination = Path(logs)
    if not source.is_dir():
        return
    destination.mkdir(parents=True, exist_ok=True)
    for path in sorted(source.iterdir()):
        if path.suffix == '.json':
            # A newer local observed-GLSL catalog takes precedence. Its own
            # generator fingerprint is checked before it is injected.
            target = destination / path.name
            if not target.exists():
                shutil.copyfile(path, target)
            continue
        predicted = path.name in {'confirmed.bin', 'models_fs.bin', 'variants.bin', 'neighborhood_fs.bin'} or path.name.startswith('preserved_')
        prefix = 'preserved_catalog_' if predicted else 'catalog_'
        shutil.copyfile(path, destination / (prefix + path.name))
        if path.name.startswith('compile_only_'):
            remove_legacy_copy(path, destination / ('catalog_' + path.name.removeprefix('compile_only_')))


# Games made on one engine draw with the same materials, so what runs of one met is what the others meet too. A game with no observations
# of its own otherwise gets none of its engine's: only another game's fs_log.bin and *_fs.bin are shared (build3ds.prepare_logs), and as
# "other" logs, which no prediction is made from. And with no state of its own, none of the combiner sets in its model files becomes a
# state (tev_to_log.py needs a logged state's other settings).
# The siblings' observed fragment states are staged as the game's own. Vertex records are not: a game's programs come from its own dump.
ENGINE_SIBLINGS = {
    'g_bnda': ('g_a2aa', 'g_a2ba'),  # Pokémon Sun: Ultra Sun, Ultra Moon
    'g_bnea': ('g_a2aa', 'g_a2ba'),  # Pokémon Moon
}
SIBLING_PREFIX = 'catalog_sibling_'
_PREDICTED = {'confirmed.bin', 'models_fs.bin', 'variants.bin', 'neighborhood_fs.bin'}


def fragment_only(data):
    """Whether a log is fragment states from end to end: a length and that many bytes of key words, with or without a miss list's tag."""
    at = 0
    while at < len(data):
        if data[at:at + 4] == b'FS  ':
            at += 4
        if len(data) - at < 4:
            return False
        size, = struct.unpack_from('<I', data, at)
        if not size or size % 4 or size > 4096 or size > len(data) - at - 4:
            return False
        at += 4 + size
    return bool(data)


def stage_siblings(root, slug, logs):
    """The observed fragment states of the games on this game's engine, as logs of its own. Returns the files staged."""
    destination = Path(logs)
    wanted = {}
    for sibling in ENGINE_SIBLINGS.get(slug, ()):
        source = directory(root) / 'games' / sibling / 'shader_logs'
        if not source.is_dir():
            continue
        for path in sorted(source.iterdir()):
            if (path.suffix != '.bin' or path.name in _PREDICTED or path.name.startswith(('preserved_', 'compile_only_', 'other_'))
                    or path.is_symlink() or not path.is_file()):
                continue
            data = path.read_bytes()
            if fragment_only(data):
                wanted[f'{SIBLING_PREFIX}{sibling}_{path.name}'] = data
    if destination.is_dir():  # what an earlier build staged and this one would not: a sibling's file renamed or withdrawn
        for old in destination.glob(SIBLING_PREFIX + '*.bin'):
            if old.name not in wanted and not old.is_symlink():
                old.unlink()
    if wanted:
        destination.mkdir(parents=True, exist_ok=True)
    for name, data in wanted.items():
        (destination / name).write_bytes(data)
    return sorted(wanted)
