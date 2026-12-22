#pragma once
// The pictures of amiibo Settings' Mii picker, made in the game from the console's own copy of amiibo Settings: what builder/miipicker.py
// makes on the PC, so the player adds nothing to the Builder. Made once, kept on the SD card (fs:/vol/external01/3dii-u/miipicker), and
// read from there as the list opens. Nothing of amiibo Settings is in the repository or in the title.
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mii_picker_pack {

using Picture = std::pair<std::string, std::vector<uint8_t>>;  // its name (as k_ms_pictures has them) and the .tex (VCT1, RGBA8)

// the pictures from amiibo Settings' content/arcmain/main.cbarc.cmp, as miipicker.parts puts them together; false and why if it can't be read
bool make(const uint8_t *archive, size_t size, std::vector<Picture> &out, std::string &error);

#ifdef __WIIU__
inline constexpr char folder[] = "fs:/vol/external01/3dii-u/miipicker";
// (any thread) the pictures in `folder`, made from the console's amiibo Settings if they aren't there yet; false if there's no amiibo Settings
// to read or it can't be read (the list keeps its plain look). Takes a while only the first time.
bool ready();
#endif

}  // namespace mii_picker_pack
