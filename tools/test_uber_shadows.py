"""Compare shadow fallback generation with the actual specialized generator."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tools/win'))
import build3ds
cpp=r'''
#include <cassert>
#include "shadergen.h"
int main(){
 // each of the four texels is unpacked and compared by itself, and only then are the results blended
 const std::string depth="dot(b0.gba, scale), dot(b1.gba, scale), dot(b2.gba, scale), dot(b3.gba, scale)";
 const std::string compare="step(vec4(zz), floor(refs + 0.5)) * vec4(b0.r, b1.r, b2.r, b3.r)";
 const std::string blend="tx0 = vec4(mix(mix(lit.x, lit.y, weight.x), mix(lit.z, lit.w, weight.x), weight.y))";
 for(bool lit:{false,true}){
  auto fallback=gpu::gen_uber_fs(lit,1);
  assert(fallback.find("if (uWrap[0].z == 2)")!=std::string::npos);
  assert(fallback.find("uWrap[0].w != 0 ? c0 : c0 / vTc2w.z")!=std::string::npos);
  assert(fallback.find("textureLod(t0, base / sz, 0.0)")!=std::string::npos);
  assert(fallback.find(depth)!=std::string::npos);
  assert(fallback.find(compare)!=std::string::npos);assert(fallback.find(blend)!=std::string::npos);
  if(lit){assert(fallback.find("dist == 0.0 && !alpha_light")!=std::string::npos);}
  assert(gpu::gen_uber_fs(lit,0).find("if (uWrap[0].z == 2)")==std::string::npos);
  for(bool ortho:{false,true}){
   gpu::DrawState ds{};ds.need_shade=true;ds.need_tex[0]=true;ds.tex[0].type=2;ds.tex[0].shadow_ortho=ortho;
   auto specialized=gpu::gen_fs_glsl(ds);
   assert(specialized.find(depth)!=std::string::npos);
   assert(specialized.find(compare)!=std::string::npos);assert(specialized.find(blend)!=std::string::npos);
   assert(specialized.find(ortho ? "uvs = c0;" : "uvs = c0 / tw;")!=std::string::npos);
  }
 }
}
'''
with tempfile.TemporaryDirectory() as directory:
    cpp_path = Path(directory) / 'test.cpp'
    exe = cpp_path.with_suffix('.exe')
    cpp_path.write_text(cpp)
    runtime = root / 'third_party/3dsrecomp/runtime'
    port = root / 'port'
    includes = [port / 'wiiu', port / 'pc/win', port / 'pc', runtime, runtime / 'gpu']
    sources = [cpp_path, port / 'wiiu/shadergen.cpp', port / 'wiiu/shaderkeys.cpp',
               runtime / 'gpu/shader.cpp', root / 'tools/win/shadergen_stubs.cpp']
    subprocess.run([*build3ds.HOST_CXX, '-std=c++20', '-O1', '-static',
                    *('-I' + str(path) for path in includes), '-include', str(port / 'pc/shim.h'),
                    *map(str, sources), '-lpthread', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS: perspective/orthographic 2D shadow fallback matches specialized depth decode and comparison; Fresnel guard retained')
