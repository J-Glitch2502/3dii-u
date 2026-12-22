#!/usr/bin/env python3
"""The controllers' pictures for the options menu's Buttons page (port/wiiu/overlay_controllers.h): Nintendo's own from the player's copy of a
game that has them, else our own drawings (port/wiiu/controllers). Nothing of Nintendo's is in the Builder.

The best there is, for each controller:
- Super Smash Bros. for Wii U: all six, from its button settings (data/ui/lumen/option_button);
- the DS Virtual Console's menu: the GamePad;
- our own drawing. For the GamePad the game puts the one from the console's System Settings over it (port/wiiu/overlay_pack.h).

Each is 588x456, what the page gives it on a 1280x720 TV, with every button where overlay_controllers.h has it.

  python builder/controllerpics.py <folder out> [Smash's content folder]"""
import hashlib
import html
import os
import re
import shutil
import struct
import sys
import zlib

import miipicker
import vcmenu

ROOT = os.environ.get('THREEDII_ROOT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # as pipeline.py finds it
VERSION = 1
PLACE = 232, 100  # the picture's corner in the menu's 854x480
SCALE = 1.5
W, H = 588, 456
NAMES = ('gamepad', 'pro', 'gamecube', 'nunchuk', 'sideways', 'classic')  # button_map.h's Kind
SMASH = '(00050000)?(10144f00|10145000|10110e00)'  # its title: America, Europe, Japan
DRAWINGS = os.path.join(ROOT, 'port', 'wiiu', 'controllers')
BUTTONS = 'data/ui/lumen/option_button/'


class ControllerPicsError(Exception):
    pass


# ---------------------------------------------------------------- Super Smash Bros. for Wii U's archive: ls says where in dt00, dt01... a
# partition is, by a hash of its name; "resource" lists the files' names and places in the others

def name_hash(name):
    b = bytearray(name.encode('ascii'))
    b[:4] = bytes(~x & 255 for x in b[:4])
    return zlib.crc32(b) & 0xffffffff


class Smash:
    def __init__(self, content):
        self.content, self.parts = content, {}
        with open(os.path.join(content, 'ls'), 'rb') as f:
            d = f.read(16 << 20)
        tag, version, count = struct.unpack_from('<hhi', d, 0)
        if tag != 0x666f or version not in (1, 2) or not 0 < count < 1 << 20:
            raise ControllerPicsError("its file list isn't one this knows")
        for i in range(count):
            if version == 1:
                self.parts.setdefault(struct.unpack_from('<I', d, 8 + 12 * i)[0], struct.unpack_from('<Ii', d, 12 + 12 * i) + (0,))
            else:
                key, start, size, which = struct.unpack_from('<IIih', d, 8 + 16 * i)
                self.parts[key] = start, size, which

    def read(self, which, at, size):
        if not 0 < size <= 64 << 20:
            raise ControllerPicsError(f'a file of {size} bytes')
        with open(os.path.join(self.content, f'dt{which:02}'), 'rb') as f:
            f.seek(at)
            d = f.read(size)
        if len(d) != size:
            raise ControllerPicsError('its data ends too soon')
        return d

    def files(self, wanted):
        """the files whose paths `wanted` says yes to: {path: bytes}"""
        start, size, which = self.parts[name_hash('resource')]
        raw = self.read(which, start, size)
        d = raw[:0x80] + zlib.decompressobj().decompress(raw[0x80:], 256 << 20)
        entries, strings, count = (struct.unpack_from('<I', d, x)[0] for x in (12, 32, 40))

        def text(at):
            at += strings + 4
            return d[at:d.index(b'\0', at)].decode('ascii', 'replace')

        at = strings + struct.unpack_from('<I', d, strings)[0] * 0x2000 + 4
        kinds = [text(x) for x in struct.unpack_from(f'<{struct.unpack_from("<I", d, at)[0]}i', d, at + 4)]
        at = entries + struct.unpack_from('<I', d, entries)[0] * 8 + 4
        at += struct.unpack_from('<I', d, at)[0] + 4
        found, folders, pack = {}, ['data/'], None
        for _ in range(count):
            place, name, stored, whole, _, flags = struct.unpack_from('<IIiiII', d, at)
            at += 24
            if place == 0xbbbbbbbb:
                continue
            word = name & 0xfffff
            if name & 0x800000:  # its start is another's
                ref = struct.unpack_from('<H', d, strings + 4 + word)[0]
                said = text(word - ((ref & 0xe0) >> 6 << 8 | ref >> 8))[:(ref & 0x1f) + 4] + text(word + 2)
            else:
                said = text(word)
            depth = flags & 255
            del folders[depth:]
            folders += [''] * (depth - len(folders)) + [said + kinds[name >> 24]]
            path = ''.join(folders)
            if flags & 0x400:
                pack = self.parts.get(name_hash(path + 'packed'))
            if pack and not path.endswith('/') and wanted(path):
                data = self.read(pack[2], pack[0] + place, stored)
                found[path] = data if stored == whole else zlib.decompressobj().decompress(data, 64 << 20)
        return found


def nut(d):
    """one of its textures (NTWU: a GX2 surface and its picture), BC3"""
    if d[:4] != b'NTWU' or len(d) < 0x100:
        raise ControllerPicsError('a texture of another kind')
    data, surface = (0x10 + struct.unpack_from('>I', d, at)[0] for at in (0x30, 0x38))
    _, w, h, _, _, code, _, _, size, _, _, _, mode, swizzle, _, _ = struct.unpack_from('>16I', d, surface)
    if code & 0x3f != 0x33 or not 0 < w <= 4096 or not 0 < h <= 4096:
        raise ControllerPicsError(f'a texture in format {code:#x}')
    rows = miipicker.untile(d[data:data + size], (w + 3) // 4, (h + 3) // 4, 16, mode | (swizzle >> 8 & 7) << 5)
    return dxt5(rows, w, h)


def dxt5(rows, w, h):
    from PIL import Image
    return Image.frombytes('RGBA', ((w + 3) // 4 * 4, (h + 3) // 4 * 4), rows, 'bcn', 3).crop((0, 0, w, h))


# where each controller is in those: (the texture, its box there), the box's corner in the menu, and how much smaller
SHEET = 1932 / 2048  # the boxes of the first sheet were measured on a picture of it this much smaller
SMASH_PICTURES = {
    'gamepad': (('img-00001', (5, 425, 530, 540), 261, 103, .63), ('img-00001', (10, 545, 525, 820), 234, 182, .75)),
    'pro': (('img-00001', (5, 5, 550, 405), 236, 104, .7),), 'gamecube': (('img-00003', (30, 10, 535, 405), 245, 104, .72),),
    'nunchuk': (('img-00001', (545, 1285, 850, 1780), 334, 101, .61),), 'sideways': (('img-00001', (880, 1612, 1410, 1760), 236, 180, .72),),
    'classic': (('img-00001', (495, 845, 1035, 1140), 238, 136, .7),)}


def smash_content(folder):
    """Smash's content folder for any of: it, or the folder above; None if it isn't one"""
    for f in (folder, os.path.join(folder, 'content')):
        if all(os.path.isfile(os.path.join(f, n)) for n in ('ls', 'dt00')):
            return f
    return None


def from_smash(content):
    try:
        wanted = {BUTTONS + n + '.nut': n for n in ('img-00001', 'img-00003')}
        sheets = {wanted[p]: nut(d) for p, d in Smash(content).files(wanted.__contains__).items()}
        if len(sheets) != 2:
            raise ControllerPicsError('its button settings have no pictures')
    except (KeyError, IndexError, ValueError, struct.error, zlib.error, OSError, miipicker.MiiPickerError) as e:
        raise ControllerPicsError(f"its files couldn't be read ({type(e).__name__}: {e})")
    out = {}
    for name, parts in SMASH_PICTURES.items():
        whole = canvas()
        for sheet, box, x, y, small in parts:
            native = 1 if sheet == 'img-00003' else 1 / SHEET
            put(whole, sheets[sheet], [v * native for v in box], x, y, (box[2] - box[0]) * small, (box[3] - box[1]) * small)
        out[name] = whole
    return out


# ---------------------------------------------------------------- the DS Virtual Console menu's

def from_vc_menu(folder):
    """its GamePad, from above and in front, out of the pack vcmenu.py made: {} if it hasn't got it"""
    try:
        with open(os.path.join(folder, 'tex', 'images__vcmenus_nus.tex'), 'rb') as f:
            d = f.read(4 << 20)
        magic, w, h, fmt, sw, sh, size = struct.unpack_from('>4s6I', d)
        if (magic, w, h, fmt, sw, sh, size) != (b'VCT1', 1024, 1024, vcmenu.FMT_BC3, 1024, 1024, 1 << 20):
            return {}
        sheet = dxt5(d[28:28 + size], w, h)
    except (OSError, ValueError, struct.error):
        return {}
    whole = canvas()
    put(whole, sheet, (0, 92, 590, 232), *VC_TOP)
    put(whole, sheet, (5, 252, 592, 575), *VC_FRONT)
    return {'gamepad': whole}


VC_TOP, VC_FRONT = (257, 100, 338, 80), (238, 179, 376, 207)


# ---------------------------------------------------------------- our own drawings (tools/draw_controllers.py makes them)

def drawing(name):
    return os.path.join(DRAWINGS, name + '.png')


def own():
    from PIL import Image
    out = {}
    for name in NAMES:
        with Image.open(drawing(name)) as im:
            out[name] = im.convert('RGBA')
    return out


def drawings():
    """which drawings these are, to make the pack again after a change to one"""
    told = hashlib.sha1()
    for name in NAMES:
        with open(drawing(name), 'rb') as f:
            told.update(f.read())
    return told.hexdigest()


# ---------------------------------------------------------------- the pack

def canvas():
    from PIL import Image
    return Image.new('RGBA', (W, H))


def put(whole, sheet, box, x, y, w, h):
    """a part of a sheet at the menu's x, y"""
    from PIL import Image
    at = [round((x - PLACE[0]) * SCALE), round((y - PLACE[1]) * SCALE)]
    size = round(w * SCALE), round(h * SCALE)
    part = sheet.convert('RGBa').resize(size, Image.LANCZOS, box=tuple(box)).convert('RGBA')
    layer = canvas()
    layer.paste(part, tuple(at))
    whole.alpha_composite(layer)


def cemu_games():
    """the folders of games Cemu's settings name"""
    home, out = os.path.expanduser('~'), []
    for settings in (os.path.join(os.environ.get('APPDATA', home), 'Cemu'), os.path.join(home, '.config', 'Cemu')):
        try:
            with open(os.path.join(settings, 'settings.xml'), encoding='utf-8', errors='replace') as f:
                told = re.search(r'<GamePaths>(.*?)</GamePaths>', f.read(1 << 20), re.S)
            out += [html.unescape(x) for x in re.findall(r'<Entry>([^<]+)</Entry>', told[1])] if told else []
        except OSError:
            pass
    return out


def is_smash(content):
    try:
        with open(os.path.join(os.path.dirname(content), 'meta', 'meta.xml'), encoding='utf-8', errors='replace') as f:
            return bool(re.search(r'<title_id[^>]*>\s*' + SMASH + r'\s*<', f.read(1 << 16), re.I))
    except OSError:
        return False


def find(places=None, depth=2):
    """Smash's content folder among the folders of games Cemu knows, or the player's own; None if nowhere"""
    home = os.path.expanduser('~')
    tops = places if places is not None else cemu_games() + [os.path.join(home, d) for d in ('Downloads', 'Documents', 'Desktop')]
    tops = [*tops, *(os.path.join(c, 'usr', 'title', '00050000') for c in (miipicker.cemu_folders() if places is None else ()))]
    for top in tops:
        for d, dirs, files in os.walk(top):
            if os.path.basename(d) == 'content':
                dirs[:] = []
                if 'ls' in files and 'dt00' in files and is_smash(d):
                    return d
            elif d[len(top):].count(os.sep) > depth:
                dirs[:] = [x for x in dirs if x == 'content']
            else:
                dirs[:] = sorted(x for x in dirs if not x.startswith('.') and x.lower() not in ('node_modules', 'appdata', '$recycle.bin'))
    return None


def current(out, source):
    try:
        with open(os.path.join(out, 'source.txt'), encoding='utf-8') as f:
            return f.read() == source
    except OSError:
        return False


def made_from_smash(out):
    try:
        with open(os.path.join(out, 'source.txt'), encoding='utf-8') as f:
            return f.read().startswith(f'{VERSION}\nsmash ')
    except OSError:
        return False


def pack(out, content=None, vc_menu=None, log=print):
    """the six pictures into `out` as .tex files, from Smash's content folder or a DS Virtual Console menu's pack where given; as they are if
    they were made from the same, or from a Smash that isn't there any more. A picture of our own GamePad is called gamepad-own, which the game knows to look for the console's"""
    source = f'{VERSION}\n'
    if content:
        source += 'smash ' + hashlib.sha1(f'{content} {os.path.getsize(os.path.join(content, "ls"))}'.encode()).hexdigest() + '\n'
    vc_file = os.path.join(vc_menu, 'tex', 'images__vcmenus_nus.tex') if vc_menu else ''
    if not content and os.path.isfile(vc_file):
        source += f'vc {os.path.getsize(vc_file)} {int(os.path.getmtime(vc_file))}\n'
    if not content:
        source += f'ours {drawings()}\n'
    if current(out, source) or not content and made_from_smash(out):
        return
    pictures, whose = {}, 'our own drawings'
    if content:
        pictures, whose = from_smash(content), 'your own Super Smash Bros. for Wii U'
    elif vc_menu and (pictures := from_vc_menu(vc_menu)):
        whose = "the GamePad's from your own DS Virtual Console game, the others our own drawings"
    drawn = own() if len(pictures) < len(NAMES) else {}
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    for name in NAMES:
        path = os.path.join(out, name + ('' if name in pictures or name != 'gamepad' else '-own'))
        (pictures.get(name) or drawn[name]).save(path + '.png')
        with open(path + '.tex', 'wb') as f:
            f.write(vcmenu.texture(path + '.png', vcmenu.FMT_BC3)[1])
        os.remove(path + '.png')
    with open(os.path.join(out, 'source.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(source)
    log(f'the controllers in the options menu: {whose}')


if __name__ == '__main__':
    pack(sys.argv[1], smash_content(sys.argv[2]) if len(sys.argv) > 2 else None)
