#pragma once
// Native C++ implementation of Roberto-Nessy's OoT3D_Standalone_Free_Cam
// Driven via tiny in-.text ARM stub + custom SVC 0x7E (USA, EUR, JP, TW).

#include <algorithm>
#include <cmath>
#include <cstring>

#include "cpu.h"
#include "loader.h"
#include "rt.h"

namespace kernel {
u32 hid_current_buttons();
void hid_cstick_read(int &dx, int &dy);
}  // namespace kernel

namespace oot3d_freecam {

struct Vec3f {
    float x, y, z;
};

struct State {
    s16 pitch = 0;
    s16 yaw = 0;
    float dist = 0.0f;
    u8 spd_opt = 3;
    u8 speed = 6;
    u8 controls = 0;  // bit0: invert X, bit1: invert Y
    u8 free_cam_enabled = 0;
    u16 screen_plane_phase = 0;
    u32 prev_buttons = 0;
};

inline State &st() {
    static State s;
    return s;
}

inline bool is_tw_version() {
    return g_game.program_id == 0x000400000008F800ULL ||
           g_game.program_id == 0x000400000008F900ULL;
}

inline u8 rd8(u32 a) { return *gptr(a); }
inline void wr8(u32 a, u8 v) { *gptr(a) = v; }

inline u16 rd16(u32 a) {
    const u8 *p = gptr(a);
    return (u16)p[0] | ((u16)p[1] << 8);
}
inline s16 rds16(u32 a) { return (s16)rd16(a); }
inline void wr16(u32 a, u16 v) {
    u8 *p = gptr(a);
    p[0] = (u8)(v & 0xFF);
    p[1] = (u8)((v >> 8) & 0xFF);
}

inline u32 rd32(u32 a) {
    const u8 *p = gptr(a);
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}
inline s32 rds32(u32 a) { return (s32)rd32(a); }
inline void wr32(u32 a, u32 v) {
    u8 *p = gptr(a);
    p[0] = (u8)(v & 0xFF);
    p[1] = (u8)((v >> 8) & 0xFF);
    p[2] = (u8)((v >> 16) & 0xFF);
    p[3] = (u8)((v >> 24) & 0xFF);
}

inline float rdf32(u32 a) {
    u32 u = rd32(a);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}
inline void wrf32(u32 a, float f) {
    u32 u;
    std::memcpy(&u, &f, 4);
    wr32(a, u);
}

inline Vec3f rd_vec3f(u32 a) {
    return {rdf32(a), rdf32(a + 4), rdf32(a + 8)};
}
inline void wr_vec3f(u32 a, const Vec3f &v) {
    wrf32(a, v.x);
    wrf32(a + 4, v.y);
    wrf32(a + 8, v.z);
}

inline float sins(u16 angle) {
    return std::sin((float)angle * (3.14159265358979323846f / 32768.0f));
}
inline float coss(u16 angle) {
    return std::cos((float)angle * (3.14159265358979323846f / 32768.0f));
}
inline float dist_xyz(const Vec3f &a, const Vec3f &b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3f lerpv(const Vec3f &a, const Vec3f &b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}
inline s16 clamp_pitch(float val) {
    if (val >= (float)0x3000) return 0x3000;
    if (val <= (float)-0x3000) return -0x3000;
    return (s16)val;
}

inline bool is_in_game_or_boss_challenge() {
    const u32 save_ctx = is_tw_version() ? 0x00595FD0u : 0x00587958u;
    const s32 entr = rds32(save_ctx + 0x0000u);
    const s32 cutscene = rds32(save_ctx + 0x0008u);
    const s32 mode = rds32(save_ctx + 0x14E4u);
    return mode == 0 ||
           (mode == 1 && (cutscene < 0xFFF0 ||
                          (entr != 0x0629 && entr != 0x0147 && entr != 0x00A0 && entr != 0x008D)));
}

inline void update_controls_and_stick(int &cdx, int &cdy) {
    State &s = st();
    static constexpr u8 kSpeeds[7] = {2, 3, 4, 6, 8, 12, 16};
    const u32 held = kernel::hid_current_buttons();
    const u32 pressed = held & ~s.prev_buttons;
    s.prev_buttons = held;

    // 3DS HID bits: R=1<<8 (0x100), L=1<<9 (0x200), Right=1<<4, Left=1<<5, Up=1<<6, Down=1<<7
    constexpr u32 BTN_RIGHT = 1u << 4;
    constexpr u32 BTN_LEFT  = 1u << 5;
    constexpr u32 BTN_UP    = 1u << 6;
    constexpr u32 BTN_DOWN  = 1u << 7;
    constexpr u32 BTN_R1    = 1u << 8;
    constexpr u32 BTN_L1    = 1u << 9;

    if ((held & BTN_L1) && (held & BTN_R1)) {
        if ((pressed & BTN_UP) && s.spd_opt < 6) s.spd_opt++;
        if ((pressed & BTN_DOWN) && s.spd_opt > 0) s.spd_opt--;
        s.speed = kSpeeds[s.spd_opt];
        if (pressed & BTN_LEFT) s.controls = (s.controls - 1) & 3u;
        if (pressed & BTN_RIGHT) s.controls = (s.controls + 1) & 3u;
    }

    kernel::hid_cstick_read(cdx, cdy);
}

inline void update_hot_room_and_distortion(u32 cam) {
    State &s = st();
    const u32 gctx = rd32(cam + 0x0D4u);
    if (!gctx) return;

    // Camera_UpdateHotRoom
    u16 dist_flags = rd16(cam + 0x19Au) & 0xFFFEu;
    if (rd8(gctx + 0x4C31u + 1u) == 3u || rd8(gctx + 0x4C31u + 6u) != 0u) {
        dist_flags |= 1u;
    }
    wr16(cam + 0x19Au, dist_flags);

    // Camera_UpdateDistortion
    u16 state_flags = rd16(cam + 0x194u);
    if (dist_flags) {
        float step = 0.0f, x_scale = 0.0f, y_scale = 0.0f, spd = 0.0f, scale_fac = 1.0f, spd_fac = 1.0f;
        if (dist_flags & 4u) {
            step = 170.0f; x_scale = -0.01f; y_scale = 0.01f; spd = 0.6f;
            scale_fac = (float)rds16(cam + 0x198u) / 60.0f; spd_fac = 1.0f;
        } else if (dist_flags & 8u) {
            step = -90.0f; x_scale = -0.22f; y_scale = 0.12f; spd = 0.1f;
            scale_fac = (float)rds16(cam + 0x198u) / 80.0f; spd_fac = 1.0f;
        } else if (dist_flags & 2u) {
            step = -18.5f; x_scale = 0.09f; y_scale = 0.09f; spd = 0.08f;
            scale_fac = rdf32(cam + 0x15Cu) - rdf32(cam + 0x08Cu + 4u);
            scale_fac = ((scale_fac > 150.0f) ? 1.0f : (scale_fac / 150.0f)) * 0.45f + rdf32(cam + 0x128u) * 0.45f;
            spd_fac = scale_fac;
        } else if (dist_flags & 1u) {
            step = 150.0f; x_scale = -0.01f; y_scale = 0.01f; spd = 0.6f;
            scale_fac = 1.0f; spd_fac = 1.0f;
        } else {
            return;
        }
        s.screen_plane_phase = (u16)(s.screen_plane_phase + (s16)(s32)((step * (2.0f / 3.0f)) * 182.04167f + 0.5f));
        spd_fac *= (2.0f / 3.0f);
        wrf32(gctx + 0x0338u + 0u, x_scale * scale_fac * sins(s.screen_plane_phase) + 1.0f);
        wrf32(gctx + 0x0338u + 4u, y_scale * scale_fac * coss(s.screen_plane_phase) + 1.0f);
        wrf32(gctx + 0x035Cu, spd * spd_fac);
        wr16(cam + 0x194u, state_flags | 0x0040u);
    } else if (state_flags & 0x0040u) {
        wrf32(gctx + 0x0338u + 0u, 1.0f);
        wrf32(gctx + 0x0338u + 4u, 1.0f);
        wrf32(gctx + 0x035Cu, 1.0f);
        wr16(cam + 0x194u, state_flags & (u16)~0x0040u);
    }
}

inline void svc_dispatch(CPU *c) {
    State &s = st();
    const u32 op = c->r[0];
    const u32 cam = c->r[1];
    if (!cam) {
        c->r[0] = 0;
        return;
    }

    if (op == 0) {
        // Op 0: Update inputs and check Camera_FreeCamEnabled(camera)
        int cdx = 0, cdy = 0;
        update_controls_and_stick(cdx, cdy);

        const Vec3f cam_at = rd_vec3f(cam + 0x080u);
        const Vec3f cam_eye = rd_vec3f(cam + 0x08Cu);
        s.dist = dist_xyz(cam_at, cam_eye);
        if (!s.free_cam_enabled) {
            s.pitch = rds16(cam + 0x182u);  // camDir.x
            s.yaw   = rds16(cam + 0x184u);  // camDir.y
        }

        if (cdx * cdx + cdy * cdy > 900) {
            s.free_cam_enabled = 1;
        }

        const u32 gctx = rd32(cam + 0x0D4u);
        const u32 player = rd32(cam + 0x0D8u);
        if (!gctx || !player || !is_in_game_or_boss_challenge()) {
            s.free_cam_enabled = 0;
        } else {
            const s16 scene_num = rds16(gctx + 0x0104u);
            const u32 main_cam_va = gctx + 0x0364u;
            const u32 p_flags1 = rd32(player + 0x1710u);
            const u32 p_flags2 = rd32(player + 0x1714u);
            const s16 status = rds16(cam + 0x188u);
            const s16 setting = rds16(cam + 0x18Au);

            if (scene_num == 0x45 || cam != main_cam_va ||
                (p_flags1 & 0x20938230u) != 0 || (p_flags2 & 0x00040000u) != 0 ||
                status != 7 ||
                setting == 0x14 || setting == 0x15 || setting == 0x19 || setting == 0x1A ||
                setting == 0x1B || setting == 0x1D || setting == 0x23 || setting == 0x40 || setting == 0x46) {
                s.free_cam_enabled = 0;
            }
        }

        c->r[0] = s.free_cam_enabled ? 1u : 0u;
        return;
    }

    if (op == 1) {
        // Op 1: After Camera_CheckWater & Camera_UpdateInterface(0), prepare `at` & `eye` in scratch stack
        const u32 scratch = c->r[2];
        update_hot_room_and_distortion(cam);
        wr8(is_tw_version() ? 0x00508A30u : 0x004FC648u, 0);  // GyroDrawHUDIcon = 0

        const u32 player = rd32(cam + 0x0D8u);
        if (!player || !scratch) {
            c->r[0] = 0;
            return;
        }

        if (rd32(player + 0x07Cu) == 0) {  // !player->actor.floorPoly
            wr16(cam + 0x1A6u, 1);  // animState = 1
            wr16(cam + 0x192u, 0);  // behaviorFlags = 0
        }

        // Copy player->actor.world (0x14 bytes at +0x028) into camera->playerPosRot (+0x0DC)
        std::memcpy(gptr(cam + 0x0DCu), gptr(player + 0x028u), 0x14u);

        const u32 save_ctx = is_tw_version() ? 0x00595FD0u : 0x00587958u;
        const s32 link_age = rds32(save_ctx + 0x0004u);
        const u8 mq_flag = rd8(save_ctx + 0x000Eu);
        const u32 p_flags1 = rd32(player + 0x1710u);

        Vec3f at = rd_vec3f(cam + 0x0DCu);
        const float head_h = (link_age ? 38.0f : 50.0f) * ((p_flags1 & 0x00002000u) ? 0.5f : 1.0f);
        at.y += head_h;
        Vec3f eye_pos = at;

        int cdx = 0, cdy = 0;
        kernel::hid_cstick_read(cdx, cdy);
        if (cdx * cdx + cdy * cdy > 900) {
            const int x_sign = (((s.controls & 1u) ^ (mq_flag ? 1u : 0u)) != 0u) ? -1 : 1;
            const int y_sign = ((s.controls & 2u) != 0u) ? -1 : 1;
            s.yaw = (s16)(s.yaw - (s16)(cdx * (int)s.speed * x_sign));
            s.pitch = clamp_pitch((float)s.pitch + (float)(cdy * (int)s.speed * y_sign));
        }

        const float target_dist = (link_age ? 150.0f : 200.0f) - 50.0f * sins((u16)s.pitch);
        s.dist = lerpf(s.dist, target_dist, 0.5f);
        eye_pos.x -= s.dist * coss((u16)s.pitch) * sins((u16)s.yaw);
        eye_pos.y -= s.dist * sins((u16)s.pitch);
        eye_pos.z -= s.dist * coss((u16)s.pitch) * coss((u16)s.yaw);

        // Zero scratch frame and store `at` (+0x00) and `eye.pos` (+0x10)
        std::memset(gptr(scratch), 0, 0x64u);
        wr_vec3f(scratch + 0x00u, at);
        wr_vec3f(scratch + 0x10u, eye_pos);

        c->r[0] = 1u;
        return;
    }

    if (op == 2) {
        // Op 2: Finalize camera view, quake offsets, out dir, room camera setting, and FoV
        const u32 out_va = c->r[2];
        const u32 scratch = c->r[3];
        const u32 gctx = rd32(cam + 0x0D4u);
        const u32 player = rd32(cam + 0x0D8u);
        if (!gctx || !player || !scratch) {
            c->r[0] = 0;
            return;
        }

        const Vec3f at = rd_vec3f(scratch + 0x00u);
        const Vec3f eye_pos = rd_vec3f(scratch + 0x10u);
        const Vec3f new_at = lerpv(rd_vec3f(cam + 0x080u), at, 0.3f);
        const Vec3f new_eye = lerpv(rd_vec3f(cam + 0x08Cu), eye_pos, 0.3f);

        wr_vec3f(cam + 0x080u, new_at);      // camera->at
        wr_vec3f(cam + 0x08Cu, new_eye);     // camera->eye
        wr_vec3f(cam + 0x0A4u, new_eye);     // camera->eyeNext

        Vec3f view_at = new_at;
        Vec3f view_eye = new_eye;
        if (rds32(scratch + 0x5Cu) != 0) {
            const Vec3f at_off = rd_vec3f(scratch + 0x38u);
            const Vec3f eye_off = rd_vec3f(scratch + 0x44u);
            view_at.x += at_off.x; view_at.y += at_off.y; view_at.z += at_off.z;
            view_eye.x += eye_off.x; view_eye.y += eye_off.y; view_eye.z += eye_off.z;
        }
        wr_vec3f(gctx + 0x01C4u, view_at);   // globalCtx->view.at
        wr_vec3f(gctx + 0x01B8u, view_eye);  // globalCtx->view.eye
        wr_vec3f(gctx + 0x01D0u, {0.0f, 1.0f, 0.0f});  // globalCtx->view.up

        // inputDir (+0x17C), camDir (+0x182), and Vec3s* out
        wr16(cam + 0x17Cu, (u16)s.pitch); wr16(cam + 0x17Eu, (u16)s.yaw); wr16(cam + 0x180u, 0);
        wr16(cam + 0x182u, (u16)s.pitch); wr16(cam + 0x184u, (u16)s.yaw); wr16(cam + 0x186u, 0);
        if (out_va) {
            wr16(out_va + 0u, (u16)s.pitch);
            wr16(out_va + 2u, (u16)s.yaw);
            wr16(out_va + 4u, 0);
        }

        // Room camera setting update
        const u8 bg_id = rd8(player + 0x081u);
        const s16 new_cam_idx = (s16)(rd32(scratch + 0x60u) & 0xFFFFu);
        s16 new_setting = 0;
        if (new_cam_idx >= 0 && bg_id == 0x32u) {
            const u32 col_hdr = rd32(gctx + 0x0A98u);  // colCtx.stat.colHeader
            if (col_hdr) {
                const u32 cam_data_list = rd32(col_hdr + 0x24u);
                if (cam_data_list) {
                    new_setting = (s16)rd16(cam_data_list + (u32)new_cam_idx * 8u);
                }
            }
        }
        const u32 save_ctx = is_tw_version() ? 0x00595FD0u : 0x00587958u;
        const s32 link_age = rds32(save_ctx + 0x0004u);
        const float player_y = rdf32(player + 0x028u + 4u);
        const float floor_y = rdf32(player + 0x084u);
        if (new_cam_idx != -1 && new_setting != 0 &&
            (new_setting != 0x35 || link_age != 0) &&
            (player_y - floor_y < 2.0f)) {
            wr16(cam + 0x190u, (u16)new_cam_idx);  // camDataIdx
            const s16 cur_setting = rds16(cam + 0x18Au);
            if (new_setting != cur_setting) {
                wr16(cam + 0x19Cu, (u16)cur_setting);  // prevSetting
                wr16(cam + 0x18Au, (u16)new_setting);  // setting
                wr16(cam + 0x18Cu, 0);                 // mode = 0
            }
        }

        const float new_fov = lerpf(rdf32(cam + 0x144u), 55.0f, 0.05f);
        wrf32(cam + 0x144u, new_fov);
        wrf32(gctx + 0x0198u, new_fov);
        c->r[0] = 1u;
        return;
    }

    c->r[0] = 0;
}

}  // namespace oot3d_freecam
