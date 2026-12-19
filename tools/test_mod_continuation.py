"""Mixed-mode dispatch for a mod hook that jumps back into a game epilogue."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third_party/3dsrecomp/tools'))
from recomp import gen, image


def compile_hook(load, slot, target=0x100004, prologue=False):
    # push {r10,lr}, followed by a separately discovered pop {r10,pc}
    text = struct.pack('<III', 0xe92d4400, 0xe92d4400 if prologue else 0xe8bd8400, 0xe8bd8400)
    data = bytearray(16)
    struct.pack_into('<I', data, 0, load)
    struct.pack_into('<I', data, slot, target)
    img = image.Image.__new__(image.Image)
    img.text = image.Segment('text', 0x100000, text, len(text), False)
    img.texts = [img.text]
    img.segments = [img.text, image.Segment('data', 0x102000, data, len(data), True)]
    img.mod_added = [(0x102000, 0x102010)]
    img.cro_switches = {}
    img.cro_imt_entries = set()
    img.cro_finally_returns = set()
    img.volatile = set()
    img.index()
    an = gen.Analyzer(img, abi=True, mixed_abi=True)
    an.funcs = {0x100004: True, 0x102000: True}
    em = gen.Emitter(an, '')
    em.abi = True
    em.protect_mod(an.funcs)
    return em


class ModContinuation(unittest.TestCase):
    def test_literal_return_preserves_epilogue(self):
        for load, slot in [(0xe51ff000, 8), (0xe51ff004, 4), (0xe59ff004, 12)]:
            with self.subTest(load=hex(load)):
                em = compile_hook(load, slot)
                self.assertTrue(em.is_safe(0x100004))
                self.assertEqual(em.an.decode(0x102000, False).kind, gen.JMP)

    def test_regular_callee_and_non_literal_load(self):
        self.assertFalse(compile_hook(0xe51ff000, 8, prologue=True).is_safe(0x100004))
        self.assertFalse(compile_hook(0xe591f000, 8).is_safe(0x100004))
        self.assertFalse(compile_hook(0xe51ff000, 8, target=0x100005).is_safe(0x100004))


if __name__ == '__main__':
    unittest.main()
