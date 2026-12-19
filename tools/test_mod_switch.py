"""Discovery of compressed ARM switches inside writable mod payloads."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third_party/3dsrecomp/tools'))
from recomp import gen, image


def cases(end=128, volatile=False, half=None):
    start = 0x100000
    data = bytearray(128)
    # ldr r2, literal; cmp r11,#3; bhi default; ldrb r2,[r2,r11]; add pc,pc,r2,lsl #2
    struct.pack_into('<5I', data, 0, 0xe59f2058, 0xe35b0003, 0x8a000010, 0xe7d2200b, 0xe08ff102)
    struct.pack_into('<I', data, 96, start + 111)
    data[111:115] = bytes([0, 4, 7, 10])
    if half:
        # Literal precedes the jump. Both index scaling forms occur in GCC.
        struct.pack_into('<I', data, 0, start + 112)
        struct.pack_into('<6I', data, 16, 0xe51f2018, 0xe35b0003, 0x8a000010,
                         *half, 0xe08ff102)
        struct.pack_into('<4h', data, 112, 0, 4, 7, -2)
    img = image.Image.__new__(image.Image)
    img.segments = img.texts = [image.Segment('data', start, bytes(data), len(data), True)]
    img.cro_switches = {}
    img.cro_finally_returns = set()
    img.volatile = {start + 96} if volatile else set()
    img.index()
    img.mod_added = [(start, start + end)]
    return gen.Analyzer(img).byte_table(start + (36 if half else 16), 2)


class Switch(unittest.TestCase):
    def test_signed_halfwords(self):
        for add in (0xe082200b, 0xe08bb00b):
            self.assertEqual(cases(half=(add, 0xe19220fb)), [0x10002c, 0x10003c, 0x100048, 0x100024])
        self.assertIsNone(cases(half=(0xe082200a, 0xe19220fb)))
        self.assertIsNone(cases(half=(0xe082200b, 0xe19220bb)))

    def test_injected(self):
        self.assertEqual(cases(), [0x100018, 0x100028, 0x100034, 0x100040])

    def test_bounds_and_volatile(self):
        for end in (0, 98, 114):
            self.assertIsNone(cases(end))
        self.assertIsNone(cases(volatile=True))


if __name__ == '__main__':
    unittest.main()
