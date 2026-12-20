"""The Wii U's DS Virtual Console menu, from the player's own copy, as a pack the game reads (port/wiiu/vcmenu.cpp).

Every DS Virtual Console title on a Wii U carries its menu in its content folder (content/0010/): a scene of sprites and labels as JSON,
its animations as JSON, its behaviour as Lua scripts, its pictures as PNG atlases with a JSON index of their parts, its fonts in BMFont's
binary format, its words per language as JSON, its sounds as WAV. None of that is ours to give out: like the 3DS system archives, it comes
from the player's own console (a DS Virtual Console game's content folder, dumped with dumpling or copied over FTP), is converted here into
the work folder once, and goes into each title built after. Nothing of it is in the repository.

The pack, content/vcmenu/ in the title:
    data.lua      return { version, files = { [original path] = data }, textures = { [original path] = {file, w, h, format} }, sounds = ... }
                  every JSON file as a Lua table (JSON null as the sentinel NULL), and every font as {info, common, pages, chars, kernings}
    scripts/      the menu's own Lua scripts, as they are
    tex/*.tex     the pictures, for GX2 as they are: 'VCT1', then big-endian u32s width, height, format, stored width, stored height,
                  bytes; then the data, rows top first. Formats: 0 RGBA, four bytes a pixel (pictures of 64x64 or less), 1 BC1 (no
                  alpha), 3 BC3, 8 two bytes a pixel (luminance, alpha: fonts)
    snd/*.wav     the sounds, as they are
The DS game itself (rom.zip) and the shaders are left out.

    python builder/vcmenu.py <content folder> <out folder>     convert by hand (the pipeline does it with --vc-menu, or finds the folder)
"""
import hashlib
import io
import json
import os
import shutil
import struct
import sys

VERSION = 1
MARK = os.path.join('data', 'scripts', 'vcmenus.lua')  # a DS Virtual Console menu's folder has this
FMT_RGBA8, FMT_BC1, FMT_BC3, FMT_LA8 = 0, 1, 3, 8


class VcMenuError(Exception):
    pass


def menu_root(folder):
    """the folder holding data/ and assets/ (content/0010) for any of: it, its content folder, the title's folder; None if none of them"""
    for f in (folder, os.path.join(folder, '0010'), os.path.join(folder, 'content', '0010')):
        if os.path.isfile(os.path.join(f, MARK)):
            return f
    return None


def find(places=None, depth=4):
    """a DS Virtual Console menu among the player's folders (Downloads, Documents, Desktop), as the system archives are found; None if none"""
    home = os.path.expanduser('~')
    for top in places or [os.path.join(home, d) for d in ('Downloads', 'Documents', 'Desktop')]:
        if not os.path.isdir(top):
            continue
        for d, dirs, _ in os.walk(top):
            if d[len(top):].count(os.sep) >= depth:
                dirs[:] = []
                continue
            dirs[:] = [x for x in dirs if not x.startswith('.') and x.lower() not in ('node_modules', 'appdata', '$recycle.bin')]
            if os.path.basename(d) == '0010' and os.path.isfile(os.path.join(d, MARK)):
                return d
    return None


def fingerprint(root):
    """what the source is, by its files' names and sizes: a pack made from it before is reused"""
    h = hashlib.sha1(str(VERSION).encode())
    for d, _, files in sorted(os.walk(root)):
        for f in sorted(files):
            if f == 'rom.zip':
                continue
            p = os.path.join(d, f)
            h.update(os.path.relpath(p, root).replace(os.sep, '/').encode() + b'\0' + str(os.path.getsize(p)).encode())
    return h.hexdigest()


# ---------------------------------------------------------------- JSON as Lua

def lua(v, out):
    if v is None:
        out.append('NULL')
    elif v is True:
        out.append('true')
    elif v is False:
        out.append('false')
    elif isinstance(v, int):
        out.append(str(v))
    elif isinstance(v, float):
        out.append(repr(v) if v == v and v not in (float('inf'), float('-inf')) else '0')
    elif isinstance(v, str):
        out.append(lua_string(v))
    elif isinstance(v, list):
        out.append('{')
        for x in v:
            lua(x, out)
            out.append(',')
        out.append('}')
    elif isinstance(v, dict):
        out.append('{')
        for k, x in v.items():
            out.append('[' + (str(k) if isinstance(k, int) else lua_string(str(k))) + ']=')
            lua(x, out)
            out.append(',')
        out.append('}')
    else:
        raise VcMenuError(f'no Lua for {type(v).__name__}')


def lua_string(s):
    b = s.encode('utf-8')
    return '"' + ''.join(chr(c) if 32 <= c < 127 and c not in (34, 92) else f'\\{c:03d}' for c in b) + '"'


# ---------------------------------------------------------------- fonts

def bmfont(data):
    """BMFont's binary format, version 3: its blocks as a table"""
    if data[:4] != b'BMF\x03':
        raise VcMenuError('not a BMFont binary file of version 3')
    font = {'pages': [], 'chars': {}, 'kernings': []}
    p = 4
    while p + 5 <= len(data):
        kind, size = data[p], struct.unpack_from('<I', data, p + 1)[0]
        b = data[p + 5:p + 5 + size]
        p += 5 + size
        if kind == 1:
            fs, bits, charset, sw, aa, pu, pr, pd, pl, sx, sy, ol = struct.unpack_from('<hBBHBBBBBBBB', b)
            font['info'] = {'size': fs, 'bold': bool(bits & 0x10), 'italic': bool(bits & 0x20), 'stretchH': sw, 'aa': aa,
                            'padding': [pu, pr, pd, pl], 'spacing': [sx, sy], 'outline': ol, 'face': b[14:].split(b'\0')[0].decode('utf-8', 'replace')}
        elif kind == 2:
            lh, base, sw, sh, pages, bits, a, r, g, bl = struct.unpack_from('<HHHHHBBBBB', b)
            font['common'] = {'lineHeight': lh, 'base': base, 'scaleW': sw, 'scaleH': sh, 'pages': pages, 'packed': bool(bits & 0x80),
                              'channels': [a, r, g, bl]}
        elif kind == 3:
            font['pages'] = [n.decode('utf-8', 'replace') for n in b.split(b'\0') if n]
        elif kind == 4:
            for q in range(0, len(b) - 19, 20):
                cid, x, y, w, h, xo, yo, xa, page, chnl = struct.unpack_from('<IHHHHhhhBB', b, q)
                font['chars'][cid] = {'x': x, 'y': y, 'w': w, 'h': h, 'xo': xo, 'yo': yo, 'xa': xa, 'page': page, 'chnl': chnl}
        elif kind == 5:
            for q in range(0, len(b) - 9, 10):
                font['kernings'].append(list(struct.unpack_from('<IIh', b, q)))
    if 'common' not in font:
        raise VcMenuError('a font without its common block')
    return font


# ---------------------------------------------------------------- pictures

def texture(path, fmt=None):
    """a PNG as a .tex: BC3 where it has alpha, BC1 where not, two bytes a pixel for a font's page (fmt FMT_LA8), and a small one,
    or any with fmt FMT_RGBA8, as it is (block compression smears a picture of a few pixels: a 16x9 test pattern came out a quarter wrong)"""
    from PIL import Image
    im = Image.open(path)
    w, h = im.size
    sw, sh = (w + 3) // 4 * 4, (h + 3) // 4 * 4
    if fmt == FMT_LA8:
        data = im.convert('LA').tobytes()
        sw, sh = w, h
    elif fmt == FMT_RGBA8 or w * h <= 64 * 64:
        fmt, data, sw, sh = FMT_RGBA8, im.convert('RGBA').tobytes(), w, h
    else:
        alpha = im.mode in ('RGBA', 'LA', 'PA') or (im.mode == 'P' and 'transparency' in im.info)
        rgba = im.convert('RGBA')
        if (sw, sh) != (w, h):  # whole blocks: the edge's last row and column repeated
            pad = Image.new('RGBA', (sw, sh))
            pad.paste(rgba, (0, 0))
            if sw > w:
                pad.paste(rgba.crop((w - 1, 0, w, h)).resize((sw - w, h)), (w, 0))
            if sh > h:
                pad.paste(pad.crop((0, h - 1, sw, h)).resize((sw, sh - h)), (0, h))
            rgba = pad
        fmt = FMT_BC3 if alpha else FMT_BC1
        b = io.BytesIO()
        (rgba if alpha else rgba.convert('RGB')).save(b, 'DDS', pixel_format='DXT5' if alpha else 'DXT1')
        dds = b.getvalue()
        if dds[:4] != b'DDS ' or dds[84:88] != (b'DXT5' if alpha else b'DXT1'):
            raise VcMenuError(f'{path}: the DDS encoder made something else')
        data = dds[128:]
        if len(data) != (sw // 4) * (sh // 4) * (16 if alpha else 8):
            raise VcMenuError(f'{path}: {len(data)} bytes of blocks for {sw}x{sh}')
    return fmt, struct.pack('>4s6I', b'VCT1', w, h, fmt, sw, sh, len(data)) + data


def tex_name(path):
    return path.strip('/').replace('/', '__').rsplit('.', 1)[0] + '.tex'


# ---------------------------------------------------------------- the pack

def pack(source, out, log=print):
    """convert the menu in `source` (a content folder, or content/0010) into `out` (made anew); the fingerprint of what it came from"""
    root = menu_root(source)
    if not root:
        raise VcMenuError(f'no DS Virtual Console menu in {source}: it needs the content folder of a DS Virtual Console game ({MARK})')
    data_dir = os.path.join(root, 'data')
    tmp = out + '.new'
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(os.path.join(tmp, 'tex'))
    os.makedirs(os.path.join(tmp, 'snd'))
    files, textures, sounds, size = {}, {}, {}, 0

    def read_json(p):
        with open(p, encoding='utf-8-sig') as f:
            return json.load(f)

    fonts_pages = set()
    for d, _, names in os.walk(data_dir):
        for n in sorted(names):
            p = os.path.join(d, n)
            key = '/' + os.path.relpath(p, data_dir).replace(os.sep, '/')
            low = n.lower()
            if low.endswith(('.json', '.scene', '.sceneanim')):
                files[key] = read_json(p)
            elif low.endswith('.fnt'):
                with open(p, 'rb') as f:
                    font = bmfont(f.read())
                files[key] = font
                fonts_pages.update(os.path.normcase(os.path.normpath(os.path.join(d, page))) for page in font['pages'])  # their case as the font names them
    conf = os.path.join(root, 'configuration_cafe.json')
    if os.path.isfile(conf):
        files['/configuration_cafe.json'] = read_json(conf)
    pictures = []
    for base in ('data', 'assets'):
        for d, _, names in os.walk(os.path.join(root, base)):
            pictures += [os.path.join(d, n) for n in sorted(names) if n.lower().endswith('.png')]
    for p in pictures:
        in_data = p.startswith(data_dir + os.sep)  # /images/... as the scenes name them; /assets/textures/... for the engine's own
        key = '/' + os.path.relpath(p, data_dir if in_data else root).replace(os.sep, '/')
        fmt, blob = texture(p, FMT_LA8 if os.path.normcase(os.path.normpath(p)) in fonts_pages else None)
        name = tex_name(key)
        with open(os.path.join(tmp, 'tex', name), 'wb') as f:
            f.write(blob)
        w, h = struct.unpack_from('>2I', blob, 4)
        textures[key] = {'file': 'tex/' + name, 'w': w, 'h': h, 'format': fmt}
        size += len(blob)
    for d, _, names in os.walk(os.path.join(data_dir, 'sounds')):
        for n in sorted(names):
            if n.lower().endswith('.wav'):
                key = '/sounds/' + n
                shutil.copyfile(os.path.join(d, n), os.path.join(tmp, 'snd', n))
                sounds[key] = 'snd/' + n
                size += os.path.getsize(os.path.join(d, n))
    scripts = os.path.join(data_dir, 'scripts')
    shutil.copytree(scripts, os.path.join(tmp, 'scripts'))
    out_lua = ['-- DS Virtual Console menu data, converted by builder/vcmenu.py from the player\'s own copy\n',
               'local NULL = setmetatable({}, {__name = "null"})\nreturn ']
    body = []
    lua({'version': VERSION, 'files': files, 'textures': textures, 'sounds': sounds}, body)
    out_lua.append(''.join(body))
    out_lua.append('\n')
    with open(os.path.join(tmp, 'data.lua'), 'w', encoding='ascii', newline='\n') as f:
        f.write(''.join(out_lua))
    stamp = fingerprint(root)
    with open(os.path.join(tmp, 'source.txt'), 'w', encoding='ascii') as f:
        f.write(stamp + '\n')
    shutil.rmtree(out, ignore_errors=True)
    os.replace(tmp, out)
    total = sum(os.path.getsize(os.path.join(d, n)) for d, _, ns in os.walk(out) for n in ns)
    log(f'DS Virtual Console menu: {len(files)} data files, {len(textures)} pictures, {len(sounds)} sounds, '
        f'{len(os.listdir(os.path.join(out, "scripts")))} script folders and files, {total >> 10} KB')
    return stamp


# ---------------------------------------------------------------- a picture of it, for the Builder's window

OWN_WORDS = {'VCM_MANUAL_BUTTON_LABEL': {'en': 'Options', 'nl': 'Opties'}}  # as port/wiiu/vcmenu_scene.cpp words it


def preview(source, out_png, language='en', size=(640, 360)):
    """A picture of the menu's main page at rest, as the TV shows it, from the player's own copy: for the Builder's window, which shows
    what the Virtual Console menu style gives. Drawn here from the scene's sprites and labels as port/wiiu/vcmenu_scene.cpp draws them
    (no scripts run: every button in its idle look); the game's screens as plain dark panels. Never part of a build."""
    from PIL import Image
    root = menu_root(source)
    if not root:
        raise VcMenuError(f'no DS Virtual Console menu in {source}')
    data = os.path.join(root, 'data')

    def read_json(rel):
        with open(os.path.join(data, rel.lstrip('/')), encoding='utf-8-sig') as f:
            return json.load(f)

    deps = {r['id']: r for r in read_json('dependencies.json')['resources']}
    strings, variables = {}, {}
    for rel in (f'strings/{language}/strings.json', 'strings/strings.json'):
        if os.path.isfile(os.path.join(data, rel)):
            s = read_json(rel)
            for k, parts in (s.get('exploded_strings') or {}).items():
                strings.setdefault(k, parts)
            for k, v in (s.get('strings') or {}).items():
                strings.setdefault(k, v)
    for name in ('A', 'B', 'ZR'):
        variables['BUTTON_' + name] = strings.get('SYS_BUTTON_' + name, '')

    def text(t):
        if not t.startswith('@'):
            return t
        key = t[1:]
        if key in OWN_WORDS:
            return OWN_WORDS[key].get(language, OWN_WORDS[key]['en'])
        v = strings.get(key, key)
        if isinstance(v, list):  # its parts, a variable's value where one's known
            v = ''.join(p.get('value', '') if p.get('type') != 'variable' else variables.get(p.get('name'), '') for p in v)
        return v

    images = {}

    def image(path):
        if path not in images:
            images[path] = Image.open(os.path.join(data, path.lstrip('/'))).convert('RGBA')
        return images[path]

    def tinted(img, color):
        r, g, b, a = (max(0.0, min(1.0, c)) for c in color)
        if (r, g, b, a) == (1, 1, 1, 1):
            return img
        ch = img.split()
        mul = [ch[0].point(lambda x: x * r), ch[1].point(lambda x: x * g), ch[2].point(lambda x: x * b), ch[3].point(lambda x: x * a)]
        return Image.merge('RGBA', mul)

    fonts = {}

    def font(fid):
        if fid not in fonts:
            path = deps[fid]['path']
            with open(os.path.join(data, path.lstrip('/')), 'rb') as f:
                fd = bmfont(f.read())
            pages = []
            for page in fd['pages']:
                folder = os.path.dirname(os.path.join(data, path.lstrip('/')))
                match = [n for n in os.listdir(folder) if n.lower() == page.lower()]
                pages.append(Image.open(os.path.join(folder, match[0])).convert('RGBA') if match else None)
            fonts[fid] = (fd, pages)
        return fonts[fid]

    scene = read_json('defaultscene.scene')['rootWorldNode']
    hidden = set()  # a button's looks but its idle one

    def scripts(n):
        for c in n.get('components') or []:
            if c.get('type') == 'script':
                for k, v in (c.get('properties') or {}).items():
                    if k in ('focusedVisual', 'pressedVisual', 'disabledVisual') and isinstance(v, dict):
                        hidden.add(v.get('linkId'))
        for ch in n.get('children') or []:
            scripts(ch)
    scripts(scene)

    def mul(a, b):
        return [a[0] * b[0] + a[1] * b[3], a[0] * b[1] + a[1] * b[4], a[0] * b[2] + a[1] * b[5] + a[2],
                a[3] * b[0] + a[4] * b[3], a[3] * b[1] + a[4] * b[4], a[3] * b[2] + a[4] * b[5] + a[5]]

    items = []

    def walk(n, parent):
        if not n.get('enabled', True) or n.get('name') in ('settings_page', 'overlapping_screens', 'occulting_black_sprite', 'screens'):
            return
        m = mul(parent, n.get('transform') or [1, 0, 0, 0, 1, 0])
        if n.get('category', 0) in (0, 1, 4):  # the TV camera's mask: 19
            for c in n.get('components') or []:
                if c.get('type') in ('sprite', 'sheet_sprite', 'label') and c.get('enabled', True) and c.get('id') not in hidden:
                    items.append((c.get('layer', 0), len(items), c, m))
        for ch in n.get('children') or []:
            walk(ch, m)
    walk(scene, [1, 0, 0, 0, 1, 0])
    items.sort(key=lambda i: (i[0], i[1]))

    canvas = Image.new('RGBA', (1280, 720), (0, 0, 0, 255))
    for _, _, c, m in items:  # the world's (0, 0) is the TV's top middle, y up
        kx, ky = (m[0] ** 2 + m[3] ** 2) ** 0.5, (m[1] ** 2 + m[4] ** 2) ** 0.5
        cx, cy = m[2] + 640, -m[5]
        color = c.get('color') or [1, 1, 1, 1]
        if c['type'] == 'label':
            fid = c.get('fontResource')
            if fid not in deps:
                continue
            fd, pages = font(fid)
            chars = {int(k): v for k, v in fd['chars'].items()}
            line_h = fd['common']['lineHeight']
            words = text(c.get('text', ''))

            def width(s):
                return sum(chars[ord(ch)]['xa'] for ch in s if ord(ch) in chars)
            lines = []
            for para in words.split('\n'):
                if c.get('wordWrap') and c.get('wrapWidth'):
                    line = ''
                    for word in para.split(' '):
                        tried = word if not line else line + ' ' + word
                        if line and width(tried) > c['wrapWidth']:
                            lines.append(line)
                            line = word
                        else:
                            line = tried
                    lines.append(line)
                else:
                    lines.append(para)
            widest = max((width(l) for l in lines), default=0)
            ha, va = c.get('horizontalAnchor'), c.get('verticalAnchor')
            left = 0 if ha == 'Left' else -widest if ha == 'Right' else -widest / 2
            top = 0 if va == 'Top' else -line_h * len(lines) if va == 'Bottom' else -line_h * len(lines) / 2
            top_c, bottom_c = c.get('gradientcolortop') or [1, 1, 1, 1], c.get('gradientcolorbottom') or [1, 1, 1, 1]
            mid = [color[i] * (top_c[i] + bottom_c[i]) / 2 for i in range(4)]
            passes = [((c.get('shadowoffsetx', 0), -c.get('shadowoffsety', 0)), c.get('shadowcolor') or [0, 0, 0, 1])] if c.get('has_shadow') else []
            passes.append(((0, 0), mid))
            for (dx, dy), col in passes:
                for li, l in enumerate(lines):
                    align = c.get('alignment')
                    x = left + (0 if align == 'Left' else widest - width(l) if align == 'Right' else (widest - width(l)) / 2)
                    y = top + li * line_h
                    for ch in l:
                        g = chars.get(ord(ch))
                        if not g:
                            continue
                        page = pages[g['page']] if g['page'] < len(pages) else None
                        if page and g['w'] and g['h']:
                            glyph = tinted(page.crop((g['x'], g['y'], g['x'] + g['w'], g['y'] + g['h'])), col)
                            gw, gh = max(1, round(g['w'] * kx)), max(1, round(g['h'] * ky))
                            canvas.alpha_composite(glyph.resize((gw, gh), Image.BILINEAR),
                                                   (round(cx + (x + g['xo']) * kx + dx), round(cy + (y + g['yo']) * ky + dy)))
                        x += g['xa']
            continue
        w, h = round(c.get('width', 0) * kx), round(c.get('height', 0) * ky)
        if w <= 0 or h <= 0:
            continue
        if c['type'] == 'sheet_sprite':
            sheet = deps.get(c.get('spriteSheet'))
            if not sheet:
                continue
            slices = read_json(sheet['path']).get('slices', {})
            box = slices.get(c.get('frame'))
            if not box:
                continue
            atlas = image(sheet['path'].rsplit('.', 1)[0] + '.png')
            img = atlas.crop((box[0], box[1], box[0] + box[2], box[1] + box[3])).resize((w, h), Image.BILINEAR)
        else:
            res = deps.get(c.get('resourceId'))
            if not res:
                continue
            if '_ph.' in res['path']:  # a picture of the game goes there: a dark screen
                img = Image.new('RGBA', (w, h), (40, 44, 56, 255))
            else:
                src = image(res['path'])
                rx, ry = c.get('repeatX', 1), c.get('repeatY', 1)
                if rx != 1 or ry != 1:  # tiled
                    tile = src.resize((max(1, round(w / rx)), max(1, round(h / ry))), Image.BILINEAR)
                    img = Image.new('RGBA', (w, h))
                    for ty in range(0, h, tile.size[1]):
                        for tx in range(0, w, tile.size[0]):
                            img.paste(tile, (tx, ty))
                else:
                    img = src.resize((w, h), Image.BILINEAR)
        canvas.alpha_composite(tinted(img, color), (round(cx - w / 2), round(cy - h / 2)))
    canvas.convert('RGB').resize(size, Image.LANCZOS).save(out_png)
    return out_png


def current(source, out):
    """the pack in `out` was made from `source` as it is now"""
    root = menu_root(source)
    try:
        with open(os.path.join(out, 'source.txt'), encoding='ascii') as f:
            return bool(root) and f.read().strip() == fingerprint(root)
    except OSError:
        return False


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    try:
        pack(sys.argv[1], sys.argv[2])
    except VcMenuError as e:
        sys.exit(str(e))
