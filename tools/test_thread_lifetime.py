#!/usr/bin/env python3
"""Test production thread retirement against the PC host shims."""
import argparse
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sys.dont_write_bytecode = True

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
parser.add_argument('--toolchain-root', type=Path)
args = parser.parse_args()
root = args.root.resolve()
sys.path.insert(0, str((args.toolchain_root or root).resolve() / 'tools/win'))
import build3ds

fixture = Path(__file__).resolve()
runtime = root / 'third_party/3dsrecomp/runtime'
with TemporaryDirectory(prefix='kernel-thread-test-') as out:
    for mode in ('native', 'resumable'):
        exe = str(Path(out) / (mode + build3ds.EXE))
        defines = ['-DRECOMP_RESUMABLE'] if mode == 'resumable' else []
        subprocess.run([*build3ds.HOST_CXX, '-std=c++20', '-O1', '-ffunction-sections',
                        '-fdata-sections', '-Wl,--gc-sections', '-static', *defines,
                        '-I' + str(runtime), '-I' + build3ds.PORT + '/pc/win',
                        '-I' + build3ds.PORT + '/pc', '-include', build3ds.PORT + '/pc/shim.h',
                        str(fixture.with_suffix('.cpp')), '-lpthread', '-o', exe], check=True)
        subprocess.run([exe], check=True, timeout=90)
        if mode == 'resumable':
            subprocess.run([exe, '--checkpoint'], check=True, timeout=30)
