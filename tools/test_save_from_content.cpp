// save_from_content (port/wiiu/save_storage.cpp) on folders of this PC standing in for the title's content and the console's save: what the
// packed save replaces and keeps, that it waits for the game's own save, that it is taken in once, and one that can't be copied in. Built and
// run by tools/selftest.py, with the Wii U's headers stood in for.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <share.h>
#include <sys/stat.h>

// what the wut headers would give (selftest.py makes them empty)
struct FSClient {};
struct FSCmdBlock {};
struct FSDirectoryEntry { char name[256]; };
typedef int FSDirectoryHandle;
typedef int FSStatus;
typedef int FSErrorFlag;
typedef long long OSTime;
typedef void *OSDynLoad_Module;
enum { OS_DYNLOAD_OK = 0, OS_DYNLOAD_EXPORT_FUNC = 0, FS_ERROR_FLAG_ALL = -1, FS_STATUS_OK = 0,
       FS_STATUS_END = -2, FS_STATUS_NOT_FOUND = -6 };
static int open_status = FS_STATUS_OK, end_status = FS_STATUS_END, close_status = FS_STATUS_OK;
static unsigned opens, closes;
static size_t entry_index;
static std::vector<const char *> entries;
static int FSOpenDir(FSClient *, FSCmdBlock *, const char *path, FSDirectoryHandle *handle, int) {
    assert(!std::strcmp(path, "/vol/save/80000011/save/0004000000086300"));
    ++opens;
    entry_index = 0;
    *handle = 12;
    return open_status;
}
static int FSReadDir(FSClient *, FSCmdBlock *, FSDirectoryHandle handle, FSDirectoryEntry *entry, int) {
    assert(handle == 12);
    if (entry_index == entries.size()) return end_status;
    std::strcpy(entry->name, entries[entry_index++]);
    return FS_STATUS_OK;
}
static int FSCloseDir(FSClient *, FSCmdBlock *, FSDirectoryHandle handle, int) {
    assert(handle == 12);
    ++closes;
    return close_status;
}
static void FSInit() {}
static int FSAddClient(FSClient *, int) { return 0; }
static void FSInitCmdBlock(FSCmdBlock *) {}
static OSTime OSGetSystemTime() { return 0; }
static long long OSTicksToMilliseconds(OSTime t) { return t; }
static long long OSTicksToSeconds(OSTime t) { return t; }
static int OSDynLoad_Acquire(const char *, OSDynLoad_Module *) { return 1; }  // no nn_save here: nothing is flushed
static int OSDynLoad_FindExport(OSDynLoad_Module, int, const char *, void **) { return 1; }
#define memalign(align, n) malloc(n)

#ifndef SAVE_MIGRATION_FIXTURE
constexpr int short_write_fd = 1234;
static unsigned writes, quota_flushes;
static ssize_t test_pwrite(int fd, const void *data, size_t size, long long at) {
    if (fd != short_write_fd) return pwrite(fd, data, size, at);
    ++writes;
    if (writes == 1) {
        assert(at == 0 && size == 5 && !std::memcmp(data, "saved", size));
        return 2;
    }
    assert(writes == 2 && quota_flushes == 1);
    assert(at == 2 && size == 3 && !std::memcmp(data, "ved", size));
    return size;
}
#define pwrite test_pwrite
#endif
#include "../port/wiiu/save_storage.cpp"
#undef pwrite

std::string g_save_base;
void rt_log(const char *, ...) {}
#ifndef SAVE_MIGRATION_FIXTURE
void rt_fatal(const char *, ...) { std::abort(); }
#endif
void wiiu::note(const char *, ...) {}
static std::recursive_mutex storage_mutex;
static std::atomic<bool> quota_waiting;
static thread_local bool quota_probe;
void wiiu::fs_begin(u32) {
    if (quota_probe) quota_waiting.store(true, std::memory_order_release);
    storage_mutex.lock();
}
bool wiiu::ensure_save_capacity(const std::string &, u64) { return true; }
void wiiu::fs_end() { storage_mutex.unlock(); }
bool wiiu::fsa_direct_flush_quota(const char *, int &) { return false; }
int wiiu::fsa_report_save_quota(const char *) { return 1; }
void wiiu::fsa_direct_check_writes() {}

namespace fs = std::filesystem;
static const std::string BYTES("\x00\x1a\r\n\xff save", 10);  // what a text mode would change

static void put(const fs::path &p, const std::string &data) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << data;
}

static std::string get(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

#ifndef SAVE_MIGRATION_FIXTURE
static void short_write_retry(const fs::path &root) {
    const auto file = (root / "pending").string();
    cache[file] = std::make_shared<wiiu::SaveFile>(wiiu::SaveFile{file, {'o', 'k'}, 0, true});
    flush_quota = [](FSClient *, FSCmdBlock *, u8 slot, FSErrorFlag) {
        assert(slot == COMMON);
        ++quota_flushes;
        if (quota_flushes == 3) {
            assert(wiiu::save_pending(true));  // quitting must wait for the quota commit
            assert(!wiiu::save_pending());  // completed writes remain usable by a backup holding the filesystem lock
        }
        return 0;
    };
    // A journal retry holds the filesystem lock. A concurrent checkpoint must
    // not hold a second lock needed by that retry while waiting for storage.
    std::mutex done_mutex;
    std::condition_variable done_changed;
    bool done = false;
    std::thread deadline([&] {
        std::unique_lock lock(done_mutex);
        if (!done_changed.wait_for(lock, std::chrono::seconds(5), [&] { return done; })) {
            std::fprintf(stderr, "save quota retry deadlocked\n");
            std::_Exit(1);
        }
    });
    wiiu::fs_begin(0xC008);
    std::thread checkpoint([] {
        quota_probe = true;
        assert(wiiu::flush_checkpoint_storage() == 0);
    });
    while (!quota_waiting.load(std::memory_order_acquire)) std::this_thread::yield();
    assert(write_retrying(short_write_fd, "saved", 5, 0) == 5);
    wiiu::fs_end();
    checkpoint.join();
    {
        std::lock_guard lock(done_mutex);
        done = true;
    }
    done_changed.notify_one();
    deadline.join();
    assert(wiiu::save_pending() && !fs::exists(file));
    wiiu::save_flush(true);
    assert(!wiiu::save_pending() && quota_flushes == 3 && get(file) == "ok");
    flush_quota = nullptr;
    cache.erase(file);
}
#endif

static bool shorter_copy(const fs::path &root) {
    const fs::path from = root / "from", to = root / "to";
    put(from / "shorter", BYTES);
    put(from / "empty", "");
    put(to / "shorter", BYTES + "old tail");
    put(to / "empty", "old contents");
    return wiiu::save_copy_tree(from.string(), to.string()) && get(to / "shorter") == BYTES &&
           fs::is_regular_file(to / "empty") && get(to / "empty").empty();
}

static void restore_listing() {
    const auto lacks_restore = [] {
        return wiiu::save_dir_lacks("fs:/vol/save/80000011/save/0004000000086300", "save_restore", ".checkpoint-restore");
    };
    assert(!lacks_restore() && opens == 0);
    save_client_ready = true;
    entries = {"savedata", "extdata", "settings.ini"};
    assert(lacks_restore() && closes == 1);
    entries = {"save_restore"};
    assert(!lacks_restore() && closes == 2);
    entries = {"savedata", ".checkpoint-restore"};
    assert(!lacks_restore() && closes == 3);
    entries = {"savedata"};
    end_status = FS_STATUS_NOT_FOUND;
    assert(!lacks_restore() && closes == 4);
    end_status = FS_STATUS_END;
    close_status = FS_STATUS_NOT_FOUND;
    assert(!lacks_restore() && closes == 5);
    close_status = FS_STATUS_OK;
    entries = {"savedata", "savedata.secure_import"};
    assert(!wiiu::save_dir_lacks("fs:/vol/save/80000011/save/0004000000086300",
                                "save_restore", ".checkpoint-restore", "savedata.secure_import"));
    open_status = FS_STATUS_NOT_FOUND;
    assert(!lacks_restore() && opens == 7 && closes == 6);
    save_client_ready = false;
}

static unsigned import_flush, fail_import_flush;

static void paired_content_import(const fs::path &root) {
    const auto packed = root / "packed";
    const std::string slot = "00001000", value("\x67\x0a\x23\x01\xef\xcd\xab\x89", 8);
    put(packed / "new.bin", "imported" + BYTES);
    const auto unconfirmed = root / "no-quota";
    put(unconfirmed / "savedata" / "old.bin", "original" + BYTES);
    put(unconfirmed / "savedata.secure" / slot, value);
    wiiu::save_from_content(packed.string(), (unconfirmed / "savedata").string(), (unconfirmed / "save_imported").string());
    assert(get(unconfirmed / "savedata" / "old.bin") == "original" + BYTES);
    assert(get(unconfirmed / "savedata.secure" / slot) == value && !fs::exists(unconfirmed / "save_imported"));
    flush_quota = [](FSClient *, FSCmdBlock *, u8 slot, FSErrorFlag) {
        assert(slot == COMMON);
        return ++import_flush == fail_import_flush ? -1 : 0;
    };
    for (unsigned fault = 0; fault <= 3; ++fault) {
        const auto title = root / ("import" + std::to_string(fault));
        const auto save = title / "savedata", secure = title / "savedata.secure", done = title / "save_imported";
        const auto previous = title / "savedata_previous", previous_secure = title / "savedata.secure_previous";
        put(save / "old.bin", "original" + BYTES);
        put(secure / slot, value);
        import_flush = 0;
        fail_import_flush = fault;
        wiiu::save_from_content(packed.string(), save.string(), done.string());
        assert(import_flush >= (fault ? fault : 3));
        assert(get(previous / "old.bin") == "original" + BYTES);
        assert(!fs::exists(title / "savedata.secure_import") && !fs::exists(title / "savedata_old"));
        assert(!fs::exists(title / "savedata_new"));
        if (fault) {
            assert(get(save / "old.bin") == "original" + BYTES && get(secure / slot) == value);
            assert(!fs::exists(save / "new.bin") && !fs::exists(previous_secure) && get(done) == "failed");
        } else {
            assert(get(save / "new.bin") == "imported" + BYTES && !fs::exists(secure));
            assert(!fs::exists(save / "old.bin") && get(previous_secure / slot) == value && get(done) == "taken");
            // another save in a later build, over progress with secure values of its own
            const std::string later("\x01\x02\x03\x04\x05\x06\x07\x08", 8);
            put(save / "played.bin", "progress");
            put(secure / slot, later);
            put(done, "taken aaaa");
            put(packed.string() + ".txt", "bbbb\n");
            wiiu::save_from_content(packed.string(), save.string(), done.string());
            assert(get(done) == "taken bbbb" && !fs::exists(save / "played.bin") && !fs::exists(secure));
            assert(get(previous / "played.bin") == "progress" && get(previous_secure / slot) == later);
            assert(!fs::exists(title / "savedata.secure_import") && !fs::exists(title / "savedata_old"));
            // cut short, the marker of the save before must not stand for it: all as it was, and marked failed
            for (unsigned cut = 1; cut <= 4; ++cut) {
                put(save / "played.bin", "progress");
                put(secure / slot, later);
                put(done, "taken aaaa");
                import_flush = 0;
                fail_import_flush = cut;
                wiiu::save_from_content(packed.string(), save.string(), done.string());
                assert(get(save / "played.bin") == "progress" && get(secure / slot) == later);
                assert(cut == 1 ? !fs::exists(done) : get(done) == "failed bbbb");
            }
            fail_import_flush = 0;
            fs::remove(packed.string() + ".txt");
        }
    }
    fail_import_flush = 0;
    for (unsigned step = 0; step <= 5; ++step) {
        const auto title = root / ("restart" + std::to_string(step));
        const auto save = title / "savedata", old = title / "savedata_old", fresh = title / "savedata_new";
        const auto secure = title / "savedata.secure", pending = title / "savedata.secure_import", done = title / "save_imported";
        put(save / "old.bin", "original" + BYTES);
        put(title / "savedata_previous" / "old.bin", "original" + BYTES);
        put(pending / slot, value);
        if (step == 5) {
            // The live raw save was already restored before the last interruption.
            put(fresh, "wrong type");
            assert(!wiiu::recover_content_import(save.string(), done.string()));
            assert(get(fresh) == "wrong type" && get(pending / slot) == value);
            assert(fs::remove(fresh));
            put(fresh / "new.bin", "imported" + BYTES);
        } else if (step >= 1) {
            put(fresh / "new.bin", "imported" + BYTES);
            fs::rename(save, old);
            if (step >= 2) fs::rename(fresh, save);
            if (step >= 3) put(done, step == 3 ? "tak" : "taken");
        }
        if (step == 2) {
            fs::create_directory(fresh); // An obstructed rollback cannot discard either original.
            assert(!wiiu::recover_content_import(save.string(), done.string()));
            assert(get(old / "old.bin") == "original" + BYTES && get(pending / slot) == value);
            assert(get(save / "new.bin") == "imported" + BYTES && fs::remove(fresh));
        }
        assert(wiiu::recover_content_import(save.string(), done.string()));
        assert(!fs::exists(pending) && !fs::exists(old) && !fs::exists(fresh));
        if (step == 4) {
            assert(!fs::exists(secure) && get(save / "new.bin") == "imported" + BYTES);
            assert(get(title / "savedata.secure_previous" / slot) == value && get(done) == "taken");
        } else {
            assert(get(save / "old.bin") == "original" + BYTES && get(secure / slot) == value);
            assert(!fs::exists(save / "new.bin") && !fs::exists(done));
        }
    }
    flush_quota = nullptr;
}

int main() {
    restore_listing();
    _fmode = _O_BINARY;  // as the console's files are
    const fs::path root = fs::temp_directory_path() / "3dii_u_save_from_content";
    fs::remove_all(root);
    const fs::path packed = root / "content" / "save_import", save = root / "save" / "savedata", done = root / "common" / "save_imported";
    const fs::path previous = root / "save" / "savedata_previous";
    const auto run = [&] { wiiu::save_from_content(packed.string(), save.string(), done.string()); };
    const auto leftovers = [&] {
        for (const char *d : {"savedata_new", "savedata_old", "savedata_previous_new", "savedata_previous_old"}) assert(!fs::exists(save.parent_path() / d));
    };
    fs::create_directories(done.parent_path());

    // a game built with no save packed into it: nothing happens, and nothing is marked
    run();
    assert(!fs::exists(save) && !fs::exists(done));
    put(packed / "main", "new" + BYTES);
    put(packed / "sub" / "more.bin", BYTES);

    // no save folder: the game has made no save on this console, so the packed one goes in at once, marked as the first
    put(packed.string() + ".txt", "aaaa\n");
    run();
    assert(get(save / "main") == "new" + BYTES && !fs::exists(previous) && get(done) == "first aaaa");
    leftovers();
    // the game formatted, which removes that marker (services/fs.cpp): in again at the next start, over the new save
    fs::remove_all(save);
    put(save / "old.bin", "formatted");
    fs::remove(done);
    run();
    assert(get(save / "main") == "new" + BYTES && !fs::exists(save / "old.bin") && get(done) == "taken aaaa");
    // a game that kept it: the next start only settles the marker, and a later format no longer brings it back
    put(done, "first aaaa");
    put(save / "main", "played");
    run();
    assert(get(save / "main") == "played" && get(done) == "taken aaaa");
    // a build with another save: that one goes in, what was played kept beside it
    put(packed.string() + ".txt", "bbbb\n");
    run();
    assert(get(save / "main") == "new" + BYTES && get(previous / "main") == "played" && get(done) == "taken bbbb");
    // markers from before the ids, and an explicit restore's: the progress stays, and the marker learns this build's save
    for (const char *old : {"taken", "failed", "Checkpoint restore\n", ""}) {
        put(save / "main", "progress");
        put(done, old);
        run();
        assert(get(save / "main") == "progress" && get(done) == "taken bbbb");
    }
    // a build from before the ids over a marker with one
    fs::remove(packed.string() + ".txt");
    run();
    assert(get(save / "main") == "progress" && get(done) == "taken bbbb");
    fs::remove(done);
    fs::remove_all(save);
    fs::remove_all(previous);

    // a packed save that can't be copied in (here a locked file where its copy goes) is tried once: the save stays as it was
    put(save / "old.bin", "old" + BYTES);
    const fs::path in_the_way = save.parent_path() / "savedata_new";
    put(in_the_way, "locked");
    int locked = -1;
    _sopen_s(&locked, in_the_way.string().c_str(), _O_RDONLY, _SH_DENYRW, _S_IREAD);
    assert(locked >= 0);
    run();
    _close(locked);
    fs::remove(in_the_way);
    assert(get(save / "old.bin") == "old" + BYTES && !fs::exists(save / "main") && get(previous / "old.bin") == "old" + BYTES);
    assert(get(done) == "failed");
    leftovers();
    run();  // and not again
    assert(!fs::exists(save / "main"));

    // taken in: the save is the packed files and only those, the one it had kept beside it, marked taken
    fs::remove(done);
    run();
    assert(get(save / "main") == "new" + BYTES && get(save / "sub" / "more.bin") == BYTES && !fs::exists(save / "old.bin"));
    assert(get(previous / "old.bin") == "old" + BYTES && get(done) == "taken" && get(packed / "main") == "new" + BYTES);
    leftovers();

    // and never again: the game's progress since stays
    put(save / "main", "played" + BYTES);
    run();
    assert(get(save / "main") == "played" + BYTES && get(previous / "old.bin") == "old" + BYTES && wiiu::files_copied > 0);

    assert(shorter_copy(root / "shorter_copy") && "a shorter copy must replace the whole destination file");
    paired_content_import(root / "paired");

#ifndef SAVE_MIGRATION_FIXTURE
    short_write_retry(root);
#endif
    fs::remove_all(root);
    puts("save_from_content: all good");
    return 0;
}
