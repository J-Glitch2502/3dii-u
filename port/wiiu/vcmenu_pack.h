#pragma once
// The DS Virtual Console menu's pack (builder/vcmenu.py's format: data.lua, scripts/, tex/, snd/), made in the game from a DS Virtual
// Console title installed on the console, so the player adds nothing to the Builder. Made once, in the background, kept on the SD card
// (fs:/vol/external01/3dii-u/vcmenu), and read from there. Nothing of the menu is in the repository or in the title.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vcmenu_pack {

// where the menu's files come from: paths below its root (content/0010), '/' between folders, "" for the root itself
struct Source {
    struct Entry {
        std::string name;
        bool folder;
    };
    virtual ~Source() = default;
    virtual bool list(const std::string &folder, std::vector<Entry> &out) = 0;
    virtual bool read(const std::string &file, std::vector<uint8_t> &out) = 0;
};
// where the pack goes: files below its root, in parts; folders are made as they're needed
struct Sink {
    virtual ~Sink() = default;
    virtual bool begin(const std::string &file) = 0;
    virtual bool write(const void *data, size_t size) = 0;
    virtual bool end() = 0;
};

// the pack of the menu in `from`, as vcmenu.pack makes it (its pictures compressed by our own encoder, so a shade apart in places);
// false and why if it can't be. A summary of what was made in `told`.
bool make(Source &from, Sink &to, std::string &error, std::string &told);

#ifdef __WIIU__
inline constexpr char folder[] = "fs:/vol/external01/3dii-u/vcmenu";
inline constexpr char wanted[] = "fs:/vol/content/vcmenu.console";  // the Builder's word that the menu is to come from the console
bool ready();  // the pack on the SD card is whole
void start();  // (once) makes it in the background, from a DS Virtual Console title on the console, if it isn't ready
bool made();   // the background's pack is done and whole (after start)
#endif

}  // namespace vcmenu_pack
