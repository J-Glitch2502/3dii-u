#pragma once
// The options menu's icons, arrows and buttons as the Wii U's System Settings has them, taken from the console's own copy: made once, in the
// background as a game starts, and kept on the SD card (fs:/vol/external01/3dii-u/overlay). Without them the menu has its own drawings
// (overlay_art.h). Nothing of System Settings is in the repository or in the title.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "overlay_art.h"

namespace overlay::pack {
// n bytes of the archive from `at`; false if they can't be had
using Read = std::function<bool(uint32_t at, uint32_t n, std::vector<uint8_t> &out)>;

// System Settings' pictures (content/Common/Package/Set2.pack) over our own drawings in la (art::kBytes): how many of them there were. What
// can't be read keeps our drawing, and error says why the first couldn't.
int make(const Read &read, uint8_t *la, std::string &error);

#ifdef __WIIU__
void prepare();              // (a thread that may wait on the card) makes the pictures if they aren't on the SD card yet
bool load(uint8_t *la);      // the pictures from the SD card, art::kBytes; false if there are none (yet)
bool ready();                // prepare has been through, whatever came of it
#endif
}  // namespace overlay::pack
