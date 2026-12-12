// A texture pack made for Citra or Azahar, which the Builder put in the title as content/tex_pack.bin (builder/texpack.py): while the game
// plays, each texture it uses is looked up by its contents, and drawn from the pack's picture once that's in memory.
#pragma once
#include <atomic>
#include <memory>
#include <gx2/texture.h>
#include "rt.h"

namespace texpack {
struct Job;
enum { UNKNOWN = -2, NONE = -1 };
// what's known about one of the game's textures
struct Use {
    int entry = UNKNOWN;
    u32 changes = 0;
    u64 since = 0;             // the flip it last changed in
    std::shared_ptr<Job> job;  // being looked up
    void changed(u64 now) {
        entry = UNKNOWN;
        changes++;
        since = now;
        job.reset();
    }
};

void init();
bool on();
// (GPU thread) the pack's picture for a texture, or nullptr: none, or not there yet. quick: a key to its contents where the renderer has a
// hash of all of them, 0 where it doesn't.
GX2Texture *find(Use &u, const u8 *src, u32 w, u32 h, u32 fmt, u64 quick, u64 now);
void flip(u64 now, void (*gpu_done)());  // once a frame: pictures not used lately go when others need their room
u32 trim(u64 now);                       // memory is short, and the GPU is done: every picture this frame hasn't used goes. Their bytes.
}  // namespace texpack
