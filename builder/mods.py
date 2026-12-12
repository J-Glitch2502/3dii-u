"""Mods, applied to a game's unpacked folder before it's recompiled, so a mod's code is recompiled with the game's.

One made for Luma3DS is a folder or a .zip holding luma/titles/<title id>/ (or just that folder's contents) with any of:
  romfs/        files that replace or add to the game's RomFS, as Luma's LayeredFS does (names match without regard to case, as on the SD card)
  code.bin      the whole code, decompressed; or code.ips / code.bps, a patch to it
  exheader.bin  the extended header, for a mod that changes the code's layout or asks for more memory for code of its own
Azahar's and Citra's layout (load/mods/<title id>/, with the code in an exefs folder) is read too. Others:
  loose files   the game's own files without a romfs folder, or with only part of their path: each goes where the game has a file like it
  .xdelta       a patch to the whole game file (xdelta.py), applied to the dump before it's unpacked
  tex1_*.png    a texture pack for Citra or Azahar (texpack.py), whose pictures the game shows in place of its own while it plays
Luma's plugins (luma/plugins/<id>/*.3gx, how CTGP-7 runs) patch the game in memory while it plays, which recompiled code never reads: refused.
Several mods go on in the order given, each over the last.

A mod's code is made for one version of the game (the update it was made on, or none), and an IPS patch can't tell: one for another version
breaks the game. A mod for several versions holds a folder for each, named after the version alone (v1.0/, v1.2/, ver 1.1/ or 1.2.0/), and the
one for the version the build uses (the update's, or the game's own) is taken. One whose single folder names another version is warned about."""
import json
import os
import re
import shutil
import struct
import zipfile
import zlib

import dumps
import texpack
import xdelta

PATCHES = ('.xdelta', '.xdelta3', '.vcdiff', '.delta')
JUNK = ('.txt', '.md', '.png', '.jpg', '.jpeg', '.gif', '.bmp', '.url', '.html', '.pdf', '.rtf', '.docx', '.ini', '.ds_store', '.db', '.mp4', '.psd', '.exe', '.bat', '.qbf')
CODE = ('code.bin', 'code.ips', 'code.bps')
TID = re.compile(r'^[0-9a-f]{16}$')


class ModError(Exception):
    pass


VERSION_FOLDER = re.compile(r'(?:v|ver\.?\s*|version\s*)?(\d{1,2})\.(\d{1,2})(?:\.(\d{1,2}))?|(?:v|ver\.?\s*|version\s*)(\d{1,2})', re.I)


def version_text(version):
    """a title version as the 3DS shows it: major.minor.micro in 6, 6 and 4 bits. 0 is a game without its update, 1.0 to a mod's maker"""
    return '1.0 (no update)' if version == 0 else f'{version >> 10}.{version >> 4 & 63}.{version & 15}'


def folder_version(path):
    """the game version a mod's folder is for, where one of its folders is named after a version alone: (major, minor, micro), or None"""
    for part in path.split('/'):
        m = VERSION_FOLDER.fullmatch(part.strip())
        if m:
            major, minor, micro, alone = m.groups()
            return (int(alone), 0, 0) if alone else (int(major), int(minor), int(micro or 0))
    return None


def code_version(game, update=None):
    """the version of the code mods go on: the update's, if there is one, or the game's own; None for a cartridge dump, whose version isn't
    in a header this reads"""
    if update is not None:
        return getattr(update, 'version', None)
    return getattr(game, 'version', None) if getattr(game, 'cia', None) else None


def same_version(found, version):
    return found == (version >> 10, version >> 4 & 63, version & 15) or (version == 0 and found == (1, 0, 0))


class Mod:
    """The files of one mod for one game: name -> how to open it, names relative to its title folder"""
    def __init__(self, path, title_id, version=None):
        """version: the title version the build uses, the update's or else the game's own, which picks a mod's folder for it"""
        self.path, self.zip = path, None
        self.version_note = ''
        if os.path.isdir(path):
            names = [os.path.relpath(os.path.join(d, f), path).replace('\\', '/') for d, _, fs in os.walk(path) for f in fs]
        elif path.lower().endswith(PATCHES):  # a patch on its own
            self.path, names = os.path.dirname(os.path.abspath(path)), [os.path.basename(path)]
        elif zipfile.is_zipfile(path):
            self.zip = zipfile.ZipFile(path)
            names = [n for n in self.zip.namelist() if not n.endswith('/')]
        else:
            raise ModError(f'{os.path.basename(path)} isn\'t a mod: choose its folder, its .zip or its .xdelta patch.')
        names = [n for n in names if not n.startswith('__MACOSX/')]
        self.name = os.path.basename(path.rstrip('/\\'))
        self.textures = [n for n in names if texpack.is_texture(n)]
        if self.textures:  # found by what's in the game's textures, so a pack for another region's title ID is fine too
            packs = {n for n in names if n.rsplit('/', 1)[-1].lower() == 'pack.json'}
            self.textures += sorted(packs)
            in_packs = {n.rpartition('/')[0] for n in self.textures}
            names = [n for n in names if n not in packs and not texpack.is_texture(n)
                     and not (n.lower().endswith(('.png', '.dds', '.ktx')) and n.rpartition('/')[0] in in_packs)]
            found, twice = texpack.pictures(self)
            if not found:
                raise ModError('None of this texture pack\'s pictures can be read: the Builder takes .png and .dds.')
            if twice > max(3, len(found) // 10):
                raise ModError('This texture pack holds several versions of the same pictures. Unpack it and add the folder of the one you want.')
            if not texpack.can_compress():  # only from the source: make_app.py packs no older one
                raise ModError('Texture packs need a newer Pillow than this Python has: pip install --upgrade pillow')
            self.pictures = len(found)
        tid = '%016x' % title_id
        self.romfs, self.loose, self.codes, self.code, self.exheader = {}, [], [], None, None
        self.patches = [n for n in names if n.lower().endswith(PATCHES)]
        self.plugin = any(n.lower().endswith('.3gx') for n in names)
        found = set()
        for n in names:
            parts = n.split('/')
            low = [x.lower() for x in parts]
            if low[-1] in CODE + ('exheader.bin',):
                found.add('/'.join(parts[:-2] if len(parts) > 1 and low[-2] == 'exefs' else parts[:-1]))
            if 'romfs' in low[:-1]:
                found.add('/'.join(parts[:low.index('romfs')]))
        roots = {p.lower(): p for n in names for p in self._prefixes(n)
                 if TID.match(p.lower().rsplit('/', 1)[-1]) and 'textures' not in p.lower().split('/')}
        # A plugin's title folder can appear ahead of the files the Builder can use.
        payloads = {f.lower() for f in found}
        roots = {k: v for k, v in roots.items() if k in payloads} or roots
        prefix = ''
        if tid in {r.rsplit('/', 1)[-1] for r in roots}:
            mine = sorted(v for k, v in roots.items() if k.rsplit('/', 1)[-1] == tid)
            versions = [f for f in mine if folder_version(f)]  # a folder for each version of the game: the one for this build's
            prefix = (self._for_version(versions, version) if len(versions) > 1 else next(v for k, v in roots.items() if k.rsplit('/', 1)[-1] == tid)) + '/'
            if len(versions) == 1 and len(mine) == 1:
                self._for_version(versions, version)  # the note, where it names another version
        elif roots and not self.patches:
            others = sorted({r.rsplit('/', 1)[-1].upper() for r in roots})
            raise ModError(f'This mod is for {", ".join(others)}, not this game ({tid.upper()}): it may be for another region or edition.')
        else:  # the title folder's contents, or a folder holding them: where code.* or romfs/ sits
            own = [f for f in found if f.rsplit('/', 1)[-1].lower() == tid[8:]]  # OnionFS's folders have half the title id
            halves = {f.rsplit('/', 1)[-1].upper() for f in found if re.fullmatch('[0-9a-fA-F]{8}', f.rsplit('/', 1)[-1])}
            if halves and not own:
                raise ModError(f'This mod is for {", ".join(sorted(halves))}, not this game ({tid[8:].upper()}): it may be for another region or edition.')
            if found:
                root = min(own or found, key=len)
                beside = [f for f in own or found if root and f != root and not f.startswith(root + '/')]
                root = self._for_version(sorted([root, *beside]), version)
                prefix = root + '/' if root else ''
        self.files = {n[len(prefix):]: n for n in names if n.startswith(prefix)}
        self.romfs = {k[len('romfs/'):]: v for k, v in self.files.items() if k.lower().startswith('romfs/')}
        top = {k.lower().removeprefix('exefs/'): v for k, v in self.files.items()}  # member names, as open() takes them
        self.codes = [top[n] for n in CODE if n in top]  # a whole code.bin goes on before a patch to it, as Luma does
        self.code = self.codes[0] if self.codes else None
        self.exheader = top.get('exheader.bin')
        if self.romfs or self.code or self.exheader:
            self.patches = []  # one for Luma, which any whole-game patch beside it only repeats
        elif not self.patches:
            try:
                self.loose = self.usable(names)
            except ModError:
                if not self.textures:
                    raise

    def _for_version(self, folders, version):
        """the one of a mod's folders for the game's version (folder_version), or a ModError; a single one is taken, with a note if it
        names another version"""
        if len(folders) == 1:
            found = folder_version(folders[0])
            if found and version is not None and not same_version(found, version):
                self.version_note = (f'{self.name} looks made for version {".".join(map(str, found))} of the game ({folders[0]}), and this '
                                     f'build uses {version_text(version)}: a mod for another version can break the game.')
            return folders[0]
        named = [(f, folder_version(f)) for f in folders]
        if version is not None and all(v for _, v in named):
            mine = [f for f, v in named if same_version(v, version)]
            if len(mine) == 1:
                return mine[0]
            raise ModError(f'This mod has a version for each version of the game ({", ".join(sorted({".".join(map(str, v)) for _, v in named}))}), '
                           f'and {"none" if not mine else "more than one"} for {version_text(version)}, the one this build uses.')
        raise ModError(f'This mod holds several versions ({", ".join(folders[:6])}). Unpack it and add the folder of the one you want.')

    @staticmethod
    def usable(names):
        """the files that can be the game's own, or a ModError that says what else this is"""
        low = [n.lower() for n in names]
        ends = lambda *kinds: any(n.endswith(kinds) for n in low)  # noqa: E731
        if ends('.3gx', '.plg'):
            raise ModError('This mod is a plugin (.3gx or .plg). Plugins change the game in memory while it runs, which a recompiled game '
                           'never reads, so it can\'t be built in.')
        if ends('.chpack'):
            raise ModError('This is a character pack for CTGP-7, which is a plugin itself and can\'t be built in.')
        if any('saltysd' in n.split('/') for n in low) or any(n.startswith(('smash/', 'model/fighter/')) for n in low):
            raise ModError('This mod is for SaltySD, which has Smash read its files from the SD card. The Builder can\'t build that in yet.')
        if ends('.cia', '.3ds', '.cci', '.cxi'):
            raise ModError('This holds a whole game or app, not a mod. If it is the game with the mod already in it, unpack it and open that file as the game.')
        left = [n for n, l in zip(names, low) if not l.endswith(JUNK) and not l.rsplit('/', 1)[-1].startswith('.')]
        if not left:
            raise ModError('No mod files in there.')
        return left

    def place(self, game_files):
        """Where this mod's loose files go: the game's file whose path ends as theirs does, as long a part of it as there is, if only one
        does. A new file goes beside them when its folder is one the game has. Nothing is placed by guessing between two."""
        if not self.loose:
            return
        tails = {}
        for path in game_files:
            parts = path.lower().split('/')
            for i in range(len(parts)):
                tails.setdefault('/'.join(parts[i:]), []).append(path)
        folders = {f.lower().rsplit('/', 1)[0] for f in game_files if '/' in f}
        placed, lost, bases = {}, [], set()
        for n in self.loose:
            parts = n.split('/')
            for i in range(len(parts)):
                hits = tails.get('/'.join(parts[i:]).lower(), [])
                whole = [h for h in hits if h.lower() == '/'.join(parts[i:]).lower()]
                if whole or len(hits) == 1:
                    to = (whole or hits)[0]
                    if to in placed:
                        raise ModError(f'This mod holds several versions of {to} ({placed[to]} and {n}). Unpack it and add the folder of the one you want.')
                    placed[to] = n
                    if whole:
                        bases.add('/'.join(parts[:i]))
                    break
            else:
                lost.append(n)
        for n in list(lost):
            for base in sorted(bases, key=len, reverse=True):
                inside = n[len(base) + 1 if base else 0:] if not base or n.startswith(base + '/') else ''
                if '/' in inside and inside.lower().rsplit('/', 1)[0] in folders:
                    placed[inside] = n
                    lost.remove(n)
                    break
        if not any(p in game_files for p in placed):
            if self.textures:  # something that came with the pack
                self.loose, self.lost = [], list(self.loose)
                return
            raise ModError('None of this mod\'s files are like the game\'s own: it is for another game or edition, or made to be put in with a tool of its own.')
        self.romfs, self.loose, self.lost = placed, [], lost

    @staticmethod
    def _prefixes(name):
        parts = name.split('/')[:-1]
        return ['/'.join(parts[:i + 1]) for i in range(len(parts))]

    def close(self):
        if self.zip:
            self.zip.close()

    def open(self, name):
        return self.zip.open(name) if self.zip else open(os.path.join(self.path, name), 'rb')

    def size(self, name):
        return self.zip.getinfo(name).file_size if self.zip else os.path.getsize(os.path.join(self.path, name))

    def read(self, name):
        with self.open(name) as f:
            return f.read()

    def changes_code(self):
        """code, or CRO modules (the code most of some games is in): either way the code finders must look again"""
        return bool(self.code or self.exheader or self.patches or has_modules(self))


def has_modules(mod):
    return any(n.lower().endswith(('.cro', '.crs', '.cro.p')) for n in (*getattr(mod, 'romfs', ()), *getattr(mod, 'loose', ())))


# ---------------------------------------------------------------- code patches
def apply_ips(data, patch):
    """IPS, and IPS32 (4-byte offsets)"""
    wide = patch[:5] == b'IPS32'
    if not (wide or patch[:5] == b'PATCH'):
        raise ModError('code.ips isn\'t an IPS patch.')
    out, at, w = bytearray(data), 5, 4 if wide else 3
    end = b'EEOF' if wide else b'EOF'
    while patch[at:at + len(end)] != end:
        if at + w + 2 > len(patch):
            raise ModError('code.ips ends early.')
        off = int.from_bytes(patch[at:at + w], 'big')
        size = int.from_bytes(patch[at + w:at + w + 2], 'big')
        at += w + 2
        if size:
            if at + size > len(patch):
                raise ModError('code.ips ends early.')
            chunk = patch[at:at + size]
            at += size
        else:  # a run of one byte
            if at + 3 > len(patch):
                raise ModError('code.ips ends early.')
            n = int.from_bytes(patch[at:at + 2], 'big')
            chunk = patch[at + 2:at + 3] * n
            at += 3
        end_off = off + len(chunk)
        if end_off > dumps.CODE_ROOM:
            raise ModError('code.ips writes beyond the guest code region.')
        if end_off > len(out):
            out.extend(bytes(end_off - len(out)))
        out[off:end_off] = chunk
    return bytes(out)


def apply_bps(data, patch):
    """BPS (beat), checked against its source's CRC so a patch for another version of the game says so"""
    if len(patch) < 19 or patch[:4] != b'BPS1':
        raise ModError('code.bps isn\'t a BPS patch.')
    src_crc, dst_crc, own_crc = struct.unpack('<III', patch[-12:])
    if zlib.crc32(patch[:-4]) != own_crc:
        raise ModError('code.bps is damaged (its checksum is wrong).')
    if zlib.crc32(data) != src_crc:
        raise ModError('code.bps was made for a different version of this game\'s code (an update, or another region).')
    at, end = 4, len(patch) - 12

    def num():
        nonlocal at
        v, shift = 0, 1
        for _ in range(5):
            if at >= end:
                break
            b = patch[at]
            at += 1
            v += (b & 0x7F) * shift
            if b & 0x80:
                return v
            shift <<= 7
            v += shift
        raise ModError('code.bps has an invalid number.')

    if num() != len(data):
        raise ModError('code.bps declares the wrong source size.')
    size = num()
    if size > dumps.CODE_ROOM:
        raise ModError('code.bps writes beyond the guest code region.')
    out = bytearray()
    meta = num()  # (not at += num(): that reads at before num() moves it)
    at += meta
    if at > end:
        raise ModError('code.bps has truncated metadata.')
    src_rel = dst_rel = 0
    while at < end:
        d = num()
        kind, n = d & 3, (d >> 2) + 1
        o = len(out)
        if o + n > size:
            raise ModError('code.bps writes beyond its declared output size.')
        if kind == 0:  # source read
            if o + n > len(data):
                raise ModError('code.bps reads beyond the source code.')
            out.extend(data[o:o + n])
        elif kind == 1:  # target read
            if at + n > end:
                raise ModError('code.bps has truncated literal data.')
            out.extend(patch[at:at + n])
            at += n
        else:
            r = num()
            delta = (-1 if r & 1 else 1) * (r >> 1)
            if kind == 2:  # source copy
                src_rel += delta
                if src_rel < 0 or src_rel + n > len(data):
                    raise ModError('code.bps reads beyond the source code.')
                out.extend(data[src_rel:src_rel + n])
                src_rel += n
            else:  # target copy, which can overlap what it writes
                dst_rel += delta
                if not 0 <= dst_rel < o:
                    raise ModError('code.bps copies from unwritten output.')
                for i in range(n):
                    out.append(out[dst_rel + i])
                dst_rel += n
    if len(out) != size or zlib.crc32(out) != dst_crc:
        raise ModError('code.bps didn\'t produce the code it should have.')
    return bytes(out)


# ---------------------------------------------------------------- RomFS (level 3: header, hash tables, directory and file entries, data)
class Dir:
    def __init__(self, name):
        self.name, self.dirs, self.files = name, [], []  # files: [name, (romfs offset, size) or a Mod file to read]

    def child(self, name, create=False):
        for d in self.dirs:
            if d.name.lower() == name.lower():
                return d
        if create:
            self.dirs.append(Dir(name))
            return self.dirs[-1]
        return None


def read_romfs(f):
    """the tree of a level 3 image, file data left where it is"""
    f.seek(0, os.SEEK_END)
    size = f.tell()
    f.seek(0)
    head = f.read(0x28)
    if len(head) != 0x28:
        raise ModError('The game\'s RomFS header is truncated.')
    h = struct.unpack('<10I', head)
    # Older empty images may end before the file-data alignment padding.
    limit = size if h[8] else (size + 15) & ~15
    if not (h[0] == 0x28 <= h[3] <= h[3] + h[4] <= h[7] <= h[7] + h[8] <= min(size, h[9]) and h[9] <= limit):
        raise ModError('The game\'s RomFS tables are outside the image.')
    f.seek(h[3])
    dm = f.read(h[4])
    f.seek(h[7])
    fm = f.read(h[8])
    u = lambda b, o: struct.unpack_from('<I', b, o)[0]
    dirs, files = set(), set()

    def name(table, at, fixed, seen):
        if at in seen or at % 4 or at + fixed > len(table):
            raise ModError('The game\'s RomFS repeats an entry or points outside its table.')
        seen.add(at)
        n = u(table, at + fixed - 4)
        start = at + fixed
        if n % 2 or start + n > len(table):
            raise ModError('The game\'s RomFS has a truncated entry name.')
        try:
            return table[start:start + n].decode('utf-16-le')
        except UnicodeDecodeError:
            raise ModError('The game\'s RomFS has an invalid UTF-16 entry name.') from None

    name(dm, 0, 24, dirs)
    root = Dir('')
    pending = [(0, root)]
    while pending:
        off, node = pending.pop()
        file = u(dm, off + 12)
        while file != 0xFFFFFFFF:
            leaf = name(fm, file, 32, files)
            fo, fs = struct.unpack_from('<QQ', fm, file + 8)
            if h[9] + fo + fs > size:
                raise ModError('The game\'s RomFS file lies outside the image.')
            node.files.append([leaf, (h[9] + fo, fs)])
            file = u(fm, file + 4)
        child = u(dm, off + 8)
        children = []
        while child != 0xFFFFFFFF:
            directory = Dir(name(dm, child, 24, dirs))
            node.dirs.append(directory)
            children.append((child, directory))
            child = u(dm, child + 4)
        pending.extend(reversed(children))
    return root


def file_names(root, at=''):
    """every file's path in the tree"""
    return [at + e[0] for e in root.files] + [n for d in root.dirs for n in file_names(d, f'{at}{d.name}/')]


def game_files(dump):
    """the paths of every file in a dump's RomFS, decrypted on the fly if it has to be"""
    with dumps.romfs_image(dump) as image:
        return file_names(read_romfs(image)) if image else []


def patch_game(mod, sources, out_path, log=print, progress=lambda done, total: None):
    """mod's .xdelta applied to the first of sources (the dump as it is, and decrypted) it was made for, at out_path"""
    problem = None
    for member in mod.patches:
        for source in sources:
            try:
                with mod.open(member) as patch:
                    xdelta.apply(source, patch, out_path, progress)
                log(f'mod {mod.name}: {os.path.basename(member)} applied to the game')
                return
            except xdelta.WrongSource:
                continue
            except xdelta.PatchError as e:
                problem = e
    raise ModError(f'{mod.name}: {problem}' if problem else f'{mod.name} was made for another dump of this game: another region or version, or a .cia where '
                   'this is a .3ds (or the other way round). Its page says which dump it needs.')


def overwritten_program_files(original, patched, update):
    """Program files changed by a whole-game patch that the update would replace."""
    def program_files(dump):
        program = dump.program()
        exheader = bytearray(program.pread(dumps.MU, 0x400))  # before the signed access descriptor
        compressed = exheader[0xD] & 1
        exheader[0xD] &= ~1  # compare the code after decoding, independent of how the dump stores it
        exefs = dumps.exefs_files(program, program.pread(0, dumps.MU))
        code = exefs.pop('.code', None)
        files = {'exefs/' + os.path.normcase(name.lstrip('.')) + '.bin': data for name, data in exefs.items()}
        files['exheader.bin'] = exheader
        if code is not None:
            files['code.bin'] = dumps.blz_decompress(code) if compressed else code
        return files

    before, after = program_files(original), program_files(patched)
    changed = {name for name in before.keys() | after.keys() if before.get(name) != after.get(name)}
    if not changed:
        return []
    replacements = program_files(update)
    return sorted(name for name in changed & replacements.keys() if replacements[name] != after.get(name))


def find_file(root, path):
    """[name, source] for a path, matched without regard to case, or None"""
    *dirs, leaf = path.split('/')
    node = root
    for d in dirs:
        node = node.child(d)
        if node is None:
            return None
    return next((e for e in node.files if e[0].lower() == leaf.lower()), None)


def add_file(root, path, source):
    *dirs, leaf = path.split('/')
    node = root
    for d in dirs:
        node = node.child(d, create=True)
    node.files.append([leaf, source])


def buckets(n):
    if n < 3:
        return 3
    if n < 19:
        return n | 1
    while any(n % p == 0 for p in (2, 3, 5, 7, 11, 13, 17)):
        n += 1
    return n


def name_hash(parent, name):
    h = parent ^ 123456789
    for c in struct.unpack(f'<{len(name)}H', name.encode('utf-16-le')):
        h = ((h >> 5) | (h << 27)) & 0xFFFFFFFF
        h ^= c
    return h


def write_romfs(root, src, out, mod_files=None):
    """root's tree as a level 3 image in out (a path); a source is (offset, size) in src, or ('mod', mod, name)"""
    # Nintendo's order, so an image with nothing changed comes out byte for byte the same: a directory's children together, then each child's
    # in turn; files depth first, each directory's together
    dirs, files, kids = [(root, 0)], [], [[]]  # (node, parent index); (entry, parent dir index); each directory's child directories

    def place_children(i):
        for d in dirs[i][0].dirs:
            dirs.append((d, i))
            kids.append([])
            kids[i].append(len(dirs) - 1)
        for k in kids[i]:
            place_children(k)

    def place_files(i):
        files.extend((e, i) for e in dirs[i][0].files)
        for k in kids[i]:
            place_files(k)
    place_children(0)
    place_files(0)
    al4 = lambda n: (n + 3) & ~3
    doff, at = [], 0
    for node, _ in dirs:
        doff.append(at)
        at += 0x18 + al4(len(node.name) * 2)
    dmeta_len = at
    foff, at = [], 0
    for e, _ in files:
        foff.append(at)
        at += 0x20 + al4(len(e[0]) * 2)
    fmeta_len = at
    sizes = []
    for e, _ in files:
        s = e[1]
        sizes.append(s[1] if s[0] != 'mod' else s[1].size(s[2]))
    data_rel, at = [], 0
    for n in sizes:
        at = (at + 15) & ~15
        data_rel.append(at)
        at += n
    nd, nf = buckets(len(dirs)), buckets(len(files))
    dh, fh = [0xFFFFFFFF] * nd, [0xFFFFFFFF] * nf
    dmeta, fmeta = bytearray(dmeta_len), bytearray(fmeta_len)
    first_dir = {i: k[0] for i, k in enumerate(kids) if k}
    nxt_dir = {a: b for k in kids for a, b in zip(k, k[1:])}
    first_file = {}
    for j, (_, p) in enumerate(files):
        first_file.setdefault(p, j)
    for j, (node, p) in enumerate(dirs):
        b = name_hash(doff[p], node.name) % nd
        sib = nxt_dir.get(j)
        fd, ff = first_dir.get(j), first_file.get(j)
        nm = node.name.encode('utf-16-le')
        struct.pack_into('<6I', dmeta, doff[j], doff[p], doff[sib] if sib is not None else 0xFFFFFFFF, doff[fd] if fd is not None else 0xFFFFFFFF,
                         foff[ff] if ff is not None else 0xFFFFFFFF, dh[b], len(nm))
        dmeta[doff[j] + 0x18:doff[j] + 0x18 + len(nm)] = nm
        dh[b] = doff[j]
    for j, (e, p) in enumerate(files):
        b = name_hash(doff[p], e[0]) % nf
        sib = j + 1 if j + 1 < len(files) and files[j + 1][1] == p else None
        nm = e[0].encode('utf-16-le')
        struct.pack_into('<IIQQII', fmeta, foff[j], doff[p], foff[sib] if sib is not None else 0xFFFFFFFF, data_rel[j], sizes[j], fh[b], len(nm))
        fmeta[foff[j] + 0x20:foff[j] + 0x20 + len(nm)] = nm
        fh[b] = foff[j]
    dh_off = 0x28
    dm_off = dh_off + nd * 4
    fh_off = dm_off + dmeta_len
    fm_off = fh_off + nf * 4
    data_off = (fm_off + fmeta_len + 15) & ~15
    tmp = out + '.part'
    with open(tmp, 'wb') as o:
        o.write(struct.pack('<10I', 0x28, dh_off, nd * 4, dm_off, dmeta_len, fh_off, nf * 4, fm_off, fmeta_len, data_off))
        o.write(struct.pack(f'<{nd}I', *dh) + dmeta + struct.pack(f'<{nf}I', *fh) + fmeta)
        for j, (e, _) in enumerate(files):
            o.write(bytes(data_off + data_rel[j] - o.tell()))
            s = e[1]
            if s[0] == 'mod':
                with s[1].open(s[2]) as i:
                    shutil.copyfileobj(i, o, 8 << 20)
            else:
                src.seek(s[0])
                left = s[1]
                while left:
                    chunk = src.read(min(8 << 20, left))
                    if not chunk:
                        raise ModError('The game\'s RomFS ended early.')
                    o.write(chunk)
                    left -= len(chunk)
    os.replace(tmp, out)



# ---------------------------------------------------------------- what a mod did to the code
RELINKED = 0.25  # more of the text changed than this: another program, not the game with patches in it


def changed_runs(old, new, start, end, gap=0):
    """[first, last + 4) offsets of the words that differ between start and end, runs at most gap bytes apart joined. old counts as zeros past its end."""
    runs = []
    for at in range(start & ~0xFFF, end, 0x1000):
        a, b = old[at:at + 0x1000].ljust(0x1000, b'\0'), new[at:at + 0x1000].ljust(0x1000, b'\0')
        if a == b:
            continue
        for o in range(max(start - at, 0) & ~3, min(0x1000, end - at), 4):
            if a[o:o + 4] != b[o:o + 4]:
                if runs and at + o - runs[-1][1] <= gap:
                    runs[-1][1] = at + o + 4
                else:
                    runs.append([at + o, at + o + 4])
    return runs


def branch_targets(code, runs, base):
    """where the ARM branches in these words go"""
    out = set()
    for lo, hi in runs:
        for o in range(lo, min(hi, len(code) - 3), 4):
            w = struct.unpack_from('<I', code, o)[0]
            if (w >> 25) & 7 == 5:
                d = (w & 0xFFFFFF) << 2
                out.add(base + o + 8 + (d - 0x4000000 if d & 0x2000000 else d) + ((w >> 23) & 2 if w >> 28 == 15 else 0))
    return out


def code_changes(old, before, new, info):
    """What the recompiler must know of a patched program (info.json's mod_code, read by recomp/image.py), or None for one built anew:
      changed  the words of the game's own code that differ: their functions can call a mod's code with values in any register
      added    the mod's own code outside .text: in memory its header asks for, or in a gap of the game's data that its patches branch to"""
    text, ro, data = (info[k] for k in ('text', 'rodata', 'data'))
    base = text['addr']
    if any(info[k]['addr'] != before[k]['addr'] for k in ('text', 'rodata', 'data')):
        return None
    changed = changed_runs(old, new, 0, text['size'])
    if sum(hi - lo for lo, hi in changed) > text['size'] * RELINKED:
        return None
    was_end = before['data']['addr'] - base + before['data']['size']
    end = min(data['addr'] - base + data['size'], len(new))
    added = []
    fresh = changed_runs(old, new, was_end, end)
    if fresh:
        added.append([fresh[0][0], fresh[-1][1]])
    holes = changed_runs(old, new, ro['addr'] - base, min(was_end, end), 64)
    targets = branch_targets(new, changed + added, base)
    while True:
        hit = [h for h in holes if any(h[0] <= t - base < h[1] for t in targets)]
        if not hit:
            break
        holes = [h for h in holes if h not in hit]
        added += hit
        targets = branch_targets(new, hit, base)
    up = lambda runs: [[base + lo, base + hi] for lo, hi in sorted(runs)]
    return dict(changed=up(changed), added=up(added))


def fit_header(ex, code, old):
    """The header with .text and .rodata long enough for what a patch wrote in the rest of their last page: on a 3DS the whole page is there."""
    ex = bytearray(ex)
    base = struct.unpack_from('<I', ex, 0x10)[0]
    for at in (0x10, 0x20):
        addr, pages, size = struct.unpack_from('<III', ex, at)
        runs = changed_runs(old, code, (addr - base + size + 3) & ~3, addr - base + pages * 0x1000)
        if runs:
            struct.pack_into('<I', ex, at + 8, runs[-1][1] - (addr - base))
    return bytes(ex)


def unpatched_entries(text, changes):
    """a functions.txt without the entries in words a mod changed"""
    keep = []
    for line in text.splitlines():
        try:
            a = int(line.split('#')[0], 16) & ~1
        except ValueError:
            continue
        if not any(lo <= a < hi for lo, hi in changes['changed']):
            keep.append(line.strip() + '\n')
    return ''.join(keep)


# ---------------------------------------------------------------- putting mods into a game's folder
def apply(mods, game_dir, log=print):
    """Every mod over the game's unpacked files, in order. A file an update has goes into the update's RomFS, which the game reads first."""
    code_path = os.path.join(game_dir, 'code.bin')
    ex_path = os.path.join(game_dir, 'exheader.bin')
    replaced = {}
    coded = [m for m in mods if m.codes or m.exheader]
    if coded:
        old_code, before = open(code_path, 'rb').read(), dumps.program_info(open(ex_path, 'rb').read())
    for mod in mods:
        if mod.plugin:
            log(f'Warning: {os.path.basename(mod.path)} also has a Luma plugin (.3gx), which can\'t be built in: only its other files are used.')
        if mod.exheader:
            ex = bytearray(open(ex_path, 'rb').read())
            new = mod.read(mod.exheader)
            if len(new) not in (0x400, 0x800):
                raise ModError(f'{os.path.basename(mod.path)}: exheader.bin should be 1 or 2 KB, not {len(new)} bytes.')
            # a header made from another edition's (OoT3D's free camera for Europe has North America's): only its memory layout, as the
            # game keeps its own title id, saves and rights
            same = len(new) > 0x208 and new[0x200:0x208] == ex[0x200:0x208]
            new = new if same else new[:0x1C0]
            ex[:len(new)] = new
            open(ex_path, 'wb').write(ex)
        for member in mod.codes:
            kind = member.rsplit('/', 1)[-1].lower()
            if kind == 'code.bin':
                size = mod.size(member)
                if size > dumps.CODE_ROOM:
                    raise ModError('code.bin exceeds the guest code region.')
                with mod.open(member) as f:
                    code = f.read(size + 1)
                if len(code) != size:
                    raise ModError('code.bin changed while the mod was being read.')
            else:
                code = open(code_path, 'rb').read()
                patch = mod.read(member)
                code = apply_ips(code, patch) if kind == 'code.ips' else apply_bps(code, patch)
            open(code_path, 'wb').write(code)
            log(f'mod {os.path.basename(mod.path)}: {kind} applied')
    if coded:
        code = open(code_path, 'rb').read()
        ex = fit_header(open(ex_path, 'rb').read(), code, old_code)
        open(ex_path, 'wb').write(ex)
        info = dumps.program_info(ex)
        need = (info['text']['pages'] + info['rodata']['pages']) * 0x1000 + info['data']['size']
        if need > dumps.CODE_ROOM:
            raise ModError('The mod\'s exheader.bin asks for more memory than there is for code.')
        if len(code) < need:
            # a mod's own header asks for memory its patch doesn't fill (OoT3D Randomizer): zeros there, as on a 3DS
            if not any(m.exheader for m in coded):
                raise ModError('The modded code is shorter than the game\'s header says: the mod\'s exheader.bin is missing, or it\'s for another version.')
            code = code.ljust(need, b'\0')
            open(code_path, 'wb').write(code)
        changes = code_changes(old_code, before, code, info)
        if changes:
            info['mod_code'] = changes
            log('mod code: %d changed places, %d KB of its own' % (len(changes['changed']), sum(hi - lo for lo, hi in changes['added']) + 1023 >> 10))
        json.dump(info, open(os.path.join(game_dir, 'info.json'), 'w'), indent=1)
    if not any(m.romfs or m.loose for m in mods):
        return 0
    images = [p for p in (os.path.join(game_dir, 'update_romfs.bin'), os.path.join(game_dir, 'romfs.bin')) if os.path.exists(p)]
    if not images:
        raise ModError('This game has no RomFS for the mod\'s files to go in.')
    trees = []
    for p in images:
        with open(p, 'rb') as f:
            trees.append(read_romfs(f))
    own = sorted({n for tree in trees for n in file_names(tree)}) if any(m.loose for m in mods) else []
    for mod in mods:
        if mod.loose:
            mod.place(own)
            log(f'mod {mod.name}: {len(mod.romfs)} loose files put where the game has them' + (f', {len(mod.lost)} left out ({mod.lost[0]})' if mod.lost else ''))
        for name, member in mod.romfs.items():
            replaced[name.lower()] = (name, mod, member)
    touched = set()
    for key, (name, mod, member) in replaced.items():
        for i, tree in enumerate(trees):
            e = find_file(tree, name)
            if e:
                e[1] = ('mod', mod, member)
                touched.add(i)
                break
        else:  # a new file: the base RomFS gets it
            add_file(trees[-1], name, ('mod', mod, member))
            touched.add(len(trees) - 1)
    for i in touched:
        with open(images[i], 'rb') as src:
            write_romfs(trees[i], src, images[i] + '.new')
        os.replace(images[i] + '.new', images[i])
    log(f'mods: {len(replaced)} RomFS files')
    return len(replaced)
