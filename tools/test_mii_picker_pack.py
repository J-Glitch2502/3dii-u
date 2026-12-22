"""The Mii picker's pictures as the game makes them from the console's amiibo Settings (port/wiiu/mii_picker_pack.cpp), against
builder/miipicker.py's, on a made-up archive of random pictures in every format and tiling they come in: the same to within a shade.
A damaged archive gives no pictures and no crash. No file of Nintendo's is needed; with --real <main.cbarc.cmp> it compares on that one too."""
import os
import random
import struct
import subprocess
import sys
import zlib

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [ROOT + '/tools/win', ROOT + '/tools', ROOT + '/builder']
import build3ds  # noqa: E402
import miipicker  # noqa: E402

WORK = build3ds.WORK + '/selftest/mii_picker_pack'
# the layouts and pictures parts() takes
WANTED = {
    'MiiSelectBg': ['MiiSelGrd', 'ScanBg'], 'BtnMii': ['BtnMii_01', 'BtnMiiAccount_01', 'BtnMiiLoading_00'],
    'IconMii': ['IconLoginAccountMii', 'IconAccountMii', 'IconFavoriteMii'], 'BtnCornerSgrSmallBody': ['PictReturnB'],
    'BtnCornerCbnRB': ['PictNextB', 'BtnKeyA_s'], 'BtnCornerSgrSmallLB': ['BtnKeyB_s', 'BtnCornerShadowL', 'BtnCornerL'],
    'BtnMiiSelectScaleUp': ['BtnSideSdw2', 'BtnSide', 'BtnSideSdw1', 'BtnScaleUp'], 'BtnMiiSelectScaleDown': ['BtnScaleDown'],
    'SelectFrame': ['SelectFrame_04', 'SelectFrameGlow_00'], 'MiiBalloon': ['BalloonCornerLNew', 'BalloonCornerC'],
    'BtnArrowMiiSelect_03B': ['BtnTransTriB_00', 'BtnTransTriB_01', 'BtnTransTriB_02'],
    'BtnArrowMiiSelect_03T': ['BtnTransTriT_00', 'BtnTransTriT_01', 'BtnTransTriT_02'],
}
FORMATS = [0x00, 0x01, 0x03, 0x09, 0x0e, 0x0f, 0x10, 0x11, 0x14, 0x17]  # those amiibo Settings has, and their kin


def flim(rnd, w, h, fmt, tiling):
    size, block = miipicker.FORMATS[fmt]
    ew, eh = ((w + 3) // 4, (h + 3) // 4) if block else (w, h)
    need = (ew + 64) * (eh + 32) * size * 2 + 65536  # more than any tiling reaches
    return rnd.randbytes(need) + b'FLIM' + bytes(0x10) + b'imag' + bytes(4) + struct.pack('>HHHBB', w, h, 0, fmt, tiling) + bytes(4)


def sarc(files):
    names = b''
    offsets = []
    for name in files:
        offsets.append(len(names))
        n = name.encode() + b'\0'
        names += n + bytes(-len(n) % 4)
    head = 0x14 + 0x0c + 16 * len(files) + 8 + len(names)
    data_at = (head + 127) // 128 * 128
    data, entries = b'', b''
    for (name, blob), off in zip(files.items(), offsets):
        entries += struct.pack('>4I', 0, 0x01000000 | off // 4, len(data), len(data) + len(blob))
        data += blob + bytes(-len(blob) % 128)
    total = data_at + len(data)
    out = (struct.pack('>4sHHII2H', b'SARC', 0x14, 0xfeff, total, data_at, 0x100, 0) + struct.pack('>4sHHI', b'SFAT', 0x0c, len(files), 0x65)
           + entries + struct.pack('>4sHH', b'SFNT', 8, 0) + names)
    return out + bytes(data_at - len(out)) + data


def archive(seed):
    rnd = random.Random(seed)
    bundle = bytearray(rnd.randbytes(300))
    for layout, pictures in WANTED.items():
        files = {f'blyt/{layout}.bflyt': rnd.randbytes(64)}
        for name in pictures:
            w, h = rnd.randint(5, 90), rnd.randint(5, 90)
            if name == 'MiiSelGrd':
                w, h = 64, 36
            elif name == 'ScanBg':
                w, h = [(64, 36), (90, 50), (40, 20)][seed % 3]  # as it is, smaller and larger
            files[f'timg/{name}^{rnd.choice("lcrs")}.bflim'] = flim(rnd, w, h, rnd.choice(FORMATS), rnd.choice((2, 4)) | rnd.randint(0, 7) << 5)
        bundle += sarc(files) + rnd.randbytes(rnd.randint(0, 200))
    return pack(bytes(bundle))


def pack(bundle):
    return struct.pack('>4s4I', b'ZCMP', 0x1234eeff, 1, 0, len(bundle)).ljust(128, b'\0') + zlib.compress(bundle, 6)


def compare(exe, file, name):
    out = f'{WORK}/out_{name}'
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        os.remove(os.path.join(out, f))
    run = subprocess.run([exe, file, out], capture_output=True, text=True, timeout=120)
    assert run.returncode == 0 and run.stdout.startswith('made '), (name, run)
    with open(file, 'rb') as f:
        want = miipicker.parts(miipicker.unpack(f.read()))
    assert sorted(f[:-4] for f in os.listdir(out)) == sorted(want), name
    worst, total, count = 0, 0, 0
    for key, im in want.items():
        with open(f'{out}/{key}.tex', 'rb') as f:
            blob = f.read()
        magic, w, h, fmt, sw, sh, size = struct.unpack_from('>4s6I', blob)
        assert (magic, w, h, fmt, sw, sh, size) == (b'VCT1', im.width, im.height, 0, im.width, im.height, im.width * im.height * 4), (name, key)
        got, ref = blob[28:], im.tobytes()
        # as they're seen: a colour by its alpha (where hardly any shows, a shade's rounding moves the colour itself a long way)
        diff = [abs(got[i] * (got[i | 3] if i & 3 != 3 else 255) - ref[i] * (ref[i | 3] if i & 3 != 3 else 255)) // 255 for i in range(len(ref))]
        worst, total, count = max(worst, max(diff)), total + sum(diff), count + len(diff)
        assert max(diff) <= 3, f'{name} {key}: {max(diff)} apart'
    print(f'{name}: {len(want)} pictures, {run.stdout.split(" in ")[1].strip()}, at most {worst} apart, on average {total / count:.4f}')


def main():
    os.makedirs(WORK, exist_ok=True)
    exe = WORK + '/test_mii_picker_pack.exe'
    subprocess.run(build3ds.HOST_CXX + ['-std=c++20', '-O2', '-Wall', '-Werror', '-fno-exceptions', f'-I{build3ds.PORT}/wiiu', '-static',
                                        ROOT + '/tools/test_mii_picker_pack.cpp', build3ds.PORT + '/wiiu/mii_picker_pack.cpp',
                                        build3ds.PORT + '/wiiu/overlay_art.cpp', '-lpthread', '-o', exe], check=True)
    for seed in range(3):
        file = f'{WORK}/made_{seed}.cmp'
        with open(file, 'wb') as f:
            f.write(archive(seed))
        compare(exe, file, f'made-up {seed}')
    with open(f'{WORK}/made_0.cmp', 'rb') as f:
        good = f.read()
    rnd = random.Random(7)
    damaged = [good[:len(good) // 2], good[:128] + bytes(64) + good[192:], good[:20] + b'\xff' * 4 + good[24:], b'ZCMP',
               pack(rnd.randbytes(5000)), pack(b'SARC\0\x14\xfe\xff' + bytes(40))]
    for i in range(12):
        b = bytearray(good)
        for _ in range(8):
            b[rnd.randrange(128, len(b))] ^= 1 << rnd.randrange(8)
        damaged.append(bytes(b))
    for i, d in enumerate(damaged):
        file = f'{WORK}/damaged.cmp'
        with open(file, 'wb') as f:
            f.write(d)
        run = subprocess.run([exe, file, WORK], capture_output=True, text=True, timeout=120)
        assert run.returncode == 0 and (run.stdout.startswith('error: ') or run.stdout.startswith('made ')), (i, run)
    print(f'{len(damaged)} damaged archives: no crash')
    if '--real' in sys.argv:
        compare(exe, sys.argv[sys.argv.index('--real') + 1], 'real')
    print('ok')


if __name__ == '__main__':
    main()
