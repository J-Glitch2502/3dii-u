#!/usr/bin/env python3
"""controllerpics.py on a made-up Super Smash Bros. for Wii U (nothing of Nintendo's): the game found by its title, its archive's pictures
read and put where the menu has them, a damaged archive refused, our own drawings with something at every button's place, and the pack made
again only when it has to be. test_controllerpics.py"""
import os
import random
import re
import struct
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import controllerpics as c  # noqa: E402


def nut(w, h, rgba):
    """one flat colour as BC3, the same in every block, so any tiling gives it back"""
    r, g, b, a = rgba
    block = bytes([a, a]) + bytes(6) + struct.pack('<HHI', *[(r >> 3) << 11 | (g >> 2) << 5 | b >> 3] * 2, 0)
    size = ((w // 4 + 31) & ~31) * ((h // 4 + 31) & ~31) * 16
    surface = struct.pack('>16I', 1, w, h, 1, 1, 0x33, 0, 1, size, 0, 0, 0, 4, 0, 8192, 0)
    head = b'NTWU' + bytes(12)
    d = bytearray(head + bytes(0xf0))
    struct.pack_into('>I', d, 0x30, 0x100 - 0x10)  # the picture's place, then the surface's
    struct.pack_into('>I', d, 0x38, 0x80 - 0x10)
    d[0x80:0x80 + len(surface)] = surface
    return bytes(d) + block * (size // 16)


def smash(folder, files, version=2):
    """ls, dt00 and the list of files in it, as the game has them; one of the files packed small"""
    strings, places = bytearray(), {}

    def said(s):
        places.setdefault(s, len(strings))
        if places[s] == len(strings):
            strings.extend(s.encode() + b'\0')
        return places[s]

    kinds = ['', '.nut', '/']
    kinds_at = [said(k) for k in kinds]
    rows, part = [], b''
    path = ['ui/', 'lumen/', 'option_button/']
    for depth, name in enumerate(path):
        # the folder with the pictures says that its files are together, in a partition of its own
        rows.append((0, said(name[:-1]) | 2 << 24, 0, 0, 0, depth + 1 | (0x400 if depth == 2 else 0)))
    for i, (name, d) in enumerate(files.items()):
        kept = zlib.compress(d) if i else d
        rows.append((len(part), said(name) | 1 << 24, len(kept), len(d), 0, 4))
        part += kept
    rows.insert(3, (0xbbbbbbbb, 0, 0, 0, 0, 0))
    text = bytes(strings).ljust(0x2000, b'\0')
    listing = bytearray(0x80)
    struct.pack_into('<I', listing, 12, 0x80)
    entries = struct.pack('<I', 0) + struct.pack('<I', 0) + b''.join(struct.pack('<IIiiII', *r) for r in rows)
    struct.pack_into('<II', listing, 32, 0x80 + len(entries), 0)
    struct.pack_into('<I', listing, 40, len(rows))
    whole = bytes(listing) + entries + struct.pack('<I', 1) + text + struct.pack('<I', len(kinds)) + struct.pack(f'<{len(kinds)}i', *kinds_at)
    resource = whole[:0x80] + zlib.compress(whole[0x80:])
    os.makedirs(folder + '/content')
    os.makedirs(folder + '/meta')
    with open(folder + '/content/dt00', 'wb') as f:
        f.write(resource + part)
    keys = [(c.name_hash('resource'), 0, len(resource)), (c.name_hash('data/ui/lumen/option_button/packed'), len(resource), len(part))]
    with open(folder + '/content/ls', 'wb') as f:
        f.write(struct.pack('<hhi', 0x666f, version, len(keys)) + b''.join(struct.pack('<IIi', *k) + (struct.pack('<hh', 0, 0) if version == 2 else b'') for k in keys))
    title(folder, '0005000010145000')


def title(folder, number):
    with open(folder + '/meta/meta.xml', 'w', encoding='utf-8') as f:
        f.write(f'<menu><title_id type="hexBinary" length="8">{number}</title_id></menu>')


def spots():
    """each controller's buttons in overlay_controllers.h: their middles"""
    with open(os.path.join(HERE, '..', 'port', 'wiiu', 'overlay_controllers.h'), encoding='utf-8') as f:
        text = f.read()
    text = text[text.index('k_all'):]
    out = []
    for part in re.split(r'\{\s*"(?=[^"]{6,}")', text)[1:]:
        out.append([(float(x), float(y)) for x, y in re.findall(r'(?:"[^"]+", (?:true|false), |DPAD\()(-?[\d.]+)f?, (-?[\d.]+)f?', part)])
    return out


def main():
    drawn = c.own()
    assert tuple(drawn) and set(drawn) == set(c.NAMES)
    places = spots()
    assert len(places) == len(c.NAMES) and all(len(p) >= 7 for p in places), [len(p) for p in places]
    for name, at in zip(c.NAMES, places):
        assert drawn[name].size == (c.W, c.H)
        for x, y in at:
            px = drawn[name].getpixel((round((x - c.PLACE[0]) * c.SCALE), round((y - c.PLACE[1]) * c.SCALE)))
            assert px[3] > 200, (name, x, y, px)

    with tempfile.TemporaryDirectory() as t:
        red, blue = (248, 0, 0, 255), (0, 0, 248, 255)
        sheets = {'img-00001': nut(2048, 2048, red), 'img-00003': nut(1024, 512, blue), 'img-00002': b'not wanted'}
        smash(t + '/games/Smash', sheets)
        smash(t + '/old/Smash', sheets, version=1)
        content = os.path.join(t, 'games', 'Smash', 'content')
        assert os.path.samefile(c.find([t]), content)
        title(t + '/games/Smash', '0005000010101010')  # another game that is made this way
        assert os.path.samefile(c.find([t]), t + '/old/Smash/content') and c.find([t + '/games']) is None
        assert c.smash_content(t + '/games/Smash') and c.smash_content(content) and not c.smash_content(t)
        for source in (content, t + '/old/Smash/content'):
            got = c.from_smash(source)
            assert set(got) == set(c.NAMES)
            for name, im in got.items():
                want = blue if name == 'gamecube' else red
                box = im.getbbox()
                middle = im.getpixel(((box[0] + box[2]) // 2, box[3] - 40))
                assert all(abs(a - b) <= 8 for a, b in zip(middle, want)), (name, middle)
                corner = [min(p[2] for p in c.SMASH_PICTURES[name]) - c.PLACE[0], min(p[3] for p in c.SMASH_PICTURES[name]) - c.PLACE[1]]
                assert all(abs(b - v * c.SCALE) <= 2 for b, v in zip(box, corner)), (name, box)

        # nothing but its own error from a damaged one
        with open(content + '/dt00', 'rb') as f:
            good = f.read()
        rnd, refused = random.Random(3), 0
        for i in range(30):
            b = bytearray(good[:rnd.randrange(len(good))] if i % 5 == 0 else good)
            for _ in range(20):
                b[rnd.randrange(min(len(b), 1500))] ^= 1 << rnd.randrange(8)
            with open(content + '/dt00', 'wb') as f:
                f.write(b)
            try:
                c.from_smash(content)
            except c.ControllerPicsError:
                refused += 1
        assert refused > 20, refused
        with open(content + '/dt00', 'wb') as f:
            f.write(good)

        out, said = t + '/out', []
        c.pack(out, None, None, said.append)
        assert sorted(os.listdir(out)) == sorted([n + '.tex' for n in c.NAMES if n != 'gamepad'] + ['gamepad-own.tex', 'source.txt']) and 'our own' in said[-1]
        c.pack(out, None, None, said.append)
        assert len(said) == 1  # as it was
        c.pack(out, content, None, said.append)
        assert len(said) == 2 and sorted(os.listdir(out)) == sorted([n + '.tex' for n in c.NAMES] + ['source.txt'])
        c.pack(out, None, None, said.append)
        c.pack(out, content, None, said.append)
        assert len(said) == 2  # Smash's stay, whether it's still there or not
        with open(out + '/pro.tex', 'rb') as f:
            head = f.read()
        assert struct.unpack_from('>4s3I', head) == (b'VCT1', c.W, c.H, c.vcmenu.FMT_BC3) and len(head) > c.W * c.H * .9
    print('controller pictures: ours with every button in its place, a made-up Smash read, 30 damaged ones without a crash, the pack kept')


if __name__ == '__main__':
    main()
