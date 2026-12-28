// eemacs::app — JPEG, GIF and WebP (photo.hpp).

#include "photo.hpp"

#include <string_view>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#if defined(__linux__)
#include <dlfcn.h>
#endif

namespace eemacs::app {

namespace {

using Bytes = std::span<const std::uint8_t>;
constexpr long long kMostPixels = 100'000'000;   // more than this is a trap, not a photograph

// ── JPEG ────────────────────────────────────────────────────────────────

constexpr std::array<std::uint8_t, 64> kZigzag{
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

struct Huffman {
    std::array<int, 18> max_code{};   // per length, -1: none
    std::array<int, 17> first{}, at{};
    std::array<std::uint8_t, 256> values{};
    bool ready = false;

    void build(const std::array<std::uint8_t, 17>& counts) {
        int code = 0, k = 0;
        for (std::size_t len = 1; len <= 16; ++len) {
            first[len] = code;
            at[len] = k;
            k += counts[len];
            code += counts[len];
            max_code[len] = counts[len] != 0 ? code - 1 : -1;
            code <<= 1;
        }
        ready = true;
    }
};

struct Component {
    int id = 0, h = 1, v = 1, quant = 0;
    int across = 0, down = 0;     // blocks kept (whole MCUs)
    int own_across = 0, own_down = 0;   // blocks its own scans have
    int dc_table = 0, ac_table = 0, last_dc = 0;
    std::vector<std::int16_t> coefficients;
    std::vector<std::uint8_t> pixels;

    [[nodiscard]] std::int16_t* block(int x, int y) {
        return &coefficients[(static_cast<std::size_t>(y) * static_cast<std::size_t>(across) + static_cast<std::size_t>(x)) * 64];
    }
};

class Jpeg {
  public:
    explicit Jpeg(Bytes b) : in_(b) {}

    [[nodiscard]] mayag::ImageData decode() {
        std::size_t p = 2;
        bool any = false;
        while (p + 4 <= in_.size()) {
            if (in_[p] != 0xFF) { ++p; continue; }
            const int marker = in_[p + 1];
            if (marker == 0xFF) { ++p; continue; }
            if (marker == 0 || marker == 1 || (marker >= 0xD0 && marker <= 0xD8)) { p += 2; continue; }
            if (marker == 0xD9) break;
            const std::size_t len = word(p + 2);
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
                std::size_t end = p;
                if (!scan(seg, p, end)) break;
                any = true;
                p = end;
            }
        }
        return any ? picture() : mayag::ImageData{};
    }

  private:
    Bytes in_;
    int width_ = 0, height_ = 0, h_max_ = 1, v_max_ = 1, restart_ = 0, adobe_ = -1;
    bool progressive_ = false;
    std::vector<Component> parts_;
    std::array<std::array<std::uint16_t, 64>, 4> quant_{};
    std::array<Huffman, 4> dc_{}, ac_{};

    // the entropy-coded bits
    std::size_t at_ = 0;
    std::uint32_t bits_ = 0;
    int held_ = 0, run_ = 0;
    bool ended_ = false;

    [[nodiscard]] std::size_t word(std::size_t i) const { return static_cast<std::size_t>(in_[i]) << 8 | in_[i + 1]; }

    void quant(Bytes s) {
        while (!s.empty()) {
            const int wide = s[0] >> 4, id = s[0] & 3;
            const std::size_t need = 1 + (wide != 0 ? 128u : 64u);
            if (s.size() < need) return;
            for (std::size_t i = 0; i < 64; ++i)
                quant_[static_cast<std::size_t>(id)][kZigzag[i]] =
                    static_cast<std::uint16_t>(wide != 0 ? s[1 + 2 * i] << 8 | s[2 + 2 * i] : s[1 + i]);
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
    [[nodiscard]] bool frame(Bytes s) {
        if (s.size() < 6 || s[0] != 8 || !parts_.empty()) return false;
        height_ = s[1] << 8 | s[2];
        width_ = s[3] << 8 | s[4];
        const std::size_t n = s[5];
        if (width_ == 0 || height_ == 0 || static_cast<long long>(width_) * height_ > kMostPixels) return false;
        if ((n != 1 && n != 3 && n != 4) || s.size() < 6 + 3 * n) return false;
        for (std::size_t i = 0; i < n; ++i) {
            Component c;
            c.id = s[6 + 3 * i];
            c.h = s[7 + 3 * i] >> 4;
            c.v = s[7 + 3 * i] & 15;
            c.quant = s[8 + 3 * i] & 3;
            if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4) return false;
            h_max_ = std::max(h_max_, c.h);
            v_max_ = std::max(v_max_, c.v);
            parts_.push_back(std::move(c));
        }
        const int mx = mcus_x(), my = mcus_y();
        for (Component& c : parts_) {
            c.across = mx * c.h;
            c.down = my * c.v;
            c.own_across = ((width_ * c.h + h_max_ - 1) / h_max_ + 7) / 8;
            c.own_down = ((height_ * c.v + v_max_ - 1) / v_max_ + 7) / 8;
            c.coefficients.assign(static_cast<std::size_t>(c.across) * static_cast<std::size_t>(c.down) * 64, 0);
        }
        return true;
    }
    [[nodiscard]] int mcus_x() const { return (width_ + 8 * h_max_ - 1) / (8 * h_max_); }
    [[nodiscard]] int mcus_y() const { return (height_ + 8 * v_max_ - 1) / (8 * v_max_); }

    void fill() {
        while (held_ <= 24) {
            int b = 0;
            if (!ended_ && at_ < in_.size()) {
                b = in_[at_];
                if (b == 0xFF) {
                    if (at_ + 1 < in_.size() && in_[at_ + 1] == 0) at_ += 2;
                    else { ended_ = true; b = 0; }   // a marker: zeros from here on
                } else ++at_;
            } else ended_ = true;
            bits_ |= static_cast<std::uint32_t>(b) << (24 - held_);
            held_ += 8;
        }
    }
    [[nodiscard]] int take(int n) {
        if (n == 0) return 0;
        if (held_ < n) fill();
        const int v = static_cast<int>(bits_ >> (32 - n));
        bits_ <<= n;
        held_ -= n;
        return v;
    }
    /// `n` bits as JPEG writes a signed number.
    [[nodiscard]] int signed_bits(int n) {
        if (n == 0) return 0;
        const int v = take(n);
        return v < (1 << (n - 1)) ? v - (1 << n) + 1 : v;
    }
    [[nodiscard]] int symbol(const Huffman& t) {
        if (held_ < 16) fill();
        const int look = static_cast<int>(bits_ >> 16);
        for (int len = 1; len <= 16; ++len) {
            const auto l = static_cast<std::size_t>(len);
            const int code = look >> (16 - len);
            if (t.max_code[l] >= 0 && code <= t.max_code[l] && code >= t.first[l]) {
                bits_ <<= len;
                held_ -= len;
                return t.values[static_cast<std::size_t>(t.at[l] + code - t.first[l]) & 255];
            }
        }
        ended_ = true;
        return 0;
    }

    void whole_block(Component& c, std::int16_t* b) {
        const int size = symbol(dc_[static_cast<std::size_t>(c.dc_table)]) & 15;
        c.last_dc += signed_bits(size);
        b[0] = static_cast<std::int16_t>(c.last_dc);
        for (std::size_t k = 1; k < 64; ++k) {
            const int rs = symbol(ac_[static_cast<std::size_t>(c.ac_table)]);
            const int r = rs >> 4, s = rs & 15;
            if (s == 0) {
                if (r != 15) break;
                k += 15;
                continue;
            }
            k += static_cast<std::size_t>(r);
            if (k > 63) break;
            b[kZigzag[k]] = static_cast<std::int16_t>(signed_bits(s));
        }
    }
    void dc_block(Component& c, std::int16_t* b, bool refine, int low) {
        if (refine) {
            if (take(1) != 0) b[0] = static_cast<std::int16_t>(b[0] | 1 << low);
            return;
        }
        c.last_dc += signed_bits(symbol(dc_[static_cast<std::size_t>(c.dc_table)]) & 15);
        b[0] = static_cast<std::int16_t>(c.last_dc * (1 << low));
    }
    void ac_first(const Component& c, std::int16_t* b, int from, int to, int low) {
        if (run_ > 0) { --run_; return; }
        for (int k = from; k <= to; ++k) {
            const int rs = symbol(ac_[static_cast<std::size_t>(c.ac_table)]);
            const int r = rs >> 4, s = rs & 15;
            if (s == 0) {
                if (r < 15) {
                    run_ = (1 << r) - 1 + (r != 0 ? take(r) : 0);
                    return;
                }
                k += 15;
                continue;
            }
            k += r;
            if (k > 63) return;
            b[kZigzag[static_cast<std::size_t>(k)]] = static_cast<std::int16_t>(signed_bits(s) * (1 << low));
        }
    }
    void ac_refine(const Component& c, std::int16_t* b, int from, int to, int low) {
        const int one = 1 << low;
        const auto correct = [&](std::int16_t& v) {
            if (take(1) != 0 && (v & one) == 0) v = static_cast<std::int16_t>(v > 0 ? v + one : v - one);
        };
        int k = from;
        if (run_ == 0) {
            for (; k <= to; ++k) {
                const int rs = symbol(ac_[static_cast<std::size_t>(c.ac_table)]);
                int r = rs >> 4;
                int value = 0;
                if ((rs & 15) == 0) {
                    if (r < 15) {
                        run_ = (1 << r) + (r != 0 ? take(r) : 0);
                        break;
                    }
                } else value = take(1) != 0 ? one : -one;
                for (; k <= to; ++k) {
                    std::int16_t& v = b[kZigzag[static_cast<std::size_t>(k)]];
                    if (v != 0) correct(v);
                    else if (r-- == 0) {
                        if (value != 0) v = static_cast<std::int16_t>(value);
                        break;
                    }
                }
                if (ended_ && held_ <= 0) return;
            }
        }
        if (run_ > 0) {
            for (; k <= to; ++k)
                if (std::int16_t& v = b[kZigzag[static_cast<std::size_t>(k)]]; v != 0) correct(v);
            --run_;
        }
    }

    [[nodiscard]] bool scan(Bytes s, std::size_t from, std::size_t& end) {
        if (s.empty()) return false;
        const std::size_t n = s[0];
        if (n < 1 || n > 4 || s.size() < 4 + 2 * n) return false;
        std::vector<Component*> of;
        for (std::size_t i = 0; i < n; ++i) {
            for (Component& c : parts_)
                if (c.id == s[1 + 2 * i]) {
                    c.dc_table = s[2 + 2 * i] >> 4 & 3;
                    c.ac_table = s[2 + 2 * i] & 3;
                    of.push_back(&c);
                    break;
                }
        }
        if (of.size() != n) return false;
        const int first = s[1 + 2 * n], last = std::min<int>(s[2 + 2 * n], 63);
        const int high = s[3 + 2 * n] >> 4, low = s[3 + 2 * n] & 15;
        if (progressive_ && (first > last || low > 13 || (first > 0 && n != 1))) return false;
        at_ = from;
        const auto reset = [&] {
            bits_ = 0;
            held_ = run_ = 0;
            ended_ = false;
            for (Component& c : parts_) c.last_dc = 0;
        };
        reset();
        const auto one = [&](Component& c, int x, int y) {
            std::int16_t* b = c.block(x, y);
            if (!progressive_) whole_block(c, b);
            else if (first == 0) dc_block(c, b, high != 0, low);
            else if (high == 0) ac_first(c, b, first, last, low);
            else ac_refine(c, b, first, last, low);
        };
        const bool alone = n == 1;
        const int across = alone ? of[0]->own_across : mcus_x(), down = alone ? of[0]->own_down : mcus_y();
        int left = restart_;
        for (int y = 0; y < down; ++y)
            for (int x = 0; x < across; ++x) {
                if (restart_ > 0 && left-- == 0) {
                    // on to the next restart marker
                    std::size_t p = at_;
                    while (p + 1 < in_.size() && !(in_[p] == 0xFF && in_[p + 1] >= 0xD0 && in_[p + 1] <= 0xD7)) {
                        if (in_[p] == 0xFF && in_[p + 1] != 0 && in_[p + 1] != 0xFF) break;
                        ++p;
                    }
                    if (p + 1 >= in_.size() || in_[p + 1] < 0xD0 || in_[p + 1] > 0xD7) { end = p; return true; }
                    at_ = p + 2;
                    reset();
                    left = restart_ - 1;
                }
                if (alone) one(*of[0], x, y);
                else
                    for (Component* c : of)
                        for (int v = 0; v < c->v; ++v)
                            for (int h = 0; h < c->h; ++h) one(*c, x * c->h + h, y * c->v + v);
                if (ended_ && at_ >= in_.size()) { end = in_.size(); return true; }   // cut short
            }
        // the next marker
        std::size_t p = at_;
        while (p + 1 < in_.size() && !(in_[p] == 0xFF && in_[p + 1] != 0 && in_[p + 1] != 0xFF && (in_[p + 1] < 0xD0 || in_[p + 1] > 0xD7))) ++p;
        end = p;
        return true;
    }

    void pixels_of(Component& c) const {
        static const auto kCos = [] {
            std::array<std::array<float, 8>, 8> t{};   // [place][frequency]
            for (std::size_t x = 0; x < 8; ++x)
                for (std::size_t u = 0; u < 8; ++u)
                    t[x][u] = static_cast<float>((u == 0 ? std::sqrt(0.125) : 0.5) *
                                                 std::cos((2.0 * static_cast<double>(x) + 1.0) * static_cast<double>(u) * 3.14159265358979323846 / 16.0));
            return t;
        }();
        const auto& q = quant_[static_cast<std::size_t>(c.quant)];
        const std::size_t stride = static_cast<std::size_t>(c.across) * 8;
        c.pixels.assign(stride * static_cast<std::size_t>(c.down) * 8, 0);
        for (int by = 0; by < c.down; ++by)
            for (int bx = 0; bx < c.across; ++bx) {
                const std::int16_t* b = c.block(bx, by);
                std::uint8_t* out = &c.pixels[static_cast<std::size_t>(by) * 8 * stride + static_cast<std::size_t>(bx) * 8];
                bool flat = true;
                for (int i = 1; i < 64 && flat; ++i) flat = b[i] == 0;
                if (flat) {
                    const auto v = static_cast<std::uint8_t>(std::clamp(std::lround(static_cast<float>(b[0] * q[0]) / 8.0f + 128.0f), 0l, 255l));
                    for (std::size_t y = 0; y < 8; ++y) std::fill_n(out + y * stride, 8, v);
                    continue;
                }
                std::array<float, 64> half{};
                for (std::size_t v = 0; v < 8; ++v)   // rows of frequencies → places across
                    for (std::size_t u = 0; u < 8; ++u) {
                        if (b[v * 8 + u] == 0) continue;
                        const float k = static_cast<float>(b[v * 8 + u]) * static_cast<float>(q[v * 8 + u]);
                        for (std::size_t x = 0; x < 8; ++x) half[v * 8 + x] += k * kCos[x][u];
                    }
                for (std::size_t y = 0; y < 8; ++y) {
                    std::array<float, 8> row{};
                    for (std::size_t v = 0; v < 8; ++v)
                        for (std::size_t x = 0; x < 8; ++x) row[x] += half[v * 8 + x] * kCos[y][v];
                    for (std::size_t x = 0; x < 8; ++x)
                        out[y * stride + x] = static_cast<std::uint8_t>(std::clamp(row[x] + 128.5f, 0.0f, 255.0f));
                }
            }
        c.coefficients = {};
    }

    [[nodiscard]] mayag::ImageData picture() {
        for (Component& c : parts_) pixels_of(c);
        mayag::ImageData img;
        img.width = width_;
        img.height = height_;
        const auto w = static_cast<std::size_t>(width_);
        img.rgba.resize(w * static_cast<std::size_t>(height_) * 4);
        std::array<std::vector<std::uint8_t>, 4> rows;
        for (auto& r : rows) r.resize(w);
        const auto byte = [](float v) { return static_cast<std::uint8_t>(std::clamp(v + 0.5f, 0.0f, 255.0f)); };
        const bool ycc = parts_.size() == 3 ? adobe_ != 0 : adobe_ == 2;
        for (int y = 0; y < height_; ++y) {
            for (std::size_t i = 0; i < parts_.size(); ++i) row_of(parts_[i], y, rows[i]);
            std::uint8_t* out = &img.rgba[static_cast<std::size_t>(y) * w * 4];
            for (std::size_t x = 0; x < w; ++x, out += 4) {
                out[3] = 255;
                if (parts_.size() == 1) {
                    out[0] = out[1] = out[2] = rows[0][x];
                    continue;
                }
                float r = rows[0][x], g = rows[1][x], b = rows[2][x];
                if (ycc) {
                    const float cb = g - 128.0f, cr = b - 128.0f, l = r;
                    r = l + 1.402f * cr;
                    g = l - 0.344136f * cb - 0.714136f * cr;
                    b = l + 1.772f * cb;
                }
                if (parts_.size() == 4) {   // CMYK, which Adobe writes the wrong way round
                    const float k = static_cast<float>(rows[3][x]) / 255.0f;
                    if (adobe_ >= 0) { r *= k; g *= k; b *= k; }
                    else { r = (255.0f - r) * (1.0f - k); g = (255.0f - g) * (1.0f - k); b = (255.0f - b) * (1.0f - k); }
                }
                out[0] = byte(r);
                out[1] = byte(g);
                out[2] = byte(b);
            }
        }
        return img;
    }
    /// Row `y` of the picture from `c`, which may have fewer pixels than it.
    void row_of(const Component& c, int y, std::vector<std::uint8_t>& out) const {
        const std::size_t stride = static_cast<std::size_t>(c.across) * 8;
        if (c.h == h_max_ && c.v == v_max_) {
            std::copy_n(&c.pixels[static_cast<std::size_t>(y) * stride], out.size(), out.begin());
            return;
        }
        const int cw = (width_ * c.h + h_max_ - 1) / h_max_, ch = (height_ * c.v + v_max_ - 1) / v_max_;
        const float ky = static_cast<float>(c.v) / static_cast<float>(v_max_), kx = static_cast<float>(c.h) / static_cast<float>(h_max_);
        const float fy = std::clamp((static_cast<float>(y) + 0.5f) * ky - 0.5f, 0.0f, static_cast<float>(ch - 1));
        const int y0 = static_cast<int>(fy), y1 = std::min(y0 + 1, ch - 1);
        const float ty = fy - static_cast<float>(y0);
        const std::uint8_t* a = &c.pixels[static_cast<std::size_t>(y0) * stride];
        const std::uint8_t* b = &c.pixels[static_cast<std::size_t>(y1) * stride];
        for (std::size_t x = 0; x < out.size(); ++x) {
            const float fx = std::clamp((static_cast<float>(x) + 0.5f) * kx - 0.5f, 0.0f, static_cast<float>(cw - 1));
            const int x0 = static_cast<int>(fx), x1 = std::min(x0 + 1, cw - 1);
            const float tx = fx - static_cast<float>(x0);
            const float top = static_cast<float>(a[x0]) * (1 - tx) + static_cast<float>(a[x1]) * tx;
            const float low = static_cast<float>(b[x0]) * (1 - tx) + static_cast<float>(b[x1]) * tx;
            out[x] = static_cast<std::uint8_t>(top * (1 - ty) + low * ty + 0.5f);
        }
    }
};

// ── GIF ─────────────────────────────────────────────────────────────────

[[nodiscard]] mayag::ImageData decode_gif(Bytes in) {
    const auto word = [&](std::size_t i) { return static_cast<int>(in[i]) | static_cast<int>(in[i + 1]) << 8; };
    if (in.size() < 13) return {};
    mayag::ImageData img;
    img.width = word(6);
    img.height = word(8);
    if (img.width == 0 || img.height == 0 || static_cast<long long>(img.width) * img.height > kMostPixels) return {};
    std::size_t p = 13;
    Bytes shared;
    if ((in[10] & 0x80) != 0) {
        const std::size_t n = 3u << ((in[10] & 7) + 1);
        if (p + n > in.size()) return {};
        shared = in.subspan(p, n);
        p += n;
    }
    int clear_index = -1;
    while (p < in.size()) {
        const int kind = in[p++];
        if (kind == 0x21) {   // an extension; one says which colour is see-through
            if (p + 6 < in.size() && in[p] == 0xF9 && in[p + 1] == 4) clear_index = (in[p + 2] & 1) != 0 ? in[p + 5] : -1;
            ++p;
            while (p < in.size() && in[p] != 0) p += in[p] + 1u;
            ++p;
            continue;
        }
        if (kind != 0x2C || p + 9 >= in.size()) return {};
        const int left = word(p), top = word(p + 2), w = word(p + 4), h = word(p + 6), flags = in[p + 8];
        p += 9;
        Bytes colours = shared;
        if ((flags & 0x80) != 0) {
            const std::size_t n = 3u << ((flags & 7) + 1);
            if (p + n >= in.size()) return {};
            colours = in.subspan(p, n);
            p += n;
        }
        const int start_bits = in[p++];
        if (start_bits < 2 || start_bits > 11 || w == 0 || h == 0) return {};
        img.rgba.assign(static_cast<std::size_t>(img.width) * static_cast<std::size_t>(img.height) * 4, 0);

        std::vector<std::uint8_t> data;
        while (p < in.size() && in[p] != 0) {
            const std::size_t n = std::min<std::size_t>(in[p], in.size() - p - 1);
            data.insert(data.end(), in.begin() + static_cast<std::ptrdiff_t>(p) + 1, in.begin() + static_cast<std::ptrdiff_t>(p + 1 + n));
            p += n + 1;
        }
        std::array<std::uint16_t, 4096> before{};
        std::array<std::uint8_t, 4096> last{}, stack{};
        const int clear = 1 << start_bits;
        for (int i = 0; i < clear; ++i) last[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
        int size = start_bits + 1, next = clear + 2, old = -1, x = 0, y = 0, pass = 0;
        std::uint8_t head = 0;
        std::uint32_t bits = 0;
        int held = 0;
        const bool laced = (flags & 0x40) != 0;
        const auto put = [&](std::uint8_t c) {
            const int px = left + x, py = top + y;
            if (px < img.width && py < img.height && y < h && c != clear_index && static_cast<std::size_t>(c) * 3 + 2 < colours.size()) {
                std::uint8_t* o = &img.rgba[(static_cast<std::size_t>(py) * static_cast<std::size_t>(img.width) + static_cast<std::size_t>(px)) * 4];
                std::copy_n(&colours[static_cast<std::size_t>(c) * 3], 3, o);
                o[3] = 255;
            }
            if (++x < w) return;
            x = 0;
            if (!laced) { ++y; return; }
            constexpr std::array<int, 4> kStep{8, 8, 4, 2}, kFrom{0, 4, 2, 1};
            y += kStep[static_cast<std::size_t>(pass)];
            while (y >= h && pass < 3) y = kFrom[static_cast<std::size_t>(++pass)];
        };
        for (const std::uint8_t byte : data) {
            bits |= static_cast<std::uint32_t>(byte) << held;
            held += 8;
            while (held >= size) {
                const int code = static_cast<int>(bits & ((1u << size) - 1));
                bits >>= size;
                held -= size;
                if (code == clear) { size = start_bits + 1; next = clear + 2; old = -1; continue; }
                if (code == clear + 1) return img;
                if (code > next || (old < 0 && code >= clear)) return img;   // broken: what there is
                std::size_t n = 0;
                int c = code;
                if (code == next) { stack[n++] = head; c = old; }
                while (c >= clear && n < stack.size() - 1) { stack[n++] = last[static_cast<std::size_t>(c)]; c = before[static_cast<std::size_t>(c)]; }
                head = last[static_cast<std::size_t>(c)];
                put(head);
                while (n > 0) put(stack[--n]);
                if (old >= 0 && next < 4096) {
                    before[static_cast<std::size_t>(next)] = static_cast<std::uint16_t>(old);
                    last[static_cast<std::size_t>(next)] = head;
                    if (++next == 1 << size && size < 12) ++size;
                }
                old = code;
            }
        }
        return img;
    }
    return {};
}

// ── WebP: by the system's libwebp, when there is one ────────────────────

[[nodiscard]] mayag::ImageData decode_webp([[maybe_unused]] Bytes in) {
    mayag::ImageData img;
#if defined(__linux__)
    using Decode = std::uint8_t* (*)(const std::uint8_t*, std::size_t, int*, int*);
    using Free = void (*)(void*);
    static void* const lib = ::dlopen("libwebp.so.7", RTLD_NOW | RTLD_LOCAL);
    static const auto decode = lib != nullptr ? reinterpret_cast<Decode>(::dlsym(lib, "WebPDecodeRGBA")) : nullptr;
    static const auto release = lib != nullptr ? reinterpret_cast<Free>(::dlsym(lib, "WebPFree")) : nullptr;
    if (decode == nullptr || release == nullptr) return img;
    int w = 0, h = 0;
    std::uint8_t* const px = decode(in.data(), in.size(), &w, &h);
    if (px == nullptr) return img;
    if (static_cast<long long>(w) * h <= kMostPixels) {
        img.width = w;
        img.height = h;
        img.rgba.assign(px, px + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    }
    release(px);
#endif
    return img;
}

} // namespace

mayag::ImageData decode_photo(std::span<const std::uint8_t> b) {
    if (b.size() > 3 && b[0] == 0xFF && b[1] == 0xD8) return Jpeg(b).decode();
    if (b.size() > 6 && b[0] == 'G' && b[1] == 'I' && b[2] == 'F') return decode_gif(b);
    if (b.size() > 12 && b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[8] == 'W' && b[9] == 'E' && b[10] == 'B') return decode_webp(b);
    return {};
}

std::optional<std::pair<int, int>> photo_size(std::span<const std::uint8_t> b) noexcept {
    const auto le = [&](std::size_t o) { return b[o] | b[o + 1] << 8; };
    const auto be = [&](std::size_t o) { return b[o] << 8 | b[o + 1]; };
    const auto is = [&](std::size_t o, std::string_view s) {
        for (std::size_t i = 0; i < s.size(); ++i) if (o + i >= b.size() || b[o + i] != static_cast<std::uint8_t>(s[i])) return false;
        return true;
    };
    const auto sized = [](int w, int h) -> std::optional<std::pair<int, int>> {
        if (w <= 0 || h <= 0) return std::nullopt;
        return std::pair{w, h};
    };
    if (is(0, "GIF8") && b.size() >= 10) return sized(le(6), le(8));
    if (is(0, "RIFF") && is(8, "WEBP") && b.size() >= 30) {
        if (is(12, "VP8X")) return sized(1 + (le(24) | b[26] << 16), 1 + (le(27) | b[29] << 16));
        if (is(12, "VP8L")) return sized(1 + (le(21) & 0x3FFF), 1 + ((b[22] >> 6 | b[23] << 2 | (b[24] & 0xF) << 10)));
        if (is(12, "VP8 ")) return sized(le(26) & 0x3FFF, le(28) & 0x3FFF);
        return std::nullopt;
    }
    if (b.size() < 4 || b[0] != 0xFF || b[1] != 0xD8) return std::nullopt;
    for (std::size_t i = 2; i + 9 < b.size();) {   // a JPEG: segment after segment, to the frame's
        if (b[i] != 0xFF) { ++i; continue; }
        const int k = b[i + 1];
        if (k == 0xFF) { ++i; continue; }
        if (k == 0x01 || (k >= 0xD0 && k <= 0xD8)) { i += 2; continue; }
        if (k >= 0xC0 && k <= 0xCF && k != 0xC4 && k != 0xC8 && k != 0xCC) return sized(be(i + 7), be(i + 5));
        if (k == 0xDA) break;
        i += 2 + static_cast<std::size_t>(be(i + 2));
    }
    return std::nullopt;
}

} // namespace eemacs::app
