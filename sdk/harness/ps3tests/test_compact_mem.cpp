// Host test of the compact guest address space (XBE_COMPACT_MEM): no 4 GB reservation, windows picked by the
// top four bits of the guest address. Also runs with XBE_FORCE_SWAP, the way the PS3 build will.
//   g++ -std=c++20 -O2 -DXBE_COMPACT_MEM [-DXBE_FORCE_SWAP] -I runtime harness/ps3tests/test_compact_mem.cpp runtime/kernel/memory.cpp -o t
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "core/log.h"
#include "cpu/x86_ops.h"
#include "kernel/memory.h"

namespace logx {
void Write(Level, const char*, ...) {}
}  // namespace logx

static int fails = 0;
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } \
    } while (0)

int main() {
    CHECK(mem::Init());
    uint8_t* base = mem::Base();  // ignored by the compact macros, as in generated code
    CHECK(base != nullptr);

    // physical RAM shows at 0x80000000 and 0xF0000000: same bytes
    X86_MEM32(0x80000100) = (uint32_t)(0xDEADBEEFu);
    CHECK(X86_MEM32(0xF0000100) == 0xDEADBEEFu);
    X86_MEM32(0xF0000104) = (uint32_t)(0x01020304u);
    CHECK(X86_MEM32(0x80000104) == 0x01020304u);

    // the windows do not overlap
    X86_MEM32(0x00010000) = (uint32_t)(0x11111111u);
    X86_MEM32(0xB0000000) = (uint32_t)(0x22222222u);
    X86_MEM32(0xD0000000) = (uint32_t)(0x33333333u);
    CHECK(X86_MEM32(0x00010000) == 0x11111111u);
    CHECK(X86_MEM32(0xB0000000) == 0x22222222u);
    CHECK(X86_MEM32(0xD0000000) == 0x33333333u);
    CHECK(X86_MEM32(0x80000100) == 0xDEADBEEFu);

    // regions without a window are null, an access there faults at once
    CHECK(xbe::g_region[1] == nullptr && xbe::g_region[0xA] == nullptr && xbe::g_region[0xE] == nullptr);

    // contiguous (physical) allocations land in the 0x80000000 window and come back zeroed
    uint32_t c = mem::AllocContiguous(0x4000, 0, 0xFFFFFFFFu, 0x1000);
    CHECK(c >= 0x80000000u && c < 0x80000000u + (64u << 20));
    CHECK(X86_MEM32(c) == 0 && X86_MEM32(c + 0x3FFC) == 0);
    X86_MEM32(c + 0x3FFC) = (uint32_t)(0xCAFEBABEu);
    CHECK(X86_MEM32((c - 0x80000000u) + 0xF0000000u + 0x3FFC) == 0xCAFEBABEu);  // seen through the other window

    // system pool
    uint32_t s = mem::AllocSystem(64);
    CHECK(s >= mem::kSystemBase && s < mem::kSystemBase + mem::kSystemSize);
    CHECK(X86_MEM32(s) == 0);
    X86_MEM64(s + 8) = (uint64_t)(0x0123456789ABCDEFull);
    CHECK(X86_MEM64(s + 8) == 0x0123456789ABCDEFull);

    // thread stack: the top is inside the window and writable just below it
    uint32_t top = mem::AllocStack(0x10000);
    CHECK(top > mem::kStackBase && top <= mem::kStackBase + mem::kStackSize);
    X86_MEM32(top - 4) = (uint32_t)(0x55AA55AAu);
    CHECK(X86_MEM32(top - 4) == 0x55AA55AAu);

    // user virtual allocation stays under the window top; decommit then commit gives zeroed pages
    uint32_t ub = 0, us = 0x20000;
    uint32_t st = mem::AllocateVirtual(ub, us, mem::kMemCommit | mem::kMemReserve, 4);
    CHECK(st == 0);
    CHECK(ub >= mem::kUserLow && ub + us <= mem::kUserHigh);
    X86_MEM32(ub + 0x1000) = (uint32_t)(0x77777777u);
    CHECK(X86_MEM32(ub + 0x1000) == 0x77777777u);
    mem::Decommit(ub + 0x1000, 0x1000);
    mem::Commit(ub + 0x1000, 0x1000);
    CHECK(X86_MEM32(ub + 0x1000) == 0);

    // rep movs / stos across the compact windows
    X86Context ctx{};
    ctx.esi = s + 8; ctx.edi = ub; ctx.ecx = 8;
    x86_rep_movs(ctx, base, 1);
    CHECK(X86_MEM64(ub) == 0x0123456789ABCDEFull);
    ctx.edi = c; ctx.ecx = 4; ctx.eax = 0x0A0B0C0D;
    x86_rep_stos(ctx, base, 4);
    CHECK(X86_MEM32(c) == 0x0A0B0C0Du && X86_MEM32(c + 12) == 0x0A0B0C0Du);

    std::printf("%s (compact, swap %s)\n", fails ? "FAILED" : "ok", XBE_SWAP_MEM ? "on" : "off");
    return fails ? 1 : 0;
}
