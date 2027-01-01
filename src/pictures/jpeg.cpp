// eemacs::pictures — JPEG, baseline and progressive. A picture that is shown
// small is made small in the transform itself: a half, a quarter or an eighth
// of each block is all that is ever computed.

#include "parts.hpp"

#include "jpeg_blocks.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace eemacs::pictures {

namespace {

constexpr int kLook = 10;   // bits of a code looked up at once
constexpr long long kMostBlocks = 60'000'000;   // read in all the scans of a file together

struct Huffman {
    std::array<int, 18> max_code{};   // per length, -1: none
    std::array<int, 17> first{}, at{};
    std::array<std::uint8_t, 256> values{};
    std::array<std::uint16_t, 1 << kLook> look{};   // length << 8 | symbol; 0: a longer code
    std::array<std::int32_t, 1 << kLook> whole{};   // value << 16 | zeros before it << 8 | bits, code and value; 0: not all in sight

    void build(const std::array<std::uint8_t, 17>& counts) {
        int code = 0, k = 0;
        look.fill(0);
        whole.fill(0);
        for (int len = 1; len <= 16; ++len) {
            const auto l = static_cast<std::size_t>(len);
            const int n = std::min<int>(counts[l], (1 << len) - code);   // (more would not be a code)
            first[l] = code;
            at[l] = k;
            max_code[l] = n > 0 ? code + n - 1 : -1;
            for (int i = 0; i < n && len <= kLook; ++i) {
                const int symbol = values[static_cast<std::size_t>(k + i)], from = (code + i) << (kLook - len), spare = kLook - len, bits = symbol & 15;
                for (int j = 0; j < 1 << spare; ++j) {
                    const auto o = static_cast<std::size_t>(from + j);
                    look[o] = static_cast<std::uint16_t>(len << 8 | symbol);
                    if (bits == 0 || bits > spare) continue;
                    const int raw = j >> (spare - bits), v = raw < 1 << (bits - 1) ? raw - (1 << bits) + 1 : raw;
                    whole[o] = v * 65536 + ((symbol >> 4) << 8 | (len + bits));
                }
            }
            k += counts[l];
            code = (code + n) << 1;
        }
    }
};

/// The entropy-coded bits, the next one on top.
struct Bits {
    Bytes in{};
    std::size_t at = 0;
    std::uint64_t top = 0;
    int held = 0, made_up = 0;   // of those held, zeros from after the end
    bool ended = false;

    [[nodiscard]] bool past_end() const noexcept { return held < made_up; }

    /// At least 32 of them.
    void fill() {
        if (held >= 32) return;
        if (at + 8 <= in.size()) {
            std::uint64_t v = 0;
            for (std::size_t i = 0; i < 8; ++i) v = v << 8 | in[at + i];
            if (((~v - 0x0101010101010101u) & v & 0x8080808080808080u) == 0) {   // no 0xFF among them
                top |= v >> held;
                at += static_cast<std::size_t>((63 - held) >> 3);
                held |= 56;
                return;
            }
        }
        slowly();
    }
    void slowly() {
        while (held <= 56) {
            std::uint64_t b = 0;
            if (!ended && at < in.size()) {
                b = in[at];
                if (b != 0xFF) ++at;
                else if (at + 1 < in.size() && in[at + 1] == 0) at += 2;
                else { ended = true; b = 0; }   // a marker: zeros from here on
            } else ended = true;
            if (ended) made_up += 8;
            else if (made_up == 0) top |= b << (56 - held);
            held += 8;
        }
    }
    [[nodiscard]] int take(int n) {   // 0 to 16
        const int v = static_cast<int>(top >> 1 >> (63 - n));
        top <<= n;
        held -= n;
        return v;
    }
    [[nodiscard]] int bit() { fill(); return take(1); }
    /// `n` bits as JPEG writes a signed number.
    [[nodiscard]] int number(int n) {
        if (n == 0) return 0;
        const int v = take(n);
        return v < (1 << (n - 1)) ? v - (1 << n) + 1 : v;
    }
    [[nodiscard]] int symbol(const Huffman& t) {
        fill();
        if (const int l = t.look[top >> (64 - kLook)]; l != 0) {
            top <<= l >> 8;
            held -= l >> 8;
            return l & 255;
        }
        const int next = static_cast<int>(top >> 48);
        for (int len = 1; len <= 16; ++len) {
            const auto l = static_cast<std::size_t>(len);
            const int code = next >> (16 - len);
            if (t.max_code[l] < 0 || code > t.max_code[l] || code < t.first[l]) continue;
            top <<= len;
            held -= len;
            return t.values[static_cast<std::size_t>(t.at[l] + code - t.first[l]) & 255];
        }
        ended = true;   // not a code: nothing after it can be trusted
        top = 0;
        held = 0;
        made_up = 1;
        return 0;
    }
};

struct Component {
    int id = 0, h = 1, v = 1, quant = 0;
    int across = 0, down = 0;           // blocks kept (whole MCUs)
    int own_across = 0, own_down = 0;   // blocks its own scans have
    int side = 8;                       // pixels each way a block becomes
    int dc_table = 0, ac_table = 0, last_dc = 0;
    std::vector<std::int16_t> coefficients;   // progressive: kept from scan to scan
    std::vector<std::uint8_t> pixels;

    [[nodiscard]] std::size_t stride() const { return static_cast<std::size_t>(across) * static_cast<std::size_t>(side); }
    [[nodiscard]] std::int16_t* block(int x, int y) {
        return &coefficients[(static_cast<std::size_t>(y) * static_cast<std::size_t>(across) + static_cast<std::size_t>(x)) * 64];
    }
    [[nodiscard]] std::uint8_t* place(int x, int y) {
        return &pixels[(static_cast<std::size_t>(y) * stride() + static_cast<std::size_t>(x)) * static_cast<std::size_t>(side)];
    }
};

/// Where the k-th frequency goes, columns first (JpegKernels::block); past the
/// last, for a run that goes too far, the last.
constexpr auto kPlace = [] {
    constexpr std::array<std::uint8_t, 64> zigzag{
        0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
        35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
    std::array<std::uint8_t, 80> p{};
    for (std::size_t i = 0; i < p.size(); ++i) p[i] = i < 64 ? static_cast<std::uint8_t>(zigzag[i] % 8 * 8 + zigzag[i] / 8) : std::uint8_t{63};
    return p;
}();

class Jpeg {
  public:
    Jpeg(Bytes b, int w, int h) : in_(b), want_w_(w), want_h_(h) {}

    [[nodiscard]] Picture decode() {
        std::size_t p = 2;
        bool any = false;
        while (p + 4 <= in_.size()) {
            if (in_[p] != 0xFF) { ++p; continue; }
            const int marker = in_[p + 1];
            if (marker == 0xFF) { ++p; continue; }
            if (marker == 0 || marker == 1 || (marker >= 0xD0 && marker <= 0xD8)) { p += 2; continue; }
            if (marker == 0xD9) break;
            const std::size_t len = be16(in_, p + 2);
            if (len < 2 || p + 2 + len > in_.size()) break;
            const Bytes seg = in_.subspan(p + 4, len - 2);
            p += 2 + len;
            if (marker == 0xDB) quant(seg);
            else if (marker == 0xC4) huffman(seg);
            else if (marker == 0xDD && seg.size() >= 2) restart_ = seg[0] << 8 | seg[1];
            else if (marker == 0xEE && seg.size() >= 12 && seg[0] == 'A' && seg[1] == 'd' && seg[2] == 'o') adobe_ = seg[11];
            else if (marker == 0xC0 || marker == 0xC1 || marker == 0xC2) {
                progressive_ = marker == 0xC2;
                if (!frame(seg)) return {};
            } else if (marker == 0xDA) {
                if (parts_.empty()) return {};
                if (!scan(seg, p)) break;
                any = true;
                p = bits_.at;
                while (p + 1 < in_.size() && !(in_[p] == 0xFF && in_[p + 1] != 0 && in_[p + 1] != 0xFF && !is_restart(in_[p + 1]))) ++p;
            }
        }
        return any ? picture() : Picture{};
    }

  private:
    Bytes in_;
    int want_w_, want_h_;
    int width_ = 0, height_ = 0, h_max_ = 1, v_max_ = 1, restart_ = 0, adobe_ = -1;
    int side_ = 8;   // pixels each way 8 of the file's become
    bool progressive_ = false;
    std::vector<Component> parts_;
    std::array<std::array<std::uint16_t, 64>, 4> quant_{};
    std::array<Huffman, 4> dc_{}, ac_{};
    Bits bits_{};
    int run_ = 0;   // blocks with nothing more in this scan
    long long blocks_ = 0;

    [[nodiscard]] static bool is_restart(int marker) { return marker >= 0xD0 && marker <= 0xD7; }

    void quant(Bytes s) {
        while (!s.empty()) {
            const bool wide = s[0] >> 4 != 0;
            const std::size_t need = 1 + (wide ? 128u : 64u);
            if (s.size() < need) return;
            for (std::size_t i = 0; i < 64; ++i)
                quant_[s[0] & 3u][kPlace[i]] = static_cast<std::uint16_t>(wide ? be16(s, 1 + 2 * i) : s[1 + i]);
            s = s.subspan(need);
        }
    }
    void huffman(Bytes s) {
        while (s.size() >= 17) {
            Huffman& t = (s[0] >> 4 != 0 ? ac_ : dc_)[s[0] & 3];
            std::array<std::uint8_t, 17> counts{};
            std::size_t n = 0;
            for (std::size_t i = 1; i <= 16; ++i) n += counts[i] = s[i];
            if (n > 256 || s.size() < 17 + n) return;
            std::copy_n(s.begin() + 17, n, t.values.begin());
            t.build(counts);
            s = s.subspan(17 + n);
        }
    }
    [[nodiscard]] static int up(long long a, long long b) { return static_cast<int>((a + b - 1) / b); }
    [[nodiscard]] bool frame(Bytes s) {
        if (s.size() < 6 || s[0] != 8 || !parts_.empty()) return false;
        height_ = s[1] << 8 | s[2];
        width_ = s[3] << 8 | s[4];
        const std::size_t n = s[5];
        if (!fits(width_, height_) || (n != 1 && n != 3 && n != 4) || s.size() < 6 + 3 * n) return false;
        while (side_ > 1 && want_w_ > 0 && want_h_ > 0 && up(width_ * (side_ / 2), 8) >= want_w_ && up(height_ * (side_ / 2), 8) >= want_h_) side_ /= 2;
        for (std::size_t i = 0; i < n; ++i) {
            Component c;
            c.id = s[6 + 3 * i];
            c.h = s[7 + 3 * i] >> 4;
            c.v = s[7 + 3 * i] & 15;
            c.quant = s[8 + 3 * i] & 3;
            if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4) return false;
            if (n == 1) c.h = c.v = 1;   // (alone, it is not divided)
            h_max_ = std::max(h_max_, c.h);
            v_max_ = std::max(v_max_, c.v);
            parts_.push_back(std::move(c));
        }
        for (Component& c : parts_) {
            // coarser colour of a picture made small needs no enlarging
            c.side = side_;
            while (c.side < 8 && c.h * c.side * 2 <= h_max_ * side_ && c.v * c.side * 2 <= v_max_ * side_) c.side *= 2;
            c.across = mcus_x() * c.h;
            c.down = mcus_y() * c.v;
            c.own_across = up(width_ * c.h, 8 * h_max_);
            c.own_down = up(height_ * c.v, 8 * v_max_);
            const std::size_t blocks = static_cast<std::size_t>(c.across) * static_cast<std::size_t>(c.down);
            if (progressive_) c.coefficients.assign(blocks * 64, 0);
            else c.pixels.assign(blocks * static_cast<std::size_t>(c.side * c.side), 128);
        }
        return true;
    }
    [[nodiscard]] int mcus_x() const { return up(width_, 8 * h_max_); }
    [[nodiscard]] int mcus_y() const { return up(height_, 8 * v_max_); }

    /// All of a block; how many of its frequencies may be other than nothing.
    [[nodiscard]] int whole_block(Component& c, std::int16_t* b) {
        const int size = bits_.symbol(dc_[static_cast<std::size_t>(c.dc_table)]) & 15;
        c.last_dc = static_cast<std::int16_t>(c.last_dc + bits_.number(size));
        b[0] = static_cast<std::int16_t>(c.last_dc);
        const Huffman& t = ac_[static_cast<std::size_t>(c.ac_table)];
        int last = 0;
        for (int k = 1; k < 64; ++k) {
            bits_.fill();
            if (const std::int32_t f = t.whole[bits_.top >> (64 - kLook)]; f != 0) {
                k += f >> 8 & 15;
                bits_.top <<= f & 255;
                bits_.held -= f & 255;
                b[kPlace[static_cast<std::size_t>(k)]] = static_cast<std::int16_t>(f >> 16);
                last = k;
                continue;
            }
            const int rs = bits_.symbol(t), r = rs >> 4, s = rs & 15;
            if (s == 0) {
                if (r != 15) break;
                k += 15;
                continue;
            }
            k += r;
            b[kPlace[static_cast<std::size_t>(k)]] = static_cast<std::int16_t>(bits_.number(s));
            last = k;
        }
        return last;
    }
    void dc_block(Component& c, std::int16_t* b, bool refine, int low) {
        if (refine) {
            if (bits_.bit() != 0) b[0] = static_cast<std::int16_t>(b[0] | 1 << low);
            return;
        }
        const int size = bits_.symbol(dc_[static_cast<std::size_t>(c.dc_table)]) & 15;
        c.last_dc = static_cast<std::int16_t>(c.last_dc + bits_.number(size));
        b[0] = static_cast<std::int16_t>(c.last_dc * (1 << low));
    }
    void ac_first(const Component& c, std::int16_t* b, int from, int to, int low) {
        if (run_ > 0) { --run_; return; }
        for (int k = from; k <= to; ++k) {
            const int rs = bits_.symbol(ac_[static_cast<std::size_t>(c.ac_table)]), r = rs >> 4, s = rs & 15;
            if (s == 0) {
                if (r < 15) {
                    run_ = (1 << r) - 1 + bits_.take(r);
                    return;
                }
                k += 15;
                continue;
            }
            k += r;
            b[kPlace[static_cast<std::size_t>(k)]] = static_cast<std::int16_t>(bits_.number(s) * (1 << low));
        }
    }
    void ac_refine(const Component& c, std::int16_t* b, int from, int to, int low) {
        const int one = 1 << low;
        const auto correct = [&](std::int16_t& v) {
            if (bits_.bit() != 0 && (v & one) == 0) v = static_cast<std::int16_t>(v > 0 ? v + one : v - one);
        };
        int k = from;
        for (; run_ == 0 && k <= to; ++k) {
            const int rs = bits_.symbol(ac_[static_cast<std::size_t>(c.ac_table)]);
            int r = rs >> 4, value = 0;
            if ((rs & 15) != 0) value = bits_.take(1) != 0 ? one : -one;
            else if (r < 15) {
                run_ = (1 << r) + bits_.take(r);
                break;
            }
            for (; k <= to; ++k) {
                std::int16_t& v = b[kPlace[static_cast<std::size_t>(k)]];
                if (v != 0) correct(v);
                else if (r-- == 0) {
                    v = static_cast<std::int16_t>(value);
                    break;
                }
            }
        }
        if (run_ == 0) return;
        for (; k <= to; ++k)
            if (std::int16_t& v = b[kPlace[static_cast<std::size_t>(k)]]; v != 0) correct(v);
        --run_;
    }

    void begin(std::size_t from) {
        bits_ = {.in = in_, .at = from};
        run_ = 0;
        for (Component& c : parts_) c.last_dc = 0;
    }
    [[nodiscard]] bool scan(Bytes s, std::size_t from) {
        const std::size_t n = at8(s, 0);
        if (n < 1 || n > 4 || s.size() < 4 + 2 * n) return false;
        std::vector<Component*> of;
        long long each = 0;
        for (std::size_t i = 0; i < n; ++i)
            for (Component& c : parts_)
                if (c.id == s[1 + 2 * i]) {
                    c.dc_table = s[2 + 2 * i] >> 4 & 3;
                    c.ac_table = s[2 + 2 * i] & 3;
                    each += c.h * c.v;
                    of.push_back(&c);
                    break;
                }
        if (of.size() != n) return false;
        const int first = s[1 + 2 * n], last = std::min<int>(s[2 + 2 * n], 63), high = s[3 + 2 * n] >> 4, low = s[3 + 2 * n] & 15;
        if (progressive_ && (first > last || low > 13 || (first > 0 && n != 1))) return false;
        const bool alone = n == 1;
        const int across = alone ? of[0]->own_across : mcus_x(), down = alone ? of[0]->own_down : mcus_y();
        blocks_ += (alone ? 1 : each) * across * down;
        if (blocks_ > kMostBlocks) return false;
        alignas(32) std::array<std::int16_t, 64> block{};
        const auto one = [&](Component& c, int x, int y) {
            if (!progressive_) {
                const int most = whole_block(c, block.data());
                draw(c, block.data(), most == 0, x, y);
                if (most == 0) block[0] = 0;
                else block.fill(0);
            } else if (first == 0) dc_block(c, c.block(x, y), high != 0, low);
            else if (high == 0) ac_first(c, c.block(x, y), first, last, low);
            else ac_refine(c, c.block(x, y), first, last, low);
        };
        begin(from);
        int left = restart_;
        for (int y = 0; y < down; ++y)
            for (int x = 0; x < across; ++x) {
                if (restart_ > 0 && left-- == 0) {   // on to the next restart marker
                    std::size_t p = bits_.at;
                    while (p + 1 < in_.size() && (in_[p] != 0xFF || in_[p + 1] == 0 || in_[p + 1] == 0xFF)) ++p;
                    if (p + 1 >= in_.size() || !is_restart(in_[p + 1])) return true;
                    begin(p + 2);
                    left = restart_ - 1;
                }
                if (bits_.past_end()) {   // broken, or cut short: what there is
                    if (restart_ == 0) return true;
                    continue;
                }
                if (alone) { one(*of[0], x, y); continue; }
                for (Component* c : of)
                    for (int v = 0; v < c->v; ++v)
                        for (int h = 0; h < c->h; ++h) one(*c, x * c->h + h, y * c->v + v);
            }
        return true;
    }

    void draw(Component& c, const std::int16_t* b, bool flat, int x, int y) const {
        const auto& q = quant_[static_cast<std::size_t>(c.quant)];
        std::uint8_t* const out = c.place(x, y);
        const std::size_t stride = c.stride();
        if (flat) {
            const auto v = static_cast<std::uint8_t>(std::clamp(((b[0] * q[0] + 4) >> 3) + 128, 0, 255));
            for (std::size_t i = 0; i < static_cast<std::size_t>(c.side); ++i) std::fill_n(out + i * stride, c.side, v);
        } else if (c.side == 8) jpeg_kernels().block(b, q.data(), out, stride);
        else small_block(b, q.data(), out, stride, c.side);
    }

    [[nodiscard]] Picture picture() {
        if (progressive_)
            for (Component& c : parts_) {
                c.pixels.resize(static_cast<std::size_t>(c.across) * static_cast<std::size_t>(c.down) * static_cast<std::size_t>(c.side * c.side));
                for (int y = 0; y < c.down; ++y)
                    for (int x = 0; x < c.across; ++x) {
                        const std::int16_t* const b = c.block(x, y);
                        draw(c, b, std::all_of(b + 1, b + 64, [](std::int16_t v) { return v == 0; }), x, y);
                    }
                c.coefficients = {};
            }
        Picture img = blank(up(width_ * side_, 8), up(height_ * side_, 8));
        const auto w = static_cast<std::size_t>(img.w);
        const bool ycc = parts_.size() == 3 ? adobe_ != 0 : adobe_ == 2;
        std::array<std::vector<std::uint8_t>, 4> spare;
        std::vector<std::uint16_t> sums(w + 32);
        for (int y = 0; y < img.h; ++y) {
            std::array<const std::uint8_t*, 4> row{};
            for (std::size_t i = 0; i < parts_.size(); ++i) row[i] = row_of(parts_[i], y, img, spare[i], sums);
            std::uint8_t* out = &img.rgba[static_cast<std::size_t>(y) * w * 4];
            if (parts_.size() == 1)
                for (std::size_t x = 0; x < w; ++x) {
                    out[x * 4] = out[x * 4 + 1] = out[x * 4 + 2] = row[0][x];
                    out[x * 4 + 3] = 255;
                }
            else if (ycc) jpeg_kernels().rgb(row[0], row[1], row[2], out, w);
            else
                for (std::size_t x = 0; x < w; ++x) {
                    for (std::size_t i = 0; i < 3; ++i) out[x * 4 + i] = row[i][x];
                    out[x * 4 + 3] = 255;
                }
            if (parts_.size() == 4)   // CMYK, which Adobe writes the wrong way round, and as brightness and colour once more
                for (std::size_t x = 0; x < w; ++x)
                    for (std::size_t i = 0; i < 3; ++i) {
                        const int v = ycc ? 255 - out[x * 4 + i] : out[x * 4 + i], k = row[3][x];
                        out[x * 4 + i] = static_cast<std::uint8_t>((adobe_ >= 0 ? v * k : (255 - v) * (255 - k)) / 255);
                    }
        }
        return img;
    }
    /// Row `y` of the picture from `c`, which may have fewer pixels than it.
    [[nodiscard]] const std::uint8_t* row_of(const Component& c, int y, const Picture& img, std::vector<std::uint8_t>& out, std::vector<std::uint16_t>& sums) const {
        const int fine_x = h_max_ * side_, fine_y = v_max_ * side_, own_x = c.h * c.side, own_y = c.v * c.side;
        const auto line = [&](int at) { return &c.pixels[static_cast<std::size_t>(at) * c.stride()]; };
        if (own_x == fine_x && own_y == fine_y) return line(y);
        const int cw = up(static_cast<long long>(img.w) * own_x, fine_x), ch = up(static_cast<long long>(img.h) * own_y, fine_y);
        const auto n = static_cast<std::size_t>(cw);
        out.resize(std::max(n * 2, static_cast<std::size_t>(img.w)) + 32);
        if (own_y * 2 == fine_y) {
            const int near = y / 2, far = std::clamp(y % 2 != 0 ? near + 1 : near - 1, 0, ch - 1);
            if (own_x == fine_x) { jpeg_kernels().twice_down(line(near), line(far), out.data(), n); return out.data(); }
            if (own_x * 2 == fine_x) { jpeg_kernels().twice_both(line(near), line(far), out.data(), n, sums.data()); return out.data(); }
        }
        if (own_y == fine_y && own_x * 2 == fine_x) { jpeg_kernels().twice_both(line(y), line(y), out.data(), n, sums.data()); return out.data(); }
        // any other division, seldom seen
        const float ky = static_cast<float>(own_y) / static_cast<float>(fine_y), kx = static_cast<float>(own_x) / static_cast<float>(fine_x);
        const float fy = std::clamp((static_cast<float>(y) + 0.5f) * ky - 0.5f, 0.0f, static_cast<float>(ch - 1));
        const int y0 = static_cast<int>(fy);
        const std::uint8_t *a = line(y0), *b = line(std::min(y0 + 1, ch - 1));
        const float ty = fy - static_cast<float>(y0);
        for (int x = 0; x < img.w; ++x) {
            const float fx = std::clamp((static_cast<float>(x) + 0.5f) * kx - 0.5f, 0.0f, static_cast<float>(cw - 1));
            const int x0 = static_cast<int>(fx), x1 = std::min(x0 + 1, cw - 1);
            const float tx = fx - static_cast<float>(x0);
            const float top = static_cast<float>(a[x0]) * (1 - tx) + static_cast<float>(a[x1]) * tx;
            const float low = static_cast<float>(b[x0]) * (1 - tx) + static_cast<float>(b[x1]) * tx;
            out[static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(top * (1 - ty) + low * ty + 0.5f);
        }
        return out.data();
    }
};

} // namespace

Size jpeg_size(Bytes b) {
    for (std::size_t i = 2; i + 9 < b.size();) {   // segment after segment, to the frame's
        if (b[i] != 0xFF) { ++i; continue; }
        const int k = b[i + 1];
        if (k == 0xFF) { ++i; continue; }
        if (k <= 0x01 || (k >= 0xD0 && k <= 0xD8)) { i += 2; continue; }
        if (k >= 0xC0 && k <= 0xCF && k != 0xC4 && k != 0xC8 && k != 0xCC) return sized(be16(b, i + 7), be16(b, i + 5));
        if (k == 0xDA) break;
        i += 2 + be16(b, i + 2);
    }
    return std::nullopt;
}

Picture jpeg(Bytes b, int w, int h) { return Jpeg(b, w, h).decode(); }

} // namespace eemacs::pictures
