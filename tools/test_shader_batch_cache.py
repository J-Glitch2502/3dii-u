"""Exercise the CafeGLSL batch cache and the existing per-shader crash retry."""
import contextlib
import hashlib
import io
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent / 'win'))
import build3ds as builder

VERTEX = ['one.vert', 'two.vert', 'three.vert']
PIXEL = ['one.frag']


def block(kind, body=b''):
    return struct.pack('>8I', 0x424c4b7b, 32, 1, 0, kind, len(body), 0, 0) + body


class ShaderBatchCache(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix='3dii-shader-cache-')
        self.addCleanup(scratch.cleanup)
        root = Path(scratch.name)
        self.out = root / 'out'
        self.glsl = self.out / 'glsl'
        self.glsl.mkdir(parents=True)
        self.compiler = root / 'glslcompiler.exe'
        self.compiler.write_bytes(b'compiler')
        self.dll = root / 'libwinpthread-1.dll'
        self.dll.write_bytes(b'pthread')
        (root / 'zlib1.dll').write_bytes(b'zlib')
        self.cache = root / 'cache'
        self.calls = []
        self.crash = None
        for name in VERTEX + PIXEL:
            (self.glsl / name).write_bytes(name.encode())
        environment = patch.dict(os.environ, {'THREEDII_OBJCACHE': str(self.cache)})
        environment.start()
        self.addCleanup(environment.stop)
        fake_compiler = patch.multiple(builder, WINDOWS=True, GLSLC=str(self.compiler), run=self.compile)
        fake_compiler.start()
        self.addCleanup(fake_compiler.stop)

    def compile(self, argv, *, cwd, **kwargs):
        names = argv[2:-2:2]
        self.calls.append(names)
        if self.crash in names:
            return subprocess.CompletedProcess(argv, 1, 'synthetic compiler crash')
        data = struct.pack('>8I', 0x47667832, 32, 7, 1, 2, 0, 0, 0)
        words = struct.pack('<II', 0, 0x688 | 40 << 23 | 1 << 21)
        for flag, name in zip(argv[1:-2:2], names):
            source = (Path(cwd) / name).read_bytes()
            head, program = (3, 5) if flag == '-vs' else (6, 7)
            data += block(head, struct.pack('>I', 1) + hashlib.sha256(source).digest())
            data += block(program, words)
        Path(argv[-1]).write_bytes(data + block(1))
        return subprocess.CompletedProcess(argv, 0, '')

    def build(self, vertex=VERTEX, pixel=PIXEL, force=False):
        (self.glsl / 'list.txt').write_text(' '.join(vertex + pixel))
        index = struct.pack('>8I', 0, 0, len(pixel), len(vertex), 0, 1, 0, 0)
        keys = b''.join(struct.pack('>QII', i + 1, i, 0)
                       for stage in (pixel, vertex) for i in range(len(stage)))
        (self.out / 'shaders.idx').write_bytes(index + keys)
        self.calls.clear()
        with contextlib.redirect_stdout(io.StringIO()):
            builder.compile_shaders(self.out.as_posix(), 1, force=force)
        return (self.out / 'shaders.gsh').read_bytes(), (self.out / 'shaders.idx').read_bytes()

    def test_reuse_invalidation_and_corrupt_batch(self):
        cold = self.build()
        self.assertEqual(self.calls, [VERTEX, PIXEL])
        self.assertEqual(self.build(), cold)
        self.assertFalse(self.calls)

        key = builder.shader_batch_key(builder.shader_compiler_id(), '-vs', self.glsl, VERTEX)
        entry = self.cache / key[:2] / (key + '.gsh')
        live = entry.read_bytes()
        for malformed in (b'Gfx2', live[:-1], live + b'extra', live[:36] + bytes(4) + live[40:]):
            entry.write_bytes(malformed)
            self.assertEqual(self.build(), cold)
            self.assertEqual(self.calls, [VERTEX])
        reversed_names = VERTEX[::-1]
        self.assertNotEqual(self.build(vertex=reversed_names), cold)
        self.assertEqual(self.calls, [reversed_names])
        renamed = [*VERTEX[:-1], 'renamed.vert']
        (self.glsl / renamed[-1]).write_bytes((self.glsl / VERTEX[-1]).read_bytes())
        self.assertEqual(self.build(vertex=renamed), cold)
        self.assertEqual(self.calls, [renamed])
        (self.glsl / VERTEX[0]).write_bytes(b'changed GLSL')
        self.assertNotEqual(self.build(), cold)
        self.assertEqual(self.calls, [VERTEX])
        for dependency in (self.dll, self.compiler):
            stat = dependency.stat()
            dependency.write_bytes(dependency.read_bytes()[::-1])
            os.utime(dependency, ns=(stat.st_atime_ns, stat.st_mtime_ns))
            self.build()
            self.assertEqual(self.calls, [VERTEX, PIXEL])
        self.build(force=True)
        self.assertEqual(self.calls, [VERTEX, PIXEL])
        builder.objcache.trim(self.cache, 0)
        self.assertEqual(list(self.cache.rglob('*.gsh')), [])

    def test_failed_original_batch_retries_every_time(self):
        self.crash = VERTEX[-1]
        first = self.build()
        self.assertEqual(self.calls, [VERTEX, PIXEL, *([name] for name in VERTEX),
                                      [VERTEX[0], VERTEX[1], VERTEX[0]]])
        self.assertEqual(struct.unpack_from('>II', first[1], 8), (1, 2))
        self.assertEqual(self.build(), first)
        self.assertEqual(self.calls, [VERTEX, *([name] for name in VERTEX),
                                      [VERTEX[0], VERTEX[1], VERTEX[0]]])
        self.crash = None
        successful = self.build()
        self.assertEqual(self.calls, [VERTEX])
        self.assertNotEqual(successful, first)
        self.assertEqual(self.build(), successful)
        self.assertFalse(self.calls)

    def test_failed_batch_preserves_other_batches_and_shader_indices(self):
        vertex = VERTEX + [f'{i:03}.vert' for i in range(102)]
        for name in vertex[len(VERTEX):]:
            (self.glsl / name).write_bytes(name.encode())
        first, last = vertex[:100], vertex[100:]
        self.crash = last[1]
        retry = [[name] for name in last] + [[last[0], last[0], *last[2:]]]

        pack, index = self.build(vertex=vertex)
        self.assertEqual(self.calls, [first, last, PIXEL, *retry])
        self.assertEqual(struct.unpack_from('>II', index, 8), (1, len(vertex) - 1))
        indices = [entry[1] for entry in struct.iter_unpack('>QII', index[32:])]
        self.assertEqual(indices, [0] + [i for i, name in enumerate(vertex) if name != self.crash])
        vertex_digests = [body[4:] for kind, _, body in builder.gfd_blocks(pack) if kind == builder.VS_HEAD]
        expected_names = [last[0] if name == self.crash else name for name in vertex]
        self.assertEqual(vertex_digests, [hashlib.sha256(name.encode()).digest() for name in expected_names])
        self.assertEqual(self.build(vertex=vertex), (pack, index))
        self.assertEqual(self.calls, [last, *retry])


if __name__ == '__main__':
    unittest.main()
