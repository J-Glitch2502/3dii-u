"""Will a code mod recompile? check_mod_code.py <mod zip or folder> <game>: puts the mod's code patch on the game as the Builder does, then
follows all the code it brings or changes with the recompiler's own analysis, and lists what a console would stop at:

  branch      a branch to somewhere that isn't known as code ("undefined instruction" on the console)
  jump        a switch whose targets aren't known, or a jump through a fixed pointer to code that isn't compiled ("missing code")

<game> is a decrypted dump (.3ds, .cci, .cxi, .cia) of the region and version the mod is for, or a folder with a clean code.bin and
exheader.bin. Works for any game and region: nothing in it knows a mod or an address. Neither file is changed. A pass says nothing about
jumps through pointers the game computes while it runs, nor how the mod plays. Exit code 0 if nothing was found."""
import argparse
import json
import os
import sys
import tempfile
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'builder'), str(ROOT / 'third_party/3dsrecomp/tools')]
import dumps  # noqa: E402
import mods  # noqa: E402
from recomp import gen, image  # noqa: E402


def clean_program(game, out):
    """the game's code.bin, exheader.bin and info.json in out; returns its title id and version"""
    version = None
    if os.path.isdir(game):
        code, ex = ((Path(game) / n).read_bytes() for n in ('code.bin', 'exheader.bin'))
        if json.loads((Path(game) / 'info.json').read_text(encoding='utf-8')).get('mod_code'):
            sys.exit('That folder already has a mod in it: give the game\'s own dump.')
    else:
        dump = dumps.Dump(game)
        if dump.encrypted():
            sys.exit('That dump is encrypted: give a decrypted one, or the folder of a build kept with --keep.')
        version = mods.code_version(dump)
        program = dump.program()
        nh, ex = program.pread(0, 0x200), program.pread(0x200, 0x800)
        code = dumps.exefs_files(program, nh, only=('.code',))['.code']
        if ex[0xD] & 1:
            code = dumps.blz_decompress(code)
    info = dumps.program_info(ex)
    (out / 'code.bin').write_bytes(code)
    (out / 'exheader.bin').write_bytes(ex)
    (out / 'info.json').write_text(json.dumps(info), encoding='utf-8')
    return int(info['program_id'], 16), version


def literal_jump(i, img):
    """the address `ldr pc, [pc, #n]` jumps to at first, or None for another instruction"""
    if i.thumb or (i.word & 0x0F7FF000) != 0x051FF000:
        return None
    n = i.word & 0xFFF
    return img.read32(i.addr + 8 + (n if i.word & 0x800000 else -n))


def unknown_switch(i, an):
    """whether this is `add pc, pc, rX, lsl #2` or `ldr pc, [rB, rX, lsl #2]`, whose targets are fixed, without all of them being known"""
    if i.thumb or not ((i.word & 0x0FFFFFF0) == 0x008FF100 or (i.word & 0x0FF00FF0) == 0x07900100 and i.word >> 12 & 15 == 15):
        return False
    if len(i.jt or ()) < 2:
        return True
    # a switch that loads how far to jump from a table, which wasn't read: the recompiler then takes the branches after it for the cases
    rm, before = i.word & 15, an.img.read32(i.addr - 4) or 0
    loads = (before & 0x0C100000) == 0x04100000 or (before & 0x0E100090) == 0x00100090 and before & 0x60
    return (i.word & 0x0FFFFFF0) == 0x008FF100 and bool(loads) and before >> 12 & 15 == rm and an.byte_table(i.addr, rm) is None


def problems(img, log=lambda *a: None):
    """[(address, kind, what)] in the code a mod brought or changed, and how many functions and instructions that is"""
    an = gen.Analyzer(img, log=log, abi=True, mixed_abi=True)
    keys = an.discover()
    mod = [tuple(r) for r in (*img.mod_added, *img.mod_changed)]
    inside = lambda a: any(lo <= a < hi for lo, hi in mod)  # noqa: E731
    changed = {a for lo, hi in img.mod_changed for a in range(lo, hi, 2)}
    found, seen, functions = {}, set(), 0
    for k in keys:
        own = any(lo <= k & ~1 < hi for lo, hi in img.mod_added)
        insts, _ = an.explore(k)
        if not own and changed.isdisjoint(insts):
            continue
        functions += 1
        for a, i in insts.items():
            if not inside(a):
                continue
            seen.add(a)
            if i.kind == gen.UDF and not an.is_trap(i):
                found[a] = ('branch' if 'branch' in (i.note or '') else 'code', f'{i.word:08x} {i.note or "undefined instruction"} (in {k & ~1:08x})')
            elif i.kind == gen.JMP and not i.ret:
                to = literal_jump(i, img)
                if to is not None:
                    if not img.in_text(to & ~1) or an.decode(to & ~1, to & 1) is None:
                        found[a] = ('jump', f'{i.word:08x} through a pointer to {to:08x}, which is no code')
                elif unknown_switch(i, an):
                    found[a] = ('jump', f'{i.word:08x} a switch whose targets aren\'t known (in {k & ~1:08x})')
    return sorted((a, *v) for a, v in found.items()), functions, len(seen)


def check(mod_path, game, limit=40):
    with tempfile.TemporaryDirectory() as d:
        out = Path(d)
        title, version = clean_program(game, out)
        mod = mods.Mod(str(mod_path), title, version)
        try:
            if not mod.codes:
                sys.exit('This mod changes no code (code.bin, code.ips or code.bps): there is nothing to recompile.')
            print(f'{title:016X}: {mod.codes[0]}')
            mod.romfs, mod.loose = {}, []  # the code alone
            mods.apply([mod], str(out))
        finally:
            mod.close()
        img = image.Image(str(out))
        if not img.mod_added and not img.mod_changed:
            print('The patch makes no changes the Builder tracks: it leaves this game as it was, or replaces the program as a whole.')
            return 1
        found, functions, instructions = problems(img)
    print(f'{functions} functions, {instructions} instructions of the mod\'s own or changed by it; {len(found)} problems')
    for a, kind, what in found[:limit]:
        print(f'  {a:08x} {kind:7} {what}')
    if len(found) > limit:
        print('  ...', dict(Counter(kind for _, kind, _ in found)))
    return int(bool(found or not instructions))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('mod', type=Path)
    parser.add_argument('game')
    a = parser.parse_args()
    try:
        sys.exit(check(a.mod, a.game))
    except (mods.ModError, dumps.DumpError) as e:
        sys.exit(str(e))
