// Host test of the SSE and MMX lane helpers, with the snippets the recompiler emits for a few instructions.
// Lane 0 is the low half whatever the host byte order, so every result below is the same native and swapped.
//   g++ -std=c++20 -O2 [-DXBE_FORCE_SWAP] -I runtime harness/ps3tests/test_sse_mmx.cpp -o t && ./t
#include <cstdio>
#include <cstring>

#include "cpu/x86_ops.h"

static int fails = 0;
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } \
    } while (0)

// byte i (0 = lowest) of an MMX value, written without the helpers under test
static uint8_t B(uint64_t v, int i) { return uint8_t(v >> (8 * i)); }

// PUNPCKL/H B,W,D as the codegen emits it (codegen_fp.cpp)
static uint64_t punpck(uint64_t D, uint64_t S, int sz, bool hi) {
    uint8_t a[8], b[8], r[8];
    uint64_t x = D, y = S;
    mmx_unpack(a, x);
    mmx_unpack(b, y);
    for (int i = 0; i < 4 / sz; i++) {
        std::memcpy(r + i * 2 * sz, a + (hi ? 4 : 0) + i * sz, sz);
        std::memcpy(r + i * 2 * sz + sz, b + (hi ? 4 : 0) + i * sz, sz);
    }
    return mmx_pack(r);
}

int main() {
    const uint64_t D = 0x8877665544332211ull, S = 0xFFEEDDCCBBAA9900ull;

    // lane views
    uint8_t lb[8];
    mmx_unpack(lb, D);
    CHECK(lb[0] == 0x11 && lb[7] == 0x88);
    uint16_t lw[4];
    mmx_unpack(lw, D);
    CHECK(lw[0] == 0x2211 && lw[3] == 0x8877);
    int16_t sw[4];
    mmx_unpack(sw, 0x00000000FFFF8000ull);
    CHECK(sw[0] == -32768 && sw[1] == -1 && sw[2] == 0);
    CHECK(mmx_pack(lb) == D && mmx_pack(lw) == D && mmx_pack(sw) == 0x00000000FFFF8000ull);

    // PADDB wraps per byte
    CHECK(mmx_map2<uint8_t>(0x01FF0000000000FEull, 0x0102000000000003ull, [](uint8_t a, uint8_t b) { return a + b; }) ==
          0x0201000000000001ull);

    // PUNPCKLBW / PUNPCKHBW / PUNPCKLWD / PUNPCKHDQ
    uint64_t r = punpck(D, S, 1, false);
    const uint8_t want_lbw[8] = {0x11, 0x00, 0x22, 0x99, 0x33, 0xAA, 0x44, 0xBB};
    for (int i = 0; i < 8; i++) CHECK(B(r, i) == want_lbw[i]);
    r = punpck(D, S, 1, true);
    const uint8_t want_hbw[8] = {0x55, 0xCC, 0x66, 0xDD, 0x77, 0xEE, 0x88, 0xFF};
    for (int i = 0; i < 8; i++) CHECK(B(r, i) == want_hbw[i]);
    CHECK(punpck(D, S, 2, false) == 0xBBAA443399002211ull);  // a0 b0 a1 b1 as words
    CHECK(punpck(D, S, 4, true) == 0xFFEEDDCC88776655ull);
    CHECK(punpck(D, S, 4, false) == 0xBBAA990044332211ull);

    // PMADDWD, PSHUFW, PACKSSDW with the emitted code
    {
        int16_t a[4], b[4];
        uint64_t x = 0x0004000300020001ull, y = 0x0008000700060005ull;
        mmx_unpack(a, x);
        mmx_unpack(b, y);
        int32_t r0 = a[0] * b[0] + a[1] * b[1], r1 = a[2] * b[2] + a[3] * b[3];
        uint64_t out = (uint64_t)(uint32_t)r0 | ((uint64_t)(uint32_t)r1 << 32);
        CHECK(r0 == 1 * 5 + 2 * 6 && r1 == 3 * 7 + 4 * 8 && out == (uint64_t(53) << 32 | 17));
    }
    {
        uint16_t a[4], rr[4];
        uint64_t x = 0x0004000300020001ull;
        mmx_unpack(a, x);
        rr[0] = a[3]; rr[1] = a[2]; rr[2] = a[1]; rr[3] = a[0];  // pshufw imm 0x1B
        CHECK(mmx_pack(rr) == 0x0001000200030004ull);
    }
    {
        int32_t a[2], b[2];
        int16_t rr[4];
        uint64_t x = 0x00000064FFFF0000ull | 0, y = 0x0000000100010000ull;
        x = (uint64_t(100) << 32) | uint32_t(-70000);
        y = (uint64_t(1) << 32) | 70000u;
        mmx_unpack(a, x);
        mmx_unpack(b, y);
        rr[0] = sat<int16_t>(a[0]); rr[1] = sat<int16_t>(a[1]); rr[2] = sat<int16_t>(b[0]); rr[3] = sat<int16_t>(b[1]);
        CHECK(rr[0] == -32768 && rr[1] == 100 && rr[2] == 32767 && rr[3] == 1);
    }

    // SSE: halves by lane, whole register through memory
    X86Xmm x{};
    x86_xq_set(x, 0, 0x1111222233334444ull);
    x86_xq_set(x, 1, 0x5555666677778888ull);
    CHECK(x.u[0] == 0x33334444u && x.u[1] == 0x11112222u && x.u[2] == 0x77778888u && x.u[3] == 0x55556666u);
    CHECK(x86_xq_get(x, 0) == 0x1111222233334444ull && x86_xq_get(x, 1) == 0x5555666677778888ull);
    x86_xq_set(x, 1, x86_xq_get(x, 0));  // movlhps
    CHECK(x.u[2] == 0x33334444u && x.u[3] == 0x11112222u);

    alignas(16) static uint8_t mem[64];
    uint8_t* base = mem;
    X86Xmm f{};
    f.f[0] = 1.0f; f.f[1] = -2.5f; f.f[2] = 3.25f; f.f[3] = 1e10f;
    x86_st_xmm(X86_PTR(uint8_t, 4), f);  // movups to an unaligned address
    CHECK((double)X86_MEMF32(4) == 1.0 && (double)X86_MEMF32(8) == -2.5 && (double)X86_MEMF32(12) == 3.25);
    X86Xmm g = x86_ld_xmm(X86_PTR(uint8_t, 4));
    CHECK(g.f[0] == 1.0f && g.f[1] == -2.5f && g.f[2] == 3.25f && g.f[3] == 1e10f);
    X86_MEM64(32) = (uint64_t)(0xAABBCCDD11223344ull);  // movlps load
    X86Xmm h{};
    x86_xq_set(h, 0, X86_MEM64(32));
    CHECK(h.u[0] == 0x11223344u && h.u[1] == 0xAABBCCDDu);

    std::printf("%s (swap %s)\n", fails ? "FAILED" : "ok", XBE_SWAP_MEM ? "on" : "off");
    return fails ? 1 : 0;
}
