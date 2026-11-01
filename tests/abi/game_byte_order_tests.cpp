#include <Game/LiveActor/Binder.hpp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace {
void require(bool ok, const char* why) { if (!ok) { std::fprintf(stderr, "game byte order: %s\n", why); std::abort(); } }
// The two low bits are unnamed padding, as on the console.
template <class T> unsigned char raw(const T& value) { unsigned char byte; std::memcpy(&byte, &value, 1); return byte & 0xfc; }
}

int main() {
    // LiveActorUtil sets 0x20 for _2 and clears 0x80 for _0 through the raw byte.
    using BinderFlags = decltype(std::declval<Binder&>()._1EC);
    static_assert(sizeof(BinderFlags) == 1, "binder flags stay one byte");
    BinderFlags flags{};
    flags._0 = 1; require(raw(flags) == 0x80, "_0 is the top bit");
    flags = {}; flags._2 = 1; require(raw(flags) == 0x20, "_2 is bit 5");
    flags = {}; flags._5 = 1; require(raw(flags) == 0x04, "_5 is bit 2");

    std::puts("binder flag bits match the console");
}
