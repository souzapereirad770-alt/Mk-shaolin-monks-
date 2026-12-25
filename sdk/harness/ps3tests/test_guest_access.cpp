// Host test of the kernel's guest accessors: floats, doubles, dword arrays, and the lock count / interlocked
// patterns used by the critical section and Interlocked* exports. Compact windows, swapped, like the PS3 build.
//   g++ -std=c++20 -O2 -DXBE_COMPACT_MEM -DXBE_FORCE_SWAP -pthread -I runtime harness/ps3tests/test_guest_access.cpp runtime/kernel/memory.cpp -o t
#include <cstdio>
#include <thread>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace logx {
void Write(Level, const char*, ...) {}
}  // namespace logx
namespace kernel {
uint8_t* g_base = nullptr;
}  // namespace kernel

static int fails = 0;
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } \
    } while (0)

int main() {
    using namespace kernel;
    CHECK(mem::Init());
    g_base = mem::Base();
    uint32_t va = mem::AllocSystem(256);
    CHECK(va != 0);

    // floats and doubles written and read through the accessors, and seen as the guest's dwords
    WF32(va, 1.5f);
    CHECK(RF32(va) == 1.5f);
    float one = 1.5f;
    uint32_t bits;
    std::memcpy(&bits, &one, 4);
    CHECK(R32(va) == bits);
    xbe::stf<double, uint64_t>(static_cast<uint8_t*>(HostPtr(va + 8)), -2.25);
    CHECK(RF64(va + 8) == -2.25);

    // a 4x4 transform stored by the guest as 16 floats, copied to a host array
    for (int i = 0; i < 16; i++) WF32(va + 32 + i * 4, float(i) + 0.5f);
    float m[16];
    ReadLE32(m, va + 32, 16);
    bool same = true;
    for (int i = 0; i < 16; i++) same = same && m[i] == float(i) + 0.5f;
    CHECK(same);
    uint32_t d[3];
    W32(va + 100, 0xAABBCCDDu); W32(va + 104, 1); W32(va + 108, 0xFFFFFFFFu);
    ReadLE32(d, va + 100, 3);
    CHECK(d[0] == 0xAABBCCDDu && d[1] == 1 && d[2] == 0xFFFFFFFFu);

    // critical section lock count (RtlEnter/Leave/TryEnter) and Interlocked*, as the exports now write them
    uint32_t cs = va + 160;
    W32(cs + 0x10, 0xFFFFFFFFu);  // free: LockCount -1
    auto* lc = reinterpret_cast<uint32_t*>(HostPtr(cs + 0x10));
    CHECK(int32_t(x86_fadd(lc, 1u) + 1u) == 0);                 // enter: first owner
    CHECK(R32(cs + 0x10) == 0);
    CHECK(int32_t(x86_fadd(lc, 1u) + 1u) == 1);                 // contended enter
    CHECK(int32_t(x86_fadd(lc, 0xFFFFFFFFu) - 1u) >= 0);        // leave with a waiter
    CHECK(int32_t(x86_fadd(lc, 0xFFFFFFFFu) - 1u) < 0);         // leave, now free
    CHECK(R32(cs + 0x10) == 0xFFFFFFFFu);
    uint32_t idle = 0xFFFFFFFFu;
    CHECK(x86_cas(lc, &idle, 0u) && R32(cs + 0x10) == 0);       // try enter
    idle = 0xFFFFFFFFu;
    CHECK(!x86_cas(lc, &idle, 0u) && idle == 0);                // try enter on a held section fails

    uint32_t* ctr = reinterpret_cast<uint32_t*>(HostPtr(va + 200));
    W32(va + 200, 41);
    CHECK(x86_fadd(ctr, 1u) + 1u == 42 && x86_fadd(ctr, 0xFFFFFFFFu) - 1u == 41);  // InterlockedIncrement/Decrement
    CHECK(x86_xchg(ctr, 7u) == 41 && R32(va + 200) == 7);                          // InterlockedExchange
    CHECK(x86_fadd(ctr, 3u) == 7 && R32(va + 200) == 10);                          // InterlockedExchangeAdd
    uint32_t exp = 10;
    CHECK(x86_cas(ctr, &exp, 99u) && R32(va + 200) == 99);                         // InterlockedCompareExchange

    // interlocked increments from several host threads
    W32(va + 200, 0);
    std::vector<std::thread> ts;
    for (int t = 0; t < 4; t++) ts.emplace_back([&] { for (int i = 0; i < 30000; i++) x86_fadd(ctr, 1u); });
    for (auto& t : ts) t.join();
    CHECK(R32(va + 200) == 120000u);

    std::printf("%s (compact, swap %s)\n", fails ? "FAILED" : "ok", XBE_SWAP_MEM ? "on" : "off");
    return fails ? 1 : 0;
}
