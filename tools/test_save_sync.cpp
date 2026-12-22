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
    const Game g = *game(0x00040000001B5000ull);
    Bytes a(g.layout->size, 0), b, c, d;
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
// The first cases are 3dssavesync's own (tests/archive3ds/cases.json), with the hashes its 3DS, PC and Android programs agree on
static void archives() {
    using namespace wiiu::save_archive;
    Bytes ramp(1300), out;
    for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = (unsigned char)(3 + 7 * i);
    const auto hash = [&](std::vector<File> f) { return pack(std::move(f), out) ? sha256(out) : ""; };
    CHECK(hash({{"main", {0, 1, 2, 3, 0xFF, 0xFE}}}) == "771e02d495c521e85b7390be4dd5472ba258994b8f16a48791a43d562e6d0fb6");
    CHECK(hash({}) == "5f70bf18a086007016e948b04aed3b82103a36bea41755b6cddfaf10ace3c6ef");
    CHECK(hash({{"d/xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", {1}}}) == "8ff747db8a25c2f2f95a9c3d4d77168f853a07c20bb4b583a2a89f5f96af543c");
    CHECK(hash({{"sub/b.bin", Bytes(512, 'b')}, {"main", ramp}, {"a.dat", {}}, {"sub/a.bin", {97}}}) == "c204a00facd81d362bc64685bc61d61e344e9143136236739175c19b1719269e");
    std::vector<File> back;
    CHECK(unpack(out, back) && back.size() == 4 && back[0].path == "a.dat" && back[1].data == ramp && back[3].path == "sub/b.bin");
    for (const char *bad : {"", "/main", "../main", "a//b", "a/", "./a", "a/..", "a\\b", "\xC3\xA9"}) CHECK(hash({{bad, {1}}}).empty());
    CHECK(hash({{std::string(101, 'x'), {1}}}).empty() && hash({{"main", {1}}, {"main", {2}}}).empty() && hash({{"big", Bytes(max_size)}}).empty());
    CHECK(pack({{"main", ramp}, {"z", {1}}}, out));
    const Bytes good = out;
    for (size_t i = 0; i < good.size(); ++i) {  // any byte of a header or of the padding changed: refused. In the data, the hash tells.
        const bool data = (i >= 512 && i < 512 + 1300) || i == 512 + 1536 + 512;
        out = good; out[i] ^= 1;
        const bool taken = unpack(out, back);
        // a letter of a name, or the lowest digit of a size, with the sum left as it was
        if (taken != data) { CHECK(taken == data); break; }
    }
    for (const size_t cut : {(size_t)0, (size_t)1, (size_t)511, (size_t)512, good.size() - 512, good.size() - 1}) CHECK(!unpack(Bytes(good.begin(), good.begin() + (long)cut), back));
    out = good; out.resize(good.size() + 512); CHECK(!unpack(out, back));
    CHECK(virtual_console({{"sav.dat", {1}}, {"SecureValue", {1}}}) && !virtual_console({{"main", {1}}}) && !virtual_console({{"sav.dat", {1}}, {"main", {1}}}));
    const Game g = *game(0x0004000000030800ull);
    const auto i = read_info(g, good);
    CHECK(i.known && i.files == 2 && i.bytes == 1301 && i.trainer.empty());
    CHECK(pack({}, out) && !read_info(g, out).known && read_info(g, out).there && pack({{"main", Bytes(9)}}, out) && !read_info(g, out).known);
    int puts = 0;
    const auto refused = [&](const Bytes &b) { return send(g, b, "", "", [&](const Bytes &, const std::string &) { ++puts; return Reply{}; }).result == Result::Failed; };
    CHECK(refused(out) && refused({}) && refused(ramp) && !puts);
}
// The places of each Pokemon game: a save made up for each, with the other games' sizes refused
static void layouts() {
    for (const auto &g : pokemon) {
        const auto &l = *g.layout;
        Bytes b(l.size);
        memcpy(&b[l.size - 0x1F0], "FEEB", 4);
        b[l.status] = 0x39; b[l.status + 1] = 0x30;  // 12345
        b[l.status + l.name] = 'R'; b[l.play] = 7; b[l.play + 2] = 9; b[l.money] = 200;
        const auto i = read_info(g, b);
        CHECK(i.known && i.trainer == "R" && i.id == 12345 && i.digits == (l.name == 0x38 ? 6 : 5) && i.hours == 7 && i.minutes == 9 && i.money == 200 && !i.files);
        for (const auto &o : pokemon) if (o.layout->size != l.size) CHECK(!read_info(o, b).known);
    }
}
int main(int argc, char **argv) {
    CHECK(sha256({}) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256({'a', 'b', 'c'}) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256(Bytes(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    CHECK(key(*game(0x00040000001B5000ull)) == "3DS-00040000001B5000" && key(*game(0x0004000000030800ull)) == "3DSA-0004000000030800");
    CHECK(!game(0) && !game(0x0005000010101A00ull) && !game(0x0004000E001B5000ull) && !game(0x00040000001A0300ull));
    CHECK(game(0x00040000001B5000ull)->tried && !game(0x00040000001B5100ull)->tried && !game(0x0004000000030800ull)->tried);
    archives();
    layouts();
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
    const Game g = *game(0x00040000001B5000ull);
    CHECK(send(g, Bytes(g.layout->size, 0), "", "", never).result == Result::Failed && send(g, Bytes(g.layout->size, 0xFF), "", "", never).result == Result::Failed);
    CHECK(send(g, Bytes(100, 3), "", "", never).result == Result::Failed && send(g, {}, "", "", never).result == Result::Failed && !puts);
    Bytes save(g.layout->size, 0); save[9] = 1;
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
        const std::string url = std::string(argv[1]) + "/saves/" + key(g);
        const auto over = [&](const char *token) { return [&, token](const Bytes &b, const std::string &expected) {
            const auto r = wiiu::network::put_save(session, url, token, b.data(), b.size(), expected, cancel, [&](const std::string &s) { printf("  %s\n", s.c_str()); });
            return Reply{r.status, r.etag, r.error};
        }; };
        story(over(argv[2]));
        auto o = send(g, save, "", "", over("wrong"));
        CHECK(o.result == Result::Failed && o.message.find("access code") != std::string::npos);
        {   // another game's save, as an archive
            const Game other = *game(0x0004000000030800ull);
            Bytes one, two;
            CHECK(wiiu::save_archive::pack({{"main", Bytes(1500000, 5)}, {"sub/x", {1}}}, one) && wiiu::save_archive::pack({{"main", Bytes(40, 6)}}, two));
            const std::string at = std::string(argv[1]) + "/saves/" + key(other);
            const Put put = [&](const Bytes &b, const std::string &expected) {
                const auto r = wiiu::network::put_save(session, at, argv[2], b.data(), b.size(), expected, cancel);
                return Reply{r.status, r.etag, r.error};
            };
            CHECK(send(other, one, "", "", put).result == Result::Sent && send(other, two, "", "", put).result == Result::Conflict);
            const auto r = wiiu::network::get_save(session, at, argv[2], cancel);  // over a directory's limit of 1 MB
            CHECK(r.status == 200 && Bytes(r.body.begin(), r.body.end()) == one && read_info(other, one).files == 2);
            CHECK(send(other, two, sha256(one), "", put).result == Result::Sent);
        }
        std::string client; long long age = -1;
        auto got = wiiu::network::get_save(session, url, argv[2], cancel);
        const Bytes back(got.body.begin(), got.body.end());
        CHECK(got.status == 200 && back.size() == g.layout->size && sha256(back) == got.etag);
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
