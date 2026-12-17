#!/usr/bin/env python3
"""A picture of the DS Virtual Console menu as the game will draw it, from a pack builder/vcmenu.py made of the player's own copy: the scene
code the console runs (port/wiiu/vcmenu_scene.cpp), built for this PC, gives the quads, and they're drawn here with Pillow. The game's
screens show as grey with their names. Nothing of the pack leaves the PC.

    python tools/vcmenu_preview.py <pack folder> <out.png> [--language nl] [--drc] [--frames 60] [--press 70:right 100:a ...]
(the pack: games/vc_menu in a checkout, after a build or `python builder/vcmenu.py <content folder> <pack folder>`)"""
import argparse
import io
import os
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GXX = 'C:/msys64/mingw64/bin/g++.exe'


def build():
    exe = os.path.join(ROOT, 'build_win_builder', 'vcmenu_preview', 'vcmenu_preview.exe')
    sources = [ROOT + '/tools/vcmenu_preview.cpp', ROOT + '/port/wiiu/vcmenu_scene.cpp', ROOT + '/port/wiiu/vcmenu_lua.cpp', ROOT + '/port/wiiu/lua_all.cpp']
    deps = sources + [ROOT + '/port/wiiu/vcmenu_scene.h', ROOT + '/port/wiiu/screen_layouts.h']
    if not os.path.exists(exe) or any(os.path.getmtime(s) > os.path.getmtime(exe) for s in deps):
        os.makedirs(os.path.dirname(exe), exist_ok=True)
        env = {**os.environ, 'PATH': os.path.dirname(GXX) + os.pathsep + os.environ.get('PATH', '')}  # (its compiler's own DLLs)
        r = subprocess.run([GXX, '-std=c++20', '-O1', '-w', '-I' + ROOT + '/port/wiiu', *sources, '-static', '-o', exe], capture_output=True,
                           text=True, env=env)
        if r.returncode:
            sys.exit(r.stdout + r.stderr)
    return exe


def texture(pack, file):
    from PIL import Image
    blob = open(os.path.join(pack, file), 'rb').read()
    w, h, fmt, sw, sh, size = struct.unpack_from('>6I', blob, 4)
    raw = blob[28:]
    if fmt == 0:
        return Image.frombytes('RGBA', (w, h), raw)
    if fmt == 8:
        la = Image.frombytes('LA', (w, h), raw)
        return la.convert('RGBA')
    hdr = bytearray(128)
    hdr[0:4] = b'DDS '
    struct.pack_into('<7I', hdr, 4, 124, 0x1007 | 0x80000, sh, sw, len(raw), 0, 1)
    struct.pack_into('<2I4s', hdr, 76, 32, 4, b'DXT5' if fmt == 3 else b'DXT1')
    struct.pack_into('<I', hdr, 108, 0x1000)
    return Image.open(io.BytesIO(bytes(hdr) + raw)).convert('RGBA').crop((0, 0, w, h))


def main():
    from PIL import Image, ImageChops, ImageDraw
    ap = argparse.ArgumentParser()
    ap.add_argument('pack')
    ap.add_argument('out')
    ap.add_argument('--language', default='en')
    ap.add_argument('--drc', action='store_true')
    ap.add_argument('--frames', type=int, default=60, help='frames played before the picture (60 a second)')
    ap.add_argument('--press', nargs='*', default=[], help='<frame>:<button> or <frame>:touch:<x>:<y> (GamePad pixels)')
    a = ap.parse_args()
    r = subprocess.run([build(), a.pack, a.language, 'drc' if a.drc else 'tv', str(a.frames)] + a.press, capture_output=True, text=True,
                       encoding='utf-8')
    if r.stderr.strip():
        print(r.stderr.strip())
    if r.returncode:
        sys.exit(1)
    textures, cache = {}, {}
    canvas = None
    quads = 0
    for line in r.stdout.splitlines():
        p = line.split()
        if p[0] == 'size':
            canvas = Image.new('RGBA', (int(float(p[1])), int(float(p[2]))), (0, 0, 0, 255))
        elif p[0] == 'texture':
            textures[int(p[1])] = p[2]
        elif p[0] == 'quad':
            t, screen = int(p[1]), int(p[2])
            x0, y0, x1, y1, u0, v0, u1, v1, cr, cg, cb, ca = map(float, p[3:15])
            repeat = p[15] == '1'
            w, h = round(x1) - round(x0), round(y1) - round(y0)
            if w <= 0 or h <= 0:
                continue
            if screen >= 0:
                turn = int(p[17]) if len(p) > 17 else 0  # a quarter turn: drawn upright, then turned (3 counter-clockwise, 1 clockwise)
                img = Image.new('RGBA', (h, w) if turn else (w, h), (120, 120, 120, 255))
                ImageDraw.Draw(img).text((8, 8), 'TOP SCREEN' if screen == 0 else 'BOTTOM SCREEN', fill=(255, 255, 255, 255))
                if turn:
                    img = img.rotate(90 if turn == 3 else -90, expand=True)
            else:
                if t not in cache:
                    cache[t] = texture(a.pack, textures[t])
                src = cache[t]
                if repeat:  # tiled: the texture repeated over the quad's u, v range
                    tw, th = src.size
                    tiled = Image.new('RGBA', (max(1, round(tw * (u1 - u0))), max(1, round(th * (v1 - v0)))))
                    for ty in range(0, tiled.size[1], th):
                        for tx in range(0, tiled.size[0], tw):
                            tiled.paste(src, (tx, ty))
                    img = tiled.resize((w, h), Image.BILINEAR)
                else:
                    sw_, sh_ = src.size
                    box = (u0 * sw_, v0 * sh_, u1 * sw_, v1 * sh_)
                    img = src.resize((w, h), Image.BILINEAR, box=box)
            tint = Image.new('RGBA', img.size, tuple(int(max(0.0, min(1.0, c)) * 255) for c in (cr, cg, cb, ca)))
            img = ImageChops.multiply(img, tint)
            canvas.alpha_composite(img, (round(x0), round(y0)))
            quads += 1
    canvas.convert('RGB').save(a.out)
    print(f'{quads} quads drawn: {a.out}')


if __name__ == '__main__':
    main()
