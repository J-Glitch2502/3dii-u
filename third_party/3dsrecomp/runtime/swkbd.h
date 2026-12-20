// The 3DS software keyboard applet, typed on the Mac's keyboard: services/apt.cpp holds the game's request
// until the player confirms or cancels; menu.mm draws the text field and takes the keys (no kernel types here,
// so Objective-C++ files can include it).
#pragma once
#include <algorithm>
#include <string>
#include <string_view>

namespace swkbd {
struct Request {
    std::string hint, initial;  // UTF-8
    std::string ok, cancel;     // button labels the game set ("" for the defaults)
    int max_len = 0;            // in UTF-16 units (0: no limit)
    int max_digits = 0;         // with `digits_limited`
    bool numpad = false, password = false, multiline = false, can_cancel = false;
    bool digits_limited = false, no_at = false, no_percent = false, no_backslash = false;
    int valid = 0;              // 0 anything, 1 not empty, 2 not empty or blank, 3 not blank, 4 fixed length
    bool refused = false;       // the game took a look at the last text and wants another; `initial` is that text, `hint` why
    unsigned serial = 0;        // changes with every request
};
inline int utf16_units(std::string_view text) {
    int units = 0;
    for (unsigned char c : text)
        if ((c & 0xc0) != 0x80) units += c >= 0xf0 ? 2 : 1;
    return units;
}

inline bool confirmable(const Request &request, std::string_view text) {
    const int units = utf16_units(text);
    if (request.max_len > 0 && units > request.max_len) return false;
    if ((request.no_at && text.find('@') != text.npos) ||
        (request.no_percent && text.find('%') != text.npos) ||
        (request.no_backslash && text.find('\\') != text.npos)) return false;
    if (request.digits_limited && std::count_if(text.begin(), text.end(), [](char c) {
        return c >= '0' && c <= '9';
    }) > request.max_digits) return false;
    switch (request.valid) {
    case 1: return !text.empty();
    case 2: return text.find_first_not_of(" \t\n\v\f\r") != text.npos;
    case 3: return text.empty() || text.find_first_not_of(" \t\n\v\f\r") != text.npos;
    case 4: return units == request.max_len;
    default: return true;
    }
}

// A text the game takes, for when there is no keyboard to ask the player with
inline std::string stand_in(const Request &request) {
    if (confirmable(request, request.initial)) return request.initial;
    const size_t most = request.max_len > 0 ? request.max_len : 63;
    for (const std::string &text : {std::string("Player").substr(0, request.numpad ? 0 : most), std::string("1"), std::string(),
                                    std::string(most, request.numpad ? '1' : 'A')})
        if (confirmable(request, text) && !(text.empty() && request.valid != 3)) return text;
    return request.initial;
}

bool pending(Request *out);                       // (any thread) a request waits for the player
void finish(const std::string &text, bool ok);    // (host thread, kernel lock not held) confirm or cancel
}  // namespace swkbd
