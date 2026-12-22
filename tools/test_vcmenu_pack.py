"""The DS Virtual Console menu's pack as the game makes it from the console's own DS Virtual Console title (port/wiiu/vcmenu_pack.cpp),
against builder/vcmenu.py's, on a made-up menu: the same data.lua (as Lua reads it), scripts and sounds, the same small and font pictures,
and block-compressed pictures that come out as close to the original as Pillow's. A damaged menu gives an error and no crash. No file of
Nintendo's is needed; with --real <content/0010> it compares on that one too."""
import io
import os
import random
import shutil
import struct
import subprocess
import sys

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [ROOT + '/tools/win', ROOT + '/tools', ROOT + '/builder']
import build3ds  # noqa: E402
import vcmenu  # noqa: E402
from PIL import Image  # noqa: E402

WORK = build3ds.WORK + '/selftest/vcmenu_pack'


# ---------------------------------------------------------------- data.lua, as Lua reads it

def read_lua(text):
    """the value data.lua returns: a table as (list of its values without keys, {key: value}), numbers as int or float"""
    i = text.index('\nreturn ') + 8

    def value():
        nonlocal i
        c = text[i]
        if c == '{':
            i += 1
            items, keyed = [], {}
            while text[i] != '}':
                if text[i] == '[':
                    i += 1
                    k = value()
                    assert text[i:i + 2] == ']=', text[i - 20:i + 20]
                    i += 2
                    keyed[k] = value()
                else:
                    items.append(value())
                assert text[i] == ',', text[i - 20:i + 20]
                i += 1
            i += 1
            return (tuple(items), tuple(sorted(keyed.items(), key=lambda kv: repr(kv[0]))))
        if c == '"':
            i += 1
            out = bytearray()
            while text[i] != '"':
                if text[i] == '\\':
                    out.append(int(text[i + 1:i + 4]))
                    i += 4
                else:
                    out.append(ord(text[i]))
                    i += 1
            i += 1
            return bytes(out)
        for word, v in (('true', True), ('false', False), ('NULL', None)):
            if text.startswith(word, i):
                i += len(word)
                return ('word', v)
        j = i
        while text[i] in '0123456789-+.eE':
            i += 1
        n = text[j:i]
        return float(n) if any(x in n for x in '.eE') else int(n)

    return value()


# ---------------------------------------------------------------- a made-up menu

def bmfont(pages, rnd):
    face = b'Made Up Sans\0'
    info = struct.pack('<hBBHBBBBBBBB', -24, 0x30, 0, 100, 1, 2, 3, 4, 5, 1, 1, 2) + face
    common = struct.pack('<HHHHHBBBBB', 28, 22, 256, 256, len(pages), 0x80, 0, 4, 4, 4)
    names = b''.join(p.encode() + b'\0' for p in pages)
    chars = b''.join(struct.pack('<IHHHHhhhBB', c, rnd.randrange(256), rnd.randrange(256), rnd.randrange(30), rnd.randrange(30),
                                 rnd.randint(-5, 5), rnd.randint(-5, 5), rnd.randint(0, 30), rnd.randrange(len(pages)), 15)
                     for c in [32, 65, 66, 0x3042, 0x1F600])
    kern = b''.join(struct.pack('<IIh', 65, 66, -2) for _ in range(3))
    out = b'BMF\x03'
    for kind, b in ((1, info), (2, common), (3, names), (4, chars), (5, kern)):
        out += struct.pack('<BI', kind, len(b)) + b
    return out


def picture(rnd, w, h, mode):
    """a picture with smooth parts and sharp ones, as a menu's are"""
    im = Image.new('RGBA', (w, h))
    px = im.load()
    for y in range(h):
        for x in range(w):
            px[x, y] = ((x * 255) // max(w - 1, 1), (y * 255) // max(h - 1, 1), (x * y) % 256, 255 if (x // 9 + y // 7) % 3 else (x * 37) % 256)
    for _ in range(12):
        x0, y0 = rnd.randrange(w), rnd.randrange(h)
        c = tuple(rnd.randrange(256) for _ in range(4))
        for y in range(y0, min(h, y0 + rnd.randint(1, 20))):
            for x in range(x0, min(w, x0 + rnd.randint(1, 30))):
                px[x, y] = c
    if mode == 'P':
        p = im.convert('RGB').quantize(64)
        p.info['transparency'] = 3
        return p
    return im.convert(mode)


def made_up(top, seed):
    rnd = random.Random(seed)
    shutil.rmtree(top, ignore_errors=True)
    for d in ('data/scripts/menus', 'data/images', 'data/fonts', 'data/sounds/voices', 'data/scenes', 'assets/textures', 'shaders'):
        os.makedirs(os.path.join(top, d))

    def put(path, data):
        with open(os.path.join(top, path), 'wb') as f:
            f.write(data if isinstance(data, bytes) else data.encode('utf-8'))

    put('data/scripts/vcmenus.lua', 'return { open = function() return 1 end }\n')
    put('data/scripts/menus/main.lua', '-- ' + ''.join(chr(rnd.randrange(32, 127)) for _ in range(500)))
    put('data/strings.json', '\ufeff{"VCM_A": {"en": "Back \\u00e9\\u3042 \\ud83d\\ude00 \\"q\\" \\\\ / \\n", "nl": "Terug"}, "list": [1, -0, 2.5, '
        '-3.25e-5, 1e16, 100.0, 0.1, true, false, null, [], {}], "deep": {"a": {"b": {"c": [[[]]]}}}, "dup": 1, "dup": 2}')
    put('data/scenes/menu.scene', '{"sprites": [' + ','.join('{"x": %d, "y": %.3f, "name": "s%d"}' % (i, rnd.random() * 100, i) for i in range(50)) + ']}')
    put('data/scenes/menu.sceneanim', '[' + ','.join(str(rnd.random()) for _ in range(40)) + ']')
    put('configuration_cafe.json', '{"screen": {"w": 1280, "h": 720}}')
    put('data/fonts/made.fnt', bmfont(['made_0.png', '../fonts/Made_1.png'], rnd))
    for name, (w, h, mode) in {'fonts/made_0.png': (128, 64, 'RGBA'), 'fonts/made_1.png': (64, 128, 'RGB'),
                               'images/atlas.png': (300, 203, 'RGBA'), 'images/opaque.png': (130, 70, 'RGB'),
                               'images/small.png': (40, 40, 'RGBA'), 'images/grey.png': (90, 90, 'L'), 'images/greyalpha.png': (66, 66, 'LA'),
                               'images/palette.png': (80, 81, 'P'), 'images/tiny.png': (1, 1, 'RGBA')}.items():
        b = io.BytesIO()
        picture(rnd, w, h, mode).save(b, 'PNG')
        put('data/' + name, b.getvalue())
    b = io.BytesIO()
    picture(rnd, 100, 60, 'RGBA').save(b, 'PNG')
    put('assets/textures/engine.png', b.getvalue())
    put('shaders/x.png', b.getvalue())  # not a picture the menu packs
    for n in ('click.wav', 'voices/hello.wav'):
        put('data/sounds/' + n, b'RIFF' + rnd.randbytes(300))
    put('rom.zip', rnd.randbytes(1000))


# ---------------------------------------------------------------- the two packs side by side

def decoded(blob):
    """a .tex as RGBA, at its own size"""
    _, w, h, fmt, sw, sh, size = struct.unpack_from('>4s6I', blob)
    d = blob[28:]
    assert len(d) == size
    if fmt == 0:
        return Image.frombytes('RGBA', (w, h), d)
    if fmt == 8:
        la = Image.frombytes('LA', (w, h), d)
        return la.convert('RGBA')
    code = b'DXT1' if fmt == 1 else b'DXT5'
    header = struct.pack('<4s7I44x', b'DDS ', 124, 0x1007, sh, sw, 0, 0, 0) + struct.pack('<2I4s5I', 32, 4, code, 0, 0, 0, 0, 0) + struct.pack('<5I', 0x1000, 0, 0, 0, 0)
    return Image.open(io.BytesIO(header + d)).convert('RGBA').crop((0, 0, w, h))


def error(a, b, alpha):
    pa, pb = a.tobytes(), b.tobytes()
    n = len(pa) if alpha else len(pa) * 3 // 4
    return sum(abs(pa[i] - pb[i]) for i in range(len(pa)) if alpha or i % 4 != 3) / n


def compare(exe, source, name):
    ours, theirs = f'{WORK}/{name}_ours', f'{WORK}/{name}_theirs'
    for d in (ours, theirs):
        shutil.rmtree(d, ignore_errors=True)
    os.makedirs(ours)
    run = subprocess.run([exe, source, ours], capture_output=True, text=True, timeout=300)
    assert run.returncode == 0 and run.stdout.startswith('made '), (name, run)
    vcmenu.pack(source, theirs, lambda s: None)
    os.remove(theirs + '/source.txt')
    listing = lambda top: sorted(os.path.relpath(os.path.join(d, f), top).replace(os.sep, '/') for d, _, fs in os.walk(top) for f in fs)  # noqa: E731
    assert listing(ours) == listing(theirs), (name, set(listing(ours)) ^ set(listing(theirs)))
    with open(ours + '/data.lua', encoding='ascii') as f:
        a = read_lua(f.read())
    with open(theirs + '/data.lua', encoding='ascii') as f:
        b = read_lua(f.read())
    assert a == b, f'{name}: data.lua differs'
    worse = []
    for f in (f for f in listing(ours) if f != "data.lua"):  # (compared above, as what it says)
        with open(f'{ours}/{f}', 'rb') as x, open(f'{theirs}/{f}', 'rb') as y:
            mine, pillow = x.read(), y.read()
        if not f.startswith('tex/') or mine[:28] != pillow[:28] or struct.unpack_from('>I', mine, 12)[0] not in (1, 3):
            assert mine == pillow, f'{name}: {f} differs'
            continue
        # block-compressed: how far each comes out from the picture itself
        fmt = struct.unpack_from('>I', mine, 12)[0]
        key = next(k for k, t in vcmenu_textures(theirs).items() if t == f)
        src = Image.open(os.path.join(vcmenu.menu_root(source), *(('data',) if not key.startswith('/assets/') else ()), *key.strip('/').split('/'))).convert('RGBA')
        if fmt == 1:
            src = src.convert('RGB').convert('RGBA')
        e_mine, e_pillow = error(decoded(mine), src, fmt == 3), error(decoded(pillow), src, fmt == 3)
        worse.append((f, e_mine, e_pillow))
        assert e_mine <= e_pillow * 1.5 + 0.5, f'{name}: {f} comes out {e_mine:.2f} from the picture, Pillow\'s {e_pillow:.2f}'
    print(f'{name}: {run.stdout.strip()}; same data, scripts and sounds; block pictures off the original by ' +
          ', '.join(f'{os.path.basename(f)} {m:.2f} (Pillow {p:.2f})' for f, m, p in worse))


def vcmenu_textures(pack):
    """{key: tex file} from a pack's data.lua"""
    with open(pack + '/data.lua', encoding='ascii') as f:
        t = read_lua(f.read())
    textures = dict(t[1])[b'textures']
    return {k.decode(): dict(v[1])[b'file'].decode() for k, v in textures[1]}


def main():
    os.makedirs(WORK, exist_ok=True)
    exe = WORK + '/test_vcmenu_pack.exe'
    subprocess.run(build3ds.HOST_CXX + ['-std=c++20', '-O2', '-Wall', '-Werror', '-fno-exceptions', f'-I{build3ds.PORT}/wiiu', '-static',
                                        ROOT + '/tools/test_vcmenu_pack.cpp', build3ds.PORT + '/wiiu/vcmenu_pack.cpp', '-lpthread', '-o', exe], check=True)
    for seed in range(2):
        top = f'{WORK}/made_{seed}/content/0010'
        made_up(top, seed)
        compare(exe, top, f'made-up {seed}')
    # damaged: no crash, and an error
    top = f'{WORK}/made_0/content/0010'
    rnd = random.Random(9)
    for i in range(14):
        made_up(top, 0)
        victim = rnd.choice(['data/images/atlas.png', 'data/images/opaque.png', 'data/strings.json', 'data/fonts/made.fnt', 'data/images/palette.png'])
        p = os.path.join(top, victim)
        with open(p, 'rb') as f:
            b = bytearray(f.read())
        if i % 3 == 0:
            b = b[:len(b) // 2]
        else:
            for _ in range(6):
                b[rnd.randrange(8 if victim.endswith('.png') else 0, len(b))] ^= 1 << rnd.randrange(8)
        with open(p, 'wb') as f:
            f.write(b)
        out = f'{WORK}/damaged'
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
        run = subprocess.run([exe, top, out], capture_output=True, text=True, timeout=120)
        assert run.returncode == 0 and (run.stdout.startswith('error: ') or run.stdout.startswith('made ')), (i, victim, run)
    shutil.rmtree(top + '/data/scripts')
    run = subprocess.run([exe, top, f'{WORK}/damaged'], capture_output=True, text=True, timeout=120)
    assert run.stdout.startswith('error: no DS Virtual Console menu'), run
    print('14 damaged menus and one without its scripts: no crash')
    if '--real' in sys.argv:
        compare(exe, sys.argv[sys.argv.index('--real') + 1], 'real')
    print('ok')


if __name__ == '__main__':
    main()
