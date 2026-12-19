"""Check USA Single Screen 3.3 hardware hooks with the builder and ARM analyzer.

Pass the release ZIP and optionally --game-dir pointing to a retained builder
workspace containing code.bin and info.json. Without it, use a zero-filled
fixture with the emulator header as a layout proxy. No game files are changed.
"""
import argparse
from pathlib import Path
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'builder'), str(ROOT / 'third_party/3dsrecomp/tools')]
import dumps
import mods
from recomp import gen, image

HOOK = 0x3016F0
TITLE = 0x0004000000033500


def check(archive, game_dir, tmp):
    mod = mods.Mod(str(archive), TITLE)
    try:
        if len(mod.codes) != 1 or not mod.exheader:
            raise ValueError('Expected one USA hardware IPS and ExHeader')
        patch = mod.read(mod.codes[0])
        layout = dumps.program_info(mod.read(mod.exheader))
        print('Builder selected', mod.codes[0])
        base = layout['text']['addr']
        data = layout['data']
        end = data['addr'] + data['size']
        expected = mods.apply_ips(b'', patch)
        offset = HOOK - base
        if expected[offset:offset + 4] != bytes.fromhex('e9290cea'):
            raise ValueError('Unexpected hook for USA 3.3 hardware')
        if game_dir is None:
            print('Synthetic base, emulator layout proxy, executable patches only')
            with zipfile.ZipFile(archive) as z:
                header = z.read('SingleScreen_3.3/USA/Emulator/load/mods/0004000000033500/exheader.bin')
            before = dumps.program_info(header)
            size = sum(before[k]['pages'] for k in ('text', 'rodata', 'data')) * 4096
            (tmp / 'code.bin').write_bytes(bytes(size))
            (tmp / 'exheader.bin').write_bytes(header)
            mod.romfs, mod.loose = {}, []
            mods.apply([mod], str(tmp))
            game_dir = tmp
    finally:
        mod.close()
    img = image.Image(str(game_dir))
    if img.info['program_id'] != layout['program_id']:
        raise ValueError('Game title mismatch')
    print('Recognized injected ranges:', [(hex(a), hex(b)) for a, b in img.mod_added])
    analyzer = gen.Analyzer(img)
    # A second fill distinguishes fully supplied words from partial IPS edits.
    alternate = mods.apply_ips(b'\xff' * len(expected), patch)
    ctx = gen.arm.Ctx(img.ro_read)
    checked = failed = 0
    pending = set()
    for off in range(0, layout['text']['size'], 4):
        raw = expected[off:off + 4]
        if raw != alternate[off:off + 4] or raw[3] & 14 != 10:
            continue
        pc = base + off
        word = int.from_bytes(raw, 'little')
        branch = gen.arm.decode(pc, word, ctx)
        if branch.kind not in (gen.B, gen.CALL) or not data['addr'] <= branch.target < end:
            continue
        checked += 1
        actual = analyzer.decode(pc, False)
        target = branch.target
        pending.add(target)
        entry = analyzer.decode(target & ~1, target & 1)
        if (actual is None or actual.word != word or actual.kind != branch.kind
                or entry is None or entry.kind == gen.UDF):
            print(f'FAIL {pc:08x} -> {target:08x}:', actual and actual.note, entry and entry.note)
            failed += 1
        elif pc == HOOK:
            print(f'{pc:08x} -> {target:08x}:', entry.note)
    print(f'{checked} complete ARM branch words targeting data, {failed} failures')
    seen = set()
    while pending:
        key = pending.pop()
        pc, thumb = key & ~1, key & 1
        if key in seen or not data['addr'] <= pc < end:
            continue
        seen.add(key)
        inst = analyzer.decode(pc, thumb)
        if inst is None or (inst.kind == gen.UDF and not analyzer.is_trap(inst)):
            print(f'Unresolved at {key:08x}:', inst and inst.note)
            failed += 1
            continue
        if inst.kind == gen.B:
            pending.add(inst.target | thumb)
        elif inst.kind == gen.CALL:
            pending.add(inst.target)
        if inst.falls_through:
            pending.add(key + inst.size)
    print(f'{len(seen)} instruction locations followed inside data, {failed} total failures')
    return int(bool(failed or not checked))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('--game-dir', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        sys.exit(check(args.archive, args.game_dir, Path(tmp)))
