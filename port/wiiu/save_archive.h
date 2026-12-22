// The whole save of a game as one file, the way 3dssavesync keeps every 3DS game but the Pokemon ones (its ADR 0028): a ustar that is always
// the same bytes for the same files, so that a 3DS, a PC and this console give a save the same hash. Also the folder it is read from and written to.
#pragma once
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace wiiu::save_archive {
using Bytes = std::vector<unsigned char>;
struct File { std::string path; Bytes data; };
inline constexpr size_t block = 512, max_size = 4 << 20;  // 3dssavesync takes 16 MB; the game is still in memory here
inline constexpr int max_depth = 8;

// Relative, no "." or "..", 100 bytes at most. The 3DS app takes only plain ASCII names, so another one would never leave this console.
inline bool path_ok(const std::string &p) {
    if (p.empty() || p.size() > 100) return false;
    for (const unsigned char c : p) if (c < 0x20 || c > 0x7E || c == '\\') return false;
    for (size_t at = 0; at <= p.size();) {
        const size_t end = std::min(p.find('/', at), p.size());
        const std::string part = p.substr(at, end - at);
        if (part.empty() || part == "." || part == "..") return false;
        at = end + 1;
    }
    return true;
}
inline void octal(unsigned char *field, size_t len, uint64_t v) {
    field[--len] = 0;
    while (len--) field[len] = (unsigned char)('0' + (v & 7)), v >>= 3;
}
inline long long octal_value(const unsigned char *p, size_t len) {
    while (len && !p[len - 1]) --len;
    if (!len) return -1;
    long long v = 0;
    for (size_t i = 0; i < len; ++i) {
        if (p[i] < '0' || p[i] > '7') return -1;
        v = v * 8 + (p[i] - '0');
    }
    return v;
}
inline unsigned header_sum(const unsigned char *h) {
    unsigned sum = 0;
    for (size_t i = 0; i < block; ++i) sum += i >= 148 && i < 156 ? ' ' : h[i];
    return sum;
}
inline size_t padded(size_t n) { return (n + block - 1) / block * block; }
inline bool zero(const unsigned char *p, size_t n) { return std::all_of(p, p + n, [](unsigned char c) { return !c; }); }

inline bool pack(std::vector<File> files, Bytes &out) {
    std::sort(files.begin(), files.end(), [](const File &a, const File &b) { return a.path < b.path; });
    size_t total = 2 * block;
    for (size_t i = 0; i < files.size(); ++i) {
        if (!path_ok(files[i].path) || (i && files[i - 1].path == files[i].path)) return false;
        total += block + padded(files[i].data.size());
        if (total > max_size) return false;
    }
    out.assign(total, 0);
    unsigned char *h = out.data();
    for (const auto &f : files) {
        memcpy(h, f.path.data(), f.path.size());
        octal(h + 100, 8, 0644);
        octal(h + 108, 8, 0);
        octal(h + 116, 8, 0);
        octal(h + 124, 12, f.data.size());
        octal(h + 136, 12, 0);
        h[156] = '0';
        memcpy(h + 257, "ustar", 6);
        memcpy(h + 263, "00", 2);
        octal(h + 329, 8, 0);
        octal(h + 337, 8, 0);
        octal(h + 148, 7, header_sum(h));
        h[155] = ' ';
        if (!f.data.empty()) memcpy(h + block, f.data.data(), f.data.size());
        h += block + padded(f.data.size());
    }
    return true;
}

// Only what pack() makes is taken: anything else is a damaged save. Packing it again must give the same bytes, which checks what no field here does.
inline bool unpack(const Bytes &in, std::vector<File> &out) {
    out.clear();
    if (in.size() > max_size) return false;
    for (size_t at = 0; at <= in.size() && in.size() - at >= block;) {
        const unsigned char *h = in.data() + at;
        if (zero(h, block)) {
            Bytes again;
            return in.size() - at == 2 * block && pack(out, again) && again == in;
        }
        const auto *end = (const unsigned char *)memchr(h, 0, 100);
        const long long size = octal_value(h + 124, 11);
        File f{std::string((const char *)h, end ? (size_t)(end - h) : 100), {}};
        at += block;
        if (!path_ok(f.path) || size < 0 || (unsigned long long)size > in.size() - at) return false;
        f.data.assign(in.begin() + (std::ptrdiff_t)at, in.begin() + (std::ptrdiff_t)(at + (size_t)size));
        at += padded((size_t)size);
        out.push_back(std::move(f));
    }
    return false;
}

// Every file and folder under dir. why: what stopped it, for the menu
inline bool read_tree(const std::string &dir, std::vector<File> &files, std::vector<std::string> &folders, std::string &why,
                      const std::string &under = "", int depth = 0) {
    namespace fs = std::filesystem;
    if (depth > max_depth) return why = "This save has too many folders inside each other.", false;
    std::error_code ec;
    fs::directory_iterator it(under.empty() ? dir : dir + "/" + under, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const std::string path = (under.empty() ? "" : under + "/") + it->path().filename().string();
        if (!path_ok(path)) return why = "A file of this save has a name 3dssavesync does not take.", false;
        std::error_code kind;
        if (it->is_directory(kind)) {
            folders.push_back(path);
            if (!read_tree(dir, files, folders, why, path, depth + 1)) return false;
            continue;
        }
        if (kind) return why = "The save could not be read (error " + std::to_string(kind.value()) + ").", false;
#ifdef O_BINARY
        const int fd = open((dir + "/" + path).c_str(), O_RDONLY | O_BINARY);
#else
        const int fd = open((dir + "/" + path).c_str(), O_RDONLY);
#endif
        if (fd < 0) return why = "The save could not be opened (error " + std::to_string(errno) + ").", false;
        struct stat st {};
        size_t total = 0;
        for (const auto &f : files) total += block + padded(f.data.size());
        const bool known = !fstat(fd, &st) && st.st_size >= 0;
        if (!known || (unsigned long long)st.st_size > max_size - std::min(max_size, total)) {
            close(fd);
            return why = known ? "This save is too large to be shared from the Wii U." : "The save could not be read.", false;
        }
        File f{path, Bytes((size_t)st.st_size)};
        size_t done = 0;
        while (done < f.data.size()) {
            const auto n = ::read(fd, f.data.data() + done, f.data.size() - done);
            if (n <= 0) break;
            done += (size_t)n;
        }
        close(fd);
        if (done != f.data.size()) return why = "The save could not be read whole.", false;
        files.push_back(std::move(f));
    }
    if (ec) return why = "The save could not be read (error " + std::to_string(ec.value()) + ").", false;
    return true;
}

// A Game Boy game's own save, which 3dssavesync keeps under another key and another form
inline bool virtual_console(const std::vector<File> &files) {
    bool sram = false;
    for (const auto &f : files) {
        if (f.path == "sav.dat") sram = true;
        else if (f.path != "SecureValue" && f.path.compare(0, 3, "rsm")) return false;
    }
    return sram;
}
inline bool has_data(const std::vector<File> &files) {
    return std::any_of(files.begin(), files.end(), [](const File &f) { return !zero(f.data.data(), f.data.size()); });
}
}  // namespace wiiu::save_archive
