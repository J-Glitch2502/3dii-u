// See save_sync.h. Saves are read and put aside on the storage thread; what goes over the network has a thread of its own.
#include "save_sync.h"

#include <sys/stat.h>

#include <ctime>
#include <memory>
#include <mutex>

#include "azl/platform.hpp"
#include "kernel.h"
#include "loader.h"
#include "network_lobby.h"
#include "network_settings.h"
#include "rt.h"
#include "save_backup.h"
#include "save_swap.h"
#include "wiiu.h"

u32 rt_log_read(u64 &pos, char *out, u32 max);

namespace wiiu::save_sync {
namespace {
constexpr const char *config_file = "fs:/vol/external01/3ds/3dssavesync/config.ini";
constexpr const char *folder = "fs:/vol/external01/3dii-u";
constexpr long long patience_ms = 75000;  // two requests of 30 s at most, and a slow name server
std::atomic<bool> closing{false}, cancel{false};
std::atomic<unsigned> awaited{0};   // the request the menu waits an answer for, or 0: whoever clears this gives it
std::atomic<bool> log_due{false};
std::atomic<long long> started{0};
std::mutex worker_m;
std::unique_ptr<azl::platform::Thread> worker;
// The server's version the page shows, which is the one a choice there is about. Only the card thread and, before it answers, the worker touch these.
std::string shown_hash;
std::shared_ptr<const Bytes> shown_save;

std::string base_file(const std::string &key) { return std::string(folder) + "/3dssavesync-" + key + ".txt"; }

// The card's lock is taken for one small file at a time
std::string read_text(const std::string &path) {
    char buf[4096];
    size_t n = 0;
    fs_begin(0xC012);
    if (FILE *f = fopen(path.c_str(), "rb")) {
        n = fread(buf, 1, sizeof buf, f);
        fclose(f);
    }
    fs_end();
    return std::string(buf, n);
}
// Lost or cut short, it only means the menu asks before it replaces the server's save
bool write_base(const std::string &path, const std::string &hash) {
    fs_begin(0xC012);
    mkdir(folder, 0777);
    bool ok = false;
    if (FILE *f = fopen(path.c_str(), "wb")) {
        ok = fwrite(hash.data(), 1, hash.size(), f) == hash.size();
        if (fclose(f)) ok = false;
    }
    fs_end();
    return ok;
}

// A worker given up on may come back much later: it only speaks for its own request
struct Turn {
    unsigned id;
    void step(const std::string &what) const {
        LOG("[save sync] %u ms, %u: %s\n", (unsigned)(azl::platform::NowMs() - started), id, what.c_str());
        if (awaited == id) save_backup::requests.progress(what);
    }
    bool claim() const {
        unsigned mine = id;
        return awaited.compare_exchange_strong(mine, 0);
    }
};

void answer(const std::string &message) {
    LOG("[save sync] answer: %s\n", message.c_str());
    log_due = true;
    save_backup::requests.complete(message);
}
std::string get_base(const Game &g) {
    std::string base = read_text(base_file(key(g)));
    return hash_valid(base) ? base : "";
}

void run_send(const Turn &turn, const Game &g, const Bytes &save, const Config &config, const std::string &replace) {
    const std::string name = key(g), url = config.url + "/saves/" + name, base = get_base(g);
    network::Session session;
    const auto step = [&](const std::string &s) { turn.step(s); };
    const auto o = send(g, save, base, replace, [&](const Bytes &body, const std::string &expected) {
        const auto r = network::put_save(session, url, config.token, body.data(), body.size(), expected, cancel, step);
        return Reply{r.status, r.etag, r.error};
    });
    if ((o.result == Result::Sent || o.result == Result::Same) && o.server != base && !write_base(base_file(name), o.server))
        LOG("[save sync] the SD card did not take the record of this save\n");
    if (turn.claim()) answer(o.message);
}

std::string device(const std::string &client) {
    return client == "wiiu" ? "Wii U" : client == "3ds" ? "3DS" : client == "pc" ? "PC" : client == "android" ? "Android" : client;
}

void run_compare(const Turn &turn, const Game &g, const Bytes &save, const Bytes &previous, const Config &config) {
    const std::string url = config.url + "/saves/" + key(g);
    network::Session session;
    const auto step = [&](const std::string &s) { turn.step(s); };
    auto r = network::get_save(session, url, config.token, cancel, step);
    std::string failed;
    Page p;
    auto theirs = std::make_shared<Bytes>(r.status == 200 ? Bytes(r.body.begin(), r.body.end()) : Bytes());
    r.body = {};
    step("3dssavesync: checking the save...");
    std::string hash;
    if (r.status == 200) {
        hash = sha256(*theirs);
        if (hash != r.etag) failed = "The server's save arrived damaged. Try again.";
        else {
            const auto h = network::get_save(session, url + "/history", config.token, cancel, step, 10);
            std::string client;
            long long age = 0;
            if (h.status == 200 && network::save_origin(h.body, hash, client, age)) p.origin = device(client) + ", " + ago(age);
        }
    } else if (r.status == 401) failed = "The 3dssavesync server refused the access code.";
    else if (!r.status) failed = "3dssavesync: " + r.error;
    else if (r.status != 404) failed = "The 3dssavesync server answered HTTP " + std::to_string(r.status) + ".";
    if (failed.empty()) {
        p.console = read_info(g, save);
        p.server = read_info(g, *theirs);
        p.previous = read_info(g, previous);
        p.archive = g.archive();
        p.tried = g.tried;
        p.verdict = compare(sha256(save), hash, get_base(g));
        p.can[SendLine] = p.verdict != Verdict::Same && (g.archive() ? p.console.known : !blank(save));
        p.can[LoadLine] = p.server.known && p.verdict != Verdict::Same;
        p.can[PutBackLine] = p.previous.known;
        p.send_asks = p.verdict == Verdict::ServerNewer || p.verdict == Verdict::Different;
    }
    if (!turn.claim()) return;
    if (failed.empty()) {
        shown_hash = hash;
        shown_save = theirs;
        { std::lock_guard<std::mutex> lock(page_m); page_data = p; }
        page_line = p.verdict == Verdict::ServerNewer ? LoadLine : p.can[SendLine] && !p.send_asks ? SendLine : BackLine;
        page_open = true;
    }
    answer(failed);
}

// The console's save on the SD card, for whatever happens to the one kept in the save storage
bool keep_copy(const Game &g, const Bytes &save) {
    char when[32];
    const time_t now = time(nullptr);
    const auto *tm = localtime(&now);
    if (!tm || !strftime(when, sizeof when, "%Y%m%d-%H%M%S", tm)) return false;
    const std::string path = std::string(folder) + "/3dssavesync-" + key(g) + "-wiiu-" + when + (g.archive() ? ".tar" : ".sav");
    fs_begin(0xC012);
    mkdir(folder, 0777);
    const bool ok = save_swap::write(path, save) && save_swap::holds(path, save.size(), sha256(save));
    fs_end();
    return ok;
}

bool start(std::function<void(const Turn &)> work, std::string &message) {
    save_backup::requests.progress("3dssavesync: starting the network...");
    if (!network::initialize_sockets()) return message = "Could not initialize Wii U networking.", false;
    std::lock_guard lock(worker_m);
    cancel = false;
    if (closing) return cancel = true, message = "The game is closing.", false;
    if (worker && !worker->JoinTimeout(300)) LOG("[save sync] the last request is still closing: left behind\n");
    worker = std::make_unique<azl::platform::Thread>();
    started = (long long)azl::platform::NowMs();
    static unsigned last;
    const Turn turn{++last};
    awaited = turn.id;
    if (!worker->Start([work = std::move(work), turn] {
            work(turn);
            LOG("[save sync] %u ms, %u: closed\n", (unsigned)(azl::platform::NowMs() - started), turn.id);
            log_due = true;
        }, -1, 47)) {
        worker.reset();
        awaited = 0;
        return message = "Could not start the network's thread.", false;
    }
    return true;
}
}  // namespace

bool begin(Job job, std::string &message) {
    page_open = false;
    const auto g = game(g_game.program_id);
    if (!g) return message = "3dssavesync is not available for this game yet.", false;
    auto save = std::make_shared<Bytes>();
    save_backup::requests.progress("3dssavesync: reading the save...");
    if (!(g->archive() ? save_backup::read_all(*save, message) : save_backup::read_main(g->layout->size, *save, message))) return false;
    if (job == Job::Load || job == Job::PutBack) {
        const bool load = job == Job::Load;
        Bytes other;
        if (load && shown_save) other = *shown_save;
        if (!load) save_backup::read_previous(g->archive() ? 0 : g->layout->size, other);
        if (!read_info(*g, other).known) return message = "That save could not be read. Nothing was changed.", false;
        save_backup::requests.progress("Copying the Wii U save to the SD card...");
        if (!keep_copy(*g, *save)) return message = "No room for a copy on the SD card. Nothing was changed.", false;
        save_backup::requests.progress("Preparing the other save...");
        if (!save_backup::stage_save(other, load)) return message = "The other save could not be written. Nothing was changed.", false;
        restart_due = true;
        return message = "Ready: it is used when the game starts again.", false;
    }
    Config config;
    if (!parse_config(read_text(config_file), config))
        return message = "Copy 3dssavesync's config.ini to SD:/3ds/3dssavesync/ first.", false;
    if (job == Job::Compare) {
        auto previous = std::make_shared<Bytes>();
        if (!save_backup::read_previous(g->archive() ? 0 : g->layout->size, *previous)) previous->clear();
        return start([g = *g, save, previous, config](const Turn &turn) { run_compare(turn, g, *save, *previous, config); }, message);
    }
    const std::string chosen = job == Job::Replace ? shown_hash : "";
    return start([g = *g, save, config, chosen](const Turn &turn) { run_send(turn, g, *save, config, chosen); }, message);
}

bool take_loaded(std::string &message, bool &replaced) {
    message.clear();
    replaced = false;
    const auto g = game(g_game.program_id);
    if (!g) return true;
    const std::string root = kernel::save_root();
    const auto flush = [] { save_dirty(); save_flush(true); return !save_pending(); };
    save_swap::Kind kind{};
    std::string hash;
    switch (g->archive() ? save_swap::apply_archive(root, flush, kind, hash) : save_swap::apply(root, g->layout->size, flush, kind, hash)) {
    case save_swap::Applied::None: return true;
    case save_swap::Applied::Kept: message = "The other save could not be used. The Wii U save was kept."; return true;
    case save_swap::Applied::Unsafe: message = "The save could not be put back. Copy it from the SD card before playing."; return false;
    case save_swap::Applied::Done: break;
    }
    replaced = true;
    // What the server and this console now have in common; after an old save is put back, nothing, so that the menu asks before it is sent
    if (kind == save_swap::Kind::Server) write_base(base_file(key(*g)), hash);
    else write_base(base_file(key(*g)), "");
    message = kind == save_swap::Kind::Server ? "The server's save is in place." : "The previous Wii U save is back.";
    return true;
}

bool watch() {
    if (!awaited || (long long)azl::platform::NowMs() - started < patience_ms || !awaited.exchange(0)) return false;
    cancel = true;
    const std::string message = "No answer after 75 s, at: " + save_backup::requests.view().message;
    answer(message);
    return true;
}

bool write_log(bool now) {
    if (!log_due.exchange(false) && !now) return false;
    static u64 pos;
    static bool begun;
    static char text[16384];
    fs_begin(0xC012);
    mkdir(folder, 0777);
    if (FILE *f = fopen((std::string(folder) + "/3dssavesync-log.txt").c_str(), begun ? "ab" : "wb")) {
        begun = true;
        while (const u32 n = rt_log_read(pos, text, sizeof text)) fwrite(text, 1, n, f);
        fclose(f);
    }
    fs_end();
    return true;
}

void shutdown() {
    closing = true;
    cancel = true;
    network::Session::interrupt();
    std::lock_guard lock(worker_m);
    if (worker) worker->JoinTimeout(1200);
}
}  // namespace wiiu::save_sync
