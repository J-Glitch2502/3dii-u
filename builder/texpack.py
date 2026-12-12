"""Texture packs made for Citra or Azahar, turned into the one file the game reads them from (port/wiiu/tex_pack.cpp).

A pack's pictures are named for the texture they replace: tex1_<width>x<height>_<hash>_<format>.png, the hash being of the texture's contents.
The game's own files stay as they are: the game finds a texture's picture by that hash while it plays. Here each picture is brought to a size a
Wii U has the memory for (up to four times the texture's, each way) and compressed as its GPU reads it, with its smaller levels.

tex_pack.bin, big-endian: 'TXP1', the count, two zeros; then per picture, sorted by hash, 32 bytes: the hash, the texture's width and height, the
picture's, its 3DS format, kind (0 RGBA, 1 BC1, 3 BC3), levels, 0, offset, size, 0; then the pictures, each level's rows, the bottom one first."""
import io
import json
import os
import re
import struct
import threading
import zlib
from concurrent.futures import ThreadPoolExecutor

NAME = re.compile(r'tex1_(\d+)x(\d+)_([0-9a-f]{1,16})_(\d+)(?!\d)(.*)\.(png|dds)$', re.I)
SIZES = (8, 16, 32, 64, 128, 256, 512, 1024)
LARGEST = 2048       # a side of a picture (port/wiiu/tex_pack.cpp)
TIMES = 4            # and how many times the texture's
ROOM = 1200 << 20    # all of them, or they're made smaller
END = (1 << 31) - 1  # as far as the game can seek
OPAQUE = (1, 3, 6, 7, 10, 12)  # the 3DS formats without alpha, whose pictures mostly have none either
SMALL = 64 * 64      # up to here not compressed, which smears a picture of a few pixels


def parse(name):
    """(hash, width, height, format) of a picture a pack replaces a texture with, or None"""
    m = NAME.match(name.rsplit('/', 1)[-1])
    if not m or re.search(r'_mip[1-9]|\.norm', m[5], re.I):  # a smaller level, which is made here, or a normal map
        return None
    w, h, fmt = int(m[1]), int(m[2]), int(m[4])
    return (int(m[3], 16), w, h, fmt) if w in SIZES and h in SIZES and fmt < 14 else None


def is_texture(name):
    return bool(re.match(r'tex1_\d+x\d+_[0-9a-f]+_', name.rsplit('/', 1)[-1], re.I))


def pictures(mod):
    """A mod's pictures: (hash, w, h, fmt) -> (member, whether its top row comes first), and how many have another that differs"""
    options, also = {}, {}
    for n in sorted(mod.textures):
        if n.rsplit('/', 1)[-1].lower() == 'pack.json':
            try:
                said = json.loads(mod.read(n).decode('utf-8-sig'))
                options[n.rpartition('/')[0]] = said.get('options') or {}
                also.update(said.get('textures') or {})
            except (ValueError, AttributeError, TypeError):
                pass
    found, twice, by_name = {}, set(), {}
    for n in sorted(mod.textures):
        key = parse(n)
        if not key:
            continue
        folder = max((f for f in options if not f or n.startswith(f + '/')), key=len, default=None)
        flip = n.lower().endswith('.png') and (options.get(folder) or {}).get('flip_png_files', True) is not False
        by_name.setdefault(n.rsplit('/', 1)[-1], (key, n, flip))
        if key not in found:
            found[key] = (n, flip)
        elif key not in twice and mod.size(found[key][0]) != mod.size(n):
            twice.add(key)
    for code, names in also.items():  # more textures that get a picture: their size is taken to be that of the one it's named for
        for n in [names] if isinstance(names, str) else names if isinstance(names, list) else []:
            if isinstance(n, str) and n.rsplit('/', 1)[-1] in by_name:
                (_, w, h, fmt), member, flip = by_name[n.rsplit('/', 1)[-1]]
                try:
                    found.setdefault((int(code, 16) & (1 << 64) - 1, w, h, fmt), (member, flip))
                except ValueError:
                    pass
    return found, len(twice)


def side(own, theirs, times):
    """how long a picture's side becomes: the texture's, or 2 or 4 times that"""
    n = own
    while n < theirs and n < own * times and n * 2 <= LARGEST:
        n *= 2
    return n


def level_count(w, h):
    n = 1
    while min(w >> n, h >> n) >= 4:
        n += 1
    return n


def stored(w, h, kind):
    return w * h * 4 if kind == 0 else ((w + 3) // 4) * ((h + 3) // 4) * (8 if kind == 1 else 16)


def can_compress():
    """whether Pillow is there and new enough: an older one (Fedora 41's 11.0) has no DXT encoder, and saves such a picture uncompressed without a word"""
    try:
        from PIL import Image
        b = io.BytesIO()
        Image.new('RGB', (8, 8)).save(b, 'DDS', pixel_format='DXT1')
        return len(b.getvalue()) == 128 + stored(8, 8, 1)
    except (ImportError, OSError, ValueError, KeyError):
        return False


def convert(data, w, h, flip, times):
    """a picture's (width, height, kind, levels, bytes)"""
    from PIL import Image
    im = Image.open(io.BytesIO(data))
    tw, th = side(w, im.width, times), side(h, im.height, times)
    im = im.convert('RGBA')
    if flip:
        im = im.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    # colour and alpha apart: resized together, what's under an alpha of 0 turns black, and games use alpha for more than see-through
    rgb, alpha = im.convert('RGB'), im.getchannel('A')
    opaque = alpha.getextrema()[0] == 255
    kind = 0 if tw * th <= SMALL else 1 if opaque else 3
    levels, out = level_count(tw, th), []
    for n in range(levels):
        size = (tw >> n, th >> n)
        if rgb.size != size:
            rgb, alpha = (x.resize(size, Image.Resampling.BOX if n else Image.Resampling.LANCZOS) for x in (rgb, alpha))
        whole = rgb if kind == 1 else Image.merge('RGBA', (*rgb.split(), alpha))
        if kind == 0:
            out.append(whole.tobytes())
            continue
        b = io.BytesIO()
        whole.save(b, 'DDS', pixel_format='DXT1' if kind == 1 else 'DXT5')
        out.append(b.getvalue()[128:])
        if len(out[-1]) != stored(*size, kind):
            raise ValueError('the DDS encoder made something else')
    return tw, th, kind, levels, b''.join(out)


def png_size(mod, member):
    """a picture's width and height from its first bytes"""
    with mod.open(member) as f:
        b = f.read(32)
    if b[:8] == b'\x89PNG\r\n\x1a\n' and len(b) >= 24:
        return struct.unpack('>II', b[16:24])
    if b[:4] == b'DDS ' and len(b) >= 20:
        return struct.unpack('<II', b[12:20])[::-1]
    return 1 << 20, 1 << 20


def write(mods, path, log=print, progress=lambda done: None):
    """mods' pictures in path, a later mod's over an earlier one's. How many there are; no file if none."""
    chosen = {}
    for m in mods:
        if m.textures:
            found, _ = pictures(m)
            chosen.update({k: (m, *v) for k, v in found.items()})
    if not chosen:
        return 0
    keys = sorted(chosen)
    shapes = {k: png_size(*chosen[k][:2]) for k in keys}
    times = TIMES
    while times > 1 and sum(stored(side(k[1], s[0], times), side(k[2], s[1], times), 1 if k[3] in OPAQUE else 3) for k, s in shapes.items()) * 4 // 3 > ROOM:
        times //= 2
    if times < TIMES:
        log(f'The texture pack is too large for a Wii U as it is: its pictures are made at most {times} times the size of the game\'s own.')
    reading = threading.Lock()  # a zip's members are read one at a time

    def one(key):
        mod, member, flip = chosen[key]
        try:
            with reading:
                data = mod.read(member)
            return convert(data, key[1], key[2], flip, times)
        except (OSError, ValueError, SyntaxError, NotImplementedError, MemoryError, zlib.error, *_bombs()) as e:
            return f'{os.path.basename(member)}: {e}'

    entries, bad = [], []
    with open(path + '.part', 'wb') as o, ThreadPoolExecutor(min(8, os.cpu_count() or 2)) as pool:
        o.write(bytes(16 + 32 * len(keys)))
        for at in range(0, len(keys), 64):  # so many in memory at a time
            for key, got in zip(keys[at:at + 64], pool.map(one, keys[at:at + 64])):
                if isinstance(got, str):
                    bad.append(got)
                    continue
                tw, th, kind, levels, data = got
                if o.tell() + len(data) > END:
                    bad.append(f'{os.path.basename(chosen[key][1])}: no room left')
                    continue
                entries.append(struct.pack('>Q4H4B3I', key[0], key[1], key[2], tw, th, key[3], kind, levels, 0, o.tell(), len(data), 0))
                o.write(data)
            progress(min(1, (at + 64) / len(keys)))
        size = o.tell()
        o.seek(0)
        o.write(struct.pack('>4sIII', b'TXP1', len(entries), 0, 0) + b''.join(entries))
    if bad:
        log(f'Warning: {len(bad)} of the texture pack\'s pictures can\'t be read and are left out ({bad[0]}).')
    if not entries:
        os.remove(path + '.part')
        return 0
    os.replace(path + '.part', path)
    log(f'texture pack: {len(entries)} pictures, {size >> 20} MB')
    return len(entries)


def _bombs():
    from PIL import Image
    return (Image.DecompressionBombError,)
