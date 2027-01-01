#include "jpeg_blocks.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>

#if defined(__x86_64__) && (defined(__clang__) || defined(__GNUC__))
#define EEMACS_AVX2 1
#endif
#if defined(__clang__) || defined(__GNUC__)
#define EEMACS_INLINE [[gnu::always_inline]] inline
#else
#define EEMACS_INLINE inline
#endif

namespace eemacs::pictures {

namespace {

using U = std::uint32_t;   // (a hostile file's numbers wrap round, which they may)

constexpr int kFine = 13;   // bits after the point
constexpr U fine(double v) { return static_cast<U>(static_cast<int>(v * (1 << kFine) + (v < 0 ? -0.5 : 0.5))); }
[[nodiscard]] EEMACS_INLINE U down(U v, int by) { return static_cast<U>(static_cast<std::int32_t>(v + (1u << (by - 1))) >> by); }

/// Eight transforms side by side (Loeffler, Ligtenberg and Moschytz, as in
/// everyone's "islow"): in[f * 8 + lane] to out[place * 8 + lane].
template <int Down> EEMACS_INLINE void pass(const U* __restrict in, U* __restrict out) {
    for (std::size_t i = 0; i < 8; ++i) {
        const U e = (in[16 + i] + in[48 + i]) * fine(0.541196100);
        const U e2 = e - in[48 + i] * fine(1.847759065), e3 = e + in[16 + i] * fine(0.765366865);
        const U e0 = (in[i] + in[32 + i]) << kFine, e1 = (in[i] - in[32 + i]) << kFine;
        const U a0 = e0 + e3, a3 = e0 - e3, a1 = e1 + e2, a2 = e1 - e2;

        const U o0 = in[56 + i], o1 = in[40 + i], o2 = in[24 + i], o3 = in[8 + i];
        const U z5 = (o0 + o2 + o1 + o3) * fine(1.175875602);
        const U z1 = (o0 + o3) * fine(-0.899976223), z2 = (o1 + o2) * fine(-2.562915447);
        const U z3 = (o0 + o2) * fine(-1.961570560) + z5, z4 = (o1 + o3) * fine(-0.390180644) + z5;
        const U b0 = o0 * fine(0.298631336) + z1 + z3, b1 = o1 * fine(2.053119869) + z2 + z4;
        const U b2 = o2 * fine(3.072711026) + z2 + z3, b3 = o3 * fine(1.501321110) + z1 + z4;

        out[i] = down(a0 + b3, Down);
        out[56 + i] = down(a0 - b3, Down);
        out[8 + i] = down(a1 + b2, Down);
        out[48 + i] = down(a1 - b2, Down);
        out[16 + i] = down(a2 + b1, Down);
        out[40 + i] = down(a2 - b1, Down);
        out[24 + i] = down(a3 + b0, Down);
        out[32 + i] = down(a3 - b0, Down);
    }
}

[[nodiscard]] EEMACS_INLINE std::uint8_t byte(int v) { return static_cast<std::uint8_t>(std::min(std::max(v, 0), 255)); }

EEMACS_INLINE void block_(const std::int16_t* c, const std::uint16_t* q, std::uint8_t* out, std::size_t stride) {
    alignas(32) std::array<U, 64> a, b;
    for (std::size_t i = 0; i < 64; ++i) a[i] = static_cast<U>(static_cast<std::int32_t>(c[i])) * q[i];
    pass<kFine - 2>(a.data(), b.data());
    for (std::size_t y = 0; y < 8; ++y)
        for (std::size_t x = 0; x < 8; ++x) a[y * 8 + x] = b[x * 8 + y];
    pass<kFine + 2 + 3>(a.data(), b.data());
    for (std::size_t y = 0; y < 8; ++y)
        for (std::size_t x = 0; x < 8; ++x) out[y * stride + x] = byte(static_cast<std::int32_t>(b[y * 8 + x] + 128));
}

EEMACS_INLINE void twice_down_(const std::uint8_t* __restrict near, const std::uint8_t* __restrict far, std::uint8_t* __restrict out, std::size_t w) {
    for (std::size_t x = 0; x < w; ++x) out[x] = static_cast<std::uint8_t>((near[x] * 3 + far[x] + 2) >> 2);
}
EEMACS_INLINE void twice_both_(const std::uint8_t* near, const std::uint8_t* far, std::uint8_t* __restrict out, std::size_t w, std::uint16_t* __restrict spare) {
    std::uint16_t* const s = spare + 1;   // one more at each end
    for (std::size_t x = 0; x < w; ++x) s[x] = static_cast<std::uint16_t>(near[x] * 3 + far[x]);
    spare[0] = s[0];
    s[w] = s[w - 1];
    for (std::size_t x = 0; x < w; ++x) {
        const int here = s[x] * 3;
        out[x * 2] = static_cast<std::uint8_t>((here + spare[x] + 8) >> 4);
        out[x * 2 + 1] = static_cast<std::uint8_t>((here + spare[x + 2] + 7) >> 4);
    }
}
EEMACS_INLINE void rgb_(const std::uint8_t* __restrict y, const std::uint8_t* __restrict cb, const std::uint8_t* __restrict cr, std::uint8_t* __restrict out, std::size_t w) {
    for (std::size_t x = 0; x < w; ++x) {
        const int l = (y[x] << 16) + 32768, u = cb[x] - 128, v = cr[x] - 128;
        const auto r = static_cast<U>(byte((l + 91881 * v) >> 16)), g = static_cast<U>(byte((l - 22554 * u - 46802 * v) >> 16)),
                   b = static_cast<U>(byte((l + 116130 * u) >> 16));
        const U p = std::endian::native == std::endian::little ? r | g << 8 | b << 16 | 0xFF000000u : r << 24 | g << 16 | b << 8 | 0xFFu;
        std::memcpy(out + x * 4, &p, 4);
    }
}

void block(const std::int16_t* c, const std::uint16_t* q, std::uint8_t* out, std::size_t stride) { block_(c, q, out, stride); }
void twice_down(const std::uint8_t* n, const std::uint8_t* f, std::uint8_t* out, std::size_t w) { twice_down_(n, f, out, w); }
void twice_both(const std::uint8_t* n, const std::uint8_t* f, std::uint8_t* out, std::size_t w, std::uint16_t* s) { twice_both_(n, f, out, w, s); }
void rgb(const std::uint8_t* y, const std::uint8_t* cb, const std::uint8_t* cr, std::uint8_t* out, std::size_t w) { rgb_(y, cb, cr, out, w); }
#ifdef EEMACS_AVX2
[[gnu::target("avx2")]] void block_wide(const std::int16_t* c, const std::uint16_t* q, std::uint8_t* out, std::size_t stride) { block_(c, q, out, stride); }
[[gnu::target("avx2")]] void twice_down_wide(const std::uint8_t* n, const std::uint8_t* f, std::uint8_t* out, std::size_t w) { twice_down_(n, f, out, w); }
[[gnu::target("avx2")]] void twice_both_wide(const std::uint8_t* n, const std::uint8_t* f, std::uint8_t* out, std::size_t w, std::uint16_t* s) { twice_both_(n, f, out, w, s); }
[[gnu::target("avx2")]] void rgb_wide(const std::uint8_t* y, const std::uint8_t* cb, const std::uint8_t* cr, std::uint8_t* out, std::size_t w) { rgb_(y, cb, cr, out, w); }
#endif

} // namespace

const JpegKernels& jpeg_kernels() noexcept {
    static const JpegKernels k = [] {
#ifdef EEMACS_AVX2
        if (__builtin_cpu_supports("avx2")) return JpegKernels{block_wide, twice_both_wide, twice_down_wide, rgb_wide};
#endif
        return JpegKernels{block, twice_both, twice_down, rgb};
    }();
    return k;
}

void small_block(const std::int16_t* c, const std::uint16_t* q, std::uint8_t* out, std::size_t stride, int side) noexcept {
    const auto at = [&](std::size_t across, std::size_t down_) {
        const std::size_t i = across * 8 + down_;
        return static_cast<U>(static_cast<std::int32_t>(c[i])) * q[i];
    };
    const auto put = [&](std::size_t x, std::size_t y, U v) { out[y * stride + x] = byte(static_cast<std::int32_t>(v + 128)); };
    if (side == 1) { put(0, 0, down(at(0, 0), 3)); return; }
    if (side == 2) {
        const U a = at(0, 0), b = at(1, 0), d = at(0, 1), e = at(1, 1);
        put(0, 0, down(a + b + d + e, 3));
        put(1, 0, down(a - b + d - e, 3));
        put(0, 1, down(a + b - d - e, 3));
        put(1, 1, down(a - b - d + e, 3));
        return;
    }
    // four from four frequencies
    const auto four = [](U a, U b, U d, U e) {
        const U even = (a + d) << (kFine - 1), odd = (a - d) << (kFine - 1);
        const U far = b * fine(0.653281482) + e * fine(0.270598050), near = b * fine(0.270598050) - e * fine(0.653281482);
        return std::array<U, 4>{even + far, odd + near, odd - near, even - far};
    };
    std::array<std::array<U, 4>, 4> half{};   // [frequency down][place across]
    for (std::size_t v = 0; v < 4; ++v) {
        half[v] = four(at(0, v), at(1, v), at(2, v), at(3, v));
        for (U& x : half[v]) x = down(x, kFine - 2);
    }
    for (std::size_t x = 0; x < 4; ++x) {
        const auto col = four(half[0][x], half[1][x], half[2][x], half[3][x]);
        for (std::size_t y = 0; y < 4; ++y) put(x, y, down(col[y], kFine + 2 + 1));
    }
}

} // namespace eemacs::pictures
