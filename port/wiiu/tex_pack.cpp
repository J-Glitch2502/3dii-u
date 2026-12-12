// Texture packs (tex_pack.h). Looking a texture up takes a hash of its unpacked texels, and a picture is read from the disc or USB drive, so
// both are a low-priority thread's work on core 0: the GPU thread only copies the texture's bytes, and draws the game's own until it hears back.
#include "tex_pack.h"
#include <algorithm>
#include <deque>
#include <malloc.h>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <coreinit/cache.h>
#include <coreinit/mutex.h>
#include <coreinit/semaphore.h>
#include <coreinit/thread.h>
#include <gx2/mem.h>
#include <gx2/surface.h>
#include "tex_hash.h"
#include "tex_tile.h"
#include "wiiu.h"

namespace texpack {
// As texpack.py writes it, big-endian: 'TXP1', the count, two zeros, then the entries, sorted by hash, then the pictures
struct Entry {
    u64 hash;
    u16 w, h;    // the game's texture
    u16 tw, th;  // the picture
    u8 fmt, kind, levels, zero;  // kind: 0 RGBA8, 1 BC1 (opaque), 3 BC3
    u32 off, size;
    u32 zero2;
};
static_assert(sizeof(Entry) == 32);

struct Image {
    GX2Texture t{};
    u32 mem = 0;
    u64 last_use = 0, retry = 0;
    std::atomic<int> state{0};  // 1 being read, 2 read, 3 in use, 4 couldn't be read
};

struct Job {
    std::vector<u8> bytes;  // a texture to look up, or
    Image *image = nullptr;  // a picture to read
    u32 w = 0, h = 0, fmt = 0;
    u64 quick = 0;
    int entry = UNKNOWN;
    std::atomic<bool> done{false};
};

constexpr u32 LIMIT = 96u << 20;       // pictures in memory
constexpr u32 SPARE = 48u << 20;       // what must stay free for the game and the renderer when one is added
constexpr u32 WAITING = 4u << 20;      // bytes of textures waiting to be looked up
constexpr u32 READ = 64u << 10;        // at a time, so the game's own reads never wait long

static FILE *file;
static std::vector<Entry> entries;
static std::unordered_set<u32> shapes;
static std::unordered_map<u64, int> known;  // quick key -> entry
static std::unordered_map<int, std::unique_ptr<Image>> images;
static std::deque<std::shared_ptr<Job>> jobs;
static OSMutex mutex;
static OSSemaphore wake;
static std::atomic<u32> waiting{0};
static u32 in_memory, wanted;
static u32 shown;

static u32 shape(u32 w, u32 h, u32 fmt) { return w << 16 | h << 4 | fmt; }
bool on() { return file != nullptr; }

static int lookup(u64 hash, u32 w, u32 h, u32 fmt) {
    auto it = std::lower_bound(entries.begin(), entries.end(), hash, [](const Entry &e, u64 v) { return e.hash < v; });
    for (; it != entries.end() && it->hash == hash; ++it)
        if (it->w == w && it->h == h && it->fmt == fmt) return (int)(it - entries.begin());
    return NONE;
}

static void elements(const Entry &e, u32 l, u32 &w, u32 &h, u32 &unit) {
    w = std::max(e.tw >> l, 1), h = std::max(e.th >> l, 1);
    unit = e.kind == 0 ? 4 : e.kind == 1 ? 8 : 16;
    if (e.kind) w = (w + 3) / 4, h = (h + 3) / 4;
}

static bool read_image(const Entry &e, Image &im) {
    std::vector<u8> b(e.size);
    for (u32 at = 0; at < e.size;) {
        const u32 n = std::min(READ, e.size - at);
        wiiu::romfs_begin();
        const bool ok = (at || !fseek(file, (long)e.off, SEEK_SET)) && fread(&b[at], 1, n, file) == n;
        wiiu::romfs_end();
        if (!ok) return false;
        at += n;
    }
    GX2Surface &s = im.t.surface;
    const u8 *src = b.data();
    u8 *mip = (u8 *)s.mipmaps;
    for (u32 l = 0; l < e.levels; l++) {
        u32 w, h, unit;
        elements(e, l, w, h, unit);
        textile::tile(src, w, h, unit, l ? mip : (u8 *)s.image);
        if (l) mip += textile::level_size(w, h, unit);
        src += (size_t)w * h * unit;
    }
    DCFlushRange(s.image, im.mem);
    return true;
}

static int worker(int, void *) {
    std::vector<u8> rows;
    for (;;) {
        OSWaitSemaphore(&wake);
        OSLockMutex(&mutex);
        std::shared_ptr<Job> j;
        if (!jobs.empty()) j = std::move(jobs.front()), jobs.pop_front();
        OSUnlockMutex(&mutex);
        if (!j) continue;
        if (j->image) {
            const bool ok = read_image(entries[j->entry], *j->image);
            j->image->state.store(ok ? 2 : 4, std::memory_order_release);
            continue;
        }
        const u32 bytes = (u32)j->bytes.size();
        if (j.use_count() > 1) {  // else the texture has changed or gone since
            j->entry = lookup(texhash::city64(j->bytes.data(), bytes), j->w, j->h, j->fmt);  // packs of either kind, told apart by which hash hits
            if (j->entry == NONE) {
                rows.resize(std::max<size_t>(rows.size(), texhash::row_size(j->w, j->h, j->fmt)));
                texhash::rows(j->bytes.data(), j->w, j->h, j->fmt, rows.data());
                j->entry = lookup(texhash::city64(rows.data(), texhash::row_size(j->w, j->h, j->fmt)), j->w, j->h, j->fmt);
                if (rows.size() > (256u << 10)) std::vector<u8>().swap(rows);
            }
            j->done.store(true, std::memory_order_release);
        }
        waiting -= bytes;
    }
}

static void give(std::shared_ptr<Job> j) {
    OSLockMutex(&mutex);
    if (j->image) jobs.push_back(std::move(j));
    else jobs.push_front(std::move(j));  // looking up is quick next to reading
    OSUnlockMutex(&mutex);
    OSSignalSemaphore(&wake);
}

void init() {
    FILE *f = fopen("fs:/vol/content/tex_pack.bin", "rb");
    if (!f) return;
    u32 head[4];
    bool ok = fread(head, 1, 16, f) == 16 && head[0] == 0x54585031 && head[1] && head[1] < 200000;
    if (ok) {
        entries.resize(head[1]);
        ok = fread(entries.data(), sizeof(Entry), entries.size(), f) == entries.size();
    }
    for (const Entry &e : entries) {
        if (!ok) break;
        u32 sum = 0;
        for (u32 l = 0; l < e.levels; l++) {
            u32 w, h, unit;
            elements(e, l, w, h, unit);
            sum += w * h * unit;
        }
        ok = e.fmt < 14 && e.levels && e.levels < 13 && e.tw && e.th && e.tw <= 2048 && e.th <= 2048 && sum == e.size;
        shapes.insert(shape(e.w, e.h, e.fmt));
    }
    OSThread *t = ok ? (OSThread *)memalign(16, sizeof(OSThread)) : nullptr;
    constexpr u32 STACK = 64 << 10;
    void *stack = t ? memalign(16, STACK) : nullptr;
    if (stack) {
        OSInitMutex(&mutex);
        OSInitSemaphore(&wake, 0);
        // below the card thread and the shader compiler
        if (OSCreateThread(t, worker, 0, nullptr, (u8 *)stack + STACK, STACK, 22, OS_THREAD_ATTRIB_AFFINITY_CPU0)) {
            OSSetThreadName(t, "texpack");
            file = f;
            OSResumeThread(t);
            LOG("[texpack] %u textures\n", (u32)entries.size());
            return;
        }
    }
    LOG("[texpack] the pack can't be used\n");
    entries.clear();
    fclose(f);
}

static bool make_room_for(Image &im, const Entry &e) {
    GX2Surface &s = im.t.surface;
    if (!s.width) {
        s.dim = GX2_SURFACE_DIM_TEXTURE_2D;
        s.width = e.tw;
        s.height = e.th;
        s.depth = 1;
        s.mipLevels = e.levels;
        s.format = e.kind == 0 ? GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8 : e.kind == 1 ? GX2_SURFACE_FORMAT_UNORM_BC1 : GX2_SURFACE_FORMAT_UNORM_BC3;
        s.aa = GX2_AA_MODE1X;
        s.use = GX2_SURFACE_USE_TEXTURE;
        s.tileMode = GX2_TILE_MODE_TILED_1D_THIN1;
        im.t.viewNumMips = e.levels;
        im.t.viewNumSlices = 1;
        im.t.compMap = e.kind == 1 ? 0x00010205 : 0x00010203;
        GX2CalcSurfaceSizeAndAlignment(&s);
        u32 mips = 0, first = 0;
        for (u32 l = 0; l < e.levels; l++) {
            u32 w, h, unit;
            elements(e, l, w, h, unit);
            (l ? mips : first) += textile::level_size(w, h, unit);
        }
        if (s.imageSize != first || s.mipmapSize != mips) {  // not the layout tile() makes
            LOG("[texpack] %ux%u kind %u: %u + %u bytes, not %u + %u\n", e.tw, e.th, e.kind, s.imageSize, s.mipmapSize, first, mips);
            im.retry = ~0ull;
            return false;
        }
        GX2InitTextureRegs(&im.t);
        im.mem = s.imageSize + s.mipmapSize;
    }
    if (in_memory + im.mem > LIMIT) {
        wanted += im.mem;
        return false;
    }
    void *spare = malloc(SPARE);  // is there still that much?
    if (!spare) return false;
    free(spare);
    s.image = memalign(s.alignment, im.mem);
    if (!s.image) return false;
    if (s.mipmapSize) s.mipmaps = (u8 *)s.image + s.imageSize;
    in_memory += im.mem;
    return true;
}

static GX2Texture *image(int n, u64 now) {
    std::unique_ptr<Image> &p = images[n];
    if (!p) p = std::make_unique<Image>();
    Image &im = *p;
    im.last_use = now;
    switch (im.state.load(std::memory_order_acquire)) {
    case 0:
        if (now < im.retry) return nullptr;
        im.retry = now + 20;
        if (make_room_for(im, entries[n])) {
            im.state = 1;
            auto j = std::make_shared<Job>();
            j->image = &im;
            j->entry = n;
            give(std::move(j));
        }
        return nullptr;
    case 2:
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, im.t.surface.image, im.mem);
        im.state = 3;
        if (!shown++) LOG("[texpack] the first picture is in use\n");
        return &im.t;
    case 3: return &im.t;
    default: return nullptr;
    }
}

GX2Texture *find(Use &u, const u8 *src, u32 w, u32 h, u32 fmt, u64 quick, u64 now) {
    if (u.entry == NONE) return nullptr;
    if (u.entry >= 0) return image(u.entry, now);
    if (fmt > 13 || !src || !shapes.count(shape(w, h, fmt))) {
        u.entry = NONE;
        return nullptr;
    }
    if (u.job) {
        if (!u.job->done.load(std::memory_order_acquire)) return nullptr;
        u.entry = u.job->entry;
        if (u.job->quick) {
            if (known.size() > 20000) known.clear();
            known[u.job->quick] = u.entry;
        }
        u.job.reset();
        return u.entry >= 0 ? image(u.entry, now) : nullptr;
    }
    if (quick)
        if (auto k = known.find(quick); k != known.end()) {
            u.entry = k->second;
            return u.entry >= 0 ? image(u.entry, now) : nullptr;
        }
    // one the game keeps rewriting (a film, a canvas) is looked up once it has stayed the same for a while
    if (u.changes > 3 && now - u.since < std::min(u.changes, 60u)) return nullptr;
    const u32 bytes = texhash::raw_size(w, h, fmt);
    if (waiting && waiting + bytes > WAITING) return nullptr;
    auto j = std::make_shared<Job>();
    j->bytes.assign(src, src + bytes);
    j->w = w, j->h = h, j->fmt = fmt, j->quick = quick;
    waiting += bytes;
    u.job = j;
    give(std::move(j));
    return nullptr;
}

static u32 drop(u64 before, u32 enough) {
    u32 freed = 0;
    while (freed < enough) {
        auto oldest = images.end();
        for (auto it = images.begin(); it != images.end(); ++it)
            if (it->second->state >= 2 && it->second->t.surface.image && it->second->last_use < before
                && (oldest == images.end() || it->second->last_use < oldest->second->last_use)) oldest = it;
        if (oldest == images.end()) break;
        freed += oldest->second->mem;
        in_memory -= oldest->second->mem;
        free(oldest->second->t.surface.image);
        images.erase(oldest);
    }
    return freed;
}

void flip(u64 now, void (*gpu_done)()) {
    if (!wanted) return;
    const u32 want = std::min(wanted, LIMIT / 4);
    wanted = 0;
    if (now < 2 || std::none_of(images.begin(), images.end(), [&](const auto &i) { return i.second->state >= 2 && i.second->last_use < now - 2; })) return;
    gpu_done();
    drop(now - 2, want);
}

u32 trim(u64 now) {
    const u32 freed = file ? drop(now, ~0u) : 0;
    if (freed) LOG("[texpack] memory is short: %u KB of pictures let go\n", freed >> 10);
    return freed;
}
}  // namespace texpack
