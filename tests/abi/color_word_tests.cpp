#include "Game/Util/Color.hpp"
#include <cstdio>
#include <cstdlib>
namespace {
void check(bool ok, const char* why) {
    if (!ok) {
        std::fprintf(stderr, "colour words: %s\n", why);
        std::abort();
    }
}
}
int main() {
    const Color8 shadow(0x00000080u);
    check(shadow.r == 0 && shadow.g == 0 && shadow.b == 0 && shadow.a == 0x80, "the low byte of a word is alpha");
    const Color8 effect(0x12345600u);
    check(effect.r == 0x12 && effect.g == 0x34 && effect.b == 0x56 && effect.a == 0, "the high byte of a word is red");
    const Color8 light(70, 35, 11, 80);
    check(static_cast<u32>(light) == 0x46230b50u, "a colour converts to its console word");
    std::puts("colour words passed");
}
