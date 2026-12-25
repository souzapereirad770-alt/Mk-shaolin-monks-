// Host test of the guest memory access layer (runtime/cpu/x86_mem.h and the X86_MEM* macros).
//   g++ -std=c++20 -O2 -I runtime -I runtime/cpu harness/ps3tests/test_mem_swap.cpp -o t && ./t            (native)
//   g++ -std=c++20 -O2 -DXBE_FORCE_SWAP -I runtime -I runtime/cpu harness/ps3tests/test_mem_swap.cpp -o t && ./t
// The second build runs the swapping path on a little endian PC. There the bytes in memory come out big
// endian, the opposite of the native build; on a big endian host (PS3) the same path gives little endian
// bytes, which is what the game expects. So the test checks the byte order against the host, and that
// every access swaps exactly once.
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>

#include "cpu/x86_ops.h"

static int fails = 0;
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } \
    } while (0)

static bool host_le() { const uint16_t x = 1; return *(const uint8_t*)&x == 1; }
// true when guest memory must hold little endian bytes in this build
static bool expect_guest_le() { return XBE_SWAP_MEM ? !host_le() : host_le(); }

int main() {
    static uint8_t mem[256];
    uint8_t* base = mem;
    std::memset(mem, 0xAA, sizeof mem);
    const bool le = expect_guest_le();

    // 32 bit, unaligned address, as the codegen writes it
    uint32_t ea = 3;
    X86_MEM32(ea) = (uint32_t)(0x11223344u);
    const uint8_t want32[4] = {0x44, 0x33, 0x22, 0x11};
    for (int i = 0; i < 4; i++) CHECK(mem[3 + i] == (le ? want32[i] : want32[3 - i]));
    uint32_t r32 = X86_MEM32(ea);
    CHECK(r32 == 0x11223344u);
    CHECK(mem[2] == 0xAA && mem[7] == 0xAA);  // neighbours untouched

    X86_MEM16(20) = (uint16_t)(0xBEEFu);
    CHECK(mem[20] == (le ? 0xEF : 0xBE) && mem[21] == (le ? 0xBE : 0xEF));
    CHECK((int16_t)X86_MEM16(20) == (int16_t)0xBEEF);

    X86_MEM64(32) = (uint64_t)(0x0102030405060708ull);
    CHECK(mem[32] == (le ? 0x08 : 0x01) && mem[39] == (le ? 0x01 : 0x08));
    CHECK(X86_MEM64(32) == 0x0102030405060708ull);

    // a copy between two refs moves the value, not the pointer
    X86_MEM32(48) = (uint32_t)(0xCAFEF00Du);
    X86_MEM32(52) = X86_MEM32(48);
    CHECK(X86_MEM32(52) == 0xCAFEF00Du);
    CHECK(std::memcmp(mem + 48, mem + 52, 4) == 0);

    // bytes stay raw
    X86_MEM8(60) = (uint8_t)(0x5A);
    CHECK(mem[60] == 0x5A && X86_MEM8(60) == 0x5A);

    // floats, loaded through the double conversion the x87 codegen emits
    X86_MEMF32(64) = (float)(1.5f);
    CHECK((double)X86_MEMF32(64) == 1.5);
    uint32_t bits;
    float f = 1.5f;
    std::memcpy(&bits, &f, 4);
    CHECK(X86_MEM32(64) == bits);  // integer view of the same bytes agrees with the float view
    X86_MEMF64(72) = -2.25;
    CHECK(X86_MEMF64(72) == -2.25);

    // x87 80 bit, byte for byte: 1.0 is 0x3FFF 8000000000000000
    x87_store80(mem + 100, 1.0);
    const uint8_t one80[10] = {0, 0, 0, 0, 0, 0, 0, 0x80, 0xFF, 0x3F};  // little endian layout, as the Xbox stores it
    for (int i = 0; i < 10; i++) CHECK(mem[100 + i] == (le ? one80[i] : one80[le ? i : (i < 8 ? 7 - i : 17 - i)]));
    CHECK(x87_load80(mem + 100) == 1.0);
    x87_store80(mem + 120, -0.15625);
    CHECK(x87_load80(mem + 120) == -0.15625);

    // rep stosw / stosd write x86 order values
    X86Context ctx{};
    ctx.ecx = 3; ctx.edi = 140; ctx.eax = 0x1234;
    x86_rep_stos(ctx, base, 2);
    for (int i = 0; i < 3; i++) CHECK(X86_MEM16(140 + 2 * i) == 0x1234);
    ctx.ecx = 2; ctx.edi = 160; ctx.eax = 0xA1B2C3D4u;
    x86_rep_stos(ctx, base, 4);
    CHECK(X86_MEM32(160) == 0xA1B2C3D4u && X86_MEM32(164) == 0xA1B2C3D4u);
    // the kernel style helpers
    xbe::st<uint32_t>(mem + 200, 0x0A0B0C0Du);
    CHECK(xbe::ld<uint32_t>(mem + 200) == 0x0A0B0C0Du);

    std::printf("%s (%s, swap %s)\n", fails ? "FAILED" : "ok", host_le() ? "little endian host" : "big endian host",
                XBE_SWAP_MEM ? "on" : "off");
    return fails ? 1 : 0;
}
