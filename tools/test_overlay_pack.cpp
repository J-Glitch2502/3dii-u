// The options menu's pictures from System Settings' Set2.pack, with overlay::pack::make (port/wiiu/mii_picker_pack.cpp) on the PC:
// <Set2.pack> <file out>; writes the texture's bytes and prints how many pictures there were. tools/test_overlay_pack.py runs it.
#include <cstdio>
#include <string>
#include <vector>

#include "overlay_pack.h"

int main(int argc, char **argv) {
    FILE *f = argc > 2 ? fopen(argv[1], "rb") : nullptr;
    if (!f) return 2;
    std::vector<uint8_t> la(overlay::pack::kBytes);
    overlay::art::draw_own(la.data());
    std::string error;
    unsigned long long read = 0;
    const int placed = overlay::pack::make(
        [&](uint32_t at, uint32_t n, std::vector<uint8_t> &out) {
            out.resize(n);
            read += n;
            return !fseek(f, (long)at, SEEK_SET) && fread(out.data(), 1, n, f) == n;
        },
        la.data(), error);
    fclose(f);
    if (!(f = fopen(argv[2], "wb")) || fwrite(la.data(), 1, la.size(), f) != la.size() || fclose(f)) return 1;
    std::printf("%d pictures, %llu bytes read, error: %s\n", placed, read, error.c_str());
}
