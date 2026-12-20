// motion_plus.h against a Wii Remote as the console's library shows it: MotionPlus on or off, what's plugged in, and whether its data comes
// through. Build: g++ -std=c++20 -Iport/wiiu tools/test_motion_plus.cpp
#include "motion_plus.h"

#include <cstdio>
#include <initializer_list>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf(__VA_ARGS__); printf("\n"); } } while (0)

using M = MotionPlus;
struct Remote {
    bool has_plus = true, passes = true;  // a MotionPlus in it; a Nunchuk its MotionPlus can read (some copies can't be)
    int plugged = M::CORE;
    bool connected = true, mplus = false;
    M m;
    uint32_t ms = 1000, naming = 0;
    int asked = 0, offs = 0;
    void ask(bool want) {
        if (want && !has_plus) return;
        if (mplus != want) naming = ms + 300;  // whatever is plugged in is found anew
        mplus = want;
    }
    uint8_t type() const {
        if (!connected) return M::GONE;
        const bool named = ms >= naming;
        if (!mplus) return named ? plugged : M::CORE;
        return !named || plugged == M::CORE ? M::MPLUS : plugged == M::NUNCHUK ? M::MPLUS_NUNCHUK : M::MPLUS_CLASSIC;
    }
    bool data() const { return mplus && passes && type() == M::MPLUS_NUNCHUK; }
    bool works() const { return type() == plugged || data() || (plugged == M::CORE && type() == M::MPLUS); }
    void plug(int what) { plugged = what, naming = ms + 300; }
    void run(uint32_t for_ms) {
        for (const uint32_t end = ms + for_ms; ms < end; ms += 16) {
            const M::Do d = m.step(type(), data(), ms);
            if (d == M::ON) asked++, ask(true);
            if (d == M::OFF) offs++, ask(false);
        }
    }
};

int main() {
    {
        Remote r;  // issue 470: seen before its Nunchuk
        r.run(2500);
        CHECK(r.mplus && r.works(), "alone: the gyro");
        r.plug(M::NUNCHUK), r.run(1000);
        CHECK(r.mplus && r.data(), "a Nunchuk plugged in later: the gyro and the stick");
        r.run(60000);
        CHECK(r.asked == 1 && !r.offs, "asked once: %d, %d", r.asked, r.offs);
        r.plug(M::CLASSIC), r.run(1000);
        CHECK(!r.mplus && r.works(), "a Classic Controller: read by itself");
        r.run(60000);
        CHECK(!r.mplus && r.asked == 1, "and left so");
        r.plug(M::NUNCHUK), r.run(3000);
        CHECK(r.mplus && r.data(), "the Nunchuk back: the gyro and the stick");
        r.plug(M::CORE), r.run(5000);
        CHECK(r.mplus && r.works(), "alone again");
    }
    for (int first : {(int)M::NUNCHUK, (int)M::CLASSIC}) {  // plugged in from the start
        Remote r;
        r.plug(first), r.run(20000);
        CHECK(r.works() && r.mplus == (first == M::NUNCHUK), "from the start: %d", first);
    }
    {
        Remote r;  // a Nunchuk MotionPlus can't read
        r.passes = false, r.plug(M::NUNCHUK), r.run(8000);
        CHECK(!r.mplus && r.works(), "its stick without the gyro");
        r.run(60000);
        CHECK(!r.mplus && r.asked == 1, "not asked again: %d", r.asked);
        r.connected = false, r.run(100), r.connected = true, r.passes = true, r.run(3000);
        CHECK(r.mplus && r.data(), "connected again: asked anew");
    }
    {
        Remote r;  // an older Wii Remote without MotionPlus
        r.has_plus = false, r.plug(M::NUNCHUK), r.run(60000);
        CHECK(r.works() && r.asked == 1 && r.offs == 1, "no MotionPlus: asked once, then left alone: %d %d", r.asked, r.offs);
    }
    if (failures) return printf("%d checks failed\n", failures), 1;
    printf("motion plus: the gyro with a Nunchuk's stick, a Classic Controller by itself\n");
    return 0;
}
