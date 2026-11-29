#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#include "x86_context.h"
#include "x86_mem.h"

typedef uint16_t __attribute__((aligned(1), may_alias)) x86_u16u;
typedef uint32_t __attribute__((aligned(1), may_alias)) x86_u32u;
typedef uint64_t __attribute__((aligned(1), may_alias)) x86_u64u;
typedef float __attribute__((aligned(1), may_alias)) x86_f32u;
typedef double __attribute__((aligned(1), may_alias)) x86_f64u;

#define X86_MEM8(a) (*(uint8_t*)(XBE_HOST(a)))
#if XBE_SWAP_MEM
// big endian host: guest memory stays little endian, every access swaps (see x86_mem.h)
#define X86_MEM16(a) (xbe::Ref<uint16_t, uint16_t>{XBE_HOST(a)})
#define X86_MEM32(a) (xbe::Ref<uint32_t, uint32_t>{XBE_HOST(a)})
#define X86_MEM64(a) (xbe::Ref<uint64_t, uint64_t>{XBE_HOST(a)})
#define X86_MEMF32(a) (xbe::Ref<float, uint32_t>{XBE_HOST(a)})
#define X86_MEMF64(a) (xbe::Ref<double, uint64_t>{XBE_HOST(a)})
#else
#define X86_MEM16(a) (*(x86_u16u*)(XBE_HOST(a)))
#define X86_MEM32(a) (*(x86_u32u*)(XBE_HOST(a)))
#define X86_MEM64(a) (*(x86_u64u*)(XBE_HOST(a)))
#define X86_MEMF32(a) (*(x86_f32u*)(XBE_HOST(a)))
#define X86_MEMF64(a) (*(x86_f64u*)(XBE_HOST(a)))
#endif
#define X86_PTR(T, a) ((T*)(XBE_HOST(a)))

// ---- locked instructions ------------------------------------------------------------------------------------
// Same meaning as the __atomic builtins, on guest (little endian) memory. On a swapping host the value in
// memory is swapped, so loads/stores swap and add runs as a compare exchange loop. or/and/xor commute with
// the swap and map straight to the builtin. The address must be naturally aligned (PPC lwarx/stwcx rule).
template <typename T>
struct x86_same {
    using type = T;
};
template <typename T>
inline T x86_al(T* p) {
    return xbe::to_guest<T>(__atomic_load_n(p, __ATOMIC_SEQ_CST));
}
template <typename T>
inline bool x86_cas(T* p, T* expected, typename x86_same<T>::type desired) {
    T ex = xbe::to_guest<T>(*expected);
    if (__atomic_compare_exchange_n(p, &ex, xbe::to_guest<T>(desired), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return true;
    *expected = xbe::to_guest<T>(ex);
    return false;
}
template <typename T>
inline T x86_xchg(T* p, typename x86_same<T>::type v) {
    return xbe::to_guest<T>(__atomic_exchange_n(p, xbe::to_guest<T>(v), __ATOMIC_SEQ_CST));
}
template <typename T>
inline T x86_fadd(T* p, typename x86_same<T>::type v) {
    if (!XBE_SWAP_MEM) return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST);
    T raw = __atomic_load_n(p, __ATOMIC_RELAXED);
    for (;;) {
        T next = xbe::to_guest<T>(T(xbe::to_guest<T>(raw) + v));
        if (__atomic_compare_exchange_n(p, &raw, next, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return xbe::to_guest<T>(raw);
    }
}
template <typename T>
inline T x86_for(T* p, typename x86_same<T>::type v) {
    return xbe::to_guest<T>(__atomic_fetch_or(p, xbe::to_guest<T>(v), __ATOMIC_SEQ_CST));
}
template <typename T>
inline T x86_fand(T* p, typename x86_same<T>::type v) {
    return xbe::to_guest<T>(__atomic_fetch_and(p, xbe::to_guest<T>(v), __ATOMIC_SEQ_CST));
}
template <typename T>
inline T x86_fxor(T* p, typename x86_same<T>::type v) {
    return xbe::to_guest<T>(__atomic_fetch_xor(p, xbe::to_guest<T>(v), __ATOMIC_SEQ_CST));
}

#define X86_FUNC(name) extern "C" void name(X86Context& __restrict ctx, uint8_t* base)
#define X86_EXTERN_FUNC(name) extern "C" void name(X86Context& __restrict ctx, uint8_t* base)
#define X86_WEAK_FUNC(name, impl) \
    extern "C" __attribute__((weak, noinline)) void name(X86Context& __restrict ctx, uint8_t* base) { impl(ctx, base); }
// [xbe] trace: logs the caller and arguments on entry, eax on return
#define X86_TRACED_FUNC(name, impl, va)                                                                    \
    extern "C" __attribute__((weak, noinline)) void name(X86Context& __restrict ctx, uint8_t* base) {      \
        uint32_t x86_ret = x86_trace(ctx, va, 0);                                                         \
        impl(ctx, base);                                                                                  \
        x86_trace(ctx, va, x86_ret);                                                                      \
    }

#define X86_PUSH32(v)            \
    do {                         \
        uint32_t _v = (v);       \
        ctx.esp -= 4;            \
        X86_MEM32(ctx.esp) = _v; \
    } while (0)

#define X86_SAVE_FLAGS() (ctx.cf = cf, ctx.zf = zf, ctx.sf = sf, ctx.of = of, ctx.pf = pf)
#define X86_LOAD_FLAGS() uint32_t cf = ctx.cf, zf = ctx.zf, sf = ctx.sf, of = ctx.of, pf = ctx.pf
#define X86_BARRIER() __asm__ volatile("" ::: "memory")
#define X86_PARITY(r) ((uint32_t)(__builtin_parity((uint32_t)(r)&0xFF) ^ 1))

#define X87_ST(i) ctx.st[(ctx.top + (i)) & 7]

// runtime services, implemented in src/cpu/dispatch.cpp
void x86_icall(X86Context& ctx, uint8_t* base, uint32_t target);
// a jump to a C++ catch continuation unwinds the host stack to the frame that resumes there (esp as the CRT set it)
struct X86Resume {
    uint32_t target, esp;
};
void x86_resume(X86Context& ctx, uint8_t* base, const X86Resume& r);
void x86_kernel(X86Context& ctx, uint8_t* base, uint32_t ordinal);
[[noreturn]] void x86_trap(X86Context& ctx, uint32_t va, const char* what);
void x86_priv(X86Context& ctx, uint32_t va, const char* what);
uint32_t x86_trace(X86Context& ctx, uint32_t va, uint32_t ret);  // ret 0 on entry, returns the return address
uint64_t x86_rdtsc();
void x86_cpuid(X86Context& ctx);

inline void x87_push(X86Context& ctx, double v) {
    ctx.top = (ctx.top - 1) & 7;
    ctx.st[ctx.top] = v;
}
inline void x87_pop(X86Context& ctx) { ctx.top = (ctx.top + 1) & 7; }

// precision control: results round to 24 bits when the control word asks for it
inline double x87_prec(X86Context& ctx, double v) { return (ctx.fcw & 0x300) ? v : double(float(v)); }

// C0 bit 8, C2 bit 10, C3 bit 14
inline void x87_compare(X86Context& ctx, double a, double b) {
    uint16_t c;
    if (std::isnan(a) || std::isnan(b)) c = 0x4500;
    else if (a > b) c = 0;
    else if (a < b) c = 0x0100;
    else c = 0x4000;
    ctx.fsw = uint16_t((ctx.fsw & ~0x4500) | c);
}

// TOP lives in status word bits 11 to 13
inline uint16_t x87_status(X86Context& ctx) { return uint16_t((ctx.fsw & ~0x3800) | ((ctx.top & 7) << 11)); }

inline double x87_round(X86Context& ctx, double v) {
    switch ((ctx.fcw >> 10) & 3) {  // control word RC field
        case 0: return std::nearbyint(v);
        case 1: return std::floor(v);
        case 2: return std::ceil(v);
        default: return std::trunc(v);
    }
}

// out of range gives the integer indefinite value, as the FPU does
inline int32_t x87_to_i32(X86Context& ctx, double v) {
    double r = x87_round(ctx, v);
    if (!(r >= -2147483648.0 && r <= 2147483647.0)) return INT32_MIN;
    return int32_t(r);
}
inline int16_t x87_to_i16(X86Context& ctx, double v) {
    double r = x87_round(ctx, v);
    if (!(r >= -32768.0 && r <= 32767.0)) return INT16_MIN;
    return int16_t(r);
}
inline int64_t x87_to_i64(X86Context& ctx, double v) {
    double r = x87_round(ctx, v);
    if (!(r >= -9223372036854775808.0 && r < 9223372036854775808.0)) return INT64_MIN;
    return int64_t(r);
}

inline double x87_load80(const uint8_t* p) {
    uint64_t mant = xbe::ld<uint64_t>(p);
    uint16_t se = xbe::ld<uint16_t>(p + 8);
    int sign = se >> 15;
    int exp = se & 0x7FFF;
    double v;
    if (exp == 0 && mant == 0) v = 0.0;
    else if (exp == 0x7FFF) v = (mant << 1) ? NAN : INFINITY;
    else v = std::ldexp(double(mant), exp - 16383 - 63);
    return sign ? -v : v;
}

inline void x87_store80(uint8_t* p, double v) {
    uint64_t mant = 0;
    uint16_t se = std::signbit(v) ? 0x8000 : 0;
    double a = std::fabs(v);
    if (std::isnan(v)) {
        se |= 0x7FFF;
        mant = 0xC000000000000000ull;
    } else if (std::isinf(v)) {
        se |= 0x7FFF;
        mant = 0x8000000000000000ull;
    } else if (a != 0.0) {
        int e;
        double m = std::frexp(a, &e);  // a = m * 2^e, m in [0.5,1)
        mant = uint64_t(std::ldexp(m, 64));
        se |= uint16_t(e - 1 + 16383);
    }
    xbe::st<uint64_t>(p, mant);
    xbe::st<uint16_t>(p + 8, se);
}

inline uint32_t x87_examine(X86Context& ctx) {
    // FXAM class into C3 C2 C0, C1 = sign
    double v = X87_ST(0);
    uint16_t c;
    if (std::isnan(v)) c = 0x0100;
    else if (std::isinf(v)) c = 0x0500;
    else if (v == 0.0) c = 0x4000;
    else if (std::fpclassify(v) == FP_SUBNORMAL) c = 0x4400;
    else c = 0x0400;
    if (std::signbit(v)) c |= 0x0200;
    ctx.fsw = uint16_t((ctx.fsw & ~0x4700) | c);
    return 0;
}

inline float sse_min(float a, float b) { return a < b ? a : b; }
inline float sse_max(float a, float b) { return a > b ? a : b; }

inline uint32_t sse_cmp(float a, float b, int pred) {
    bool r;
    switch (pred & 7) {
        case 0: r = a == b; break;
        case 1: r = a < b; break;
        case 2: r = a <= b; break;
        case 3: r = std::isnan(a) || std::isnan(b); break;
        case 4: r = !(a == b); break;
        case 5: r = !(a < b); break;
        case 6: r = !(a <= b); break;
        default: r = !(std::isnan(a) || std::isnan(b)); break;
    }
    return r ? 0xFFFFFFFFu : 0u;
}

inline int32_t sse_cvt(float v) {
    float r = std::nearbyint(v);
    if (!(r >= -2147483648.0f && r < 2147483648.0f)) return INT32_MIN;
    return int32_t(r);
}
inline int32_t sse_cvtt(float v) {
    if (!(v >= -2147483648.0f && v < 2147483648.0f)) return INT32_MIN;
    return int32_t(v);
}

template <typename T>
constexpr T sat(int64_t v) {
    constexpr int64_t lo = std::numeric_limits<T>::min(), hi = std::numeric_limits<T>::max();
    return T(v < lo ? lo : v > hi ? hi : v);
}
static_assert(sat<int16_t>(-300) == -300 && sat<int16_t>(40000) == 32767 && sat<int8_t>(-5) == -5);

// lane wise helpers on 64 bit MMX values
// lane 0 is always the low bits, whatever the host byte order (no memcpy between the 64 bit value and lanes)
template <typename T>
inline void mmx_unpack(T* out, uint64_t v) {
    constexpr int n = 8 / sizeof(T);
    for (int i = 0; i < n; i++) out[i] = T(v >> (i * 8 * sizeof(T)));
}
template <typename T>
inline uint64_t mmx_pack(const T* in) {
    constexpr int n = 8 / sizeof(T);
    uint64_t v = 0;
    for (int i = 0; i < n; i++) v |= uint64_t(typename std::make_unsigned<T>::type(in[i])) << (i * 8 * sizeof(T));
    return v;
}
template <typename T, typename F>
inline uint64_t mmx_map2(uint64_t a, uint64_t b, F f) {
    constexpr int n = 8 / sizeof(T);
    T x[n], y[n], r[n];
    mmx_unpack(x, a);
    mmx_unpack(y, b);
    for (int i = 0; i < n; i++) r[i] = T(f(x[i], y[i]));
    return mmx_pack(r);
}

// SSE: u[i] is lane i (lane 0 = lowest address) on every host. Whole register and 64 bit half access go through
// these, so a big endian host swaps per lane and never reads the union as q[].
inline X86Xmm x86_ld_xmm(const uint8_t* p) {
    X86Xmm v;
    for (int i = 0; i < 4; i++) v.u[i] = xbe::ld<uint32_t>(p + 4 * i);
    return v;
}
inline void x86_st_xmm(uint8_t* p, const X86Xmm& v) {
    for (int i = 0; i < 4; i++) xbe::st<uint32_t>(p + 4 * i, v.u[i]);
}
inline uint64_t x86_xq_get(const X86Xmm& x, int i) { return uint64_t(x.u[2 * i]) | (uint64_t(x.u[2 * i + 1]) << 32); }
inline void x86_xq_set(X86Xmm& x, int i, uint64_t v) {
    x.u[2 * i] = uint32_t(v);
    x.u[2 * i + 1] = uint32_t(v >> 32);
}

// rep movs: element by element semantics, fast path when the ranges cannot interfere
inline void x86_rep_movs(X86Context& ctx, uint8_t* base, uint32_t w) {
    uint32_t n = ctx.ecx;
    if (!n) return;
    uint32_t bytes = n * w;
    if (!ctx.df && (ctx.edi - ctx.esi >= bytes || ctx.edi <= ctx.esi)) {
        std::memmove(XBE_HOST(ctx.edi), XBE_HOST(ctx.esi), bytes);
        ctx.esi += bytes;
        ctx.edi += bytes;
        ctx.ecx = 0;
        return;
    }
    int32_t d = ctx.df ? -int32_t(w) : int32_t(w);
    for (; n; n--) {
        std::memcpy(XBE_HOST(ctx.edi), XBE_HOST(ctx.esi), w);
        ctx.esi += d;
        ctx.edi += d;
    }
    ctx.ecx = 0;
}

inline void x86_rep_stos(X86Context& ctx, uint8_t* base, uint32_t w) {
    uint32_t n = ctx.ecx;
    if (!n) return;
    if (!ctx.df && w == 1) {
        std::memset(XBE_HOST(ctx.edi), uint8_t(ctx.eax), n);
        ctx.edi += n;
        ctx.ecx = 0;
        return;
    }
    int32_t d = ctx.df ? -int32_t(w) : int32_t(w);
    uint32_t v = ctx.eax;
    uint8_t le[4];  // the value as guest memory holds it
    if (w == 4) xbe::st<uint32_t>(le, v);
    else if (w == 2) xbe::st<uint16_t>(le, uint16_t(v));
    else le[0] = uint8_t(v);
    for (; n; n--) {
        std::memcpy(XBE_HOST(ctx.edi), le, w);
        ctx.edi += d;
    }
    ctx.ecx = 0;
}
