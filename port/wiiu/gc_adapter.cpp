// Nintendo's GameCube Controller Adapter for Wii U over nsyshid (gc_adapter.h): when it is plugged in, one write starts it, and from then on a
// read is always waiting for its next packet, whose controllers the input thread takes (gc_pad). Unplugged, the controllers are gone.
#include "gc_adapter.h"
#include "rt.h"

#include <atomic>
#include <cstring>
#include <malloc.h>
#include <mutex>
#include <nsyshid/hid.h>

namespace {
HIDClient client;
std::atomic<uint32_t> adapter{0};  // its handle, 0 for none
uint8_t *out_buf, *in_buf;         // the console's USB wants buffers of its own alignment
gc::Centres centres;
gc::Pad pads[4];
std::mutex lock;

void got(uint32_t handle, int32_t error, uint8_t *buffer, uint32_t bytes, void *) {
    if (handle != adapter.load()) return;  // unplugged meanwhile
    if (error >= 0) {
        gc::Pad fresh[4];
        std::lock_guard<std::mutex> hold(lock);
        if (gc::parse(buffer, bytes, centres, fresh)) memcpy(pads, fresh, sizeof pads);
    }
    if (error < 0 && error != -1) {  // anything but a read that timed out: the adapter is likely going away
        std::lock_guard<std::mutex> hold(lock);
        for (auto &p : pads) p = gc::Pad{};
    }
    HIDRead(handle, in_buf, gc::kPacket, got, nullptr);
}

void started(uint32_t handle, int32_t error, uint8_t *, uint32_t, void *) {
    LOG("[gc] adapter started: %d\n", (int)error);
    if (handle == adapter.load()) HIDRead(handle, in_buf, gc::kPacket, got, nullptr);
}

int32_t attach(HIDClient *, HIDDevice *device, HIDAttachEvent event) {
    if (!gc::is_adapter(device->vid, device->pid)) return 0;  // not ours: left to whoever wants it
    if (event == HID_DEVICE_DETACH) {
        if (adapter.load() == device->handle) {
            adapter = 0;
            std::lock_guard<std::mutex> hold(lock);
            for (auto &p : pads) p = gc::Pad{};
            memset(&centres, 0, sizeof centres);
        }
        return 0;
    }
    LOG("[gc] adapter plugged in, id %04x:%04x\n", device->vid, device->pid);
    adapter = device->handle;
    out_buf[0] = gc::kStart;
    HIDWrite(device->handle, out_buf, 1, started, nullptr);
    return 1;
}
}  // namespace

namespace wiiu {
void gc_adapter_start() {
    out_buf = (uint8_t *)memalign(64, 64);
    in_buf = (uint8_t *)memalign(64, 64);
    if (!out_buf || !in_buf || HIDSetup() < 0) return;
    HIDAddClient(&client, attach);
}

bool gc_pad(int port, gc::Pad &pad) {
    std::lock_guard<std::mutex> hold(lock);
    pad = pads[port & 3];
    return pad.there;
}
}  // namespace wiiu
