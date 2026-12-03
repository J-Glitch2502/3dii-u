"""Import locally extracted 3DS system archives into a shared content store."""
import argparse
import hashlib
import json
import os
import re
import shutil
from pathlib import Path
import tempfile

from dumps import ESSENTIAL_ARCHIVES, SYSTEM_ARCHIVES, is_romfs


def digest_file(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def publish_file(path, write, digest):
    """Publish only complete files. Repeated imports reuse verified files."""
    if path.exists():
        if digest_file(path) != digest:
            raise ValueError(f'Existing shared file is corrupt: {path.name}')
        return
    fd, temporary = tempfile.mkstemp(prefix='.import-', dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as stream:
            write(stream)
            stream.flush()
            os.fsync(stream.fileno())
        if digest_file(Path(temporary)) != digest:
            raise ValueError(f'Source changed during import: {path.name}')
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def import_archives(source, store):
    """Return the immutable manifest for one verified set of archives."""
    paths = {}
    for title_id in SYSTEM_ARCHIVES:
        path = source / f'{title_id}.romfs'
        if path.is_file():
            if not is_romfs(path):
                raise ValueError(f'{path.name} is not an extracted RomFS image')
            paths[title_id] = path
    missing = set(ESSENTIAL_ARCHIVES) - paths.keys()
    if missing:
        raise ValueError('Missing essential 3DS system archives: ' + ', '.join(sorted(missing)))
    hashes = {title_id: digest_file(path) for title_id, path in paths.items()}
    manifest = {'format': 1, 'archives': hashes}
    payload = (json.dumps(manifest, sort_keys=True, separators=(',', ':')) + '\n').encode('ascii')
    generation = hashlib.sha256(payload).hexdigest()
    blobs, sets = store / 'blobs', store / 'sets'
    for folder in (blobs, sets):
        folder.mkdir(parents=True, exist_ok=True)
    for title_id, source_path in paths.items():
        checksum = hashes[title_id]
        def copy(stream):
            with source_path.open('rb') as original:
                shutil.copyfileobj(original, stream)
        publish_file(blobs / f'{checksum}.romfs', copy, checksum)
    result = sets / f'{generation}.json'
    publish_file(result, lambda stream: stream.write(payload), generation)
    return result


def activate_set(store, manifest):
    """Publish a small lookup table the Wii U can read without a JSON parser."""
    encoded = manifest.read_bytes()
    generation = hashlib.sha256(encoded).hexdigest()
    if manifest.resolve() != (store / 'sets' / f'{generation}.json').resolve():
        raise ValueError('Select an intact manifest from this archive store')
    data = json.loads(encoded)
    archives = data.get('archives') if isinstance(data, dict) and data.get('format') == 1 else None
    if (not isinstance(archives, dict) or not set(ESSENTIAL_ARCHIVES) <= archives.keys()
            or not archives.keys() <= set(SYSTEM_ARCHIVES)):
        raise ValueError('Invalid shared archive manifest')
    for checksum in archives.values():
        if not isinstance(checksum, str) or not re.fullmatch(r'[0-9a-f]{64}', checksum):
            raise ValueError('Invalid shared archive checksum')
        if digest_file(store / 'blobs' / f'{checksum}.romfs') != checksum:
            raise ValueError(f'Shared archive failed integrity check: {checksum}')
    payload = '3ds-system-archives 1\n' + ''.join(
        f'{title_id} {checksum}\n' for title_id, checksum in sorted(archives.items()))
    fd, temporary = tempfile.mkstemp(prefix='.active-', dir=store)
    try:
        with os.fdopen(fd, 'wb') as stream:
            stream.write(payload.encode('ascii'))
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, store / 'active.txt')
    finally:
        Path(temporary).unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='folder of extracted title-ID .romfs files')
    parser.add_argument('store', type=Path, help='shared system-archive storage folder')
    parser.add_argument('--activate', action='store_true', help='select the imported set for the Wii U')
    args = parser.parse_args()
    try:
        manifest = import_archives(args.source, args.store)
        if args.activate:
            activate_set(args.store, manifest)
        print(manifest)
    except (OSError, ValueError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
