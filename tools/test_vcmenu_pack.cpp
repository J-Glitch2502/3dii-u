// Makes the DS Virtual Console menu's pack with port/wiiu/vcmenu_pack.cpp on the PC: <a menu's folder (content/0010)> <folder out>;
// prints what it made, or why it couldn't. tools/test_vcmenu_pack.py gives it a made-up menu and compares with builder/vcmenu.py.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include "vcmenu_pack.h"

namespace fs = std::filesystem;

static fs::path u8(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }
static std::string text(const fs::path &p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

struct DiskSource : vcmenu_pack::Source {
    fs::path root;
    bool list(const std::string &folder, std::vector<Entry> &out) override {
        std::error_code e;
        for (const auto &d : fs::directory_iterator(root / u8(folder), e)) out.push_back({text(d.path().filename()), d.is_directory()});
        return !e;
    }
    bool read(const std::string &file, std::vector<uint8_t> &out) override {
        out.clear();
        FILE *f = _wfopen((root / u8(file)).c_str(), L"rb");
        if (!f) return false;
        uint8_t part[65536];
        for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) out.insert(out.end(), part, part + n);
        fclose(f);
        return true;
    }
};

struct DiskSink : vcmenu_pack::Sink {
    fs::path root;
    FILE *f = nullptr;
    bool begin(const std::string &file) override {
        const fs::path p = root / u8(file);
        std::error_code e;
        fs::create_directories(p.parent_path(), e);
        return (f = _wfopen(p.c_str(), L"wb")) != nullptr;
    }
    bool write(const void *data, size_t size) override { return f && fwrite(data, 1, size, f) == size; }
    bool end() override {
        const bool ok = f && fclose(f) == 0;
        f = nullptr;
        return ok;
    }
};

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    DiskSource from;
    DiskSink to;
    from.root = u8(argv[1]);
    to.root = u8(argv[2]);
    std::string error, told;
    const auto t0 = std::chrono::steady_clock::now();
    if (!vcmenu_pack::make(from, to, error, told)) {
        printf("error: %s\n", error.c_str());
        return 0;
    }
    printf("made %s in %lld ms\n", told.c_str(),
           (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    return 0;
}
