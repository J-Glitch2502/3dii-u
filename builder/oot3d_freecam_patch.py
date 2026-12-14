"""In-.text ARM11 stub injector for OoT3D Native Free Camera (Roberto-Nessy port).

Patches ONLY 1 instruction at `Camera_Update + 4` and places a 46-instruction
(184-byte) ARM stub inside the unused zero-padded end of `.text` (e.g.
0x004C99A8..0x004CA000 on USA/EUR/JP, 0x004CF3C4..0x004D0000 on TW), bumping
`text.size` up to the end of its existing `text_pages` page boundary so:
  - `len(code.bin)` does NOT change by a single byte
  - `rodata`, `data`, and `bss` addresses/sizes do NOT change
  - `3dsrecomp` statically translates the stub into native PowerPC C code
  - Pre-learned OoT3D shaders and upstream function tables remain 100% active
"""
from __future__ import annotations

import json
import os
import struct
from typing import Dict, Tuple

# Per-region exact addresses from Roberto-Nessy/OoT3D_Standalone_Free_Cam
OOT3D_SPECS: Dict[int, dict] = {
    # USA (0004000000033500) - Rev 0 & Rev 1 share identical .text layout
    0x0004000000033500: {
        'region': 'USA',
        'cam_hook': 0x002D84C8,
        'orig_insn': 0xE1A06000,   # mov r6, r0
        'epilogue': 0xE8BD8FF0,    # ldmia sp!, {r4-r11, pc}
        'stub_va': 0x004C99A8,
        'text_end': 0x004CA000,
        'check_water': 0x002D06A0,
        'update_iface': 0x00330D84,
        'bg_check': 0x003553FC,
        'quake_update': 0x004787C8,
        'get_cam_data': 0x0047BFD8,
    },
    # EUR (0004000000033600)
    0x0004000000033600: {
        'region': 'EUR',
        'cam_hook': 0x002D84C8,
        'orig_insn': 0xE1A06000,
        'epilogue': 0xE8BD8FF0,
        'stub_va': 0x004C99A8,
        'text_end': 0x004CA000,
        'check_water': 0x002D06A0,
        'update_iface': 0x00330D84,
        'bg_check': 0x003553FC,
        'quake_update': 0x004787E8,
        'get_cam_data': 0x0047BFF8,
    },
    # JP (0004000000033400)
    0x0004000000033400: {
        'region': 'JP',
        'cam_hook': 0x002D7FE0,
        'orig_insn': 0xE1A06000,
        'epilogue': 0xE8BD8FF0,
        'stub_va': 0x004C99A8,
        'text_end': 0x004CA000,
        'check_water': 0x002D01B8,
        'update_iface': 0x0033089C,
        'bg_check': 0x00354F14,
        'quake_update': 0x004787A0,
        'get_cam_data': 0x0047BFB0,
    },
    # TW (000400000008F800 / 000400000008F900)
    0x000400000008F800: {
        'region': 'TW',
        'cam_hook': 0x002ED2C8,
        'orig_insn': 0xE1A04001,   # mov r4, r1
        'epilogue': 0xE8BD8FF3,    # ldmia sp!, {r0, r1, r4-r11, pc}
        'stub_va': 0x004CF3C4,
        'text_end': 0x004D0000,
        'check_water': 0x002E29D4,
        'update_iface': 0x002E276C,
        'bg_check': 0x00295D90,
        'quake_update': 0x00159FC0,
        'get_cam_data': 0x0015D958,
    },
}
OOT3D_SPECS[0x000400000008F900] = OOT3D_SPECS[0x000400000008F800]


def _arm_b(src_va: int, dst_va: int, cond: int = 0xE) -> int:
    off = (dst_va - (src_va + 8)) // 4
    return (cond << 28) | 0x0A000000 | (off & 0x00FFFFFF)


def _arm_bl(src_va: int, dst_va: int) -> int:
    off = (dst_va - (src_va + 8)) // 4
    return 0xEB000000 | (off & 0x00FFFFFF)


def build_stub_words(spec: dict) -> list[int]:
    base = spec['stub_va']
    words: list[int] = []
    labels: Dict[str, int] = {}
    fixups: list[Tuple[int, str, int]] = []  # (idx, label, cond)

    def emit(w: int) -> None:
        words.append(w & 0xFFFFFFFF)

    def cur_va() -> int:
        return base + len(words) * 4

    def emit_b_label(lbl: str, cond: int = 0xE) -> None:
        fixups.append((len(words), lbl, cond))
        words.append(0)

    # Entry from Camera_Update + 4: r0 = Vec3s* out, r1 = Camera* camera
    emit(0xE1A04000)  # mov r4, r0
    emit(0xE1A05001)  # mov r5, r1
    emit(0xE24DD064)  # sub sp, sp, #0x64 (keeps sp 8-byte AAPCS aligned)

    # Op 0: check Camera_FreeCamEnabled(camera) + update right-stick/hotkey state
    emit(0xE3A00000)  # mov r0, #0
    emit(0xE1A01005)  # mov r1, r5
    emit(0xEF00007E)  # svc 0x7E
    emit(0xE3500000)  # cmp r0, #0
    emit_b_label('active', cond=0x1)  # bne active

    # Disabled: restore stack & args, run overwritten instruction, resume Camera_Update + 8
    emit(0xE28DD064)  # add sp, sp, #0x64
    emit(0xE1A00004)  # mov r0, r4
    emit(0xE1A01005)  # mov r1, r5
    emit(spec['orig_insn'])
    emit(_arm_b(cur_va(), spec['cam_hook'] + 4))

    labels['active'] = cur_va()
    emit(0xE1A00005)  # mov r0, r5
    emit(_arm_bl(cur_va(), spec['check_water']))
    emit(0xE3A00000)  # mov r0, #0
    emit(_arm_bl(cur_va(), spec['update_iface']))

    # Op 1: HotRoom + Distortion + GyroDrawHUDIcon=0 + compute intended at/eye
    emit(0xE3A00001)  # mov r0, #1
    emit(0xE1A01005)  # mov r1, r5
    emit(0xE1A0200D)  # mov r2, sp
    emit(0xEF00007E)  # svc 0x7E
    emit(0xE3500000)  # cmp r0, #0
    emit_b_label('epilogue', cond=0x0)  # beq epilogue

    # Camera_BGCheckInfo(camera, &at, &eye)
    emit(0xE1A00005)  # mov r0, r5
    emit(0xE1A0100D)  # mov r1, sp (&at)
    emit(0xE28D2010)  # add r2, sp, #0x10 (&eye)
    emit(_arm_bl(cur_va(), spec['bg_check']))

    # Quake_Update(camera, &camShake) -> [sp + 0x5C]
    emit(0xE1A00005)  # mov r0, r5
    emit(0xE28D1038)  # add r1, sp, #0x38 (&camShake)
    emit(_arm_bl(cur_va(), spec['quake_update']))
    emit(0xE58D005C)  # str r0, [sp, #0x5C]

    # Camera_GetCamDataId(&globalCtx->colCtx (+0xA98), player->actor.floorPoly (+0x7C), floorBgId (+0x81))
    emit(0xE59500D4)  # ldr r0, [r5, #0xD4] (globalCtx)
    emit(0xE59510D8)  # ldr r1, [r5, #0xD8] (player)
    emit(0xE2800DA2)  # Wait: 0xA2 ror 26 = (0xA2 << 6) = 0x2880! Let's encode 0xA80 properly: 0x2A ror 26 -> imm12 = 0xD2A!
    words.pop()
    emit(0xE2800D2A)  # add r0, r0, #0xA80  (rot=13 -> ror 26 -> <<6; 0x2A << 6 = 0xA80)
    emit(0xE2800018)  # add r0, r0, #0x18   (0xA80 + 0x18 = 0xA98)
    emit(0xE5D12081)  # ldrb r2, [r1, #0x81]
    emit(0xE591107C)  # ldr r1, [r1, #0x7C]
    emit(_arm_bl(cur_va(), spec['get_cam_data']))
    emit(0xE58D0060)  # str r0, [sp, #0x60]

    # Op 2: Finalize camera view, quake offsets, out dir, room camera setting, and FoV
    emit(0xE3A00002)  # mov r0, #2
    emit(0xE1A01005)  # mov r1, r5
    emit(0xE1A02004)  # mov r2, r4
    emit(0xE1A0300D)  # mov r3, sp
    emit(0xEF00007E)  # svc 0x7E

    labels['epilogue'] = cur_va()
    emit(0xE28DD064)  # add sp, sp, #0x64
    emit(spec['epilogue'])

    for idx, lbl, cond in fixups:
        words[idx] = _arm_b(base + idx * 4, labels[lbl], cond=cond)

    return words


def apply_oot3d_freecam(game_dir: str, title_id: int) -> bool:
    """Inject native Free Cam stub into unpacked OoT3D `game_dir` if matching vanilla code."""
    spec = OOT3D_SPECS.get(title_id)
    if not spec:
        return False

    code_path = os.path.join(game_dir, 'code.bin')
    info_path = os.path.join(game_dir, 'info.json')
    exh_path = os.path.join(game_dir, 'exheader.bin')
    if not (os.path.isfile(code_path) and os.path.isfile(info_path)):
        return False

    with open(info_path, 'r', encoding='utf-8') as f:
        info = json.load(f)

    text_addr = info['text']['addr']
    ro_addr = info['rodata']['addr']
    if text_addr != 0x00100000 or ro_addr < spec['text_end']:
        return False

    with open(code_path, 'rb') as f:
        code = bytearray(f.read())

    hook_off = spec['cam_hook'] - text_addr
    stub_off = spec['stub_va'] - text_addr
    stub_words = build_stub_words(spec)
    stub_bytes = struct.pack(f'<{len(stub_words)}I', *stub_words)

    if stub_off + len(stub_bytes) > (spec['text_end'] - text_addr):
        return False
    if hook_off < 0 or hook_off + 4 > len(code) or stub_off + len(stub_bytes) > len(code):
        return False

    cur_hook_word = struct.unpack_from('<I', code, hook_off)[0]
    if cur_hook_word != spec['orig_insn']:
        # Either already patched by a user mod or unrecognized revision: leave untouched
        return False

    # Verify target stub area is unused zero padding
    if any(b != 0 for b in code[stub_off: stub_off + len(stub_bytes)]):
        return False

    # Write stub & 1-instruction branch at Camera_Update + 4
    code[stub_off: stub_off + len(stub_bytes)] = stub_bytes
    struct.pack_into('<I', code, hook_off, _arm_b(spec['cam_hook'], spec['stub_va']))

    with open(code_path, 'wb') as f:
        f.write(code)

    # Extend text.size within its already-allocated page boundary (spec['text_end'])
    new_text_size = max(info['text']['size'], (spec['stub_va'] - text_addr) + len(stub_bytes))
    info['text']['size'] = new_text_size
    with open(info_path, 'w', encoding='utf-8') as f:
        json.dump(info, f, indent=2)

    if os.path.isfile(exh_path):
        with open(exh_path, 'rb') as f:
            exh = bytearray(f.read())
        if len(exh) >= 0x20:
            struct.pack_into('<I', exh, 0x18, new_text_size)
            with open(exh_path, 'wb') as f:
                f.write(exh)

    return True
