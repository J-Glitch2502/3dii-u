"""The Wii U's own Mii picker look, from the player's own copy of amiibo Settings, as a pack the game reads (port/wiiu/gx2_backend.cpp).

amiibo Settings (a system title, 000500301006D00A, ...D10A or ...D20A by region) draws its Mii picker from one archive,
content/arcmain/main.cbarc.cmp: a compressed bundle of layouts and pictures. No game can call that picker: the console switches to the
application and ends the game. So the list is the runtime's own, drawn with these pictures. None of them is
ours to give out: they come from the player's own files, are converted here into the work folder once, and go into each title built after,
as the DS Virtual Console menu's are (vcmenu.py, whose .tex format this uses). Nothing of them is in the repository.

    python builder/miipicker.py <amiibo Settings' folder> <out folder>     convert by hand (the pipeline does it by itself)
"""
import html
import io
import os
import re
import shutil
import struct
import sys
import zlib

import vcmenu

VERSION = 2
ARCHIVE = os.path.join('content', 'arcmain', 'main.cbarc.cmp')
TITLES = ('1006d10a', '1006d20a', '1006d00a')
MAX_ARCHIVE = 64 << 20  # 11 MB unpacked


class MiiPickerError(Exception):
    pass


# ---------------------------------------------------------------- the bundle

def unpack(data):
    """main.cbarc.cmp: 'ZCMP', a header of 128 bytes, then one zlib stream"""
    if data[:4] != b'ZCMP':
        raise MiiPickerError('not the archive of amiibo Settings')
    z = zlib.decompressobj()
    try:
        out = z.decompress(data[128:], MAX_ARCHIVE)
    except zlib.error as e:
        raise MiiPickerError(f'a damaged archive: {e}')
    if not z.eof:
        raise MiiPickerError('an archive cut short, or larger than any known')
    return out


def sarc(d):
    """a SARC archive's files by name"""
    header, data = struct.unpack_from('>H', d, 4)[0], struct.unpack_from('>I', d, 12)[0]
    if d[:4] != b'SARC' or d[header:header + 4] != b'SFAT':
        raise MiiPickerError('not a SARC archive')
    count = struct.unpack_from('>H', d, header + 6)[0]
    entries = header + 12
    names = entries + 16 * count + 8
    files = {}
    for i in range(count):
        _, name, start, end = struct.unpack_from('>4I', d, entries + 16 * i)
        p = names + (name & 0xffffff) * 4
        if not (p < len(d) and start <= end <= len(d) - data):
            raise MiiPickerError('a damaged SARC archive')
        files[d[p:d.index(b'\0', p)].decode('ascii', 'replace')] = d[data + start:data + end]
    return files


def layouts(bundle):
    """{layout's name: its archive's files} of every layout in the bundle"""
    found, p = {}, -1
    while (p := bundle.find(b'SARC', p + 1)) >= 0:
        if bundle[p + 6:p + 8] != b'\xfe\xff':
            continue
        files = sarc(bundle[p:p + struct.unpack_from('>I', bundle, p + 8)[0]])
        for name in files:
            if name.endswith('.bflyt'):
                found[os.path.basename(name)[:-6]] = files
    return found


# ---------------------------------------------------------------- pictures

# a FLIM's format: bytes a texel (or a 4x4 block's), whether in blocks
FORMATS = {0x00: (1, False), 0x01: (1, False), 0x02: (1, False), 0x03: (2, False), 0x05: (2, False), 0x06: (4, False), 0x07: (2, False),
           0x08: (2, False), 0x09: (4, False), 0x0c: (8, True), 0x0d: (16, True), 0x0e: (16, True), 0x0f: (8, True), 0x10: (8, True),
           0x11: (16, True), 0x14: (4, False), 0x15: (8, True), 0x16: (16, True), 0x17: (16, True)}
MICRO = {1: 'x0 x1 x2 y1 y0 y2', 2: 'x0 x1 x2 y0 y1 y2', 4: 'x0 x1 y0 x2 y1 y2', 8: 'x0 y0 x1 x2 y1 y2', 16: 'y0 x0 x1 x2 y1 y2'}


def untile(data, w, h, size, tiling):
    """a picture as the Wii U's GPU keeps it as rows: w and h in elements of size bytes; tiling: GX2TileMode, and its swizzle in the top 3 bits"""
    mode, swizzle = tiling & 0x1f, tiling >> 5
    if mode not in (2, 4):  # GX2_TILE_MODE_TILED_1D_THIN1, for small ones, and GX2_TILE_MODE_TILED_2D_THIN1
        raise MiiPickerError(f'a picture in tile mode {mode}')
    pitch_align, rows = (max(32, 32 * (256 // (size * 8) // 8)), 16) if mode == 4 else (max(8, 256 // size // 8), 8)
    pitch = (w + pitch_align - 1) // pitch_align * pitch_align
    if len(data) < pitch * ((h + rows - 1) // rows * rows) * size:
        raise MiiPickerError(f'{len(data)} bytes for a tiled picture of {w}x{h}')
    bits = [(b[0] == 'y', int(b[1])) for b in MICRO[size].split()]
    micro = [[sum(((y if is_y else x) >> n & 1) << i for i, (is_y, n) in enumerate(bits)) * size for x in range(8)] for y in range(8)]
    out = bytearray(w * h * size)
    at = 0
    if mode == 2:
        for y in range(h):
            for x in range(w):
                a = (y // 8 * (pitch // 8) + x // 8) * 64 * size + micro[y & 7][x & 7]
                out[at:at + size] = data[a:a + size]
                at += size
        return bytes(out)
    macro_bytes, per_row = 512 * size, pitch // 32
    for y in range(h):
        row, macro_y = micro[y & 7], y // 16 * per_row
        for x in range(w):
            pipe = (y >> 3 ^ x >> 3) & 1
            bank = (y >> 5 ^ x >> 3) & 1 | ((y >> 4 ^ x >> 4) & 1) << 1
            turned = (pipe | bank << 1) ^ swizzle
            total = row[x & 7] + ((x // 32 + macro_y) * macro_bytes >> 3)
            a = (total & ~0xff) << 3 | turned >> 1 << 9 | (turned & 1) << 8 | total & 0xff
            out[at:at + size] = data[a:a + size]
            at += size
    return bytes(out)


def blocks(data, w, h, code, dxgi=None):
    """a block-compressed picture, its blocks in rows, through Pillow's DDS reader"""
    from PIL import Image
    header = struct.pack('<4s7I44x', b'DDS ', 124, 0x1007, h, w, 0, 0, 0) + struct.pack('<2I4s5I', 32, 4, code, 0, 0, 0, 0, 0) + struct.pack('<5I', 0x1000, 0, 0, 0, 0)
    return Image.open(io.BytesIO(header + data))


def picture(flim):
    """a .bflim as an RGBA picture"""
    from PIL import Image
    if len(flim) < 0x28 or flim[-0x28:-0x24] != b'FLIM':
        raise MiiPickerError('not a FLIM picture')
    w, h, _, fmt, tiling = struct.unpack_from('>HHHBB', flim, len(flim) - 0x0c)
    if fmt not in FORMATS or not w or not h or w > 4096 or h > 4096:
        raise MiiPickerError(f'a picture of {w}x{h} in format {fmt:#x}')
    size, block = FORMATS[fmt]
    ew, eh = ((w + 3) // 4, (h + 3) // 4) if block else (w, h)
    d = untile(flim[:-0x28], ew, eh, size, tiling)
    full = (ew * 4, eh * 4)
    if fmt in (0x0c, 0x15):
        im = blocks(d, *full, b'DXT1').convert('RGBA')
    elif fmt in (0x0d, 0x16):
        im = blocks(d, *full, b'DXT3').convert('RGBA')
    elif fmt in (0x0e, 0x17):
        im = blocks(d, *full, b'DXT5').convert('RGBA')
    elif fmt in (0x0f, 0x10):  # one channel: luminance, or alpha
        one = blocks(d, *full, b'ATI1').convert('L')
        white = Image.new('L', full, 255)
        im = Image.merge('RGBA', (one, one, one, white) if fmt == 0x0f else (white, white, white, one))
    elif fmt == 0x11:  # luminance and alpha
        lum, alpha = blocks(d, *full, b'ATI2').convert('RGB').split()[:2]
        im = Image.merge('RGBA', (lum, lum, lum, alpha))
    elif fmt == 0x00:
        one = Image.frombytes('L', (w, h), d)
        im = Image.merge('RGBA', (one, one, one, Image.new('L', (w, h), 255)))
    elif fmt == 0x01:
        white = Image.new('L', (w, h), 255)
        im = Image.merge('RGBA', (white, white, white, Image.frombytes('L', (w, h), d)))
    elif fmt == 0x03:
        im = Image.frombytes('LA', (w, h), d).convert('RGBA')
    elif fmt in (0x09, 0x14):
        im = Image.frombytes('RGBA', (w, h), d)
    else:
        raise MiiPickerError(f'a picture in format {fmt:#x}')
    return im.crop((0, 0, w, h))


# ---------------------------------------------------------------- the picker's parts, their layers put together

def layer(im, black=(0, 0, 0, 0), white=(255, 255, 255, 255), alpha=255):
    """a picture as a layout's material shows it: each channel from the material's black colour to its white one"""
    from PIL import Image
    channels = [c.point([min(255, max(0, round(b + (w - b) * i / 255))) for i in range(256)]) for c, b, w in zip(im.split(), black, white)]
    channels[3] = channels[3].point([round(i * alpha / 255) for i in range(256)])
    return Image.merge('RGBA', channels)


def stack(size, *layers):
    """layers over each other, each in the middle"""
    from PIL import Image
    out = Image.new('RGBA', size)
    for im in layers:
        placed = Image.new('RGBA', size)
        placed.paste(im, ((size[0] - im.width) // 2, (size[1] - im.height) // 2))
        out = Image.alpha_composite(out, placed)
    return out


def parts(bundle):
    """{name: picture} of what the list draws; the colours are the layouts' own"""
    from PIL import Image, ImageChops
    found = layouts(bundle)

    def get(layout, name):
        for path, data in found.get(layout, {}).items():
            if os.path.basename(path).split('^')[0] == name:
                return picture(data)
        raise MiiPickerError(f'this amiibo Settings has no {layout}/{name}')

    grey = lambda v, a: (v, v, v, a)  # noqa: E731
    grd = get('MiiSelectBg', 'MiiSelGrd')  # at its own size: the other, twice that, only adds lines one shade in 255 apart
    scan = layer(get('MiiSelectBg', 'ScanBg').resize(grd.size), (0, 0x38, 0x13, 0)).convert('RGB')
    green = layer(grd, (0x38, 0xe0, 0x5c, 0)).convert('RGB')
    card, gloss = get('BtnMii', 'BtnMii_01'), get('BtnMii', 'BtnMiiAccount_01')
    out = {
        'bg': ImageChops.multiply(scan, green).convert('RGBA'),
        'card': stack(card.size, card, gloss),
        'card_on': stack(card.size, layer(card, (0, 48, 0, 0), (158, 227, 255, 255)), gloss),
        'head': layer(get('BtnMii', 'BtnMiiLoading_00'), (255, 255, 255, 0)),
        'crown_me': get('IconMii', 'IconLoginAccountMii'),
        'crown_account': get('IconMii', 'IconAccountMii'),
        'crown_favourite': get('IconMii', 'IconFavoriteMii'),
        'back': layer(get('BtnCornerSgrSmallBody', 'PictReturnB'), grey(0x46, 0)),
        'next': layer(get('BtnCornerCbnRB', 'PictNextB'), grey(0x46, 0)),
        'key_b': get('BtnCornerSgrSmallLB', 'BtnKeyB_s'),
        'key_a': get('BtnCornerCbnRB', 'BtnKeyA_s'),
        'corner': stack((246, 200), layer(get('BtnCornerSgrSmallLB', 'BtnCornerShadowL'), alpha=150), get('BtnCornerSgrSmallLB', 'BtnCornerL')),
        'side': stack((319, 112), layer(get('BtnMiiSelectScaleUp', 'BtnSideSdw2'), grey(0x50, 0)),
                      layer(get('BtnMiiSelectScaleUp', 'BtnSide'), grey(0xba, 0), grey(0xf0, 255)),
                      layer(get('BtnMiiSelectScaleUp', 'BtnSideSdw1'), grey(0xc8, 0))),
        'side_off': layer(get('BtnMiiSelectScaleUp', 'BtnSide'), grey(0x96, 0), grey(0x96, 0x50)),
        'larger': layer(get('BtnMiiSelectScaleUp', 'BtnScaleUp'), grey(255, 0), grey(0x5c, 255)),
        'smaller': layer(get('BtnMiiSelectScaleDown', 'BtnScaleDown'), grey(255, 0), grey(0x5c, 255)),
        'frame': layer(get('SelectFrame', 'SelectFrame_04'), (0, 0xa8, 0xca, 0), (0, 0xd0, 0xe8, 255)),
        'glow': layer(get('SelectFrame', 'SelectFrameGlow_00'), (0, 0x9d, 0xce, 0), (0, 0xc1, 0xf2, 0x66)),
        'balloon': layer(get('MiiBalloon', 'BalloonCornerLNew'), white=grey(0x3c, 255)),
        'balloon_tip': layer(get('MiiBalloon', 'BalloonCornerC'), white=grey(0x3c, 255)),
    }
    for side, way in (('B', 'down'), ('T', 'up')):
        name = 'BtnArrowMiiSelect_03' + side
        tri = 'BtnTransTri' + side
        out['arrow_' + way] = stack((212, 106), layer(get(name, tri + '_00'), grey(0x2d, 255), grey(0x2d, 0)),
                                    layer(get(name, tri + '_02'), grey(0xa0, 0), grey(0xf0, 0xf5), 220), layer(get(name, tri + '_01'), white=grey(255, 0xf0)))
    for name in ('card', 'card_on', 'head', 'crown_me', 'crown_account', 'crown_favourite'):  # the fuller grids draw these at a third of their size
        out[name + '_half'] = out[name].resize(((out[name].width + 1) // 2, (out[name].height + 1) // 2), Image.LANCZOS)
    return out


# ---------------------------------------------------------------- the player's copy, and the pack

def archive(folder):
    """the picker's archive for any of: the title's folder, its content folder, the archive itself; None if none of them"""
    for p in (folder, os.path.join(folder, ARCHIVE), os.path.join(folder, *ARCHIVE.split(os.sep)[1:])):
        if os.path.isfile(p) and os.path.basename(p).lower() == 'main.cbarc.cmp':
            return p
    return None


def cemu_folders():
    """where Cemu keeps its console's files: beside its settings, or where they say"""
    home = os.path.expanduser('~')
    places = []
    for settings in (os.path.join(os.environ.get('APPDATA', home), 'Cemu'), os.path.join(home, '.config', 'Cemu'),
                     os.path.join(home, 'Library', 'Application Support', 'Cemu')):
        try:
            with open(os.path.join(settings, 'settings.xml'), encoding='utf-8', errors='replace') as f:
                told = re.search(r'<mlc_path>([^<]+)</mlc_path>', f.read(1 << 20))
            if told:
                places.append(html.unescape(told[1]))
        except OSError:
            pass
        places.append(os.path.join(settings, 'mlc01'))
    return places + [os.path.join(home, '.local', 'share', 'Cemu', 'mlc01')]


def find(places=None, consoles=None, depth=5):
    """amiibo Settings among Cemu's system titles, or the player's folders (Downloads, Documents, Desktop); None if nowhere"""
    for console in cemu_folders() if consoles is None else consoles:
        for title in TITLES:
            if found := archive(os.path.join(console, 'sys', 'title', '00050030', title)):
                return found
    home = os.path.expanduser('~')
    for top in places or [os.path.join(home, d) for d in ('Downloads', 'Documents', 'Desktop')]:
        for d, dirs, files in os.walk(top):
            if os.path.basename(d).lower() == 'arcmain' and (found := next((f for f in files if f.lower() == 'main.cbarc.cmp'), None)):
                return os.path.join(d, found)
            deep = d[len(top):].count(os.sep) >= depth
            dirs[:] = [] if deep else [x for x in dirs if not x.startswith('.') and x.lower() not in ('node_modules', 'appdata', '$recycle.bin')]
    return None


def pack(source, out, log=print):
    """convert the picker's pictures in `source` (archive() says what that can be) into `out`, made anew"""
    path = archive(source)
    if not path:
        raise MiiPickerError(f'no amiibo Settings in {source}: it needs {ARCHIVE.replace(os.sep, "/")}')
    if os.path.getsize(path) > MAX_ARCHIVE:
        raise MiiPickerError('an archive larger than any known')
    with open(path, 'rb') as f:
        data = f.read()
    try:
        pictures = parts(unpack(data))
    except (struct.error, ValueError, IndexError, OSError) as e:
        raise MiiPickerError(f'a damaged archive: {e}')
    tmp = out + '.new'
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    total = 0
    for name, im in pictures.items():
        png = io.BytesIO()
        im.save(png, 'PNG')
        png.seek(0)
        _, blob = vcmenu.texture(png, vcmenu.FMT_RGBA8)  # as they are: compressed blocks show in soft edges and gradients
        with open(os.path.join(tmp, name + '.tex'), 'wb') as f:
            f.write(blob)
        total += len(blob)
    with open(os.path.join(tmp, 'version.txt'), 'w', encoding='ascii') as f:  # last, so a pack that has it is whole
        f.write(f'{VERSION}\n')
    shutil.rmtree(out, ignore_errors=True)
    os.replace(tmp, out)
    log(f'Mii list: {len(pictures)} pictures from your amiibo Settings, {total >> 10} KB')


def ready(out):
    """whether `out` holds a pack of this version"""
    try:
        with open(os.path.join(out, 'version.txt'), encoding='ascii') as f:
            return f.read().strip() == str(VERSION)
    except (OSError, ValueError):
        return False


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    try:
        pack(sys.argv[1], sys.argv[2])
    except MiiPickerError as e:
        sys.exit(str(e))
