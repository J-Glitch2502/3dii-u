// The game's save sent to a 3dssavesync server (https://github.com/programgames/3dssavesync) from the options menu, and the
// server's put in its place (save_swap.h). The menu shows both first. The server keeps every version it is given.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "save_archive.h"

namespace wiiu::save_sync {
using Bytes = std::vector<unsigned char>;

// The Pokemon games' save is the one file "main", which 3dssavesync keeps as it is under 3DS-<title ID>: Layout tells it apart, and where the
// menu finds what it shows (PKHeX's SaveBlockAccessor 6XY, 6AO, 7SM and 7USUM). Every other game's is all its files, as one archive under
// 3DSA-<title ID> (save_archive.h).
struct Layout { size_t size, play, status, name, money; };
struct Game {
    uint64_t id;
    const Layout *layout;  // null: an archive
    bool tried;            // on a console. The menu says so of the others.
    bool archive() const { return !layout; }
};
inline constexpr Layout xy{0x65600, 0x1800, 0x14000, 0x48, 0x4208}, oras{0x76000, 0x1800, 0x14000, 0x48, 0x4208},
    sm{0x6BE00, 0x40C00, 0x1200, 0x38, 0x4004}, usum{0x6CC00, 0x41000, 0x1400, 0x38, 0x4404};
inline constexpr Game pokemon[] = {
    {0x0004000000055D00ull, &xy, false}, {0x0004000000055E00ull, &xy, false},      // X, Y
    {0x000400000011C400ull, &oras, false}, {0x000400000011C500ull, &oras, false},  // Omega Ruby, Alpha Sapphire
    {0x0004000000164800ull, &sm, false}, {0x0004000000175E00ull, &sm, false},      // Sun, Moon
    {0x00040000001B5000ull, &usum, true}, {0x00040000001B5100ull, &usum, false},   // Ultra Sun, Ultra Moon
};
// Super Mario Maker's saves are tied to one console: 3dssavesync leaves them alone
inline constexpr uint64_t left_out[] = {0x00040000001A0300ull, 0x00040000001A0400ull, 0x00040000001A0500ull, 0x00040000001BB800ull};
constexpr std::optional<Game> game(uint64_t id) {
    if (id >> 32 != 0x00040000) return {};
    for (const auto i : left_out) if (i == id) return {};
    for (const auto &g : pokemon) if (g.id == id) return g;
    return Game{id, nullptr, false};
}
inline std::string key(const Game &g) {
    char s[24];
    snprintf(s, sizeof s, "%s-%016llX", g.archive() ? "3DSA" : "3DS", (unsigned long long)g.id);
    return s;
}

// What the menu tells of a save, read from the save itself. An archive only tells how many files it holds.
struct Info {
    bool there = false, known = false;  // known: it reads as a save of this game
    std::string trainer, saved;
    unsigned id = 0, hours = 0, minutes = 0, money = 0, files = 0;
    int digits = 6;  // of the trainer's number
    size_t bytes = 0;
};
inline Info read_info(const Game &g, const Bytes &b) {
    Info o;
    o.there = !b.empty();
    if (g.archive()) {
        std::vector<save_archive::File> files;
        o.known = o.there && save_archive::unpack(b, files) && save_archive::has_data(files);
        o.files = (unsigned)files.size();
        for (const auto &f : files) o.bytes += f.data.size();
        return o;
    }
    const Layout &l = *g.layout;
    if (b.size() != l.size || memcmp(&b[l.size - 0x1F0], "FEEB", 4)) return o;
    const auto u16 = [&](size_t at) { return (unsigned)(b[at] | b[at + 1] << 8); };
    const auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
    for (size_t at = l.status + l.name; at < l.status + l.name + 0x1A; at += 2) {
        const unsigned c = u16(at);
        if (!c) break;
        if (c < 0x80) o.trainer += (char)c;
        else if (c < 0x800) o.trainer += {(char)(0xC0 | c >> 6), (char)(0x80 | (c & 63))};
        else o.trainer += {(char)(0xE0 | c >> 12), (char)(0x80 | (c >> 6 & 63)), (char)(0x80 | (c & 63))};
    }
    const bool six_digits = l.name == 0x38;  // from Sun and Moon on
    o.digits = six_digits ? 6 : 5;
    o.id = six_digits ? u32(l.status) % 1000000 : u16(l.status);
    o.hours = u16(l.play);
    o.minutes = b[l.play + 2];
    const unsigned d = u32(l.play + 4);
    char s[40];
    snprintf(s, sizeof s, "%04u-%02u-%02u %02u:%02u", d & 0xFFF, d >> 12 & 15, d >> 16 & 31, d >> 21 & 31, d >> 26);
    o.saved = s;
    o.money = u32(l.money);
    o.known = !o.trainer.empty();
    return o;
}

enum class Verdict { NoServer, Same, ConsoleNewer, ServerNewer, Different };
// base: the save both last had in common, or empty
inline Verdict compare(const std::string &local, const std::string &server, const std::string &base) {
    if (server.empty()) return Verdict::NoServer;
    if (server == local) return Verdict::Same;
    if (!base.empty() && server == base) return Verdict::ConsoleNewer;
    if (!base.empty() && local == base) return Verdict::ServerNewer;
    return Verdict::Different;
}

// The menu's page on both saves. The storage thread fills it, then opens it; the menu closes it.
enum Line { SendLine, LoadLine, PutBackLine, BackLine, Lines };
struct Page {
    Info console, server, previous;
    Verdict verdict = Verdict::NoServer;
    std::string origin;  // the server's version: from which device, and when
    bool can[Lines] = {false, false, false, true};
    bool send_asks = false;  // sending replaces a save this console never had
    bool archive = false, tried = false;  // of the game
};
inline std::atomic<bool> page_open{false}, restart_due{false};
inline std::atomic<int> page_line{0};
inline std::mutex page_m;
inline Page page_data;
inline Page page() { std::lock_guard<std::mutex> lock(page_m); return page_data; }
inline const char *verdict_text(Verdict v) {
    switch (v) {
    case Verdict::NoServer: return "The server has no save for this game yet.";
    case Verdict::Same: return "Both are the same save.";
    case Verdict::ConsoleNewer: return "The Wii U save follows the server's: you can send it.";
    case Verdict::ServerNewer: return "The server's save follows the Wii U's: you can load it.";
    default: return "Two different saves: choose which one to keep.";
    }
}
inline std::string ago(long long s) {
    if (s < 0) return "";
    if (s < 60) return "just now";
    if (s < 3600) return std::to_string(s / 60) + " min ago";
    if (s < 86400) return std::to_string(s / 3600) + " h ago";
    return std::to_string(s / 86400) + (s < 172800 ? " day ago" : " days ago");
}

struct Config { std::string url, token; };
// 3dssavesync's own config.ini, as its PC program writes it for the 3DS: "url" and "jeton" are the lines that matter here
inline bool parse_config(const std::string &text, Config &out) {
    Config c;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.starts_with("url=")) c.url = line.substr(4);
        else if (line.starts_with("jeton=")) c.token = line.substr(6);
    }
    while (!c.url.empty() && c.url.back() == '/') c.url.pop_back();
    if (c.url.empty() || c.token.empty()) return false;
    out = c;
    return true;
}

inline std::string sha256(const Bytes &in) {
    static constexpr uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
        0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
        0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
        0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
        0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    const auto rot = [](uint32_t x, int n) { return x >> n | x << (32 - n); };
    Bytes tail(in.begin() + in.size() / 64 * 64, in.end());
    tail.push_back(0x80);
    while (tail.size() % 64 != 56) tail.push_back(0);
    for (int i = 7; i >= 0; --i) tail.push_back((unsigned char)((uint64_t)in.size() * 8 >> (8 * i)));
    const auto block = [&](const unsigned char *p) {
        uint32_t w[64], v[8];
        for (int i = 0; i < 16; ++i) w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
        for (int i = 16; i < 64; ++i)
            w[i] = w[i - 16] + w[i - 7] + (rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ w[i - 15] >> 3) + (rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, h, sizeof v);
        for (int i = 0; i < 64; ++i) {
            const uint32_t a = v[7] + (rot(v[4], 6) ^ rot(v[4], 11) ^ rot(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
            const uint32_t b = (rot(v[0], 2) ^ rot(v[0], 13) ^ rot(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 7 * sizeof *v);
            v[4] += a;
            v[0] = a + b;
        }
        for (int i = 0; i < 8; ++i) h[i] += v[i];
    };
    for (size_t at = 0; at + 64 <= in.size(); at += 64) block(in.data() + at);
    for (size_t at = 0; at < tail.size(); at += 64) block(tail.data() + at);
    char s[65];
    for (int i = 0; i < 8; ++i) snprintf(s + 8 * i, 9, "%08x", (unsigned)h[i]);
    return s;
}
inline bool hash_valid(const std::string &s) { return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos; }

// A PUT's answer. status 0: the server wasn't reached, and error says why. hash: the server's current version, from its ETag.
struct Reply { long status = 0; std::string hash, error; };
// expected: the hash the server must hold for the save to be taken; empty: it must hold none
using Put = std::function<Reply(const Bytes &, const std::string &expected)>;

enum class Result { Failed, Same, Sent, ServerNewer, Conflict };
struct Outcome { Result result = Result::Failed; std::string message, local, server; };

inline bool blank(const Bytes &b) {
    for (const auto c : b) if (c != b[0] || (c != 0 && c != 0xFF)) return false;
    return true;
}

// base: the save this console and the server last had in common, or empty. replace: the server's version the player chose to replace, or empty.
// The server refuses a save unless it is told which version it follows, so another device's progress is never replaced unasked.
inline Outcome send(const Game &g, const Bytes &save, const std::string &base, const std::string &replace, const Put &put) {
    Outcome o;
    if (g.archive() ? !read_info(g, save).known : save.size() != g.layout->size || blank(save)) {
        o.message = "This save isn't one the game has finished making. Save in the game first.";
        return o;
    }
    o.local = sha256(save);
    std::string expected = replace;
    for (int tries = 0; tries < 2; ++tries) {
        const Reply r = put(save, expected);
        if (r.status == 200) {
            o.result = Result::Sent;
            o.server = o.local;
            o.message = "Save sent to 3dssavesync.";
            return o;
        }
        if (r.status == 401) o.message = "The 3dssavesync server refused the access code.";
        else if (!r.status) o.message = "3dssavesync: " + r.error;
        else if (r.status != 412) o.message = "The 3dssavesync server answered HTTP " + std::to_string(r.status) + ".";
        else if (!hash_valid(r.hash)) o.message = "The server's save changed meanwhile. Try again.";
        if (!o.message.empty()) return o;
        o.server = r.hash;
        if (o.server == o.local) {
            o.result = Result::Same;
            o.message = "The server already has this save.";
            return o;
        }
        if (o.local == base) {
            o.result = Result::ServerNewer;
            o.message = "The server has a newer save. Nothing was sent.";
            return o;
        }
        if (o.server != base || expected == base) break;
        expected = base;  // the server still holds what this console sent last: this save follows it
    }
    o.result = Result::Conflict;
    o.message = "The server has a different save. Nothing was sent. Compare them again.";
    return o;
}

// Compare: fetch the server's save and open the page. Send, Replace, Load, PutBack: what was chosen there, on the saves it showed.
enum class Job { Compare, Send, Replace, Load, PutBack };
// (card thread) true: a thread of its own is on it and will answer, so the network never holds up the game's saves. false: message is the answer
bool begin(Job, std::string &message);
// (start-up, before the game opens its save) the save chosen last time, put in place. false: the game must not start
bool take_loaded(std::string &message, bool &replaced);
bool watch();  // (card thread, often) answer for a request that never came back, so that the menu is not held for good. true: it just did
bool write_log(bool now);  // (card thread) after a request, or now: this start's log, to SD:/3dii-u/3dssavesync-log.txt
void shutdown();  // the game is closing: give up on the server
}  // namespace wiiu::save_sync
