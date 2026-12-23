// Checks, on a PC, the vertex shader that reads its bool uniforms as it runs (shadergen.h's kVsBoolsMade): for a small program made up here
// that tests eleven bools, one more than a build makes every set of; shader_ends, which keeps a set no run ends with out of the build; and
// how a forward jump is written. `python tools/selftest.py` builds it with the generator's own objects.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "shadergen.h"

using namespace gpu;

static int failures;
static void expect(bool ok, const char *what) {
    if (!ok) {
        failures++;
        printf("FAILED: %s\n", what);
    }
}

// ---- PICA instructions (shader.cpp's decode_one has the layouts)
static u32 mov(u32 out, u32 in) { return 0x13u << 26 | out << 21 | in << 12; }  // o<out> = v<in>, with operand descriptor 0
static u32 flow(u32 op, u32 bid, u32 dst, u32 num) { return op << 26 | bid << 22 | dst << 10 | num; }
enum : u32 { NOP = 0x21u << 26, END = 0x22u << 26, CALLU = 0x26, IFU = 0x27, IFC = 0x28, LOOP = 0x29, JMPU = 0x2d };

// Bools 0 to `bools` - 1 each decide something: an if, an if with an else, a call, a jump taken when its bool is clear, then plain ifs.
static std::vector<u32> program(u32 bools) {
    std::vector<u32> c = {
        flow(IFU, 0, 2, 0), mov(0, 0),             //  0: if (b0) o0 = v0
        flow(IFU, 1, 4, 1), mov(1, 1), mov(1, 2),  //  2: if (b1) o1 = v1; else o1 = v2
        flow(CALLU, 2, 27, 1),                     //  5: if (b2) call 27
        flow(JMPU, 3, 8, 1), mov(2, 3), NOP,       //  6: if (!b3) skip the next: o2 = v3
    };
    for (u32 b = 4; b < 11; b++) {                 //  9: if (b4) ... if (b10), two words each
        c.push_back(b < bools ? flow(IFU, b, (u32)c.size() + 2, 0) : NOP);
        c.push_back(mov(3, b & 3));
    }
    c.insert(c.end(), {NOP, END, NOP, NOP, mov(5, 0), NOP});  // 23; the called routine is word 27
    return c;
}

int main() {
    u32 swizzle[512] = {0x36F};  // descriptor 0: all four components, in order
    const u8 iu[4][4] = {};
    s8 slots[24];
    memset(slots, -1, sizeof slots);
    for (int i = 0; i < 4; i++) slots[i] = (s8)i;  // the position is output register 0

    std::vector<u32> eleven = program(11), ten = program(10);
    expect(eleven.size() == 29 && eleven[27] == mov(5, 0), "the made-up program's layout");
    eleven.resize(512);
    ten.resize(512);
    ShaderProgram *p = shader_decode(eleven.data(), 29, swizzle), *q = shader_decode(ten.data(), 29, swizzle);
    expect(vs_open_bools(p, 0) == 0x7FF, "eleven bools are more than a build makes every set of: all eleven are left open");
    expect(vs_open_bools(q, 0) == 0, "ten bools: every set is made, none left open");

    u32 inputs = 0;
    const std::string open = gen_vs_glsl(p, 0, 0, iu, slots, &inputs, 0x7FF);
    expect(!open.empty(), "the program is written with its bools left open");
    for (u32 b = 0; b < 11; b++) expect(open.find("((uInt[0].w >> " + std::to_string(b) + ") & 1) != 0") != std::string::npos, "every open bool is read from the uniform block");
    // the sense of each kind of test: what follows it is what the program does when the test holds
    const size_t if1 = open.find("if (((uInt[0].w >> 1) & 1) != 0) {"), else1 = open.find("} else {", if1), v1 = open.find("v1", if1), v2 = open.find("v2", if1);
    expect(if1 != std::string::npos && v1 < else1 && else1 < v2, "an if on an open bool: its own branch first, the other after the else");
    const size_t if3 = open.find("if (!(!(((uInt[0].w >> 3) & 1) != 0))) {"), v3 = open.find("v3", if3);
    expect(if3 != std::string::npos && v3 < open.find('}', if3), "a jump taken when its bool is clear: what it skips runs when the bool is set");

    // decided the usual way, nothing is read as it runs, and each set of bools gives its own code
    bool none[16] = {}, some[16] = {}, others[16] = {};
    some[1] = some[3] = true;
    others[0] = others[2] = others[10] = true;
    const std::string a = gen_vs_glsl(p, 0, 0, iu, slots, &inputs), b = gen_vs_glsl(p, 0, 1u << 1 | 1u << 3, iu, slots, &inputs);
    expect(!a.empty() && !b.empty() && a != b, "the same program with its bools decided");
    expect(a.find("uInt[0].w") == std::string::npos && b.find("uInt[0].w") == std::string::npos, "a shader with its bools decided reads none of them");
    // (the program's own code: every input is declared above main, read or not)
    const std::string code_a = a.substr(a.find("void main()")), code_b = b.substr(b.find("void main()"));
    expect(code_a.find("v2") != std::string::npos && code_a.find("v1") == std::string::npos && code_b.find("v1") != std::string::npos && code_b.find("v2") == std::string::npos,
           "decided, only the branch a bool selects is there");

    // the open shader has one key whatever the bools are, and no decided shader's key
    const u64 k = vs_variant_key(p, 0, none, slots, 0x7FF);
    expect(k == vs_variant_key(p, 0, some, slots, 0x7FF) && k == vs_variant_key(p, 0, others, slots, 0x7FF), "open bools aren't in the open shader's key");
    expect(k != vs_variant_key(p, 0, none, slots) && k != vs_variant_key(p, 0, some, slots), "the open shader's key is no decided shader's");
    expect(vs_variant_key(p, 0, some, slots) != vs_variant_key(p, 0, others, slots), "decided shaders keep a key for each set");

    // a set of bools under which the program goes round for ever, which a build making every set makes up: 0: if (b14) jump to 3; 1: o0 = v0;
    // 2: if (b0) jump back to 1; 3: end. With b0 and not b14 no run ends.
    std::vector<u32> loop = {flow(JMPU, 14, 3, 0), mov(0, 0), flow(JMPU, 0, 1, 0), END};
    loop.resize(512);
    ShaderProgram *r = shader_decode(loop.data(), 4, swizzle);
    expect(!shader_ends(r, 0, 1u << 0), "jumping back on b0 with b14 clear never ends");
    expect(shader_ends(r, 0, 0) && shader_ends(r, 0, 1u << 14) && shader_ends(r, 0, 1u << 0 | 1u << 14), "every other set ends");
    expect(shader_ends(p, 0, 0) && shader_ends(p, 0, 0x7FF), "the program above ends with any set");
    // one that ends only by an if: 0: if (b1) run 1, else 2; 1: if (b0) jump to 1, which runs the word before the if's end, so it closes; 2: end
    std::vector<u32> by_if = {flow(IFU, 1, 2, 1), flow(JMPU, 0, 1, 0), END, NOP};
    by_if.resize(512);
    ShaderProgram *f = shader_decode(by_if.data(), 4, swizzle);
    expect(shader_ends(f, 0, 1u << 0 | 1u << 1) && shader_ends(f, 0, 1u << 0), "a run that only leaves through an if's end ends");

    // A forward jump over a stretch that nests is an if around it, and the code after it is written once: 0: if (b0) jump to 2; 1: o1 = v1;
    // 2: o0 = v2; 3: end
    std::vector<u32> over = {flow(JMPU, 0, 2, 0), mov(1, 1), mov(0, 2), END};
    over.resize(512);
    ShaderProgram *o = shader_decode(over.data(), 4, swizzle);
    const std::string once = gen_vs_glsl(o, 0, 0, iu, slots, &inputs, 1);
    const std::string body = once.substr(once.find("void main()"));
    expect(!once.empty() && body.find("v2") != std::string::npos && body.find("v2") == body.rfind("v2"), "the code after a jump is written once");
    // A jump onto a loop's end leaves the loop open in shader_run (it pops a region only after the word before its end), so that stays with
    // the CPU: 0: loop to 2; 1: if (b0) jump to 3; 2: o0 = v0; 3: end
    std::vector<u32> onto = {flow(LOOP, 0, 2, 0), flow(JMPU, 0, 3, 0), mov(0, 0), END};
    onto.resize(512);
    ShaderProgram *l = shader_decode(onto.data(), 4, swizzle);
    expect(gen_vs_glsl(l, 0, 1u << 0, iu, slots, &inputs).empty() && !gen_vs_glsl(l, 0, 0, iu, slots, &inputs).empty(),
           "a jump onto a loop's end isn't written as the loop's end");

    std::vector<u32> deep(512, NOP);
    for (u32 i = 0; i < 8; i++) deep[i] = flow(IFU, 0, 20 - i, 0);
    deep[8] = flow(IFU, 1, 11, 0);
    deep[21] = END;
    ShaderProgram *nested = shader_decode(deep.data(), 22, swizzle);
    expect(!shader_glsl_spec(nested, 0, 1, iu, &inputs).empty(), "a ninth false IFU does not push the IF stack");
    expect(shader_glsl_spec(nested, 0, 3, iu, &inputs).empty(), "a ninth taken IFU still exceeds the IF stack");
    shader_free(nested);

    std::vector<u32> alternatives(512, NOP);
    for (u32 i = 0; i < 9; i++) {
        const u32 at = 2 * i, dst = at + 2, end = 34 - at;
        alternatives[at] = flow(IFC, 0, dst, end - dst);
    }
    alternatives[34] = END;
    ShaderProgram *else_chain = shader_decode(alternatives.data(), 35, swizzle);
    expect(!shader_glsl_spec(else_chain, 0, 0, iu, &inputs).empty(), "nested ELSE paths do not keep the IF stack slots");
    shader_free(else_chain);

    // A program's key is made from the words its entry can run, and a subroutine is its CALL's words and no more. The console's shader
    // memory keeps the end of a longer program loaded before (gpu.cpp's code_size only grows), where a build has the program alone:
    // both must make the same key. The eleven-bool program above ends with its subroutine (word 27) and a NOP.
    {
        std::vector<u32> alone = program(11), after_longer = program(11);
        // what a longer program left from word 29 on: ifs on bools 12 and 13, an instruction with another operand descriptor, its END
        after_longer.insert(after_longer.end(), {flow(IFU, 12, 31, 0), mov(6, 1) | 5, flow(IFU, 13, 33, 0), mov(7, 2) | 6, NOP, END});
        const u32 longer_words = (u32)after_longer.size();
        alone.resize(512);
        after_longer.resize(512);
        u32 swz2[512] = {0x36F, 0, 0, 0, 0, 0x36F, 0x36F};
        ShaderProgram *own = shader_decode(alone.data(), 29, swz2), *stale = shader_decode(after_longer.data(), longer_words, swz2);
        expect(vs_variant_key(own, 0, some, slots) == vs_variant_key(stale, 0, some, slots) &&
               vs_variant_key(own, 0, none, slots, 0x7FF) == vs_variant_key(stale, 0, none, slots, 0x7FF),
               "a longer program's leftover words after the last subroutine don't change the key");
        expect(vs_open_bools(stale, 0) == 0x7FF, "nor the bools the program is taken to read");
        u32 in_own = 0, in_stale = 0;
        expect(gen_vs_glsl(own, 0, 0, iu, slots, &in_own) == gen_vs_glsl(stale, 0, 0, iu, slots, &in_stale), "nor the shader written for it");
        // the subroutine's own word still counts, as does one the main program runs
        std::vector<u32> other_sub = program(11), other_main = program(11);
        other_sub[27] = mov(5, 1);
        other_main[7] = mov(2, 2);
        other_sub.resize(512);
        other_main.resize(512);
        ShaderProgram *s1 = shader_decode(other_sub.data(), 29, swz2), *s2 = shader_decode(other_main.data(), 29, swz2);
        expect(vs_variant_key(own, 0, some, slots) != vs_variant_key(s1, 0, some, slots), "a subroutine's words are in the key");
        expect(vs_variant_key(own, 0, some, slots) != vs_variant_key(s2, 0, some, slots), "the main program's words are in the key");
        // a subroutine called for two words has both
        std::vector<u32> two = program(11), two_other = program(11);
        two[5] = two_other[5] = flow(CALLU, 2, 27, 2);
        two_other[28] = mov(6, 3);
        two.resize(512);
        two_other.resize(512);
        ShaderProgram *t1 = shader_decode(two.data(), 29, swz2), *t2 = shader_decode(two_other.data(), 29, swz2);
        expect(vs_variant_key(t1, 0, some, slots) != vs_variant_key(t2, 0, some, slots), "every word a CALL covers is in the key");
        // A block that ends the program doesn't hide what comes after it: 0: if (b0) { 1: end } 2: o0 = v<n>; 3: end
        std::vector<u32> e1 = {flow(IFU, 0, 2, 0), END, mov(0, 1), END}, e2 = {flow(IFU, 0, 2, 0), END, mov(0, 2), END};
        e1.resize(512);
        e2.resize(512);
        ShaderProgram *b1 = shader_decode(e1.data(), 4, swz2), *b2 = shader_decode(e2.data(), 4, swz2);
        expect(vs_variant_key(b1, 0, none, slots) != vs_variant_key(b2, 0, none, slots), "the words after an if whose block ends the program are in the key");
        // A jump out of a subroutine never returns: what it lands on is read to the next END, like the main program.
        // 0: call 3 for one word; 1: end; 2: nop; 3: jump to 5; 4: nop; 5: o0 = v<n>; 6: end
        std::vector<u32> j1 = {flow(0x24, 0, 3, 1), END, NOP, flow(0x2c, 0, 5, 0), NOP, mov(0, 1), END}, j2 = j1;
        j2[5] = mov(0, 2);
        j1.resize(512);
        j2.resize(512);
        ShaderProgram *g1 = shader_decode(j1.data(), 7, swz2), *g2 = shader_decode(j2.data(), 7, swz2);
        expect(vs_variant_key(g1, 0, none, slots) != vs_variant_key(g2, 0, none, slots), "the words a jump out of a subroutine lands on are in the key");
        // So does an if that skips its block onto the subroutine's end: shader_run looks for the return only as it steps from one word to
        // the next. 0: call 3 for two words; 1: end; 2: nop; 3: if (b0) { 4: nop } 5: o0 = v<n>; 6: end
        std::vector<u32> k1 = {flow(0x24, 0, 3, 2), END, NOP, flow(IFU, 0, 5, 0), NOP, mov(0, 1), END}, k2 = k1;
        k2[5] = mov(0, 2);
        k1.resize(512);
        k2.resize(512);
        ShaderProgram *h1 = shader_decode(k1.data(), 7, swz2), *h2 = shader_decode(k2.data(), 7, swz2);
        expect(vs_variant_key(h1, 0, none, slots) != vs_variant_key(h2, 0, none, slots), "the words an if skips to at a subroutine's end are in the key");
        // A main program with no END of its own does run into what lies after it, on a 3DS too: those words stay in its key.
        std::vector<u32> open_end = {mov(0, 0), mov(1, 1)}, open_tail = {mov(0, 0), mov(1, 1), mov(2, 2), END};
        open_end.resize(512, 0);
        open_tail.resize(512, 0);
        ShaderProgram *n1 = shader_decode(open_end.data(), 2, swz2), *n2 = shader_decode(open_tail.data(), 4, swz2);
        expect(vs_variant_key(n1, 0, none, slots) != vs_variant_key(n2, 0, none, slots), "a main program that doesn't end keeps the words it runs into");
        for (ShaderProgram *x : {own, stale, s1, s2, t1, t2, b1, b2, g1, g2, h1, h2, n1, n2}) shader_free(x);
    }

    printf(failures ? "open bools: %d failed\n" : "open bools: ok\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
