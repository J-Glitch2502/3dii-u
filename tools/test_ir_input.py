"""Compile the actual frontend mapping and right-stick selection without a console or game."""
from pathlib import Path
import re
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'win'))
import build3ds


def function(source, signature):
    start = source.index(signature)
    at = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[at] == '{') - (source[at] == '}')
        at += 1
    return source[start:at]


def main():
    source = (ROOT / 'port/wiiu/frontend_wiiu.cpp').read_text()
    keys = source.index('static constexpr struct { buttons::Key key; u32 pad, pro; } k_keys[]')
    mapped = '\n'.join([source[keys:source.index('};', keys) + 2], function(source, 'static void press_as_3ds('), function(source, 'static u32 pro_as_gamepad(')])
    start = source.index('        float rx = pad_rx, ry = pad_ry;')
    selection = source[start:source.index('        cx = ', start)]
    slots = re.search(r'constexpr int kSlots = \d+;', source).group()  # the controller channels, then a GameCube adapter's ports
    constants = sorted(set(re.findall(r'(?:VPAD|WPAD_PRO)_(?:BUTTON|TRIGGER)_\w+', mapped + selection)))
    definitions = []
    for prefix in ('VPAD', 'WPAD_PRO'):
        values = [v for v in constants if v.startswith(prefix + '_BUTTON')]
        definitions.extend(f'constexpr u32 {v}=1u<<{i};' for i, v in enumerate(values))
    definitions += [f'constexpr u32 {v}={v.replace("TRIGGER", "BUTTON")};' for v in constants if '_TRIGGER_' in v]
    code = '#include <cassert>\n#include <cmath>\n#include "button_map.h"\nusing u32=unsigned;\nstruct { buttons::Row buttons[buttons::kKinds]; } g_settings;\n' + '\n'.join([slots] + definitions) + '\n' + mapped
    code += '''
struct Input {float x,y; bool zl,zr,r;};
static Input select(float pad_rx,float pad_ry,u32 pad_held,const float pro_rx[kSlots],const float pro_ry[kSlots],const u32 pro_hold[kSlots]) {
''' + selection + '''
buttons::Pressed p;  // as hid_thread adds them up, for a game with a Circle Pad Pro
press_as_3ds(buttons::GamePad, pad_held, true, p);
for (int i = 0; i < kSlots; i++) press_as_3ds(buttons::Pro, pro_hold[i], true, p);
return {rx,ry,p.zl,p.zr,p.r};
}
int main() {
    const auto as = [](buttons::Kind kind, u32 hold, bool extra) { buttons::Pressed p; press_as_3ds(kind, hold, extra, p); return p.pad; };
    const auto map_buttons = [&](u32 hold, bool aliases) { return as(buttons::GamePad, hold, !aliases); };
    const auto map_pro = [&](u32 hold, bool aliases) { return as(buttons::Pro, hold, !aliases); };
    for(bool aliases : {false,true}) {
        assert(map_buttons(VPAD_BUTTON_L|VPAD_BUTTON_R, aliases)==(3u<<8));
        assert(map_pro(WPAD_PRO_BUTTON_L|WPAD_PRO_BUTTON_R, aliases)==(3u<<8));
        assert(map_buttons(VPAD_BUTTON_ZL|VPAD_BUTTON_ZR, aliases)==(aliases?(3u<<8):0));
        assert(map_pro(WPAD_PRO_BUTTON_ZL|WPAD_PRO_BUTTON_ZR, aliases)==(aliases?(3u<<8):0));
        assert(map_buttons(VPAD_BUTTON_A|VPAD_BUTTON_X, aliases)==(1u|(1u<<10)));
        assert(map_pro(WPAD_PRO_BUTTON_A|WPAD_PRO_BUTTON_X, aliases)==(1u|(1u<<10)));
    }
    buttons::choose(g_settings.buttons[buttons::Pro], buttons::A, buttons::AsB);  // the player's own: that controller's alone
    assert(map_pro(WPAD_PRO_BUTTON_A, false)==2 && map_buttons(VPAD_BUTTON_A, false)==1);
    assert(pro_as_gamepad(WPAD_PRO_TRIGGER_ZL|WPAD_PRO_TRIGGER_ZR|WPAD_PRO_BUTTON_STICK_L)==
           (VPAD_BUTTON_ZL|VPAD_BUTTON_ZR|VPAD_BUTTON_STICK_L));
    assert(pro_as_gamepad(WPAD_PRO_BUTTON_STICK_R|WPAD_PRO_BUTTON_MINUS)==
           (VPAD_BUTTON_STICK_R|VPAD_BUTTON_MINUS));
    float x[kSlots]={0.1f,-0.8f,0.2f,0}, y[kSlots]={0.1f,0.1f,0.1f,0};
    u32 h[kSlots]={WPAD_PRO_BUTTON_ZR,WPAD_PRO_BUTTON_R,0,0};
    auto input=select(0.1f,0.1f,VPAD_BUTTON_ZL,x,y,h);
    assert(input.x==-0.8f && input.y==0.1f && input.zl && input.zr && input.r);
    input=select(0.9f,-0.9f,0,x,y,h);
    assert(input.x==0.9f && input.y==-0.9f && !input.zl && input.zr && input.r);
    for(int i=0;i<kSlots;i++) {x[i]=y[i]=0;h[i]=0;}
    input=select(0,0,0,x,y,h);
    assert(input.x==0 && input.y==0 && !input.zl && !input.zr && !input.r);
    y[kSlots-1]=0.5f;h[kSlots-1]=WPAD_PRO_BUTTON_R;  // the last slot counts as the first does
    input=select(0,0,0,x,y,h);
    assert(input.y==0.5f && input.r && !input.zl && !input.zr);
}
'''
    code = '#include <initializer_list>\n' + code
    out = Path(build3ds.WORK) / 'selftest/ir_input'
    out.mkdir(parents=True, exist_ok=True)
    cpp, exe = out / 'input.cpp', out / 'input.exe'
    cpp.write_text(code)
    subprocess.run(build3ds.HOST_CXX + ['-std=c++20','-O1','-static','-I'+str(ROOT / 'port/wiiu'),str(cpp),'-o',str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=10)
    # Mapping is recalculated from held state each iteration, even without a fresh VPAD sample.
    thread = function(source, 'static int hid_thread(')
    assert 'pad_buttons' not in thread
    assert 'press_as_3ds(buttons::GamePad, pad_held, extra_pad, pressed);' in thread
    assert 'press_as_3ds(kinds[ch], pro_hold[ch], extra_pad, pressed);' in thread and 'press_as_3ds(kinds[i], hold, extra_pad, pressed);' in thread
    assert 'pro_x[ch] = pro_y[ch] = pro_rx[ch] = pro_ry[ch] = 0;' in thread
    assert 'overlay_pressed(st.trigger, st.hold)' in thread
    assert 'overlay_pressed(down, pro_as_gamepad(pro_hold[ch]))' in thread
    assert 'menu_took_input = menu_was_open || wiiu::menu_open();' in thread
    assert re.search(r'if \(menu_took_input\) \{\s*pressed = \{\};[^}]*kernel::hid_extra_pad\(0, 0, false, false, false\);', thread)
    print('IR input: actual GamePad/Pro mappings, menu chord, strongest right stick and trigger merging passed')


if __name__ == '__main__':
    main()
