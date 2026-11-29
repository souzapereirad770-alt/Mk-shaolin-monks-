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

}  // namespace xbe
