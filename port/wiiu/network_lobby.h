#pragma once
#include <functional>
#include "network_config.h"
#include <atomic>
#include <vector>
namespace wiiu::network {
struct Room {
    std::string name, host, game, verify_uid;
    unsigned long long game_id = 0;
    unsigned port = 0, players = 0, capacity = 0, version = 0;
    bool password = false;
    int ping_ms = -1;
};
struct HttpResult { bool ok = false; std::string body, error; long status = 0; };
HttpResult web_request(const Config &, const std::string &path, const char *method,
                       const std::atomic<bool> &cancel, const std::string &bearer = {}, bool credentials = false);
// One connection for several requests to a 3dssavesync server. It is closed with this object, so an answer never waits for that.
// Closing one reads from it a last time (curl's mbedtls_close), and on a console that never came back: the thread stayed there, and then the
// game could not quit (2026-12-22). The socket is shut down first, so there is nothing left to wait for.
class Session {
public:
    Session();
    ~Session();
    Session(const Session &) = delete;
    static void interrupt();  // shut down the socket in use, from another thread: the game is closing
    void *curl;
};
struct PutResult { long status = 0; std::string etag, error; };  // status 0: no answer
// a save to a 3dssavesync server, over http or https. expected: the version it must hold (If-Match), or empty for none (If-None-Match)
PutResult put_save(Session &, const std::string &url, const std::string &token, const unsigned char *data, size_t size,
                   const std::string &expected, const std::atomic<bool> &cancel, const std::function<void(const std::string &)> &step = {});
struct GetResult { long status = 0; std::string etag, body, error; };
GetResult get_save(Session &, const std::string &url, const std::string &token, const std::atomic<bool> &cancel, const std::function<void(const std::string &)> &step = {}, long seconds = 30);
// which device sent the version with this hash, and how many seconds ago, from a 3dssavesync server's history. false: it isn't there
bool save_origin(const std::string &history, const std::string &hash, std::string &client, long long &age);
bool decode_rooms(const std::string &, std::vector<Room> &, std::string &error);
std::string room_authentication(const Config &, const Room &, const std::atomic<bool> &, std::string &error);
}
