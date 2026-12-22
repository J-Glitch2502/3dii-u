// Another save put in the place of the game's file "main", or of all its files (apply_archive), for save_sync.cpp. Nothing is replaced while the game runs, which would write over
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
    std::string main, next, note, previous, secure, live, fresh, old;  // the last three are folders
    explicit Files(const std::string &root)
        : main(root + "/savedata/main"), next(root + "/3dssavesync-next.sav"), note(root + "/3dssavesync-next.txt"),
          previous(root + "/3dssavesync-previous.sav"), secure(root + "/savedata.secure"),
          live(root + "/savedata"), fresh(root + "/3dssavesync-new"), old(root + "/3dssavesync-old") {}
};

// The whole file, only if it is of this size (0: any). error: errno, or 0 if it was there but not as expected
inline bool read(const std::string &path, size_t size, Bytes &out, int *error = nullptr, long long *length = nullptr) {
    errno = 0;
    const int fd = open(path.c_str(), O_RDONLY | binary);
    if (error) *error = fd < 0 ? errno : 0;
    if (fd < 0) return false;
    struct stat st {};
    const long long there = !fstat(fd, &st) ? (long long)st.st_size : -1;
    if (length) *length = there;
    if (!size && there > 0 && there <= (long long)save_archive::max_size) size = (size_t)there;
    bool ok = size && there == (long long)size;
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

// What was chosen, from its note. None: nothing was; Kept: the note is no good
inline Applied read_note(const Files &f, Kind &kind, std::string &hash) {
    constexpr size_t head = 12, whole = head + 2 + 64 + 1;
    Bytes b;
    int error = 0;
    const bool readable = read(f.note, whole, b, &error);
    if (error == ENOENT) return Applied::None;
    const std::string note(b.begin(), b.end());
    if (!readable || note.compare(0, head, "3DIIU-SWAP1\n") || (note[head] != 'S' && note[head] != 'P') || !save_sync::hash_valid(note.substr(head + 2, 64))) return Applied::Kept;
    kind = (Kind)note[head];
    hash = note.substr(head + 2, 64);
    return Applied::Done;
}

inline Applied apply(const std::string &root, size_t size, const Flush &flush, Kind &kind, std::string &hash) {
    const Files f(root);
    const Applied chosen = read_note(f, kind, hash);
    if (chosen == Applied::None) return chosen;
    const bool valid = chosen == Applied::Done;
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

// The same for a save of several files. They can't be swapped one by one, so the new save is made whole in a folder of its own, and the
// folders change places. The folders the game made stay, even empty: an archive doesn't tell of them, and a game may count on them.
enum class Folder { Missing, There, Unknown };
inline Folder folder(const std::string &path) {
    std::error_code ec;
    const auto st = std::filesystem::status(path, ec);
    if (st.type() == std::filesystem::file_type::not_found) return Folder::Missing;
    return !ec && st.type() == std::filesystem::file_type::directory ? Folder::There : Folder::Unknown;
}
inline bool clear(const std::string &path) {
    if (!SAVE_SWAP_STEP("clear")) return false;
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
    return !ec;
}
inline bool pack_folder(const std::string &path, Bytes &out, std::vector<std::string> *folders = nullptr) {
    std::vector<save_archive::File> files;
    std::vector<std::string> found;
    std::string why;
    if (folder(path) != Folder::There || !save_archive::read_tree(path, files, found, why) || !save_archive::pack(std::move(files), out)) return false;
    if (folders) *folders = std::move(found);
    return true;
}
inline bool folder_holds(const std::string &path, const std::string &hash) {
    Bytes b;
    return pack_folder(path, b) && save_sync::sha256(b) == hash;
}
inline bool make_folder(const std::string &path, const std::vector<std::string> &folders, const std::vector<save_archive::File> &files) {
    namespace fs = std::filesystem;
    if (!clear(path) || !SAVE_SWAP_STEP("mkdir")) return false;
    std::error_code ec;
    fs::create_directories(path, ec);
    for (const auto &d : folders) if (!ec) fs::create_directories(path + "/" + d, ec);
    for (const auto &file : files) {
        if (ec) return false;
        fs::create_directories(fs::path(path + "/" + file.path).parent_path(), ec);
        if (ec || !write(path + "/" + file.path, file.data)) return false;
    }
    return !ec;
}

inline Applied apply_archive(const std::string &root, const Flush &flush, Kind &kind, std::string &hash) {
    const Files f(root);
    const Applied chosen = read_note(f, kind, hash);
    const auto forget = [&] { drop(f.note); drop(f.next); flush(); clear(f.fresh); clear(f.old); flush(); };  // the note first: the rest is nothing without it
    if (chosen == Applied::None) {
        if (folder(f.old) == Folder::There && folder(f.live) == Folder::Missing) return move(f.old, f.live) && flush() ? Applied::Kept : Applied::Unsafe;
        return chosen;
    }
    const auto keep = [&] {
        const Folder live = folder(f.live);
        if (live == Folder::Unknown || (live == Folder::Missing && !(move(f.old, f.live) && flush()))) return Applied::Unsafe;
        forget();
        return Applied::Kept;
    };
    if (chosen != Applied::Done) return keep();
    const auto put_in = [&] {
        if ((move(f.fresh, f.live) && flush()) || folder_holds(f.live, hash)) return forget(), Applied::Done;
        return keep();
    };
    const Folder live = folder(f.live);
    if (live == Folder::Unknown) return Applied::Unsafe;
    if (live == Folder::Missing) return folder_holds(f.fresh, hash) ? put_in() : keep();  // cut between the two moves
    Bytes current, next;
    std::vector<std::string> folders;
    std::vector<save_archive::File> files;
    if (!pack_folder(f.live, current, &folders)) return keep();
    if (save_sync::sha256(current) == hash) return forget(), Applied::Done;
    if (!read(f.next, 0, next) || save_sync::sha256(next) != hash || !save_archive::unpack(next, files) || !save_archive::has_data(files)) return keep();
    if (!clear(f.old) || !make_folder(f.fresh, folders, files) || !flush() || !folder_holds(f.fresh, hash)) return keep();
    if (!write(f.previous, current) || !flush() || !holds(f.previous, current.size(), save_sync::sha256(current))) return keep();
    if (!clear(f.secure) || !flush()) return keep();  // as above
    if (!move(f.live, f.old) || !flush()) return keep();
    return put_in();
}
}  // namespace wiiu::save_swap
