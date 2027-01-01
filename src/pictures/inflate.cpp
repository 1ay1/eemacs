#include <eemacs/pictures/inflate.hpp>

#include <algorithm>
#include <array>
#include <cstring>

namespace eemacs::pictures {

namespace {

constexpr int kLook = 11;

struct Codes {
    std::array<std::uint16_t, 1 << kLook> look{};   // symbol << 4 | length; 0: a longer code
    std::array<int, 17> first{}, at{}, count{};
    std::array<std::uint16_t, 320> sorted{};

    /// False when the lengths can't be those of a code.
    [[nodiscard]] bool build(std::span<const std::uint8_t> lengths) {
        look.fill(0);
        count.fill(0);
        for (const std::uint8_t l : lengths) ++count[l];
        count[0] = 0;
        int code = 0, k = 0;
        for (std::size_t l = 1; l <= 15; ++l) {
            code = (code + count[l - 1]) << 1;
            first[l] = code;
            at[l] = k;
            k += count[l];
            if (code + count[l] > 1 << l) return false;
        }
        auto next = at;
        for (std::size_t s = 0; s < lengths.size(); ++s) {
            const std::size_t l = lengths[s];
            if (l == 0) continue;
            const int i = next[l]++;
            sorted[static_cast<std::size_t>(i)] = static_cast<std::uint16_t>(s);
            if (l > kLook) continue;
            std::uint32_t c = static_cast<std::uint32_t>(first[l] + i - at[l]), back = 0;   // written from its top bit down
            for (std::size_t b = 0; b < l; ++b, c >>= 1) back = back << 1 | (c & 1);
            for (std::size_t j = back; j < look.size(); j += std::size_t{1} << l) look[j] = static_cast<std::uint16_t>(s << 4 | l);
        }
        return true;
    }
};

struct Bits {
    Bytes in;
    std::size_t at = 0;
    std::uint64_t low = 0;
    int held = 0, made_up = 0;

    void fill() {   // at least 48
        while (held < 48) {
            if (at < in.size()) low |= static_cast<std::uint64_t>(in[at++]) << held;
            else made_up += 8;
            held += 8;
        }
    }
    [[nodiscard]] bool past_end() const { return held < made_up; }
    [[nodiscard]] std::uint32_t take(int n) {
        const auto v = static_cast<std::uint32_t>(low & ((std::uint64_t{1} << n) - 1));
        low >>= n;
        held -= n;
        return v;
    }
    [[nodiscard]] int symbol(const Codes& t) {
        if (const std::uint32_t e = t.look[low & ((1u << kLook) - 1)]; e != 0) {
            low >>= e & 15;
            held -= static_cast<int>(e & 15);
            return static_cast<int>(e >> 4);
        }
        int code = 0;
        std::uint64_t v = low;
        for (std::size_t l = 1; l <= 15; ++l, v >>= 1) {
            code = code << 1 | static_cast<int>(v & 1);
            if (code - t.first[l] >= t.count[l] || code < t.first[l]) continue;
            low >>= l;
            held -= static_cast<int>(l);
            return t.sorted[static_cast<std::size_t>(t.at[l] + code - t.first[l])];
        }
        return -1;
    }
};

[[nodiscard]] bool read_codes(Bits& b, Codes& letters, Codes& far) {
    b.fill();
    const std::size_t n = b.take(5) + 257, m = b.take(5) + 1, k = b.take(4) + 4;
    constexpr std::array<std::uint8_t, 19> kOrder{16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    std::array<std::uint8_t, 19> small{};
    for (std::size_t i = 0; i < k; ++i) { b.fill(); small[kOrder[i]] = static_cast<std::uint8_t>(b.take(3)); }
    if (!letters.build(small)) return false;
    std::array<std::uint8_t, 320 + 138> all{};
    for (std::size_t i = 0; i < n + m;) {
        b.fill();
        const int s = b.symbol(letters);
        if (s < 0 || b.past_end() || (s == 16 && i == 0)) return false;
        if (s < 16) { all[i++] = static_cast<std::uint8_t>(s); continue; }
        const std::size_t times = s == 16 ? 3 + b.take(2) : s == 17 ? 3 + b.take(3) : 11 + b.take(7);
        std::fill_n(&all[i], times, s == 16 ? all[i - 1] : std::uint8_t{0});
        i += times;
    }
    return n <= 288 && letters.build({all.data(), n}) && far.build({all.data() + n, m});
}

} // namespace

std::size_t inflate(Bytes in, std::span<std::uint8_t> out) {
    static constexpr std::array<std::uint16_t, 29> kLength{3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr std::array<std::uint8_t, 29> kLengthMore{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr std::array<std::uint16_t, 30> kFar{1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                                        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    if (in.size() < 2) return 0;
    Bits b{in.subspan(2)};   // after zlib's own two bytes
    std::size_t n = 0;
    Codes letters, far;
    for (bool last = false; !last && n < out.size();) {
        b.fill();
        last = b.take(1) != 0;
        const std::uint32_t kind = b.take(2);
        if (kind == 3 || b.past_end()) return n;
        if (kind == 0) {
            static_cast<void>(b.take(b.held & 7));
            b.fill();
            const std::size_t len = b.take(16);
            static_cast<void>(b.take(16));
            if (b.past_end()) return n;
            const std::size_t from = b.at - static_cast<std::size_t>((b.held - b.made_up) / 8);
            const std::size_t some = std::min({len, b.in.size() - from, out.size() - n});
            std::copy_n(b.in.begin() + static_cast<std::ptrdiff_t>(from), some, out.begin() + static_cast<std::ptrdiff_t>(n));
            n += some;
            if (some < len) return n;
            b = Bits{b.in, from + some};
            continue;
        }
        if (kind == 1) {
            std::array<std::uint8_t, 288> l{};
            for (std::size_t i = 0; i < l.size(); ++i) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            std::array<std::uint8_t, 30> d{};
            d.fill(5);
            if (!letters.build(l) || !far.build(d)) return n;
        } else if (!read_codes(b, letters, far)) return n;
        for (;;) {
            b.fill();
            const int s = b.symbol(letters);
            if (s < 0 || b.past_end()) return n;
            if (s < 256) {
                if (n == out.size()) return n;
                out[n++] = static_cast<std::uint8_t>(s);
                continue;
            }
            if (s == 256) break;
            const auto i = static_cast<std::size_t>(s - 257);
            if (i >= kLength.size()) return n;
            const std::size_t length = std::min<std::size_t>(kLength[i] + b.take(kLengthMore[i]), out.size() - n);
            const int f = b.symbol(far);
            if (f < 0 || f >= 30) return n;
            const std::size_t back = kFar[static_cast<std::size_t>(f)] + b.take(f < 4 ? 0 : f / 2 - 1);
            if (back > n || b.past_end()) return n;
            std::uint8_t* const to = out.data() + n;
            const std::uint8_t* const from = to - back;
            if (back >= length) std::memcpy(to, from, length);
            else for (std::size_t j = 0; j < length; ++j) to[j] = from[j];
            n += length;
            if (n == out.size()) return n;
        }
    }
    return n;
}

} // namespace eemacs::pictures
