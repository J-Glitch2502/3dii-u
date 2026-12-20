"""The Mii heads' renderer (port/wiiu/mii_head.cpp) on made-up face parts: a file is read, unpacked and drawn as it should be, and one that is
damaged gives no picture and no crash. No file of Nintendo's is needed."""
import os
import random
import struct
import subprocess
import sys
import zlib

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [ROOT + '/tools/win', ROOT + '/tools']
import build3ds  # noqa: E402

WORK = build3ds.WORK + '/selftest/mii_head'
TEXTURES, SHAPES, SIDE = 317, 857, 64
T_EYE, T_BROW, T_MOUTH = 135, 197, 256
S_FACE, S_MASK, S_HAIR = 268, 281, 329


def shape(x0, y0, x1, y1, z, extra=b''):
    """a flat rectangle that faces the player, its texture over the whole of it"""
    corners = [(x0, y1, 0, 0), (x1, y1, 1, 0), (x0, y0, 0, 1), (x1, y0, 1, 1)]
    data = [b''.join(struct.pack('>4f', x, y, z, 0) for x, y, _, _ in corners), struct.pack('>I', 511 << 20) * 4,
            b''.join(struct.pack('>2f', u, v) for _, _, u, v in corners), bytes([127, 0, 0, 127]) * 4, bytes([0, 255, 0, 0]) * 4,
            struct.pack('>6H', 0, 2, 1, 1, 2, 3)]
    at, places = 72 + len(extra), []
    for d in data:
        places.append(at)
        at += len(d)
    return struct.pack('>12I', *places, *[len(d) for d in data[:5]], 6) + bytes(24) + extra + b''.join(data)


def picture(colour):
    """32x32 of one colour, 1 or 4 bytes a pixel: the tiles' order can't be seen"""
    return bytes(colour) * 1024 + struct.pack('>IHHBBH', 0, 32, 32, 1, {1: 0, 4: 2}[len(colour)], 0)


def parts_file(level):
    parts = {}
    parts['s', S_FACE] = shape(-30, 0, 30, 60, 0, struct.pack('>9f', 0, 60, 0, 0, 30, 0, 0, 0, 0))
    parts['s', S_MASK] = shape(-30, 0, 30, 60, 1)
    parts['s', S_HAIR + 5] = shape(-30, -8, 30, 8, 2)
    parts['t', T_EYE] = picture((255, 0, 0, 255))  # black, all of it
    parts['t', T_BROW] = picture((0,))
    parts['t', T_MOUTH] = picture((0, 0, 0, 0))
    lists = {'t': [bytes(16)] * TEXTURES, 's': [bytes(16)] * SHAPES}
    at, body = 0x14 + 44 + TEXTURES * 16 + 48 + SHAPES * 16, b''
    for (kind, i), raw in parts.items():
        packer = zlib.compressobj(level, zlib.DEFLATED, 15, 8, zlib.Z_FIXED if level == 1 else zlib.Z_DEFAULT_STRATEGY)
        packed = packer.compress(raw) + packer.flush()
        lists[kind][i] = struct.pack('>4I', at + len(body), len(raw), len(packed), 0)
        body += packed
    return b'FFRA' + bytes(16 + 44) + b''.join(lists['t']) + bytes(48) + b''.join(lists['s']) + body


def mii(hair=5, skin=0, colour=7):
    d = bytearray(96)
    d[0x2E] = d[0x2F] = 64
    struct.pack_into('<I', d, 0x30, skin << 5 | hair << 16 | colour << 24)
    struct.pack_into('<I', d, 0x34, 4 << 9 | 3 << 13 | 4 << 16 | 2 << 21 | 12 << 25)
    struct.pack_into('<I', d, 0x38, 4 << 8 | 3 << 12 | 6 << 16 | 2 << 21 | 10 << 25)
    return bytes(d)


def main():
    os.makedirs(WORK, exist_ok=True)
    exe = WORK + '/test_mii_head.exe'
    subprocess.run(build3ds.HOST_CXX + ['-std=c++20', '-O2', '-Wall', '-Werror', f'-I{build3ds.PORT}/wiiu', '-static', ROOT + '/tools/test_mii_head.cpp',
                                        build3ds.PORT + '/wiiu/mii_head.cpp', '-lpthread', '-o', exe], check=True)

    def draw(file, miis):
        with open(WORK + '/parts.bin', 'wb') as f:
            f.write(file)
        with open(WORK + '/miis.bin', 'wb') as f:
            f.write(b''.join(miis))
        run = subprocess.run([exe, WORK + '/parts.bin', WORK + '/miis.bin', str(SIDE), WORK + '/out.bin'], capture_output=True, text=True, timeout=60)
        assert run.returncode == 0, run
        with open(WORK + '/out.bin', 'rb') as f:
            return run.stdout.split(), f.read()

    whole = 28 + SIDE * SIDE * 4
    pictures = []
    for level in (0, 1, 9):  # stored, with the fixed codes, with its own
        sizes, out = draw(parts_file(level), [mii(), mii(skin=5), mii(hair=132), mii(skin=6)])
        assert sizes == [str(whole)] * 2 + ['0'] * 2, sizes  # the last two are no Miis
        pictures.append(out)
    assert pictures[0] == pictures[1] == pictures[2]

    def at(x, y, n=0):
        p = (n * SIDE * SIDE + y * SIDE + x) * 4
        return pictures[0][p:p + 4]

    assert at(1, 1)[3] == 0 and at(SIDE - 2, SIDE // 2)[3] == 0  # nothing beside the head
    light, dark = at(SIDE // 2, 38), at(SIDE // 2, 38, 1)
    assert light[3] == dark[3] == 255 and light[0] > light[1] > light[2] and light[0] > dark[0] + 80, (light, dark)  # skin, of two colours
    hair = at(SIDE // 2, next(y for y in range(SIDE) if at(SIDE // 2, y)[3] == 255) + 2)
    assert hair[0] > hair[1] > hair[2] and hair[2] < light[2] - 30, (hair, light)
    black = [x for x in range(SIDE) if any(at(x, y)[3] == 255 and max(at(x, y)[:3]) < 12 for y in range(15, 45))]
    assert black and min(black) < SIDE // 2 < max(black) and abs(min(black) + max(black) - (SIDE - 1)) <= 2, black  # two eyes, as far from the middle

    good = parts_file(9)
    assert draw(b'', [mii()])[0] == ['no', 'parts'] and draw(b'FFRB' + good[4:], [mii()])[0] == ['no', 'parts']
    dice, lists = random.Random(1), len(good) - 1500
    for i in range(60):  # damaged: whatever comes of it, it ends well
        bad = bytearray(good)
        for _ in range(dice.randrange(1, 40)):
            bad[dice.randrange(lists if i % 2 else 4, len(bad))] = dice.randrange(256)
        draw(bytes(bad[:dice.randrange(lists, len(bad))] if i % 3 == 0 else bad), [mii()])
    print('Mii heads: drawn from made-up parts, damaged ones survived')


main()
