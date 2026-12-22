#!/usr/bin/env python3
"""Run the renderer's actual retirement loop against simulated reused guest memory.

GPU allocation calls are replaced by stubs; no ROM, Cemu, or Wii U SDK is needed.
CXX may select a native C++ compiler. The Windows builder's compiler is used there.
"""
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent

PREAMBLE = r'''
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <memory>
#include <cassert>
#include <cstdio>
#include "surface_readback.h"
using surface_readback::guest_wrote;
using u64=uint64_t;using u32=uint32_t;
struct Surface {u64 drawn=0,written_after=0; surface_readback::Spans written; u64 last_use=0; u32 addr=0x1000,written_lo=0,written_hi=0;bool first_use=false;u32 bytes()const{return 16;}bool depth=false,in_list=false,shared_depth=false,gpu_newer=false,guest_newer=false,mem1=false; void *image(){return nullptr;} };
std::vector<std::unique_ptr<Surface>> surfaces;
Surface *cur_color=nullptr,*cur_depth=nullptr,*depth_owner=nullptr;
size_t next_surface_retirement;
bool transfer_source(const Surface&){return false;}
u64 use_counter=1900; bool state_sent_valid=true,state_lost=false;
void (*GfxHeapFreeMEM1)(void*)=nullptr;
namespace wiiu { bool menu_open() { return false; } }  // the menu keeps the targets of its pictures (menu_shot)
unsigned writes=0; unsigned char archive[4]={'d','a','r','c'};
void write_back(Surface&){writes++;for(auto &b:archive)b=0xff;}
'''

TESTS = r'''
Surface* add(bool dirty,bool depth=false){auto p=std::make_unique<Surface>();p->gpu_newer=dirty;p->depth=depth;auto *s=p.get();surfaces.push_back(std::move(p));return s;}
int main(){
 auto *dirty=add(true);forget_unused();assert(surfaces.size()==1 && surfaces[0].get()==dirty);assert(writes==0 && archive[0]=='d');
 dirty->guest_newer=true;forget_unused();assert(surfaces.size()==1); // Partial CPU writes do not make the whole GPU image disposable.
 dirty->gpu_newer=false;forget_unused();assert(surfaces.empty());assert(!state_sent_valid && state_lost);
 add(true,true);forget_unused();assert(surfaces.empty());
 auto *s=add(false);s->last_use=101;forget_unused();assert(surfaces.size()==1);s->last_use=100;forget_unused();assert(surfaces.empty());
 s=add(false);cur_color=s;forget_unused();assert(surfaces.size()==1);cur_color=nullptr;cur_depth=s;forget_unused();assert(surfaces.size()==1);cur_depth=nullptr;
 s->in_list=true;forget_unused();assert(surfaces.size()==1);s->in_list=false;s->shared_depth=true;depth_owner=s;forget_unused();assert(surfaces.size()==1);depth_owner=nullptr;forget_unused();assert(surfaces.empty());
 add(false);add(false);forget_unused();assert(surfaces.size()==1);forget_unused();assert(surfaces.empty());
 // Many completed scene lifetimes can retire once a definite write supersedes every byte.
 for(int i=0;i<10000;++i){s=add(true);guest_wrote(*s,0x1000,16);assert(!s->gpu_newer && s->first_use);forget_unused();assert(surfaces.empty());}
 s=add(true);guest_wrote(*s,0xff0,32);forget_unused();assert(surfaces.empty());
 // A bounding span made from separated writes is not proof the gap was overwritten.
 s=add(true);guest_wrote(*s,0x1000,4);guest_wrote(*s,0x100c,4);forget_unused();assert(surfaces.size()==1 && s->gpu_newer);
 guest_wrote(*s,0x1000,15);forget_unused();assert(surfaces.empty());
 s=add(true);
 guest_wrote(*s,0x1001,16);forget_unused();assert(surfaces.size()==1);
 guest_wrote(*s,0x1000,16);forget_unused();assert(surfaces.empty());
 s=add(true);guest_wrote(*s,0x1000,16);s->gpu_newer=true;s->guest_newer=false;guest_wrote(*s,0x1000,4);forget_unused();assert(surfaces.size()==1);surfaces.clear();
 assert(writes==0 && archive[0]=='d');puts("PASS: real retirement function preserves reused archive and GPU-dirty surfaces, retires synchronized/depth targets, respects age and references; 10000 full-overwrite cycles reclaim without accumulation, partial/gapped writes retain GPU data");
}
'''

# room_from_idle_targets: a heap of a few blocks, found full, and which targets go for a new one
ROOM_PREAMBLE = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#include "surface_readback.h"
using u64=uint64_t;using u32=uint32_t;
struct Surface {u64 drawn=0,written_after=0;surface_readback::Spans written;u64 last_use=0;u32 addr=0x1000;bool first_use=false;
 bool depth=false,in_list=false,shared_depth=false,gpu_newer=false,guest_newer=false,mem1=false,flushed=false;void *mem=nullptr;
 u32 bytes()const{return 16;}void *image(){return mem;}u32 image_size(){return 64;}};
std::vector<std::unique_ptr<Surface>> surfaces;
Surface *cur_color=nullptr,*cur_depth=nullptr,*depth_owner=nullptr,*transfer=nullptr;
bool transfer_source(const Surface &s){return &s==transfer;}
u64 use_counter=1000;bool state_sent_valid=true,state_lost=false,menu=false;
namespace wiiu { bool menu_open() { return menu; } }
int blocks=0,need=1,waits=0;char block;
void LOG(const char*,...){}
void flush_surface(Surface &s){s.flushed=true;}
void draw_done(){++waits;}
void *memalign(u32,u32){return blocks>=need?&block:nullptr;}
void release(void *p){assert(p==&block && waits);waits=0;++blocks;}
#define free release
'''

ROOM_TESTS = r'''
#undef free
Surface *add(u32 addr,u64 last,bool gpu,bool depth=false){auto p=std::make_unique<Surface>();p->addr=addr;p->last_use=last;p->gpu_newer=gpu;p->depth=depth;p->mem=&block;
 p->drawn=last;auto *s=p.get();surfaces.push_back(std::move(p));return s;}
bool there(Surface *s){return std::any_of(surfaces.begin(),surfaces.end(),[&](auto &p){return p.get()==s;});}
void fresh(int n){surfaces.clear();blocks=0;need=n;state_sent_valid=true;state_lost=false;}
int main(){
 // the one nothing is lost with goes before a longer unused one that alone holds its picture
 fresh(1);auto *only=add(0x1000,10,true),*spare=add(0x2000,500,false),*now=add(0x3000,1000,false);
 assert(room_from_idle_targets(64,64)==&block && there(only) && !there(spare) && there(now) && !state_sent_valid && state_lost);
 // a picture a newer target has drawn over everywhere is lost with neither
 fresh(1);auto *over=add(0x1000,10,true),*newer=add(0x1000,20,true);
 assert(room_from_idle_targets(64,64) && !there(over) && there(newer));
 // then those that alone hold theirs, the longest unused first and no more than it takes
 fresh(2);auto *a=add(0x1000,300,true),*b=add(0x2000,100,true),*c=add(0x3000,200,true),*recent=add(0x4000,950,true);
 assert(room_from_idle_targets(64,64) && there(a) && !there(b) && !there(c) && there(recent));
 // never one in use, borrowed, in fast memory, waiting for a transfer or just used, whatever that means for the new one
 fresh(1);cur_color=add(0x1000,1,false);cur_depth=add(0x2000,1,false,true);depth_owner=add(0x3000,1,false,true);transfer=add(0x4000,1,true);
 add(0x5000,1,true)->in_list=true;add(0x6000,1,true)->mem1=true;add(0x7000,1,false,true)->shared_depth=true;add(0x8000,1,false)->mem=nullptr;add(0x9000,995,false);
 assert(!room_from_idle_targets(64,64) && surfaces.size()==9 && state_sent_valid && !state_lost);
 cur_color=cur_depth=depth_owner=transfer=nullptr;
 // nor any while the options menu shows the game's last pictures
 fresh(1);add(0x1000,1,false);menu=true;assert(!room_from_idle_targets(64,64) && surfaces.size()==1);menu=false;
 // hours of new places, each drawn into once: they never run out
 fresh(1);for(int i=0;i<20000;++i){use_counter=2000+200*i;blocks=0;add(0x1000+(i%997)*0x100,use_counter-150,true);assert(room_from_idle_targets(64,64));}
 assert(surfaces.empty());
 puts("PASS: idle targets make room for a new one: harmless ones first, then the longest unused, never one in use");
}
'''


def main():
    source = (ROOT / 'port/wiiu/gx2_backend.cpp').read_text()
    start = source.index('void forget_unused() {')
    end = source.index('\n}\n', start) + 3
    if os.environ.get('CXX'):
        compiler = shlex.split(os.environ['CXX'])
    elif os.name == 'nt':
        sys.path.insert(0, str(ROOT / 'tools/win'))
        import build3ds
        compiler = build3ds.HOST_CXX
    else:
        compiler = ['c++']
    with tempfile.TemporaryDirectory(prefix='3dii_retirement_') as tmp:
        tmp = Path(tmp)
        test = tmp / 'test.cpp'
        exe = tmp / ('test.exe' if os.name == 'nt' else 'test')
        room = source.index('static void *room_from_idle_targets(u32 align, u32 size) {')
        room = source[room:source.index('\n}\n', room) + 3]
        for text in (PREAMBLE + source[start:end] + TESTS, ROOM_PREAMBLE + room + ROOM_TESTS):
            test.write_text(text)
            subprocess.run(compiler + ['-std=c++20', '-O1', '-I'+str(ROOT/'port/wiiu'), str(test), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    main()
