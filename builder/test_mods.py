#!/usr/bin/env python3
"""Mods with code of their own, as they come for Luma3DS and Azahar, on a made-up program: python builder/test_mods.py"""
import json
import os
import struct
import sys
import tempfile
import zipfile
import zlib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'builder'), str(ROOT / 'tools/win'), str(ROOT / 'third_party/3dsrecomp')]
import dumps  # noqa: E402
import mods  # noqa: E402
from tools.recomp import gen, image  # noqa: E402

TID = 0x0004000000123400
BASE, RO, DATA = 0x100000, 0x101000, 0x102000
NEW = 0x105000  # past the game's data and bss


def header(text=0x800, data=0x100, bss=0x1000, data_pages=1):
    ex = bytearray(0x800)
    struct.pack_into('<III', ex, 0x10, BASE, 1, text)
    struct.pack_into('<III', ex, 0x20, RO, 1, 0x100)
    struct.pack_into('<III', ex, 0x30, DATA, data_pages, data)
    struct.pack_into('<I', ex, 0x3C, bss)
    return bytes(ex)


def ips(*records):
    return b'PATCH' + b''.join(o.to_bytes(3, 'big') + len(d).to_bytes(2, 'big') + d for o, d in records) + b'EOF'


def words(*w):
    return struct.pack('<%dI' % len(w), *w)


def bl(at, to):
    return 0xEB000000 | (to - at - 8 >> 2) & 0xFFFFFF


class TestMods(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.game = self.root / 'game'
        self.game.mkdir()
        code = bytearray(0x2100)
        code[0:0x14] = words(0xE92D4010, 0xE3A04031, 0xE1A00004, 0xE2800001, 0xE8BD8010)  # push {r4, lr}; r4 = 49; r0 = r4; r0 += 1; pop {r4, pc}
        code[0x100:0x108] = words(0xE3A00007, 0xE12FFF1E)
        self.old = bytes(code)
        (self.game / 'code.bin').write_bytes(code)
        (self.game / 'exheader.bin').write_bytes(header())
        self.log = []

    def mod(self, files, name='mod', folder='luma/titles/0004000000123400'):
        path = self.root / name
        for f, data in files.items():
            (path / folder / f).parent.mkdir(parents=True, exist_ok=True)
            (path / folder / f).write_bytes(data)
        return mods.Mod(str(path), TID)

    def apply(self, *made):
        mods.apply(made, str(self.game), self.log.append)
        return json.loads((self.game / 'info.json').read_text())

    def test_own_memory_and_code(self):
        """OoT3D's randomizer and free camera: a header with more data, a patch that fills part of it, and calls there from the game's code"""
        hook = words(0xE92D5FFF, 0xE1A00004, 0xE8BD5FFF, 0xE12FFF1E)  # reads its caller's r4
        info = self.apply(self.mod({'code.ips': ips((8, words(bl(BASE + 8, NEW))), (NEW - BASE, hook)),
                                    'exheader.bin': header(data=0x4000, bss=0, data_pages=4)}))
        code = (self.game / 'code.bin').read_bytes()
        self.assertEqual((len(code), code[NEW - BASE:NEW - BASE + 16]), (0x6000, hook))
        self.assertFalse(any(code[NEW - BASE + 16:]))
        self.assertEqual(info['mod_code'], {'changed': [[BASE + 8, BASE + 12]], 'added': [[NEW, NEW + 16]]})
        an = gen.Analyzer(image.Image(str(self.game)), log=lambda *a: None)
        keys = an.discover()
        self.assertIn(NEW, keys)
        em = gen.Emitter(an, str(self.root / 'gen'))
        em.abi = True
        em.run(keys)
        self.assertEqual(em.mod_functions, {BASE, NEW})
        self.assertTrue(em.is_safe(BASE) and em.is_safe(NEW) and not em.is_safe(BASE + 0x100))
        self.assertFalse(em.undefined)

    def test_rest_of_a_split_function(self):
        """OoT3D's camera: the function a hook is in goes on in a piece with an entry of its own, which takes its frame down and returns for it"""
        code = bytearray(self.old)
        code[0:0x10] = words(0xE92D4010, 0xE24DD008, 0xE1A00004, 0xEA00007B)  # push {r4, lr}; sp -= 8; r0 = r4; b 0x100200
        code[0x200:0x208] = words(0xE28DD008, 0xE8BD8010)  # sp += 8; pop {r4, pc}
        (self.game / 'code.bin').write_bytes(code)
        self.apply(self.mod({'code.ips': ips((8, words(0xE1A00001)))}))
        an = gen.Analyzer(image.Image(str(self.game)), log=lambda *a: None)
        an.extra = {BASE + 0x200}
        em = gen.Emitter(an, str(self.root / 'gen'))
        em.abi = True
        em.run(an.discover())
        self.assertEqual(em.mod_functions, {BASE, BASE + 0x200})

    def test_gap_in_data_and_end_of_text(self):
        """a small patch puts its code where the game has room: the rest of .text's last page, or unused data"""
        info = self.apply(self.mod({'code.ips': ips((8, words(bl(BASE + 8, BASE + 0x900), bl(BASE + 12, RO + 0x40))), (0x900, words(0xE12FFF1E)),
                                                    (RO - BASE + 0x40, words(0xE12FFF1E)), (RO - BASE + 0xC0, words(5)))}))
        self.assertEqual(info['text']['size'], 0x904)
        self.assertEqual(info['mod_code']['added'], [[RO + 0x40, RO + 0x44]])  # the changed number at 0xC0 is data
        self.assertEqual(dumps.program_info((self.game / 'exheader.bin').read_bytes())['text']['size'], 0x904)

    def test_other_editions_header(self):
        own, other = bytearray(header()), bytearray(header(data=0x4000, bss=0, data_pages=4))
        own[0x200:0x208], other[0x200:0x208] = struct.pack('<Q', TID), struct.pack('<Q', TID - 0x100)
        (self.game / 'exheader.bin').write_bytes(own)
        info = self.apply(self.mod({'exheader.bin': bytes(other)}))
        self.assertEqual((info['program_id'], info['data']['size']), ('%016X' % TID, 0x4000))

    def test_missing_header(self):
        with self.assertRaisesRegex(mods.ModError, 'exheader.bin is missing'):
            self.apply(self.mod({'code.bin': self.old[:0x1000]}))

    def test_another_program(self):
        """a whole new code.bin isn't the game with patches in it"""
        self.assertNotIn('mod_code', self.apply(self.mod({'code.bin': bytes(b ^ 0x55 for b in self.old)})))

    def test_whole_code_then_patch(self):
        new = bytearray(self.old)
        new[4:8] = words(0xE3A04032)
        info = self.apply(self.mod({'code.ips': ips((12, words(0xE2800002))), 'code.bin': bytes(new)}))
        self.assertEqual((self.game / 'code.bin').read_bytes()[4:16], words(0xE3A04032, 0xE1A00004, 0xE2800002))
        self.assertEqual(info['mod_code']['changed'], [[BASE + 4, BASE + 8], [BASE + 12, BASE + 16]])

    def test_azahar_layout(self):
        for name, folder in (('a', 'load/mods/0004000000123400/exefs'), ('b', 'My mod/exefs'), ('c', 'exefs')):
            m = self.mod({'code.ips': ips((12, words(0xE2800002)))}, name, folder)
            self.assertEqual(len(m.codes), 1, name)
            self.assertTrue(m.changes_code())
        both = self.mod({'exefs/code.ips': ips((12, words(0xE2800002))), 'romfs/a.bin': b'a'}, 'd', 'My mod')
        self.assertEqual((len(both.codes), list(both.romfs)), (1, ['a.bin']))

    def test_plugin_beside_files(self):
        path = self.root / 'plugin.zip'
        with zipfile.ZipFile(path, 'w') as z:
            z.writestr('luma/plugins/0004000000123400/a.3gx', b'')
            z.writestr('luma/plugins/0004000000123400/readme.txt', b'Plugin notes')
            z.writestr('luma/titles/0004000000123400/code.ips', ips((12, words(0xE2800002))))
        m = mods.Mod(str(path), TID)
        self.addCleanup(m.close)
        self.apply(m)
        self.assertTrue(any('plugin' in line for line in self.log))

    def test_learned_entries(self):
        self.assertEqual(mods.unpatched_entries('0x00100000\n0x00100008 # x\n0x00100101\n', {'changed': [[BASE + 8, BASE + 12]]}), '0x00100000\n0x00100101\n')

    def files(self, *names):
        path = self.root / 'loose'
        for n in names:
            (path / n).parent.mkdir(parents=True, exist_ok=True)
            (path / n).write_bytes(n.encode())
        return mods.Mod(str(path), TID)

    GAME = ['ObjectData/Mario.szs', 'ObjectData/Luigi.szs', 'model/headwear/hat1.bin', 'a/same.bin', 'b/same.bin']

    def test_loose_files(self):
        """mods that are just the game's files: with a folder round them, part of their path, only their name, or a new one beside them"""
        m = self.files('My mod/readme.txt', 'My mod/ObjectData/mario.szs', 'My mod/ObjectData/New.szs', 'My mod/hats/hat1.bin', 'My mod/x/same.bin')
        self.assertFalse(m.romfs)
        m.place(self.GAME)
        self.assertEqual(m.romfs, {'ObjectData/Mario.szs': 'My mod/ObjectData/mario.szs', 'model/headwear/hat1.bin': 'My mod/hats/hat1.bin',
                                   'ObjectData/New.szs': 'My mod/ObjectData/New.szs'})
        self.assertEqual(m.lost, ['My mod/x/same.bin'])

    def test_loose_files_of_another_game(self):
        with self.assertRaisesRegex(mods.ModError, 'another game'):
            self.files('other/thing.szs').place(self.GAME)

    def test_loose_versions(self):
        with self.assertRaisesRegex(mods.ModError, 'several versions'):
            self.files('Red/ObjectData/Mario.szs', 'Blue/ObjectData/Mario.szs').place(self.GAME)

    def test_code_for_several_regions(self):
        with self.assertRaisesRegex(mods.ModError, 'several versions'):
            self.files('EU/code.bin', 'NA/code.bin')

    def version_mod(self, *names, version):
        path = Path(tempfile.mkdtemp(dir=self.root))
        for n in names:
            (path / n).parent.mkdir(parents=True, exist_ok=True)
            (path / n).write_bytes(n.encode())
        return mods.Mod(str(path), TID, version)

    def test_a_folder_for_each_version(self):
        """a mod made for each version of the game (v1.0, v1.2): the folder for the code the build uses, the update's"""
        t = 'luma/titles/0004000000123400/code.ips'
        v12 = 1 << 10 | 2 << 4
        m = self.version_mod('v1.0/' + t, 'v1.2/' + t, version=v12)
        self.assertEqual(m.code, 'v1.2/' + t)
        self.assertEqual(self.version_mod('ver 1.0.0/code.ips', 'Version 1.2/code.ips', version=0).code, 'ver 1.0.0/code.ips')
        with self.assertRaisesRegex(mods.ModError, r'none for 1\.1\.0'):
            self.version_mod('v1.0/' + t, 'v1.2/' + t, version=1 << 10 | 1 << 4)
        with self.assertRaisesRegex(mods.ModError, 'several versions'):  # a cartridge's version isn't known
            self.version_mod('v1.0/' + t, 'v1.2/' + t, version=None)

    def test_one_folder_for_another_version(self):
        m = self.version_mod('Widescreen/v1.1/luma/titles/0004000000123400/code.ips', version=1 << 10 | 2 << 4)
        self.assertEqual(m.code, 'Widescreen/v1.1/luma/titles/0004000000123400/code.ips')
        self.assertIn('version 1.1.0', m.version_note)
        self.assertIn('1.2.0', m.version_note)
        bare = self.version_mod('Widescreen/v1.1/exefs/code.ips', version=1 << 10 | 2 << 4)
        self.assertEqual(bare.code, 'Widescreen/v1.1/exefs/code.ips')
        self.assertIn('version 1.1.0', bare.version_note)
        self.assertIn('1.2.0', bare.version_note)
        # a mod's own version in its name ("Weapons HD 1.4.2") is no game version
        self.assertEqual(self.version_mod('Weapons HD 1.4.2/luma/titles/0004000000123400/romfs/a.bin', version=0).version_note, '')

    def test_half_title_ids(self):
        self.assertEqual(list(self.files('OnionFS/00123400/romfs/a.bin', 'OnionFS/00999900/romfs/a.bin').romfs), ['a.bin'])
        with self.assertRaisesRegex(mods.ModError, 'another region'):
            import shutil
            shutil.rmtree(self.root / 'loose')
            self.files('OnionFS/00999900/romfs/a.bin')

    def test_what_it_is_instead(self):
        for name, said in (('load/textures/0004000000123400/tex1_64x64_0123456789ABCDEF_3.ktx', 'texture pack'), ('a.plg', 'plugin'), ('Sonic.chpack', 'CTGP-7'),
                           ('x/saltysd/smash/model/a.bch', 'SaltySD'), ('whole.cia', 'whole game'), ('readme.txt', 'No mod files')):
            with self.subTest(name), tempfile.TemporaryDirectory() as d, self.assertRaisesRegex(mods.ModError, said):
                (Path(d) / name).parent.mkdir(parents=True, exist_ok=True)
                (Path(d) / name).write_bytes(b'x')
                mods.Mod(d, TID)

    def test_texture_pack(self):
        import io
        import texpack
        from PIL import Image

        def png(size, colour, top=None):
            im = Image.new('RGBA', size, colour)
            if top:
                im.paste(top, (0, 0, size[0], size[1] // 2))
            b = io.BytesIO()
            im.save(b, 'PNG')
            return b.getvalue()
        at = self.root / 'pack'
        for name, data in (('load/textures/0004000000999900/tex1_16x8_00000000000000FF_13_mip0.png', png((30, 16), (9, 8, 7, 0), (1, 2, 3, 4))),
                           ('load/textures/0004000000999900/tex1_16x8_00000000000000FF_13_mip1.png', b'x'),
                           ('load/textures/0004000000999900/tex1_128x64_FFFFFFFFFFFFFFFE_12.png', png((4096, 64), (255, 0, 0, 255))),
                           ('load/textures/0004000000999900/preview.png', b'x'), ('load/textures/0004000000999900/tex1_64x64_1_3.png', b'broken'),
                           ('load/mods/0004000000123400/romfs/a.bin', b'a'), ('readme.txt', b'x')):
            (at / name).parent.mkdir(parents=True, exist_ok=True)
            (at / name).write_bytes(data)
        m = mods.Mod(str(at), TID)
        self.assertEqual((list(m.romfs), m.loose, m.pictures), (['a.bin'], [], 3))
        out = str(self.root / 'tex_pack.bin')
        self.assertEqual(texpack.write([m], out, self.log.append), 2)  # the broken one is left out, and said to be
        self.assertIn('1 of the texture pack', self.log[0])
        b = open(out, 'rb').read()
        self.assertEqual(struct.unpack_from('>4sI', b), (b'TXP1', 2))
        one, two = (struct.unpack_from('>Q4H4B3I', b, 16 + 32 * i) for i in (0, 1))
        self.assertEqual((one[:8], two[:8]), ((0xFF, 16, 8, 32, 16, 13, 0, 3), ((1 << 64) - 2, 128, 64, 512, 64, 12, 1, 5)))
        self.assertEqual(two[9] + two[10], len(b))
        self.assertEqual(b[one[9]:one[9] + 4], bytes((9, 8, 7, 0)))  # the bottom row first, its colour kept under an alpha of 0
        (at / 'other').mkdir()
        for i in range(8):
            for folder, n in ((at, 1), (at / 'other', 2)):
                (folder / f'tex1_8x8_{i + 16:016X}_0.png').write_bytes(bytes(n))
        with self.assertRaisesRegex(mods.ModError, 'several versions'):
            mods.Mod(str(at), TID)

    def test_loose_files_in_a_romfs(self):
        tree = mods.Dir('')
        mods.add_file(tree, 'ObjectData/Mario.szs', (0, 4))
        (self.root / 'four').write_bytes(b'game')
        with open(self.root / 'four', 'rb') as src:
            mods.write_romfs(tree, src, str(self.game / 'romfs.bin'))
        self.apply_files(self.files('Mario.szs'))
        with open(self.game / 'romfs.bin', 'rb') as f:
            at, size = mods.find_file(mods.read_romfs(f), 'ObjectData/Mario.szs')[1]
            f.seek(at)
            self.assertEqual(f.read(size), b'Mario.szs')

    def apply_files(self, mod):
        self.assertEqual(mods.apply([mod], str(self.game), self.log.append), 1)

    def test_whole_game_patch(self):
        """an .xdelta: text from the game, text of its own, a run, and a copy that overlaps what it writes"""
        (self.root / 'game.3ds').write_bytes(b'the old game, all of it')
        (self.root / 'other.3ds').write_bytes(b'THE OLD GAME, ALL OF IT')
        want = b'the new game' + b'!' * 5 + b'abababab'
        # copy 4 from 0; add 'new'; copy 5 from 7; run 5; add 'ab'; copy 6 from 23 + 19
        inst, data, addr = bytes([20, 4, 21, 0, 5, 3, 22]), b'new' + b'!' + b'ab', bytes([0, 7, 23 + 17])
        body = bytes([len(want), 0, len(data), len(inst), len(addr)]) + zlib.adler32(want).to_bytes(4, 'big') + data + inst + addr
        patch = bytes.fromhex('d6c3c40000') + bytes([5, 23, 0, len(body)]) + body
        (self.root / 'hack.xdelta').write_bytes(patch)
        m = mods.Mod(str(self.root / 'hack.xdelta'), TID)
        self.assertTrue(m.changes_code())
        out = self.root / 'out.3ds'
        mods.patch_game(m, [str(self.root / 'other.3ds'), str(self.root / 'game.3ds')], str(out), self.log.append)
        self.assertEqual(out.read_bytes(), want)
        with self.assertRaisesRegex(mods.ModError, 'another dump'):
            mods.patch_game(m, [str(self.root / 'other.3ds')], str(out), self.log.append)


if __name__ == '__main__':
    unittest.main()
