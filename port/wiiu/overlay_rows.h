#pragma once

namespace wiiu::overlay {
struct Rows {
    int smooth, keyboard, states, network, backup, restore, sync, restart, quit;

    constexpr Rows(bool cap, bool resumable, bool modern, bool reload, bool savesync = false)
        : smooth(modern ? (cap ? 9 : 8) : -1), keyboard(modern ? smooth + 1 : -1),
          states((cap ? 9 : 8) + 2 * modern), network(states + 2 * resumable),
          backup(modern ? network + 1 : -1),
          restore(modern ? network + 2 : -1),
          sync(modern && savesync ? network + 3 : -1),
          restart(modern && reload ? network + 3 + savesync : -1),
          quit(network + (modern ? 3 + reload + savesync : 1)) {}

    constexpr int count() const { return quit + 1; }
    constexpr float height() const { return (330.0f - (count() - 1) * gap) / count(); }
    constexpr float top(int row) const { return first + row * (height() + gap); }

    constexpr int hit(int x, int y) const {
        if (x < 40 || x >= 814 || y < first) return -1;
        const int row = int((y - first) / (height() + gap));
        return row < count() && y < top(row) + height() ? row : -1;
    }

    static constexpr float first = 82, gap = 5;
};

// The page on the two saves of 3dssavesync: two cards side by side, a line on how they compare, then what can be done
struct SavePage {
    static constexpr int count = 4;
    static constexpr float card_top = 80, card_bottom = 250, verdict = 256, first = 282, height = 29, gap = 5;
    static constexpr float top(int line) { return first + line * (height + gap); }
    static constexpr int hit(int x, int y) {
        if (x < 40 || x >= 814 || y < first) return -1;
        const int line = int((y - first) / (height + gap));
        return line < count && y < top(line) + height ? line : -1;
    }
};
}
