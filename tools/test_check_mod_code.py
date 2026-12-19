"""check_mod_code.py on a made-up game and mods: a hook into code of the mod's own passes, and each way a mod can stop a game is found."""
import contextlib
import io
import json
import struct
import tempfile
import unittest
from pathlib import Path

import check_mod_code

BASE, RODATA, DATA = 0x100000, 0x101000, 0x102000
MOD = DATA + 0x100  # past the game's own data: the mod's header asks for more
TITLE = 0x00040000000FFF00


def header(data_size):
    ex = bytearray(0x800)
    for at, addr in ((0x10, BASE), (0x20, RODATA), (0x30, DATA)):
        struct.pack_into('<III', ex, at, addr, 1, 0x1000 if at != 0x30 else data_size)
    struct.pack_into('<Q', ex, 0x200, TITLE)
    return bytes(ex)


def branch(at, to):
    return 0xEA000000 | (to - at - 8 >> 2) & 0xFFFFFF


def run(words):
    """the checker's exit code and report for a mod whose own code is words, entered from the game's second instruction"""
    with tempfile.TemporaryDirectory() as d:
        game, mod = Path(d, 'game'), Path(d, 'mod', '%016X' % TITLE)
        game.mkdir()
        mod.mkdir(parents=True)
        # push {r4, lr}; nop; pop {r4, pc}
        code = struct.pack('<3I', 0xE92D4010, 0xE320F000, 0xE8BD8010).ljust(0x2000, b'\0') + bytes(0x80)
        (game / 'code.bin').write_bytes(code)
        (game / 'exheader.bin').write_bytes(header(0x80))
        (game / 'info.json').write_text(json.dumps(check_mod_code.dumps.program_info(header(0x80))))
        ips = b'PATCH'
        for at, ws in ((4, [branch(BASE + 4, MOD)]), (MOD - BASE, words)):
            body = struct.pack('<%dI' % len(ws), *ws)
            ips += at.to_bytes(3, 'big') + len(body).to_bytes(2, 'big') + body
        (mod / 'code.ips').write_bytes(ips + b'EOF')
        (mod / 'exheader.bin').write_bytes(header(0x200))
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = check_mod_code.check(mod.parent, str(game))
        return rc, out.getvalue()


BACK = branch(MOD + 4, BASE + 8)


class Check(unittest.TestCase):
    def test_hook_and_return(self):
        rc, out = run([0xE3A00001, BACK])  # mov r0, #1
        self.assertEqual(rc, 0, out)
        self.assertIn('0 problems', out)

    def test_return_through_pointer(self):
        rc, out = run([0xE51FF004, BASE + 8])  # ldr pc, [pc, #-4]
        self.assertEqual(rc, 0, out)
        rc, out = run([0xE51FF004, 0x00900000])
        self.assertEqual(rc, 1, out)
        self.assertIn('%08x jump' % MOD, out)

    def test_branch_out_of_the_code(self):
        rc, out = run([0xE3A00001, branch(MOD + 4, 0x00900000)])
        self.assertEqual(rc, 1, out)
        self.assertIn('%08x branch' % (MOD + 4), out)

    def test_switch_without_a_known_table(self):
        rc, out = run([0xE5902000, 0xE08FF102, BACK, BACK])  # ldr r2, [r0]; add pc, pc, r2, lsl #2
        self.assertEqual(rc, 1, out)
        self.assertIn('%08x jump' % (MOD + 4), out)


if __name__ == '__main__':
    unittest.main()
