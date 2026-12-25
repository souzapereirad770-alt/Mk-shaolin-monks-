// Host test of the locked-instruction helpers (x86_al/cas/xchg/fadd/for/fand/fxor), native and swapped.
//   g++ -std=c++20 -O2 [-DXBE_FORCE_SWAP] -pthread -I runtime harness/ps3tests/test_atomics.cpp -o t
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "cpu/x86_ops.h"

static int fails = 0;
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } \
    } while (0)

template <typename T>
static void single(uint8_t* mem) {
    T* p = reinterpret_cast<T*>(mem);
    const T mask = T(~T(0));
    xbe::st<T>(mem, T(0x12));
    CHECK(x86_al(p) == T(0x12));
    CHECK(x86_xchg(p, T(0x34)) == T(0x12) && xbe::ld<T>(mem) == T(0x34));
    CHECK(x86_fadd(p, T(0x10)) == T(0x34) && xbe::ld<T>(mem) == T(0x44));
    CHECK(x86_fadd(p, T(mask)) == T(0x44) && xbe::ld<T>(mem) == T(0x43));  // wraps like xadd with -1
    T exp = T(0x43);
    CHECK(x86_cas(p, &exp, T(0x50)) && xbe::ld<T>(mem) == T(0x50));
    exp = T(0x99);  // wrong guess: fails and reports what is there
    CHECK(!x86_cas(p, &exp, T(0x60)) && exp == T(0x50) && xbe::ld<T>(mem) == T(0x50));
    CHECK(x86_for(p, T(0x05)) == T(0x50) && xbe::ld<T>(mem) == T(0x55));
    CHECK(x86_fand(p, T(0x0F)) == T(0x55) && xbe::ld<T>(mem) == T(0x05));
    CHECK(x86_fxor(p, T(0xFF)) == T(0x05) && xbe::ld<T>(mem) == T(0xFA));
    CHECK(x86_fand(p, T(~T(0x02))) == T(0xFA) && xbe::ld<T>(mem) == T(0xF8));  // btr style
}

int main() {
    alignas(16) static uint8_t mem[64];
    single<uint8_t>(mem);
    single<uint16_t>(mem + 8);
    single<uint32_t>(mem + 16);
    single<uint64_t>(mem + 24);

    // byte layout of a locked 32 bit store: same convention as the plain access path
    std::memset(mem + 40, 0, 8);
    x86_xchg(reinterpret_cast<uint32_t*>(mem + 40), 0x11223344u);
    uint32_t viaplain;
    std::memcpy(&viaplain, mem + 40, 4);
    CHECK(viaplain == xbe::to_guest<uint32_t>(0x11223344u));

    // contention: lock xadd and a cmpxchg loop from several threads on one location
    uint32_t* shared = reinterpret_cast<uint32_t*>(mem + 48);
    xbe::st<uint32_t>(mem + 48, 0u);
    const int kThreads = 4, kIter = 50000;
    std::vector<std::thread> ts;
    for (int t = 0; t < kThreads; t++) {
        ts.emplace_back([&] { for (int i = 0; i < kIter; i++) x86_fadd(shared, 1u); });
        ts.emplace_back([&] {
            for (int i = 0; i < kIter; i++) {
                uint32_t a = x86_al(shared);
                while (!x86_cas(shared, &a, a + 1)) {}
            }
        });
    }
    for (auto& t : ts) t.join();
    CHECK(xbe::ld<uint32_t>(mem + 48) == uint32_t(2 * kThreads * kIter));

    std::printf("%s (swap %s)\n", fails ? "FAILED" : "ok", XBE_SWAP_MEM ? "on" : "off");
    return fails ? 1 : 0;
}
