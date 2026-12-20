"""Exercise Wii U texture allocation and recovery under GPU heap pressure."""
from pathlib import Path
import subprocess
import sys
import tempfile

from test_vertex_cache import function

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tools/win'))
import build3ds

source = (root / 'port/wiiu/gx2_backend.cpp').read_text()
harness = r'''
#include <algorithm>
#include <cassert>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <vector>
using u32 = unsigned;
using u64 = unsigned long long;
using u8 = unsigned char;
using std::memset;
static u64 use_counter = 1, st_luts;
static unsigned waits;
static bool exhausted;
static int image, original_image;
using OSTime = u64;
struct GX2Surface { void *image; unsigned alignment = 256, mipmapSize = 0, imageSize = 128; void *mipmaps = nullptr; };
struct GX2Texture { GX2Surface surface; };
static GX2Texture make_float_lut(u32, u32) { return {{exhausted ? nullptr : &image}}; }
static void draw_done() { ++waits; }
#define FATAL(...) throw std::runtime_error("no LUT storage")
#define LOG(...) do {} while (0)
struct Tex {
    u64 last_use;
    u32 mem = 128;
    u32 addr, w = 8, h = 8, fmt = 0, levels = 1;
    GX2Texture t = {{&image}};
    void *spare = nullptr;
    bool changed_before = false;
    u32 lag_rows[1]{};
    u64 spare_used_until = 0;
};
static u64 tex_memory;
static std::vector<std::unique_ptr<Tex>> textures;
static std::map<u32, Tex *> tex_index;
static u32 tex_key(u32 addr, u32, u32, u32, u32) { return addr; }
static unsigned freed_images, allocation_attempts;
static unsigned allocation_threshold = 3;
namespace mem {
static void host_free(void *p) { if (p) ++freed_images; }
}
static void *test_allocate(u32, u32) {
    ++allocation_attempts;
    return freed_images >= allocation_threshold ? &image : nullptr;
}
namespace mem { static void *host_alloc(u32 a, u32 n) { return test_allocate(a, n); } }
constexpr u64 TEX_MEMORY_LIMIT = 128ull << 20;
static u64 texture_memory_budget = TEX_MEMORY_LIMIT, vtx_cache_size;
namespace texpack { static u32 trim(u64) { return 0; } }
static u32 memory_recovery_calls, memory_texture_retries, memory_budget_drops, st_flips = 10;
struct VtxEntry { void *buf; u32 used, size; };
static std::map<u32, VtxEntry> vtx_cache;
static std::vector<std::pair<void *, u32>> vtx_retired;
static unsigned freed_vertices;
static void free_vertex(void *p) { if (p) ++freed_vertices; }
// Recovery must not append to the retirement vector when allocation has failed.
static void vtx_retire(VtxEntry &) { assert(false && "allocating during memory recovery"); }
static u64 GX2GetRetiredTimeStamp() { return 100; }
static void GX2WaitTimeStamp(u64) { ++waits; }
static u64 GX2GetLastSubmittedTimeStamp() { return 100; }
static void GX2Flush() {}
static OSTime prof_now() { return 0; }
static void prof_add(int, OSTime) {}
static unsigned st_syncs;
constexpr int P_SYNC = 0, P_TEXFL = 1;
#define free free_vertex
#define memalign test_allocate
''' + source[source.index('struct LutTex {'):source.index('constexpr u32 LIGHT_POOL')] + function(source, 'bool find_lut(') + '\n' + function(source, 'u64 trim_idle_textures(u32 wanted, bool exhaust) {') + r'''
''' + function(source, 'void relieve_memory(u32 wanted) {') + '\n' + 'constexpr u32 TEX_IDLE_PRESENTS = 3600;\n' + function(source, 'void expire_textures() {') + '\n' + function(source, 'void evict_textures(') + '\n' + function(source, 'void *allocate_texture_image(') + '\n' + function(source, 'bool replace_image(') + '\n' + function(source, 'void *gpu_memalign(') + r'''
static void pressure_retry() {
    use_counter = 10;
    for (u32 i = 0; i < 4; ++i) {
        auto t = std::make_unique<Tex>(Tex{i < 3 ? u64(i) : use_counter, 128, i});
        tex_index.emplace(i, t.get());
        textures.push_back(std::move(t));
        tex_memory += 128;
    }
    const unsigned before = waits;
    assert(gpu_memalign(256, 384) == &image);
    assert(waits == before + 1);
    assert(freed_images == 3 && allocation_attempts == 3);
    assert(textures.size() == 1 && tex_index.size() == 1 && tex_memory == 128);
    assert(textures[0]->last_use == use_counter && tex_index.at(3) == textures[0].get());
}

static void texture_pressure_retry() {
    textures.clear(); tex_index.clear(); tex_memory = 0;
    use_counter = 6400;
    for (u32 i = 0; i < 3; ++i) {  // long unused, just within the limit, in use
        auto t = std::make_unique<Tex>(Tex{i == 0 ? u64(100) : i == 1 ? use_counter - TEX_IDLE_PRESENTS : use_counter, 128, i});
        tex_index[i] = t.get();
        tex_memory += t->mem;
        textures.push_back(std::move(t));
    }
    expire_textures();
    assert(textures.size() == 2 && tex_memory == 256 && !tex_index.contains(0) && tex_index.contains(1));
    use_counter += 2;
    expire_textures();  // looked at now and then only
    assert(textures.size() == 2);
    textures.clear(); tex_index.clear(); tex_memory = 0;
    freed_images = allocation_attempts = 0;
    allocation_threshold = 9;
    texture_memory_budget = TEX_MEMORY_LIMIT;
    use_counter = 100;
    for (u32 i = 0; i < 10; ++i) {
        auto t = std::make_unique<Tex>(Tex{i < 9 ? u64(i) : use_counter, 128, i});
        tex_index.emplace(i, t.get());
        textures.push_back(std::move(t));
        tex_memory += 128;
    }
    const auto recoveries = memory_recovery_calls;
    assert(allocate_texture_image(256, 1024) == &image);
    assert(allocation_attempts == 4 && freed_images == 9);
    assert(memory_recovery_calls == recoveries + 1);
    assert(texture_memory_budget == (64ull << 20));
    assert(textures.size() == 1 && tex_index.at(9) == textures[0].get());
    assert(textures[0]->last_use == use_counter);
    // An oversized live working set is legal. The budget is a soft target.
    tex_memory = 80ull << 20;
    allocation_threshold = 0;
    assert(allocate_texture_image(256, 128) == &image);
    assert(textures.size() == 1 && tex_memory == (80ull << 20));
    // Unrecoverable pressure fails without discarding a bound texture.
    allocation_threshold = 100;
    assert(allocate_texture_image(256, 128) == nullptr);
    assert(textures.size() == 1 && texture_memory_budget == (64ull << 20));
    tex_memory = 128;
}

static void vertex_pressure() {
    vtx_cache.emplace(1, VtxEntry{&image, st_flips - 1, 128});
    vtx_cache.emplace(2, VtxEntry{&image, st_flips, 256});
    vtx_cache_size = 384;
    vtx_retired.emplace_back(&image, st_flips + 3);
    vtx_retired.emplace_back(&image, st_flips + 4);
    relieve_memory(128);
    assert(freed_vertices == 2 && vtx_cache_size == 256);
    assert(vtx_cache.size() == 1 && vtx_cache.at(2).used == st_flips);
    assert(vtx_retired.size() == 1 && vtx_retired[0].second == st_flips + 4);
}

static void reduced_budget(bool spare) {
    textures.clear(); tex_index.clear(); tex_memory = 0;
    freed_images = allocation_attempts = 0;
    allocation_threshold = 1;
    texture_memory_budget = 64ull << 20;
    for (u32 i = 0; i < 2; ++i) {
        auto t = std::make_unique<Tex>(Tex{i ? use_counter : 0, 40u << 20, i});
        tex_index.emplace(i, t.get());
        tex_memory += t->mem;
        textures.push_back(std::move(t));
    }
    Tex *active = textures.back().get();
    if (spare) {
        active->t.surface.image = &original_image;
        active->changed_before = true;
        assert(replace_image(*active));
        assert(active->spare == &original_image && active->t.surface.image == &image);
        assert(tex_memory == (80ull << 20));
    } else {
        assert(allocate_texture_image(256, 32u << 20) == &image);
        assert(tex_memory == (40ull << 20));
    }
    assert(freed_images == 1 && allocation_attempts == 1);
    assert(textures.size() == 1 && textures[0].get() == active && tex_index.at(1) == active);
    assert(texture_memory_budget == (64ull << 20));
}

int main() {
    std::vector<LutTex> pool;
    LutTex *current = nullptr;
    assert(find_lut(pool, 4, 1, 256, 24, current));
    auto *first = current;
    ++use_counter;
    assert(find_lut(pool, 4, 2, 256, 24, current));
    exhausted = true;
    ++use_counter;
    assert(find_lut(pool, 4, 3, 256, 24, current));
    assert(current == first && current->key == 3 && current->t.surface.image && pool.size() == 2);
    assert(waits == 1);
    assert(!find_lut(pool, 4, 3, 256, 24, current));
    std::vector<LutTex> empty;
    current = nullptr;
    try {
        find_lut(empty, 4, 1, 256, 24, current);
        assert(false && "a missing first allocation must fail cleanly");
    } catch (const std::runtime_error &) {
        assert(empty.empty() && current == nullptr);
    }
    pressure_retry();
    texture_pressure_retry();
    vertex_pressure();
    reduced_budget(false);
    reduced_budget(true);
}
'''

with tempfile.TemporaryDirectory(prefix='3dii-lut-') as directory:
    src, exe = Path(directory) / 'test.cpp', Path(directory) / 'test.exe'
    src.write_text(harness)
    subprocess.run([*build3ds.HOST_CXX, '-std=c++20', '-O1', '-static', str(src), '-lpthread', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('GX2 recovery avoids retirement allocation, preserves live resources, and retries texture allocation after a full idle purge.')
