// Makes the Mii picker's pictures with port/wiiu/mii_picker_pack.cpp on the PC: <amiibo Settings' main.cbarc.cmp> <folder out>; writes
// <name>.tex for each, or prints why it couldn't. tools/test_mii_picker_pack.py gives it a made-up archive and compares with builder/miipicker.py.
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
#include "mii_picker_pack.h"

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    std::vector<uint8_t> archive;
    if (FILE *f = fopen(argv[1], "rb")) {
        uint8_t part[65536];
        for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) archive.insert(archive.end(), part, part + n);
        fclose(f);
    }
    std::vector<mii_picker_pack::Picture> pictures;
    std::string error;
    const auto t0 = std::chrono::steady_clock::now();
    if (!mii_picker_pack::make(archive.data(), archive.size(), pictures, error)) {
        printf("error: %s\n", error.c_str());
        return 0;
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    for (const auto &p : pictures) {
        FILE *f = fopen((std::string(argv[2]) + "/" + p.first + ".tex").c_str(), "wb");
        if (!f || fwrite(p.second.data(), 1, p.second.size(), f) != p.second.size()) return 1;
        fclose(f);
    }
    printf("made %zu in %lld ms\n", pictures.size(), (long long)ms);
    return 0;
}
