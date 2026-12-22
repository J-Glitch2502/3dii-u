// The 3dssavesync upload's decisions against a server in memory. Built with -DSAVE_SYNC_LIVE and port/wiiu/network_lobby.cpp, and given
// the address and access code of a real server without a save for this game, the same steps go over HTTP.
#include "../port/wiiu/save_sync.h"
#ifdef SAVE_SYNC_LIVE
#include "../port/wiiu/network_lobby.h"
#endif
#include <cstdlib>
using namespace wiiu::save_sync;
static int checks, failures;
#define CHECK(t) do { ++checks; if (!(t)) { ++failures; printf("FAIL line %d: %s\n", __LINE__, #t); } } while (0)

static void story(const Put &put) {
    const Game &g = *game(0x00040000001B5000ull);
    Bytes a(g.size, 0), b, c, d;
    for (size_t i = 0; i < a.size(); ++i) a[i] = (unsigned char)(i * 7 + (i >> 9));
    b = a; b[5] ^= 1; c = a; c[6] ^= 1; d = a; d[7] ^= 1;
    auto o = send(g, a, "", "", put);                       // an empty server
    CHECK(o.result == Result::Sent && o.server == sha256(a));
    CHECK(send(g, a, "", "", put).result == Result::Same);  // as after an answer that was lost
    CHECK(send(g, b, sha256(a), "", put).result == Result::Sent);        // progress after the last one sent
    CHECK(send(g, a, sha256(a), "", put).result == Result::ServerNewer); // nothing new here, another device played
    o = send(g, c, sha256(a), "", put);                     // both played
    CHECK(o.result == Result::Conflict && o.server == sha256(b));
    CHECK(send(g, b, "", "", put).result == Result::Same);  // the conflict changed nothing there
    o = send(g, c, "", "", put);                            // never synced from here, the server has a save
    CHECK(o.result == Result::Conflict && o.server == sha256(b));
    CHECK(send(g, c, "", o.server, put).result == Result::Sent);  // chosen
    o = send(g, d, "", sha256(b), put);                     // chosen, but the server moved on since
    CHECK(o.result == Result::Conflict && o.server == sha256(c));
    CHECK(send(g, c, "", "", put).result == Result::Same);
}
int main(int argc, char **argv) {
    CHECK(sha256({}) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256({'a', 'b', 'c'}) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256(Bytes(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    CHECK(key(0x00040000001B5000ull) == "3DS-00040000001B5000" && !game(0x0004000000030800ull));
    Config config;
    CHECK(parse_config("url=http://192.168.1.20:8765/\r\njeton=a=b\r\nroms=x\r\n", config) && config.url == "http://192.168.1.20:8765" && config.token == "a=b");
    CHECK(!parse_config("url=http://x\n", config) && !parse_config("", config) && config.token == "a=b");
    CHECK(compare("a", "", "") == Verdict::NoServer && compare("a", "a", "") == Verdict::Same && compare("a", "b", "b") == Verdict::ConsoleNewer);
    CHECK(compare("a", "b", "a") == Verdict::ServerNewer && compare("a", "b", "c") == Verdict::Different && compare("a", "b", "") == Verdict::Different);
    CHECK(ago(5) == "just now" && ago(125) == "2 min ago" && ago(7300) == "2 h ago" && ago(90000) == "1 day ago" && ago(200000) == "2 days ago");
    {
        Bytes b(0x6CC00, 0);
        const auto at = [&](size_t i, std::initializer_list<int> v) { for (int x : v) b[i++] = (unsigned char)x; };
        CHECK(!read_info(*game(0x00040000001B5000ull), b).known && !read_info(*game(0x00040000001B5000ull), {}).there);
        at(b.size() - 0x1F0, {'F', 'E', 'E', 'B'}); at(0x1400, {0x40, 0xE2, 1, 0}); at(0x1438, {'Z', 0, 0xE9, 0});
        const unsigned d = 2026u | 12u << 12 | 22u << 16 | 16u << 21 | 45u << 26;
        at(0x41000, {2, 1, 38, 0, (int)(d & 255), (int)(d >> 8 & 255), (int)(d >> 16 & 255), (int)(d >> 24)}); at(0x4404, {0x10, 0x27});
        const auto i = read_info(*game(0x00040000001B5000ull), b);
        CHECK(i.known && i.trainer == "Z\xC3\xA9" && i.id == 123456 && i.hours == 258 && i.minutes == 38 && i.saved == "2026-12-22 16:45" && i.money == 10000);
    }
    int puts = 0;
    const Put never = [&](const Bytes &, const std::string &) { ++puts; return Reply{}; };
    const Game &g = *game(0x00040000001B5000ull);
    CHECK(send(g, Bytes(g.size, 0), "", "", never).result == Result::Failed && send(g, Bytes(g.size, 0xFF), "", "", never).result == Result::Failed);
    CHECK(send(g, Bytes(100, 3), "", "", never).result == Result::Failed && send(g, {}, "", "", never).result == Result::Failed && !puts);
    Bytes save(g.size, 0); save[9] = 1;
    for (long status : {0L, 401L, 500L, 412L}) {  // no answer, code refused, server full, a 412 that names no version
        const auto o = send(g, save, "", "", [&](const Bytes &, const std::string &) { return Reply{status, "", "x"}; });
        CHECK(o.result == Result::Failed && !o.message.empty());
    }
    std::string held;
    story([&](const Bytes &body, const std::string &expected) {
        if (expected != held) return Reply{412, held, ""};
        held = sha256(body);
        return Reply{200, held, ""};
    });
#ifdef SAVE_SYNC_LIVE
    if (argc == 3) {
        std::atomic<bool> cancel{false};
        wiiu::network::Session session;  // one for all, as a page's two requests share theirs
        const std::string url = std::string(argv[1]) + "/saves/" + key(g.id);
        const auto over = [&](const char *token) { return [&, token](const Bytes &b, const std::string &expected) {
            const auto r = wiiu::network::put_save(session, url, token, b.data(), b.size(), expected, cancel, [&](const std::string &s) { printf("  %s\n", s.c_str()); });
            return Reply{r.status, r.etag, r.error};
        }; };
        story(over(argv[2]));
        auto o = send(g, save, "", "", over("wrong"));
        CHECK(o.result == Result::Failed && o.message.find("access code") != std::string::npos);
        std::string client; long long age = -1;
        auto got = wiiu::network::get_save(session, url, argv[2], cancel);
        const Bytes back(got.body.begin(), got.body.end());
        CHECK(got.status == 200 && back.size() == g.size && sha256(back) == got.etag);
        const auto history = wiiu::network::get_save(session, url + "/history", argv[2], cancel);
        CHECK(history.status == 200 && wiiu::network::save_origin(history.body, got.etag, client, age) && client == "wiiu" && age >= 0 && age < 60);
        CHECK(!wiiu::network::save_origin(history.body, "x", client, age) && !wiiu::network::save_origin("[", "x", client, age));
        CHECK(wiiu::network::get_save(session, url, "wrong", cancel).status == 401 && wiiu::network::get_save(session, std::string(argv[1]) + "/saves/3DS-0004000000000000", argv[2], cancel).status == 404);
        cancel = true;
        CHECK(!wiiu::network::get_save(session, url, argv[2], cancel).status);
        CHECK(send(g, save, "", "", over(argv[2])).result == Result::Failed);
        cancel = false;
        const auto off = wiiu::network::put_save(session, "http://127.0.0.1:9/saves/x", "t", save.data(), save.size(), "", cancel);
        CHECK(off.status == 0 && !off.error.empty());
        printf("live: %s\n", off.error.c_str());
    }
#endif
    printf("save sync: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
