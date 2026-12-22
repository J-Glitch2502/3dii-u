#!/usr/bin/env python3
"""The controllers' pictures for the options menu's Buttons page (port/wiiu/overlay_controllers.h): Nintendo's own from the player's copy of a
game that has them, else our own drawings, made here. Nothing of Nintendo's is in the Builder.

The best there is, for each controller:
- Super Smash Bros. for Wii U: all six, from its button settings (data/ui/lumen/option_button);
- the DS Virtual Console's menu: the GamePad;
- our own drawing. For the GamePad the game puts the one from the console's System Settings over it (port/wiiu/overlay_pack.h).

Each is 588x456, what the page gives it on a 1280x720 TV, with every button where overlay_controllers.h has it.

  python builder/controllerpics.py <folder out> [Smash's content folder]"""
import hashlib
import html
import math
import os
import re
import shutil
import struct
import sys
import zlib

import miipicker
import vcmenu

VERSION = 1
PLACE = 232, 100  # the picture's corner in the menu's 854x480
SCALE = 1.5
W, H = 588, 456
NAMES = ('gamepad', 'pro', 'gamecube', 'nunchuk', 'sideways', 'classic')  # button_map.h's Kind
SMASH = '(00050000)?(10144f00|10145000|10110e00)'  # its title: America, Europe, Japan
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


# ---------------------------------------------------------------- our own drawings, white with black lines as the console's own help has them

class Pen:
    """drawn four times as large, in the menu's own coordinates"""
    LINE, GREY = (17, 17, 17, 255), (140, 140, 140, 255)

    def __init__(self):
        from PIL import Image, ImageDraw
        self.k = SCALE * 4
        self.im = Image.new('RGBA', (W * 4, H * 4))
        self.d = ImageDraw.Draw(self.im)

    def at(self, x, y):
        return (x - PLACE[0]) * self.k, (y - PLACE[1]) * self.k

    def shape(self, points, fill=(255, 255, 255, 255), line=LINE, wide=2.6):
        p = [self.at(*q) for q in points]
        self.d.polygon(p, fill=fill)
        if line:
            self.d.line(p + p[:2], fill=line, width=round(wide * self.k), joint='curve')

    def line(self, points, colour=LINE, wide=1.3):
        self.d.line([self.at(*q) for q in points], fill=colour, width=round(wide * self.k), joint='curve')

    def disk(self, x, y, r, fill=(255, 255, 255, 255), line=LINE, wide=1.5):
        (x0, y0), (x1, y1) = self.at(x - r, y - r), self.at(x + r, y + r)
        self.d.ellipse((x0, y0, x1, y1), fill=fill, outline=line, width=round(wide * self.k) if line else 0)

    def box(self, x, y, w, h, r, turned=0, **how):  # x, y: its middle
        c, s, out = math.cos(math.radians(turned)), math.sin(math.radians(turned)), []
        r = min(r, w / 2, h / 2)
        for cx, cy, start in ((w / 2 - r, h / 2 - r, 0), (r - w / 2, h / 2 - r, 90), (r - w / 2, r - h / 2, 180), (w / 2 - r, r - h / 2, 270)):
            for a in range(start, start + 91, 6):
                px, py = cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a))
                out.append((x + px * c - py * s, y + px * s + py * c))
        self.shape(out, **how)

    def curve(self, start, *parts, **how):  # cubic Béziers from one to the next: (x1, y1, x2, y2, x, y)
        out = [start]
        for x1, y1, x2, y2, x, y in parts:
            (x0, y0) = out[-1]
            for i in range(1, 25):
                t = i / 24
                a, b, c, e = (1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3
                out.append((a * x0 + b * x1 + c * x2 + e * x, a * y0 + b * y1 + c * y2 + e * y))
        if how.pop('open', False):
            self.line(out, **how)
        else:
            self.shape(out[:-1] if out[-1] == out[0] else out, **how)

    def text(self, s, x, y, size, colour=GREY):
        from PIL import ImageFont
        self.d.text(self.at(x, y), s, font=ImageFont.load_default(size * self.k), fill=colour, anchor='mm')

    def button(self, s, x, y, r, **how):
        self.disk(x, y, r, **how)
        if s in '+-':
            self.line(((x - r * .45, y), (x + r * .45, y)), self.GREY, 1.4)
            if s == '+':
                self.line(((x, y - r * .45), (x, y + r * .45)), self.GREY, 1.4)
        else:
            self.text(s, x, y, r * 1.15)

    def cross(self, x, y, reach):  # the D-pad
        a, b = reach, reach * .34
        self.shape([(x + p, y + q) for p, q in ((-b, -a), (b, -a), (b, -b), (a, -b), (a, b), (b, b), (b, a), (-b, a), (-b, b), (-a, b), (-a, -b), (-b, -b))], wide=1.6)

    def stick(self, x, y, r):
        self.disk(x, y, r, wide=1.8)
        self.disk(x, y, r * .72, wide=1.3)

    def done(self):
        from PIL import Image
        return self.im.resize((W, H), Image.LANCZOS)


def turned_about(points, dx, sx, sy, y0):
    """a body drawn for one place, stretched to another"""
    return [tuple((v - 427) * sx + 427 + dx if i % 2 == 0 else (v - y0) * sy + y0 for i, v in enumerate(p)) for p in points]


def own():
    out = {}
    p = Pen()  # the GamePad from above, then its front
    p.box(294, 130, 36, 44, 9)
    p.box(558, 130, 36, 44, 9)
    p.box(426, 141, 318, 58, 20)
    p.line(((272, 158), (580, 158)), wide=1)
    for x, z, s in ((293.1, 'ZL', 'L'), (559, 'ZR', 'R')):
        p.box(x, 122.5, 28, 13, 5, wide=1.4)
        p.box(x + (1.9 if s == 'L' else -1.3), 142.1, 24, 19, 5, wide=1.4)
        p.text(z, x, 122.5, 8)
        p.text(s, x + (1.9 if s == 'L' else -1.3), 142.1, 10)
    p.box(426, 283, 372, 194, 66)
    p.box(426, 202, 102, 11, 5, fill=(74, 70, 68, 255), wide=1)
    p.box(426, 283, 210, 122, 4, wide=1.6)
    p.box(426, 283, 202, 114, 1, fill=(90, 90, 90, 255), wide=1)
    p.stick(274, 230, 14)
    p.stick(578, 230, 14)
    p.cross(289.5, 273.5, 16)
    for s, x, y, r in (('X', 565.5, 260, 7.4), ('A', 581.2, 274.2, 7.4), ('B', 565.5, 289.2, 7.4), ('Y', 549, 274.2, 7.4), ('+', 549, 311.8, 5.2), ('-', 549, 330.5, 5.2)):
        p.button(s, x, y, r, wide=1.2)
    p.disk(426, 361, 6.5, wide=1.2)
    out['gamepad'] = p.done()

    p = Pen()  # the Pro Controller
    for x, a, z, s, lx in ((324.2, -8, 'ZL', 'L', 322.1), (525.8, 8, 'ZR', 'R', 529.3)):
        p.box(x, 119, 32, 22, 6, a)
        p.text(z, x, 117, 8)
        p.box(lx, 134, 66, 18, 7, a, wide=2)
    body = [(427, 144.1), (459.8, 144.1, 477.8, 140, 494.2, 130.2), (507.4, 122, 530.3, 122, 545.1, 133.5), (564.8, 149.9, 574.6, 176.1, 582.8, 208.9),
            (592.6, 248.3, 600.8, 290.9, 601.7, 323.7), (602.5, 354.9, 579.5, 363.1, 559.8, 350), (538.5, 333.6, 527, 288.5, 491, 288.5), (468, 288.5, 451.6, 288.5, 427, 288.5)]
    left = [(402.4, 288.5, 386, 288.5, 363, 288.5), (327, 288.5, 315.5, 333.6, 294.2, 350), (274.5, 363.1, 251.5, 354.9, 252.3, 323.7),
            (253.2, 290.9, 261.4, 248.3, 271.2, 208.9), (279.4, 176.1, 289.2, 149.9, 308.9, 133.5), (323.7, 122, 346.6, 122, 359.8, 130.2), (376.2, 140, 394.2, 144.1, 427, 144.1)]
    # over the L and R, whose upper halves show
    p.curve(*turned_about(body + left, 0, 1.04, 1.06, 100))
    p.stick(317, 196, 23)
    p.stick(533, 196, 23)
    p.cross(357.8, 252.4, 27)
    for s, x, y in (('X', 492.2, 230.7), ('A', 518.1, 255.2), ('B', 492.2, 278.3), ('Y', 467, 253.8)):
        p.button(s, x, y, 11.8)
    p.button('-', 394.9, 210.4, 8)
    p.button('+', 455.1, 210.4, 8)
    p.disk(425, 210.4, 7.5, wide=1.2)
    p.disk(425, 253, 6, line=(210, 40, 40, 255))
    p.text('L', 322, 131, 8)
    p.text('R', 529, 131, 8)
    out['pro'] = p.done()

    p = Pen()  # the GameCube's
    p.curve((427, 128), (427, 100, 470, 96, 470, 128), open=True, wide=6)
    p.box(306.9, 160.9, 56, 40, 14, -24)
    p.box(544.5, 160, 56, 40, 14, 22)
    p.box(549, 172, 66, 24, 8, 24, fill=(120, 112, 190, 255), wide=2)
    body = [(427, 124), (469.8, 124, 503, 127.8, 529.1, 137.3), (564.8, 149.7, 587.5, 176.2, 593.2, 219), (598, 261.8, 601.8, 304.5, 601.8, 337.8), (601.8, 371, 588.5, 384.3, 575.2, 382.9),
            (561, 380.5, 554.3, 361.5, 532.5, 295), (527.7, 323.5, 507.8, 333, 484.9, 333), (460.2, 333, 443.1, 314, 443.1, 291.2), (443.1, 266.5, 455.5, 252.2, 462.1, 238),
            (450.8, 237.1, 438.4, 236.1, 427, 236.1), (415.6, 236.1, 403.2, 237.1, 391.9, 238), (398.5, 252.2, 410.9, 266.5, 410.9, 291.2), (410.9, 314, 393.8, 333, 369.1, 333),
            (346.2, 333, 326.3, 323.5, 321.6, 295), (299.7, 361.5, 293.1, 380.5, 278.8, 382.9), (265.5, 384.3, 252.2, 371, 252.2, 337.8), (252.2, 304.5, 256, 261.8, 260.8, 219),
            (266.5, 176.2, 289.2, 149.7, 324.9, 137.3), (351, 127.8, 384.2, 124, 427, 124)]
    p.curve(*turned_about(body, 0, 1.02, .93, 420), fill=(232, 230, 243, 255))
    p.disk(317, 241, 42, fill=(243, 242, 249, 255), wide=1.2)
    p.disk(538, 235, 56, fill=(243, 242, 249, 255), wide=1.2)
    p.stick(317, 241, 23)
    p.cross(368.8, 317.8, 24)
    p.disk(485.7, 317, 24, fill=(255, 222, 96, 255), wide=1.8)
    p.disk(485.7, 317, 15, fill=(255, 222, 96, 255), wide=1.2)
    p.text('C', 485.7, 317, 14, (138, 106, 0, 255))
    p.button('Y', 528, 202.6, 13)
    p.button('X', 576.9, 230, 13)
    p.disk(538, 240.1, 21, fill=(92, 195, 138, 255))
    p.text('A', 538, 240.1, 20, (255, 255, 255, 255))
    p.disk(496.3, 260.2, 13.6, fill=(240, 104, 92, 255))
    p.text('B', 496.3, 260.2, 14, (255, 255, 255, 255))
    p.disk(427.2, 236.5, 7)
    p.text('L', 300, 157, 14)
    p.text('Z', 570, 172, 11, (255, 255, 255, 255))
    out['gamecube'] = p.done()

    p = Pen()  # the Wii Remote with a Nunchuk
    cord = (372, 282), (372, 440, 505, 420, 486, 350), (478, 330, 400, 330, 392, 362), (388, 400, 486, 402, 491, 330)
    p.curve(*cord, open=True, wide=6)
    p.curve(*cord, open=True, wide=3, colour=(255, 255, 255, 255))
    p.box(345, 141.9, 14, 15, 5, 8)
    p.box(341, 158, 14, 22, 5, 8)
    p.curve((372, 124), (394, 124, 402, 140, 401, 166), (399, 215, 396, 250, 390, 272), (384, 288, 364, 288, 360, 272), (351, 250, 342, 200, 343, 160), (344, 136, 352, 124, 372, 124))
    p.stick(378, 153, 13)
    p.box(511, 156.5, 10, 24, 4, wide=1.8)
    p.box(491, 306, 22, 24, 3, wide=1.8)
    p.box(484, 202, 48, 196, 9)
    p.cross(476.7, 136.4, 10.5)
    p.button('A', 477.4, 165.1, 7)
    p.button('-', 468.8, 195.6, 4.3, wide=1)
    p.disk(477, 197, 3, wide=1)
    p.button('+', 485.3, 198.6, 4.3, wide=1)
    p.button('1', 477.4, 246.2, 5.5, wide=1.2)
    p.button('2', 477.4, 262, 5.5, wide=1.2)
    for i in range(12):
        p.disk(472 + i % 3 * 5, 212 + i // 3 * 5, 1, fill=p.GREY, line=None)
    p.disk(468, 114, 3, line=(210, 40, 40, 255), wide=1.2)
    p.line(((500, 108), (500, 296)), p.GREY, 1)
    out['nunchuk'] = p.done()

    p = Pen()  # and alone, held sideways
    p.box(339.7, 264, 34, 22, 6, wide=2)
    p.box(427, 226, 376, 78, 11)
    p.line(((241, 229), (613, 229)), p.GREY, 1)
    p.cross(302.2, 203, 21)
    p.button('A', 356.2, 203, 11)
    p.button('-', 416.7, 215.3, 6.4, wide=1.2)
    p.disk(416.7, 203, 4, wide=1)
    p.button('+', 416.7, 191.5, 6.4, wide=1.2)
    p.button('1', 510.3, 203, 9)
    p.button('2', 542.7, 203, 9)
    for i in range(15):
        p.disk(444 + i % 5 * 7, 196 + i // 5 * 7, 1.4, fill=p.GREY, line=None)
    p.disk(256, 215, 4.5, line=(210, 40, 40, 255), wide=1.4)
    p.text('B', 339.7, 270, 8)
    out['sideways'] = p.done()

    p = Pen()  # the Classic Controller
    p.box(315.7, 154, 72, 26, 9, -11)
    p.box(536.9, 154, 72, 26, 9, 11)
    p.box(382.2, 148, 30, 22, 5)
    p.box(471.8, 148, 30, 22, 5)
    p.box(427, 330, 10, 22, 2)
    p.box(427, 238, 372, 166, 80)
    for s, x, y in (('L', 315.7, 151), ('R', 536.9, 151), ('ZL', 382.2, 145), ('ZR', 471.8, 145)):
        p.text(s, x, y, 9)
    p.stick(379, 278, 22)
    p.stick(475, 278, 22)
    p.cross(314.3, 223.5, 31)
    for s, x, y in (('x', 540.4, 201.1), ('a', 574.7, 224.9), ('b', 537.6, 248.7), ('y', 504, 225.6)):
        p.button(s, x, y, 13)
    p.button('-', 400.4, 224.9, 8)
    p.button('+', 454.3, 224.9, 8)
    p.disk(427.3, 224.9, 7, wide=1.2)
    out['classic'] = p.done()
    return out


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
