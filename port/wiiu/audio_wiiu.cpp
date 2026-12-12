// Audio output: two looping AX voices (left and right) play ring buffers that the DSP HLE fills, on the TV and the GamePad.
#include <coreinit/cache.h>
#include <malloc.h>
#include <sndcore2/core.h>
#include <sndcore2/device.h>
#include <sndcore2/voice.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "audio/host.h"
#include "audio_iface.h"
#include "wiiu.h"
#include "audio_ring.h"

namespace {
constexpr u32 RING = 8192;     // samples per channel
constexpr u32 CUSHION = 1600;  // aimed distance from what plays to what is written: about 50 ms
s16 *ring[2];
AXVoice *voice[2];
AXVoice *click_voice;
alignas(64) s16 click_pcm[768];
u32 write_pos;
bool playing;
bool initialized;
std::atomic<float> gain{1.0f};
u32 queue_min = RING, queue_max, wrapped_reads, low_recoveries, wrapped_recoveries;
std::mutex output_mutex;

void start_voices() {
    for (int c = 0; c < 2; c++) {
        AXVoiceBegin(voice[c]);
        AXSetVoiceState(voice[c], AX_VOICE_STATE_PLAYING);
        AXVoiceEnd(voice[c]);
    }
    playing = true;
}

u32 play_pos() {
    AXVoiceOffsets off;
    AXGetVoiceOffsets(voice[0], &off);
    return off.currentOffset % RING;
}

constexpr int MENU_VOICES = 8;  // the DS Virtual Console menu's (play_menu_sound)
AXVoice *menu_voice[MENU_VOICES];
int menu_next;

// The caller owns output_mutex, including rollback from partially completed startup.
void cleanup_locked() {
    playing = false;
    for (AXVoice *&v : menu_voice)
        if (v) AXFreeVoice(v), v = nullptr;
    AXVoice *const mine[2] = {voice[0], voice[1]};
    voice[0] = voice[1] = nullptr;
    for (AXVoice *v : mine)
        if (v) AXFreeVoice(v);
    if (click_voice) {
        AXFreeVoice(click_voice);
        click_voice = nullptr;
    }
    if (initialized) AXQuit();
    initialized = false;
    for (s16 *&buffer : ring) {
        free(buffer);
        buffer = nullptr;
    }
    write_pos = 0;
}
}  // namespace

namespace audio {
void init() {
    std::lock_guard lock(output_mutex);
    if (initialized) return;
    AXInitParams params{};
    params.renderer = AX_INIT_RENDERER_48KHZ;
    params.pipeline = AX_INIT_PIPELINE_SINGLE;
    AXInitWithParams(&params);
    initialized = true;
    for (int c = 0; c < 2; c++) {
        ring[c] = (s16 *)memalign(64, RING * 2);
        if (!ring[c]) {
            LOG("[audio] cannot allocate ring buffer\n");
            cleanup_locked();
            return;
        }
        memset(ring[c], 0, RING * 2);
        DCFlushRange(ring[c], RING * 2);
        voice[c] = AXAcquireVoice(31, nullptr, nullptr);
        if (!voice[c]) {
            LOG("[audio] no voice available\n");
            cleanup_locked();
            return;
        }
        AXVoiceBegin(voice[c]);
        AXSetVoiceType(voice[c], 0);
        AXVoiceVeData ve{};
        ve.volume = 0x8000;
        AXSetVoiceVe(voice[c], &ve);
        // channel 0 is left, channel 1 is right, on both devices
        AXVoiceDeviceMixData mix[6];
        memset(mix, 0, sizeof mix);
        mix[c].bus[0].volume = 0x8000;
        AXSetVoiceDeviceMix(voice[c], AX_DEVICE_TYPE_TV, 0, mix);
        AXSetVoiceDeviceMix(voice[c], AX_DEVICE_TYPE_DRC, 0, mix);
        AXVoiceOffsets off{};
        off.dataType = AX_VOICE_FORMAT_LPCM16;
        off.loopingEnabled = AX_VOICE_LOOP_ENABLED;
        off.loopOffset = 0;
        off.endOffset = RING - 1;
        off.currentOffset = 0;
        off.data = ring[c];
        AXSetVoiceOffsets(voice[c], &off);
        AXSetVoiceSrcType(voice[c], AX_VOICE_SRC_TYPE_LINEAR);
        AXSetVoiceSrcRatio(voice[c], 32728.0f / AXGetInputSamplesPerSec());
        AXVoiceEnd(voice[c]);
    }
    write_pos = CUSHION;
}
void set_volume(float v) { gain = v; }

// The DS Virtual Console menu's sounds: voices of their own, a few, taken in turn and kept; a mono sound in both ears, a stereo one a voice
// an ear. Each plays once, at its own rate, at the menu's volume times the options menu's.
void play_menu_sound(const MenuSound &s, float volume) {
    std::lock_guard lock(output_mutex);
    if (!initialized || !s.frames || !s.data[0]) return;
    const float v = std::clamp(volume * gain, 0.0f, 1.0f);
    for (int c = 0; c < s.channels; c++) {
        AXVoice *&voice = menu_voice[menu_next];
        menu_next = (menu_next + 1) % MENU_VOICES;
        if (!voice) voice = AXAcquireVoice(30, nullptr, nullptr);
        if (!voice) return;
        AXVoiceBegin(voice);
        AXSetVoiceState(voice, AX_VOICE_STATE_STOPPED);
        AXSetVoiceType(voice, 0);
        AXVoiceVeData ve{};
        ve.volume = (u16)(0x8000 * v);
        AXSetVoiceVe(voice, &ve);
        AXVoiceDeviceMixData mix[6];
        memset(mix, 0, sizeof mix);
        if (s.channels == 1) mix[0].bus[0].volume = mix[1].bus[0].volume = 0x8000;  // both ears
        else mix[c].bus[0].volume = 0x8000;
        AXSetVoiceDeviceMix(voice, AX_DEVICE_TYPE_TV, 0, mix);
        AXSetVoiceDeviceMix(voice, AX_DEVICE_TYPE_DRC, 0, mix);
        AXVoiceOffsets off{};
        off.dataType = AX_VOICE_FORMAT_LPCM16;
        off.loopingEnabled = AX_VOICE_LOOP_DISABLED;
        off.loopOffset = 0;
        off.endOffset = s.frames - 1;
        off.currentOffset = 0;
        off.data = s.data[c];
        AXSetVoiceOffsets(voice, &off);
        AXSetVoiceSrcType(voice, AX_VOICE_SRC_TYPE_LINEAR);
        AXSetVoiceSrcRatio(voice, (float)s.rate / AXGetInputSamplesPerSec());
        AXSetVoiceState(voice, AX_VOICE_STATE_PLAYING);
        AXVoiceEnd(voice);
    }
}
// The game's start-up sound (content/boot_sound.btsnd, tools/make_game_title.py), played here as the game starts. The Wii U Menu plays a
// title's meta/bootSound.btsnd only while its start-up screen shows, which this runtime leaves within a moment, and Cemu not unless asked:
// both stayed silent. The .btsnd as the Wii U reads it: two big-endian words, then 48 kHz stereo 16-bit samples, big-endian as this CPU is.
void play_boot_sound(const char *path) {
    static MenuSound sound;  // its samples stay while the voices read them
    if (sound.frames) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    u32 head[2];
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    constexpr u32 LONGEST = 48000 * 12;  // a start-up sound, not a song
    const u32 frames = size > 8 ? std::min<u32>((u32)(size - 8) / 4, LONGEST) : 0;
    s16 *both = frames && fread(head, 4, 2, f) == 2 ? (s16 *)malloc(frames * 4) : nullptr;
    const bool read = both && fread(both, 4, frames, f) == frames;
    fclose(f);
    s16 *left = read ? (s16 *)memalign(64, frames * 2) : nullptr, *right = left ? (s16 *)memalign(64, frames * 2) : nullptr;
    if (!right) {
        free(both);
        free(left);
        if (frames) LOG("[audio] the start-up sound %s can't be read\n", path);
        return;
    }
    for (u32 i = 0; i < frames; i++) left[i] = both[i * 2], right[i] = both[i * 2 + 1];
    free(both);
    DCFlushRange(left, frames * 2);
    DCFlushRange(right, frames * 2);
    sound.data[0] = left, sound.data[1] = right, sound.frames = frames, sound.rate = 48000, sound.channels = 2;
    play_menu_sound(sound, 1.0f);
    LOG("[audio] start-up sound: %u ms\n", frames / 48);
}
void stop_menu_sounds() {
    std::lock_guard lock(output_mutex);
    for (AXVoice *voice : menu_voice)
        if (voice) {
            AXVoiceBegin(voice);
            AXSetVoiceState(voice, AX_VOICE_STATE_STOPPED);
            AXVoiceEnd(voice);
        }
}
void menu_click() {
    const float volume = gain.load(std::memory_order_relaxed);
    if (volume <= 0) return;
    std::unique_lock lock(output_mutex, std::try_to_lock);
    if (!lock || !initialized) return;
    if (!click_voice) {
        click_voice = AXAcquireVoice(8, nullptr, nullptr);
        if (!click_voice) return;
        for (unsigned i = 0; i < std::size(click_pcm); ++i) {
            const float x = (float)i / (std::size(click_pcm) - 1);
            click_pcm[i] = (s16)(3800.0f * sinf(100.0f * x) * x * (1 - x) * (1 - x) * 6.75f);
        }
        DCFlushRange(click_pcm, sizeof click_pcm);
    }
    AXVoiceBegin(click_voice);
    AXSetVoiceState(click_voice, AX_VOICE_STATE_STOPPED);
    AXVoiceVeData ve{};
    ve.volume = (u16)(0x8000 * volume);
    AXSetVoiceVe(click_voice, &ve);
    AXVoiceDeviceMixData mix[6]{};
    mix[0].bus[0].volume = mix[1].bus[0].volume = 0x6000;
    AXSetVoiceDeviceMix(click_voice, AX_DEVICE_TYPE_TV, 0, mix);
    AXSetVoiceDeviceMix(click_voice, AX_DEVICE_TYPE_DRC, 0, mix);
    AXVoiceOffsets off{};
    off.dataType = AX_VOICE_FORMAT_LPCM16;
    off.loopingEnabled = AX_VOICE_LOOP_DISABLED;
    off.endOffset = std::size(click_pcm) - 1;
    off.data = click_pcm;
    AXSetVoiceOffsets(click_voice, &off);
    AXSetVoiceSrcType(click_voice, AX_VOICE_SRC_TYPE_LINEAR);
    AXSetVoiceSrcRatio(click_voice, 1.0f);
    AXSetVoiceState(click_voice, AX_VOICE_STATE_PLAYING);
    AXVoiceEnd(click_voice);
}
#ifdef RECOMP_RESUMABLE
void checkpoint_clear_output() {
    for (int c = 0; c < 2; c++) if (ring[c]) {
        memset(ring[c], 0, RING * 2); DCFlushRange(ring[c], RING * 2);
    }
    write_pos = playing ? (play_pos() + CUSHION) % RING : CUSHION;
}
#endif

// silence while the HOME Menu is up: the voices would otherwise repeat what's in the ring
void pause(bool on) {
    std::lock_guard lock(output_mutex);
    if (on && click_voice) {
        AXVoiceBegin(click_voice);
        AXSetVoiceState(click_voice, AX_VOICE_STATE_STOPPED);
        AXVoiceEnd(click_voice);
    }
    if (!playing || !voice[0] || !voice[1]) return;
    for (int c = 0; c < 2; c++) {
        AXVoiceBegin(voice[c]);
        AXSetVoiceState(voice[c], on ? AX_VOICE_STATE_STOPPED : AX_VOICE_STATE_PLAYING);
        AXVoiceEnd(voice[c]);
    }
}
// Safe with the audio thread still running: host_output and pause do nothing once the voices are gone
void shutdown() {
    std::lock_guard lock(output_mutex);
    cleanup_locked();
}

namespace hle {
void host_output(const Sample *samples, size_t n) {
    std::lock_guard lock(output_mutex);
    if (!voice[0] || !voice[1]) return;
    if (playing) {
        // keep a steady distance: on an underrun or a pile-up, jump to where the cushion should be
        const u32 distance = audio_ring::distance(write_pos, play_pos(), RING);
        if (distance < 160 || distance > RING / 2) {
            if (distance > RING / 2) wrapped_recoveries++;
            else low_recoveries++;
            // what lies between the voices and the new place is old sound: silence, not a repeat of it
            for (int c = 0; c < 2; c++) {
                memset(ring[c], 0, RING * 2);
                DCFlushRange(ring[c], RING * 2);
            }
            write_pos = (play_pos() + CUSHION) % RING;
        }
    }
    const float g = gain;
    for (size_t i = 0; i < n; i++) {
        const u32 at = write_pos;
        ring[0][at] = g == 1.0f ? samples[i][0] : (s16)(samples[i][0] * g);
        ring[1][at] = g == 1.0f ? samples[i][1] : (s16)(samples[i][1] * g);
        write_pos = (write_pos + 1) % RING;
    }
    // the written span, which may wrap
    const u32 end = write_pos, start = (end + RING - (u32)n) % RING;
    for (int c = 0; c < 2; c++) {
        if (start < end) {
            DCFlushRange(ring[c] + start, n * 2);
        } else {
            DCFlushRange(ring[c] + start, (RING - start) * 2);
            DCFlushRange(ring[c], end * 2);
        }
    }
    if (!playing && write_pos >= CUSHION * 2) start_voices();
}
int host_queued() {
    std::lock_guard lock(output_mutex);
    if (!playing) return -1;
    const u32 raw = audio_ring::distance(write_pos, play_pos(), RING);
    const u32 ready = audio_ring::queued(raw, RING);
    queue_min = std::min(queue_min, ready);
    queue_max = std::max(queue_max, ready);
    wrapped_reads += raw > RING / 2;
    return (int)ready;
}
}  // namespace hle

// Called only by the audio producer, outside its tick. No AX callback, net
// thread, file write or cross-thread ring inspection is introduced.
void report_output_timing() {
    LOG("[audio-ring] queued min/max %u/%u samples; low recoveries %u, wrapped recoveries %u, wrapped observations %u\n",
        queue_min == RING ? 0 : queue_min, queue_max, low_recoveries, wrapped_recoveries, wrapped_reads);
    queue_min = RING;
    queue_max = low_recoveries = wrapped_recoveries = wrapped_reads = 0;
}
}  // namespace audio
