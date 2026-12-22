// The swap of the game's save with every step failing in turn, and with the power cut at every step: the save left is always whole.
#define SAVE_SWAP_TEST
#include "../port/wiiu/save_swap.h"
#include <cstdio>
#include <fstream>
using namespace wiiu::save_swap;
namespace fs = std::filesystem;
static int checks, failures;
#define CHECK(t) do { ++checks; if (!(t)) { ++failures; printf("FAIL line %d (step %d): %s\n", __LINE__, at, #t); } } while (0)
struct Cut {};
int main(int argc, char **argv) {
    const std::string root = std::string(argc > 1 ? argv[1] : ".") + "/swap-test";
    const Files f(root);
    const size_t size = 445440;
    Bytes old(size, 1), fresh(size, 2), older(size, 3);
    int at = -1, step = 0, fail_at = -1; bool cut = false;
    const auto gate = [&](const char *) { if (step++ != fail_at) return true; if (cut) throw Cut{}; return false; };
    const Flush flush = [&] { return gate("flush"); };
    permit = gate;
    const auto put = [](const std::string &p, const Bytes &b) { std::ofstream(p, std::ios::binary).write((const char *)b.data(), (std::streamsize)b.size()); };
    const auto is = [&](const std::string &p, const Bytes &b) { Bytes x; return read(p, size, x) && x == b; };
    const auto clear = [&] {  // Windows may hold a file just closed for a moment
        std::error_code ec;
        for (int i = 0; i < 200 && (fs::remove_all(root, ec), fs::exists(root)); ++i) usleep(10000);
    };
    const auto reset = [&] {
        fail_at = -1; clear(); fs::create_directories(f.secure); fs::create_directories(root + "/savedata");
        put(f.main, old); put(f.previous, older); put(f.secure + "/00001000", Bytes(8, 9)); step = 0;
    };
    Kind kind{}; std::string hash;
    reset();
    CHECK(apply(root, size, flush, kind, hash) == Applied::None && is(f.main, old) && fs::exists(f.secure));
    CHECK(stage(root, fresh, Kind::Server, flush) && is(f.main, old) && is(f.previous, older) && fs::exists(f.secure));
    CHECK(apply(root, size, flush, kind, hash) == Applied::Done && kind == Kind::Server && hash == wiiu::save_sync::sha256(fresh));
    CHECK(is(f.main, fresh) && is(f.previous, old) && !fs::exists(f.secure) && missing(f.next) && missing(f.note));
    CHECK(apply(root, size, flush, kind, hash) == Applied::None);
    CHECK(stage(root, old, Kind::Previous, flush) && apply(root, size, flush, kind, hash) == Applied::Done && kind == Kind::Previous && is(f.main, old) && is(f.previous, fresh));
    for (int damage = 0; damage < 3; ++damage) {  // what was left beside is no good: the save stays
        reset(); CHECK(stage(root, fresh, Kind::Server, flush));
        if (damage == 0) put(f.next, older); else if (damage == 1) put(f.next, Bytes(10, 2)); else put(f.note, Bytes(20, 'x'));
        CHECK(apply(root, size, flush, kind, hash) == Applied::Kept && is(f.main, old) && missing(f.note));
        CHECK(apply(root, size, flush, kind, hash) == Applied::None);
    }
    for (const bool staging : {true, false}) for (const bool power : {false, true}) {
        int points = 0;
        for (at = 0;; ++at) {
            reset(); cut = power;
            if (!staging) CHECK(stage(root, fresh, Kind::Server, flush));
            step = 0; fail_at = at;
            bool threw = false, done = false; Applied r = Applied::None;
            try { if (staging) done = stage(root, fresh, Kind::Server, flush); else r = apply(root, size, flush, kind, hash); } catch (Cut) { threw = true; }
            const bool reached = step > at;
            fail_at = -1;
            if (!threw && !staging) {
                CHECK(r == Applied::Done || r == Applied::Kept);
                CHECK(is(f.main, r == Applied::Done ? fresh : old));
            }
            if (staging) CHECK(is(f.main, old) && is(f.previous, older));
            const auto next = apply(root, size, flush, kind, hash);  // the start after
            CHECK(next != Applied::Unsafe && (is(f.main, old) || is(f.main, fresh)));
            if (staging && !threw && !done) CHECK(is(f.main, old));
            if (is(f.main, fresh)) CHECK(is(f.previous, old));  // the save replaced is always kept
            CHECK(apply(root, size, flush, kind, hash) == Applied::None);
            if (!reached) break;
            ++points;
        }
        printf("%s, %s: %d steps\n", staging ? "stage" : "apply", power ? "power cut" : "failure", points);
        CHECK(points >= 5);
    }
    // The same for a save of several files in folders
    {
        using wiiu::save_archive::File;
        Bytes was, will, before;
        CHECK(wiiu::save_archive::pack({{"main", Bytes(3000, 1)}, {"gone", {1, 2}}, {"d/x", {3}}}, was));
        CHECK(wiiu::save_archive::pack({{"main", Bytes(5000, 2)}, {"d/x", {4}}, {"n/w/y", {5}}}, will));
        CHECK(wiiu::save_archive::pack({{"main", {9}}}, before));
        const std::string target = wiiu::save_sync::sha256(will), first = wiiu::save_sync::sha256(was);
        const auto fresh_start = [&] {
            fail_at = -1; clear(); fs::create_directories(f.secure); fs::create_directories(f.live + "/d"); fs::create_directories(f.live + "/empty");
            put(f.live + "/main", Bytes(3000, 1)); put(f.live + "/gone", {1, 2}); put(f.live + "/d/x", {3}); put(f.previous, before); put(f.secure + "/00001000", Bytes(8, 9)); step = 0;
        };
        const auto kept = [&](const Bytes &b) { Bytes x; return read(f.previous, 0, x) && x == b; };
        at = -1; fresh_start();
        CHECK(apply_archive(root, flush, kind, hash) == Applied::None && folder_holds(f.live, first) && fs::exists(f.secure));
        CHECK(stage(root, will, Kind::Server, flush) && folder_holds(f.live, first));
        CHECK(apply_archive(root, flush, kind, hash) == Applied::Done && kind == Kind::Server && hash == target && folder_holds(f.live, target));
        CHECK(kept(was) && !fs::exists(f.secure) && !fs::exists(f.old) && !fs::exists(f.fresh) && missing(f.next) && missing(f.note) && !fs::exists(f.live + "/gone"));
        CHECK(fs::is_directory(f.live + "/empty"));  // a folder the game made
        CHECK(apply_archive(root, flush, kind, hash) == Applied::None);
        CHECK(stage(root, was, Kind::Previous, flush) && apply_archive(root, flush, kind, hash) == Applied::Done && kind == Kind::Previous && folder_holds(f.live, first) && kept(will));
        for (int damage = 0; damage < 3; ++damage) {
            fresh_start(); CHECK(stage(root, will, Kind::Server, flush));
            if (damage == 0) put(f.next, was); else if (damage == 1) put(f.next, Bytes(1024)); else put(f.note, Bytes(20, 'x'));
            CHECK(apply_archive(root, flush, kind, hash) == Applied::Kept && folder_holds(f.live, first) && missing(f.note) && kept(before) && fs::exists(f.secure));
        }
        for (const bool power : {false, true}) {
            int points = 0;
            for (at = 0;; ++at) {
                fresh_start(); cut = power;
                CHECK(stage(root, will, Kind::Server, flush));
                step = 0; fail_at = at;
                bool threw = false; Applied result = Applied::None;
                try { result = apply_archive(root, flush, kind, hash); } catch (Cut) { threw = true; }
                const bool reached = step > at;
                fail_at = -1;
                if (!threw) CHECK((result == Applied::Done && folder_holds(f.live, target)) || (result == Applied::Kept && folder_holds(f.live, first)));
                const auto next = apply_archive(root, flush, kind, hash);  // the start after
                const bool swapped = folder_holds(f.live, target);
                CHECK(next != Applied::Unsafe && (swapped || folder_holds(f.live, first)));
                CHECK(fs::is_directory(f.live + "/empty"));
                if (swapped) CHECK(kept(was));
                CHECK(apply_archive(root, flush, kind, hash) == Applied::None && missing(f.note));
                if (!reached) break;
                ++points;
            }
            printf("apply files, %s: %d steps\n", power ? "power cut" : "failure", points);
            CHECK(points >= 15);
        }
    }
    clear();
    printf("save swap: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
