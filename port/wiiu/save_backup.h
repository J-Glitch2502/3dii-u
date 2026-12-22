#pragma once
#include <mutex>
#include <string>
#include <vector>

namespace wiiu::save_backup {
// Run export/staging on the storage thread with guest save writes paused. Restore runs
// before guest files are opened; only Unsafe requires stopping startup.
enum class Restore { None, Restored, Deferred, Unsafe };
bool export_to_card(std::string &message);
bool stage_restore(std::string &message);
// The save's file "main", whole and only if it is of this size, read with guest save writes paused as an export is
bool read_main(size_t size, std::vector<unsigned char> &out, std::string &message);
// Every file of the save, as the archive 3dssavesync keeps (save_archive.h), read the same way
bool read_all(std::vector<unsigned char> &out, std::string &message);
// The save kept when another took its place, and another to take its place at the next start (save_swap.h)
bool read_previous(size_t size /* 0: any */, std::vector<unsigned char> &out);
bool stage_save(const std::vector<unsigned char> &save, bool from_server);
Restore take_staged_restore(std::string &message);
bool newest_backup(int when[6]);  // (with the card's lock held) the newest backup's date: year, month, day, hour, minute, second
// (card thread) newest_backup's answer kept, for threads that must not go near the card: the DS Virtual Console menu draws on the GPU thread
void note_newest();
bool known_newest(int when[6]);

enum class Action { None, Export, StageRestore, Compare, Send, SendReplacing, Load, PutBack };
// Input queues one action; the card thread owns it through completion. GPU reads a copy.
class Requests {
    std::mutex mutex;
    Action pending = Action::None;
    bool busy = false;
    std::string message;
public:
    struct View { bool busy; std::string message; };
    bool request(Action action) {
        std::lock_guard<std::mutex> lock(mutex);
        if (busy || action == Action::None) return false;
        pending = action;
        busy = true;
        message = action == Action::Export ? "Backing up to the SD card..." :
                  action == Action::Compare ? "Comparing with 3dssavesync..." :
                  action == Action::Load || action == Action::PutBack ? "Preparing the other save..." :
                  action != Action::StageRestore ? "Sending the save to 3dssavesync..." : "Staging the newest backup for next start...";
        return true;
    }
    Action take() {
        std::lock_guard<std::mutex> lock(mutex);
        const Action action = pending;
        pending = Action::None;
        return action;
    }
    void complete(const std::string &result) {
        std::lock_guard<std::mutex> lock(mutex);
        message = result;
        busy = false;
    }
    void progress(const std::string &step) {  // how far a slow one is; nothing once it has been answered
        std::lock_guard<std::mutex> lock(mutex);
        if (busy) message = step;
    }
    View view() {
        std::lock_guard<std::mutex> lock(mutex);
        return {busy, message};
    }
};
extern Requests requests;
}  // namespace wiiu::save_backup
