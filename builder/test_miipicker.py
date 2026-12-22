#!/usr/bin/env python3
"""miipicker.py on a made-up amiibo Settings (nothing of Nintendo's): its archive found and unpacked, a damaged one refused, tiled pictures
put in rows, and the pack's files as the game reads them. test_miipicker.py"""
import os
import struct
import sys
import tempfile
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import miipicker  # noqa: E402

PICTURES = {
    'MiiSelectBg': ('ScanBg', 'MiiSelGrd'), 'BtnMii': ('BtnMii_01', 'BtnMiiAccount_01', 'BtnMiiLoading_00'),
    'IconMii': ('IconLoginAccountMii', 'IconAccountMii', 'IconFavoriteMii'), 'BtnCornerSgrSmallBody': ('PictReturnB',),
    'BtnCornerCbnRB': ('PictNextB', 'BtnKeyA_s'), 'BtnCornerSgrSmallLB': ('BtnKeyB_s', 'BtnCornerShadowL', 'BtnCornerL'),
    'BtnMiiSelectScaleUp': ('BtnSideSdw2', 'BtnSide', 'BtnSideSdw1', 'BtnScaleUp'), 'BtnMiiSelectScaleDown': ('BtnScaleDown',),
    'SelectFrame': ('SelectFrame_04', 'SelectFrameGlow_00'), 'MiiBalloon': ('BalloonCornerLNew', 'BalloonCornerC'),
    'BtnArrowMiiSelect_03B': ('BtnTransTriB_00', 'BtnTransTriB_01', 'BtnTransTriB_02'),
    'BtnArrowMiiSelect_03T': ('BtnTransTriT_00', 'BtnTransTriT_01', 'BtnTransTriT_02')}


def flim(w, h, color, mode=2):
    """one colour, RGBA: the same in any tiling"""
    stored = bytes(color) * (max(32, (w + 31) // 32 * 32) * ((h + 15) // 16 * 16))
    return stored + b'FLIM' + bytes(0x18) + struct.pack('>HHHBB', w, h, 0x800, 9, mode) + struct.pack('>I', len(stored))


def sarc(files):
    names, nodes, data = b'', b'', b''
    for i, (name, body) in enumerate(files.items()):
        nodes += struct.pack('>4I', i, 0x01000000 | len(names) // 4, len(data), len(data) + len(body))
        raw = name.encode() + b'\0'
        names += raw + bytes(-len(raw) % 4)
        data += body
    head = 0x14 + 12 + len(nodes) + 8 + len(names)
    return (b'SARC' + struct.pack('>HHII', 0x14, 0xfeff, head + len(data), head) + bytes(4) + b'SFAT' + struct.pack('>HHI', 12, len(files), 101) +
            nodes + b'SFNT' + struct.pack('>HH', 8, 0) + names + data)


def compressed(layouts):
    bundle = b'CA01' + bytes(60)
    for layout, names in layouts.items():
        files = {f'blyt/{layout}.bflyt': b'FLYT'}
        files.update({f'timg/{n}^t.bflim': flim(24, 20, (10, 200, 30, 255)) for n in names})
        bundle += sarc(files)
    return b'ZCMP' + bytes(124) + zlib.compress(bundle)


def refused(f):
    try:
        f()
    except miipicker.MiiPickerError:
        return True
    return False


# each element where the GPU puts it: told apart by its own bytes, all of them found once
def tiling(size, mode, w, h):
    pitch = max(32, 32 * (256 // (size * 8) // 8)) if mode == 4 else max(8, 256 // size // 8)
    stored = (w + pitch - 1) // pitch * pitch * ((h + 15) // 16 * 16)
    rows = miipicker.untile(b''.join(i.to_bytes(size, 'big') if size > 1 else bytes([i % 251]) for i in range(stored)), w, h, size, mode | 0x60)
    if size > 1:
        seen = [int.from_bytes(rows[i:i + size], 'big') for i in range(0, len(rows), size)]
        assert len(set(seen)) == w * h and max(seen) < stored
    return rows


for size in (1, 2, 4, 8, 16):
    for mode in (2, 4):
        tiling(size, mode, 64, 32)
first = tiling(4, 2, 16, 8)  # 4 bytes: x0 x1 y0 x2 y1 y2 within a tile of 8x8, the next tile after it
assert [int.from_bytes(first[i * 4:i * 4 + 4], 'big') for i in (0, 1, 2, 4, 8, 16)] == [0, 1, 2, 8, 64, 4]
assert refused(lambda: miipicker.untile(bytes(64), 64, 64, 4, 4)) and refused(lambda: miipicker.untile(bytes(1 << 16), 8, 8, 4, 1))

with tempfile.TemporaryDirectory() as tmp:
    title = os.path.join(tmp, 'mlc01', 'sys', 'title', '00050030', '1006d20a')
    folder = os.path.join(title, 'content', 'arcmain')
    os.makedirs(folder)
    source = os.path.join(folder, 'main.cbarc.cmp')
    with open(source, 'wb') as f:
        f.write(compressed(PICTURES))
    assert all(miipicker.archive(p) == source for p in (title, os.path.join(title, 'content'), source))
    assert miipicker.archive(tmp) is None
    assert miipicker.find([], [os.path.join(tmp, 'mlc01')]) == source
    assert miipicker.find([os.path.dirname(title)], []) == source
    out = os.path.join(tmp, 'pack')
    assert not miipicker.ready(out)
    miipicker.pack(title, out, lambda s: None)
    assert miipicker.ready(out)
    names = {n[:-4] for n in os.listdir(out) if n.endswith('.tex')}
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'port', 'wiiu', 'gx2_backend.cpp'), encoding='utf-8') as f:
        wanted = f.read().split('k_ms_pictures[MP_COUNT] = {', 1)[1].split('}', 1)[0].replace('\n', ' ')
    assert names == {n.strip().strip('"') for n in wanted.split(',')}, 'the game reads other pictures than the pack has'
    for name in names:
        with open(os.path.join(out, name + '.tex'), 'rb') as f:
            b = f.read()
        w, h, fmt, sw, sh, size = struct.unpack_from('>6I', b, 4)
        assert b[:4] == b'VCT1' and len(b) == 28 + size and fmt == 0 and size == sw * sh * 4, name
    with open(os.path.join(out, 'bg.tex'), 'rb') as f:
        assert struct.unpack('>6I', f.read(28)[4:]) == (24, 20, 0, 24, 20, 24 * 20 * 4)

    # a damaged or other archive is refused, and leaves the pack there was
    whole = compressed(PICTURES)
    for bad in (b'nothing', whole[:-20], whole[:128] + b'\0' + whole[129:], compressed({'BtnMii': PICTURES['BtnMii']})):
        with open(source, 'wb') as f:
            f.write(bad)
        assert refused(lambda: miipicker.pack(title, out, lambda s: None)) and miipicker.ready(out)
    assert refused(lambda: miipicker.pack(tmp, out))
print('the Mii list\'s pictures: found, unpacked, put in rows and packed; damaged archives refused')
