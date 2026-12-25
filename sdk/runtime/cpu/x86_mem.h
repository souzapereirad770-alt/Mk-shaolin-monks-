#pragma once
// Guest memory access for hosts whose byte order differs from the Xbox's (x86, little endian).
//
// The guest image keeps x86 byte order, so disc data, textures and everything the game wrote stay valid.
// Every access made on the guest's behalf goes through here. On a big endian host (the PS3's PPU, where
// GCC turns a swapped access into lwbrx/stwbrx) the value is swapped once per access. On a little endian
// host nothing changes, unless XBE_FORCE_SWAP is defined, which tests the swapping path on a PC.
#include <cstdint>
#include <cstring>

#if defined(XBE_FORCE_SWAP) || (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define XBE_SWAP_MEM 1
#else
#define XBE_SWAP_MEM 0
#endif

namespace xbe {

inline uint8_t bswap(uint8_t v) { return v; }
inline uint16_t bswap(uint16_t v) { return __builtin_bswap16(v); }
inline uint32_t bswap(uint32_t v) { return __builtin_bswap32(v); }
inline uint64_t bswap(uint64_t v) { return __builtin_bswap64(v); }

// the same operation turns a host value into guest bytes and back
template <typename U>
inline U to_guest(U v) {
    if (XBE_SWAP_MEM) return bswap(v);
    return v;
}

// unaligned integer access to guest memory
template <typename U>
inline U ld(const uint8_t* p) {
    U v;
    std::memcpy(&v, p, sizeof(U));
    return to_guest(v);
}
template <typename U>
inline void st(uint8_t* p, U v) {
    v = to_guest(v);
    std::memcpy(p, &v, sizeof(U));
}

// floats and doubles stored by the guest
template <typename V, typename U>
inline V ldf(const uint8_t* p) {
    U u = ld<U>(p);
    V v;
    std::memcpy(&v, &u, sizeof(V));
    return v;
}
template <typename V, typename U>
inline void stf(uint8_t* p, V v) {
    U u;
    std::memcpy(&u, &v, sizeof(U));
    st<U>(p, u);
}

// what X86_MEM16/32/64 and X86_MEMF32/F64 are on a swapping host: V is the value type, U the integer of
// the same size that carries its bits. The codegen only reads one as a value and assigns one.
template <typename V, typename U>
struct Ref {
    uint8_t* p;
    operator V() const {
        U u = ld<U>(p);
        V v;
        std::memcpy(&v, &u, sizeof(V));
        return v;
    }
    Ref& operator=(V v) {
        U u;
        std::memcpy(&u, &v, sizeof(U));
        st<U>(p, u);
        return *this;
    }
    Ref& operator=(const Ref& o) { return *this = V(o); }  // copies the value, not the pointer
};

// little endian fields of a file or disc image (XBE header, XDVDFS tables), the same on every host: unlike xbe::ld
// these do not follow XBE_SWAP_MEM, because the bytes come from outside guest memory
inline uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
inline uint64_t le64(const uint8_t* p) { return uint64_t(le32(p)) | (uint64_t(le32(p + 4)) << 32); }

}  // namespace xbe

// ---- address translation -------------------------------------------------------------------------------------
// Default: one flat 4 GB reservation, host = base + guest address (PC, Android).
// XBE_COMPACT_MEM (PS3, which cannot reserve 4 GB): the guest space is a few small windows. The top four bits of
// the guest address pick a window, the rest is the offset inside it. Regions with no window are null, so a stray
// guest address faults at once instead of reading someone else's memory.
#ifndef XBE_COMPACT_MEM
#define XBE_COMPACT_MEM 0
#endif
#if XBE_COMPACT_MEM
namespace xbe {
extern uint8_t* g_region[16];  // filled in by mem::Init()
inline uint8_t* host(uint32_t a) { return g_region[a >> 28] + (a & 0x0FFFFFFFu); }
}  // namespace xbe
#define XBE_HOST_B(b, a) (::xbe::host((uint32_t)(a)))
#else
#define XBE_HOST_B(b, a) ((b) + (uint32_t)(a))
#endif
#define XBE_HOST(a) XBE_HOST_B(base, a)  // generated code and cpu/ helpers: `base` is in scope
