"""Check stale-only, largest-first scheduling through the build's compile entry point."""
import contextlib
import io
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import build3ds as builder


class CompileScheduling(unittest.TestCase):
    def test_stale_sources_run_largest_first(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            flags = ['compiler', '-O2']
            items = []
            for name, size in [('tiny', 3), ('fresh', 90), ('large', 60), ('tied', 3), ('missing', 0)]:
                src = root / (name + '.c')
                obj = root / (name + '.o')
                if size:
                    src.write_bytes(b'x' * size)
                    os.utime(src, (100, 100))
                if name == 'fresh':
                    obj.write_bytes(b'\x7fELF' + bytes(80))
                    os.utime(obj, (200, 200))
                    obj.with_suffix('.o.cmd').write_text(' '.join(flags))
                items.append((name, str(src), str(obj), flags))

            calls = []

            def compile_source(src, obj, argv, timeout, fallback, hits, force):
                calls.append(Path(src).stem)
                return subprocess.CompletedProcess(argv, int(not Path(src).exists()), 'compiler diagnostic')

            output = io.StringIO()
            with (patch.object(builder, 'cached_compile', side_effect=compile_source),
                  patch.object(builder.objcache, 'trim', side_effect=AssertionError('failed compile trimmed cache')),
                  contextlib.redirect_stdout(output),
                  self.assertRaisesRegex(SystemExit, 'compile errors above')):
                builder.compile_all(items, 1, 'test code')

            self.assertEqual(calls, ['large', 'tiny', 'tied', 'missing'])
            self.assertEqual([item[0] for item in items], ['tiny', 'fresh', 'large', 'tied', 'missing'])
            self.assertIn('1 of 5 up to date', output.getvalue())
            self.assertIn('compiler diagnostic', output.getvalue())
            for name in ('large', 'tiny', 'tied'):
                self.assertEqual((root / (name + '.o.cmd')).read_text(), ' '.join(flags))
            self.assertFalse((root / 'missing.o.cmd').exists())


if __name__ == '__main__':
    unittest.main()
