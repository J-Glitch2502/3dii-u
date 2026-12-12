"""Checks a packaged Builder's engine without a game: the app runs this itself, as it runs every build script.
  "<app's executable>" tools/macos/check_app.py <folder for the results>
Its own copies of the tools make a piece of Wii U code and real shaders. result.json holds each output's SHA-256, to lay beside another
PC's: a shader compiler that gives other programs on one system would draw otherwise on the console. Exit 1 if a tool failed."""
import hashlib
import json
import os
import ssl
import subprocess
import sys
import traceback
import urllib.request
from pathlib import Path

out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
root = Path(os.environ.get('THREEDII_ROOT') or Path(__file__).resolve().parents[2])
sys.path[:0] = [str(root / 'tools'), str(root / 'tools/win')]
import build3ds  # noqa: E402  where the engine's tools are

done, failed = {}, {}
# what Windows makes of the same shaders (2026-12-06)
WINDOWS = {'shaders': '43b6867402d3222b46e8a0b693a7e430873e6711d6bc0c9fb8e7f22d63afad40',
           'fallback': '8aef4b433f8e912c6b05575cb824e63cdeeb8fd935d113aeabe27b8b9e1689c5'}


def run(*argv):
    r = subprocess.run([str(a) for a in argv], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
    if r.returncode:
        raise RuntimeError(f'{os.path.basename(str(argv[0]))} ended with {r.returncode}: {r.stdout[-1500:]}')
    return r.stdout


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def wiiu_code():
    """devkitPPC: C++ with the standard library, made into a Wii U object"""
    source, made = out / 'hello.cpp', out / 'hello.o'
    source.write_text('#include <string>\n#include <vector>\nstd::string hello(const std::vector<int> &v) { return std::to_string(v.size()); }\n')
    run(build3ds.BIN + 'g++' + build3ds.EXE, '-std=c++20', '-O2', '-mcpu=750', '-c', source, '-o', made)
    if made.read_bytes()[:6] != b'\x7fELF\x01\x02':
        raise RuntimeError('not a big-endian ELF object')
    return run(build3ds.BIN + 'g++' + build3ds.EXE, '-dumpversion').strip()


def shaders():
    """CafeGLSL v0.2.0, every game's shader compiler"""
    vert, frag, made = out / 'a.vert', out / 'a.frag', out / 'a.gsh'
    vert.write_text('#version 450\nlayout(location=0) in vec4 p; layout(location=1) in vec2 t; layout(location=0) out vec2 uv;\n'
                    'void main() { gl_Position = p * vec4(0.7, -1.3, 1.0, 1.0); uv = t * 0.3 + sin(p.xy); }\n')
    frag.write_text('#version 450\nlayout(location=0) in vec2 uv; layout(location=0) out vec4 c; layout(binding=0) uniform sampler2D s;\n'
                    'void main() { vec4 a = texture(s, uv); if (a.a < 0.1) discard; c = pow(a, vec4(1.0 / 2.2)) * normalize(uv).xyxy; }\n')
    run(build3ds.GLSLC, '-vs', vert, '-ps', frag, '-o', made)
    return sha(made)


def fallback():
    """the shader generator and CafeGLSL 1.0.0-rc1: the fallback programs that go into every game"""
    from build_fallback_pack import build
    from production_fallbacks import compiler_path
    generator = Path(os.environ.get('THREEDII_SHADERGEN') or build3ds.WORK + '/shadergen/shadergen' + build3ds.EXE)
    return sha(build(generator, compiler_path(), out / 'fallback', os.cpu_count() or 2, full=True, generator_args=('--fallback',)))


def https():
    with urllib.request.urlopen('https://raw.githubusercontent.com/J-Glitch2502/3dii-u/main/builder/compat.json', timeout=30) as r:
        json.load(r)
    return ssl.OPENSSL_VERSION


def free_memory():
    mb = build3ds.free_mb()
    if not 0 < mb < 1 << 24:
        raise RuntimeError(f'{mb} MB can\'t be right')
    return f'{mb} MB'


for check in (wiiu_code, shaders, fallback, https, free_memory):
    try:
        done[check.__name__] = check()
    except (Exception, SystemExit):
        failed[check.__name__] = traceback.format_exc()[-2500:]
for name, want in WINDOWS.items():
    if name in done:
        print(f'{name}: ' + ('the same as on Windows' if done[name] == want else 'WARNING: other programs than on Windows'))
(out / 'result.json').write_text(json.dumps(dict(system=sys.platform, done=done, failed=failed), indent=1))
print(json.dumps(done, indent=1), *(f'\nFAILED {k}\n{v}' for k, v in failed.items()), flush=True)
sys.exit(1 if failed else 0)
