"""Unit tests for the persistent generated-C cache (gencache) in build3ds.py."""
import importlib.util
import os
import shutil
import tempfile
import types
import unittest
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('b3_gencache', os.path.join(HERE, 'build3ds.py'))
b3 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(b3)


class GenCacheTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix='gencache_test_'))
        self.prev_env = {k: os.environ.get(k) for k in ('THREEDII_GENCACHE', 'THREEDII_NO_GENCACHE')}
        os.environ['THREEDII_GENCACHE'] = str(self.tmp / 'gencache')
        os.environ.pop('THREEDII_NO_GENCACHE', None)

    def tearDown(self):
        for k, v in self.prev_env.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _make_game(self, subdir, code_bytes=b'CODE_V1', funcs='0x00100000\n'):
        gdir = self.tmp / subdir
        gdir.mkdir(parents=True, exist_ok=True)
        (gdir / 'info.json').write_text('{"name":"test"}', encoding='utf-8')
        (gdir / 'code.bin').write_bytes(code_bytes)
        (gdir / 'functions.txt').write_text(funcs, encoding='utf-8')
        gen_dir = gdir / 'gen_out'
        return types.SimpleNamespace(
            name='testgame',
            dir=str(gdir),
            gen_dir=str(gen_dir),
            mode='abi',
            safe_ranges=[],
        )

    def test_store_fetch_across_fresh_extract_dirs_and_invalidation(self):
        g1 = self._make_game('extract_1')
        g2 = self._make_game('extract_2')  # different folder, identical inputs

        orig_fn_list = b3.functions_list
        orig_do_gen = b3.do_gen
        calls = []

        def fake_functions_list(g):
            return os.path.join(g.dir, 'functions.txt')

        def fake_do_gen(g, args, gen_dir=None, abi=None):
            calls.append(g.dir)
            out = Path(gen_dir or g.gen_dir)
            out.mkdir(parents=True, exist_ok=True)
            (out / 'table.c').write_text(f'// generated {len(calls)}\n', encoding='utf-8')
            (out / 'chunk_0.c').write_bytes(b'int f(void){return 42;}\n')

        try:
            b3.functions_list = fake_functions_list
            b3.do_gen = fake_do_gen
            args = types.SimpleNamespace(force=False)

            # 1. Cold build -> miss -> runs do_gen and stores
            b3.gen_or_fetch(g1, args)
            self.assertEqual(len(calls), 1)
            self.assertTrue((Path(g1.gen_dir) / 'table.c').is_file())

            # 2. Fresh extraction folder with same inputs -> cache hit (no do_gen!)
            b3.gen_or_fetch(g2, args)
            self.assertEqual(len(calls), 1)
            self.assertEqual((Path(g2.gen_dir) / 'table.c').read_text(encoding='utf-8'), '// generated 1\n')

            # 3. Changing code.bin invalidates cache -> runs do_gen again
            (Path(g2.dir) / 'code.bin').write_bytes(b'CODE_V2')
            b3.gen_or_fetch(g2, args)
            self.assertEqual(len(calls), 2)
            self.assertEqual((Path(g2.gen_dir) / 'table.c').read_text(encoding='utf-8'), '// generated 2\n')

            # 4. THREEDII_NO_GENCACHE=1 bypasses cache
            os.environ['THREEDII_NO_GENCACHE'] = '1'
            b3.gen_or_fetch(g2, args)
            self.assertEqual(len(calls), 3)
        finally:
            b3.functions_list = orig_fn_list
            b3.do_gen = orig_do_gen


if __name__ == '__main__':
    unittest.main()
