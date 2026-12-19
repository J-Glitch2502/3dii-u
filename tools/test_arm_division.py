"""Computed branches in libgcc's unrolled ARM division helpers."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third_party/3dsrecomp/tools'))
from recomp import gen, image


def division(signed, corrupt=False):
    words = [0x108FF102 if signed else 0x108FF103, 0xE320F000]
    for shift in range(31, -1, -1):
        bits = shift << 7
        if signed:
            words.extend([0xE1530001 | bits, 0xE0A00000, 0x20433001 | bits])
        else:
            words.extend([0xE1500001 | bits, 0xE0A22002, 0x20400001 | bits])
    if corrupt:
        words[-1] ^= 1
    data = struct.pack('<98I', *words)
    img = image.Image.__new__(image.Image)
    img.segments = img.texts = [image.Segment('text', 0x100000, data, len(data), False)]
    img.cro_switches = {}
    img.cro_finally_returns = set()
    img.volatile = set()
    img.index()
    an = gen.Analyzer(img)
    return an.jump_table(an.decode(0x100000, False), False)


class Division(unittest.TestCase):
    def test_all_shift_counts(self):
        for signed in (True, False):
            self.assertEqual(division(signed), [0x100008 + i * 12 for i in range(32)])

    def test_partial_match_keeps_normal_fallback(self):
        self.assertEqual(division(True, corrupt=True), [0x100008])


if __name__ == '__main__':
    unittest.main()
