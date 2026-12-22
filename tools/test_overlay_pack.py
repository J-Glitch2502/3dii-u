"""The options menu's pictures as a game takes them from the console's System Settings (overlay::pack::make), on a made-up Set2.pack: each in
its own cell, our drawing kept where one is missing or damaged, never the whole archive read, and no crash on a damaged one. No file of
Nintendo's is needed; --real <Set2.pack> makes them from that one too, into pieces.bin beside the test (tools/test_overlay_menu.cpp draws with it)."""
import os
import random
import struct
import subprocess
import sys

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [ROOT + '/tools/win', ROOT + '/tools', ROOT + '/builder']
import build3ds  # noqa: E402
from test_mii_picker_pack import sarc  # noqa: E402

WORK = build3ds.WORK + '/selftest/overlay_pack'
WIDTH = 1280
# picture: (its layout, its cell)
WANTED = {'PictB_120': ('ConfigScrollTop_01', (0, 0, 192, 192)), 'PictB_239': ('ConfigScrollTop_01', (192, 0, 192, 192)),
          'PictB_174': ('ConfigScrollTop_01', (384, 0, 192, 192)), 'PictB_171': ('ConfigScrollTop_01', (576, 0, 192, 192)),
          'PictB_132': ('ConfigScrollTop_01', (768, 0, 192, 192)), 'PictB_500': ('ConfigScrollTop_01', (960, 0, 192, 192)),
          'PictB_012': ('BtnCornerLB', (1152, 0, 96, 96)), 'PictT_029': ('BtnCornerLB', (1152, 96, 96, 96)), 'BtnKeyB_s': ('BtnCornerLB', (392, 256, 56, 60)),
          'BtnKeyA_s': ('BtnCornerRB', (392, 192, 56, 60)), 'BtnLauncherR_00': ('BtnSlide_00', (272, 192, 114, 187))}
# and what isn't one of the menu's: the hand (its shadow under it, then its outline) and the GamePad's front, after those
MORE = {'CursorBaseShadow': ('Cursor', (128, 128)), 'CursorBase_00': ('Cursor', (128, 128)), 'CursorBaseAlpha_01': ('Cursor', (128, 128)),
        'FirstBootPict_04': ('ConfigReminderDRC', (420, 250))}
ART, HAND = 1280 * 416 * 2, 128 * 128 * 2


def yaz0(d):  # with runs copied from just before, near and far lengths alike
    out, steps, i = b'', [], 0
    while i < len(d):
        n = 0
        if i:
            while n < 273 and i + n < len(d) and d[i + n] == d[i - 1]:
                n += 1
        if n >= 3:
            steps.append((0, struct.pack('>H', (n - 2) << 12) if n < 18 else struct.pack('>HB', 0, n - 18)))
            i += n
        else:
            steps.append((1, d[i:i + 1]))
            i += 1
    for g in range(0, len(steps), 8):
        part = steps[g:g + 8]
        out += bytes([sum(s[0] << (7 - k) for k, s in enumerate(part))]) + b''.join(s[1] for s in part)
    return b'Yaz0' + struct.pack('>I', len(d)) + bytes(8) + out


def flim(w, h, grey, alpha):  # one shade throughout, 8 bits each of luminance and alpha, so that any tiling gives it back
    return bytes((grey, alpha)) * ((w + 64) * (h + 32) * 2) + b'FLIM' + bytes(0x10) + b'imag' + bytes(4) + struct.pack('>HHHBB', w, h, 0, 3, 4) + bytes(4)


def archive(without=()):
    layouts = {}
    for i, (name, (layout, _)) in enumerate(WANTED.items()):
        if name not in without:
            layouts.setdefault(layout, {})[f'timg/{name}^t.bflim'] = flim(40 + i, 30 + i, 10 + 20 * i, 250 - 10 * i)
    for i, (name, (layout, size)) in enumerate(MORE.items()):
        if name not in without:
            layouts.setdefault(layout, {})[f'timg/{name}^t.bflim'] = flim(*size, 40 + 50 * i, 100 + 50 * i if i != 1 else 255)
    files = {f'Common/Layout/{k}.szs': yaz0(sarc({f'{k}.arc': sarc(v)})) for k, v in layouts.items()}
    files['Common/Layout/Another.szs'] = bytes(3 << 20)  # nobody asked for
    return sarc(files)


def run(exe, blob, name):
    file, out = f'{WORK}/{name}.pack', f'{WORK}/{name}.bin'
    with open(file, 'wb') as f:
        f.write(blob)
    r = subprocess.run([exe, file, out], capture_output=True, text=True, timeout=120)
    assert r.returncode == 0, (name, r)
    with open(out, 'rb') as f:
        la = f.read()
    return int(r.stdout.split()[0]), int(r.stdout.split(', ')[1].split()[0]), la


def cell(la, box):
    x, y, w, h = box
    return b''.join(la[((y + j) * WIDTH + x) * 2:((y + j) * WIDTH + x + w) * 2] for j in range(h))


def main():
    os.makedirs(WORK, exist_ok=True)
    exe = WORK + '/test_overlay_pack.exe'
    subprocess.run(build3ds.HOST_CXX + ['-std=c++20', '-O2', '-Wall', '-Werror', '-fno-exceptions', f'-I{build3ds.PORT}/wiiu', '-static', ROOT + '/tools/test_overlay_pack.cpp',
                                        build3ds.PORT + '/wiiu/mii_picker_pack.cpp', build3ds.PORT + '/wiiu/overlay_art.cpp', '-lpthread', '-o', exe], check=True)
    good = archive()
    placed, read, la = run(exe, good, 'made')
    assert placed == len(WANTED) + len(MORE) and read < 3 << 20, (placed, read)
    assert len(la) == ART + 2 * HAND + 420 * 250 * 2, len(la)
    each = [set(zip(*[iter(la[a:b])] * 2)) for a, b in ((ART, ART + HAND), (ART + HAND, ART + 2 * HAND), (ART + 2 * HAND, len(la)))]
    assert each == [{(90, 255)}, {(140, 200)}, {(190, 250)}], each
    for i, (name, (_, box)) in enumerate(WANTED.items()):
        assert set(zip(*[iter(cell(la, box))] * 2)) == {(10 + 20 * i, 250 - 10 * i)}, name
    none, _, own = run(exe, bytes(100), 'nothing')
    assert none == 0 and not any(own[ART:])
    gone = ('PictB_171', 'BtnLauncherR_00', 'CursorBase_00', 'CursorBaseShadow', 'CursorBaseAlpha_01')
    placed, _, la = run(exe, archive(gone), 'some')
    assert placed == len(WANTED) - 2 + 1 and not any(la[ART:ART + 2 * HAND]) and any(la[ART + 2 * HAND:]) and all((cell(la, box) == cell(own, box)) == (name in gone) for name, (_, box) in WANTED.items())
    rnd = random.Random(5)
    for i in range(24):
        b = bytearray(good if i % 4 else good[:rnd.randrange(len(good))])
        for _ in range(12):
            b[rnd.randrange(len(b) if i % 2 else min(len(b), 4000))] ^= 1 << rnd.randrange(8)
        assert 0 <= run(exe, bytes(b), 'damaged')[0] <= len(WANTED) + len(MORE)
    print('the options menu\'s pictures: in their cells, ours where one is missing, 24 damaged archives without a crash')
    if '--real' in sys.argv:
        r = subprocess.run([exe, sys.argv[sys.argv.index('--real') + 1], WORK + '/pieces.bin'], capture_output=True, text=True)
        print('real:', r.returncode, r.stdout.strip(), WORK + '/pieces.bin')


if __name__ == '__main__':
    main()
