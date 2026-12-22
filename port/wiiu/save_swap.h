// Another save put in the place of the game's file "main", for save_sync.cpp. Nothing is replaced while the game runs, which would write over
// it: stage() leaves the new save beside the old one, and apply() swaps them at the next start, before the game opens anything.
// The old save is kept as "previous", and a power cut at any step leaves the old save or the new one, whole.
#pragma once
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fcntl.h>
#include <functional>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "save_sync.h"

namespace wiiu::save_swap {
using save_sync::Bytes;
using Flush = std::function<bool()>;
enum class Kind { Server = 'S', Previous = 'P' };
enum class Applied { None, Done, Kept, Unsafe };  // Unsafe: the game has no save in place, and must not start and make a new one

#ifdef SAVE_SWAP_TEST
inline std::function<bool(const char *)> permit;  // false: this step fails; it may throw, as a power cut
#define SAVE_SWAP_STEP(name) (!permit || permit(name))
#else
#define SAVE_SWAP_STEP(name) true
#endif
#ifdef O_BINARY
inline constexpr int binary = O_BINARY;
#else
inline constexpr int binary = 0;
#endif

struct Files {
    std::string main, next, note, previous, secure;
    explicit Files(const std::string &root)
        : main(root + "/savedata/main"), next(root + "/3dssavesync-next.sav"), note(root + "/3dssavesync-next.txt"),
          previous(root + "/3dssavesync-previous.sav"), secure(root + "/savedata.secure") {}
};

// The whole file, only if it is of this size. error: errno, or 0 if it was there but not as expected
inline bool read(const std::string &path, size_t size, Bytes &out, int *error = nullptr, long long *length = nullptr) {
    errno = 0;
    const int fd = open(path.c_str(), O_RDONLY | binary);
    if (error) *error = fd < 0 ? errno : 0;
    if (fd < 0) return false;
    struct stat st {};
    const long long there = !fstat(fd, &st) ? (long long)st.st_size : -1;
    if (length) *length = there;
    bool ok = there == (long long)size;
    if (ok) {
        out.resize(size);
        size_t done = 0;
        while (done < size) {
            const auto n = ::read(fd, out.data() + done, size - done);
            if (n <= 0) break;
            done += (size_t)n;
        }
        ok = done == size;
    }
    close(fd);
    return ok;
}
inline bool missing(const std::string &path) {
    errno = 0;
    const int fd = open(path.c_str(), O_RDONLY | binary);
    if (fd >= 0) close(fd);
    return fd < 0 && errno == ENOENT;
}
inline bool drop(const std::string &path) {
    return SAVE_SWAP_STEP("drop") && (!unlink(path.c_str()) || errno == ENOENT);
}
inline bool move(const std::string &from, const std::string &to) { return SAVE_SWAP_STEP("move") && !rename(from.c_str(), to.c_str()); }
inline bool write(const std::string &path, const Bytes &data) {
    if (!drop(path) || !SAVE_SWAP_STEP("write")) return false;
    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | binary, 0660);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < data.size()) {
        const auto n = ::write(fd, data.data() + done, data.size() - done);
        if (n <= 0) break;
        done += (size_t)n;
    }
    return !close(fd) && done == data.size();
}
inline bool holds(const std::string &path, size_t size, const std::string &hash) {
    Bytes b;
    return read(path, size, b) && save_sync::sha256(b) == hash;
}

inline bool stage(const std::string &root, const Bytes &save, Kind kind, const Flush &flush) {
    const Files f(root);
    const std::string hash = save_sync::sha256(save), note = std::string("3DIIU-SWAP1\n") + (char)kind + "\n" + hash + "\n";
    // the note is written last: without it, the save beside is nothing
    if (drop(f.note) && write(f.next, save) && flush() && holds(f.next, save.size(), hash) && write(f.note, Bytes(note.begin(), note.end())) && flush()) return true;
    drop(f.note);
    drop(f.next);
    flush();
    return false;
}

inline Applied apply(const std::string &root, size_t size, const Flush &flush, Kind &kind, std::string &hash) {
    const Files f(root);
    constexpr size_t head = 12, whole = head + 2 + 64 + 1;
    Bytes b;
    int error = 0;
    const bool readable = read(f.note, whole, b, &error);
    if (error == ENOENT) return Applied::None;
    const std::string note(b.begin(), b.end());
    const bool valid = readable && !note.compare(0, head, "3DIIU-SWAP1\n") && (note[head] == 'S' || note[head] == 'P') && save_sync::hash_valid(note.substr(head + 2, 64));
    if (valid) kind = (Kind)note[head], hash = note.substr(head + 2, 64);
    const auto forget = [&] { drop(f.note); drop(f.next); flush(); };
    const auto keep = [&] {  // the old save, put back if it had been moved
        if (missing(f.main) && !(move(f.previous, f.main) && flush())) return Applied::Unsafe;
        forget();
        return Applied::Kept;
    };
    if (!valid) return keep();
    if (!holds(f.next, size, hash)) {
        if (!holds(f.main, size, hash)) return keep();
        forget();  // the swap was done, and cut before it was noted
        return Applied::Done;
    }
    // The old save's secure values would make the game refuse another one. They are the game's to make again, and it takes a save without any.
    std::error_code ec;
    if (!SAVE_SWAP_STEP("secure")) return keep();
    std::filesystem::remove_all(f.secure, ec);
    if (ec || !flush()) return keep();
    if (!missing(f.main) && (!drop(f.previous) || !move(f.main, f.previous) || !flush())) return keep();
    if (!move(f.next, f.main) || !flush()) {
        if (holds(f.main, size, hash)) return forget(), Applied::Done;
        return keep();
    }
    forget();
    return Applied::Done;
}
}  // namespace wiiu::save_swap
