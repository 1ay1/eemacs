// eemacs::pictures — PNG at every depth, interlaced or not, and APNG.

#include "parts.hpp"

#include <eemacs/pictures/inflate.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace eemacs::pictures {

namespace {

struct Head {
    int w = 0, h = 0, depth = 0, kind = 0;
    bool laced = false;
    Bytes palette{}, clear{};

    [[nodiscard]] int channels() const { return kind == 2 ? 3 : kind == 4 ? 2 : kind == 6 ? 4 : 1; }
    [[nodiscard]] bool known() const {
        const bool whole = depth == 8 || depth == 16, part = depth == 1 || depth == 2 || depth == 4;
        return fits(w, h) && (kind == 0 ? whole || part : kind == 3 ? part || depth == 8 : (kind == 2 || kind == 4 || kind == 6) && whole);
    }
};

/// Calls `f(name, body)` for each chunk until it says no. One cut short comes too.
template <class F> void chunks(Bytes b, F&& f) {
    for (std::size_t p = 8; p + 8 <= b.size();) {
        const std::size_t len = be32(b, p);
        if (!f(text(b.subspan(p + 4, 4)), b.subspan(p + 8, std::min(len, b.size() - p - 8)))) return;
        if (len > b.size() - p - 8) return;
        p += len + 12;
    }
}

[[nodiscard]] Head head_of(Bytes b) {
    Head d;
    if (b.size() < 33 || b[0] != 0x89 || text(b.subspan(1, 3)) != "PNG" || text(b.subspan(12, 4)) != "IHDR") return d;
    if (!fits(be32(b, 16), be32(b, 20))) return d;
    d.w = static_cast<int>(be32(b, 16));
    d.h = static_cast<int>(be32(b, 20));
    d.depth = b[24];
    d.kind = b[25];
    d.laced = b[28] == 1;
    return d;
}

template <std::size_t N> void unfilter_row(int filter, std::uint8_t* row, const std::uint8_t* above, std::size_t n) {
    if (filter == 1)
        for (std::size_t x = N; x < n; ++x) row[x] = static_cast<std::uint8_t>(row[x] + row[x - N]);
    else if (filter == 2)
        for (std::size_t x = 0; x < n; ++x) row[x] = static_cast<std::uint8_t>(row[x] + above[x]);
    else if (filter == 3) {
        for (std::size_t x = 0; x < std::min(N, n); ++x) row[x] = static_cast<std::uint8_t>(row[x] + above[x] / 2);
        for (std::size_t x = N; x < n; ++x) row[x] = static_cast<std::uint8_t>(row[x] + (row[x - N] + above[x]) / 2);
    } else if (filter == 4) {
        for (std::size_t x = 0; x < std::min(N, n); ++x) row[x] = static_cast<std::uint8_t>(row[x] + above[x]);
        for (std::size_t x = N; x < n; ++x) {
            const int a = row[x - N], b = above[x], c = above[x - N];
            const int pa = std::abs(b - c), pb = std::abs(a - c), pc = std::abs(a + b - 2 * c);
            const int ab = pb < pa ? b : a, near = std::min(pa, pb);
            row[x] = static_cast<std::uint8_t>(row[x] + (pc < near ? c : ab));
        }
    }
}

/// One unfiltered row as pixels, `step` apart.
void put_row(const Head& d, const std::uint8_t* row, std::uint8_t* out, int n, std::size_t step) {
    const auto count = static_cast<std::size_t>(n);
    if (d.depth == 8 && step == 4 && d.kind == 6) { std::memcpy(out, row, count * 4); return; }
    if (d.depth == 8 && step == 4 && d.kind == 2 && d.clear.size() < 6) {
        for (std::size_t x = 0; x < count; ++x) {
            out[x * 4] = row[x * 3];
            out[x * 4 + 1] = row[x * 3 + 1];
            out[x * 4 + 2] = row[x * 3 + 2];
            out[x * 4 + 3] = 255;
        }
        return;
    }
    const auto channels = static_cast<std::size_t>(d.channels()), depth = static_cast<std::size_t>(d.depth);
    const std::uint32_t most = (1u << d.depth) - 1;
    const auto sample = [&](std::size_t x, std::size_t c) -> std::uint32_t {
        const std::size_t i = x * channels + c;
        if (depth == 8) return row[i];
        if (depth == 16) return static_cast<std::uint32_t>(row[i * 2]) << 8 | row[i * 2 + 1];
        return static_cast<std::uint32_t>(row[i * depth / 8] >> (8 - depth - i * depth % 8)) & most;
    };
    const auto to8 = [&](std::uint32_t v) { return static_cast<std::uint8_t>((v * 255 + most / 2) / most); };
    for (std::size_t x = 0; x < count; ++x, out += step) {
        if (d.kind == 3) {
            const std::size_t i = sample(x, 0);
            for (std::size_t c = 0; c < 3; ++c) out[c] = static_cast<std::uint8_t>(at8(d.palette, i * 3 + c));
            out[3] = i < d.clear.size() ? d.clear[i] : 255;
            continue;
        }
        const bool grey = channels < 3;
        bool clear = d.clear.size() >= (grey ? 2u : 6u) && channels % 2 == 1;
        for (std::size_t c = 0; c < 3; ++c) {
            const std::uint32_t v = sample(x, grey ? 0 : c);
            clear = clear && v == be16(d.clear, grey ? 0 : c * 2);
            out[c] = to8(v);
        }
        out[3] = channels % 2 == 0 ? to8(sample(x, channels - 1)) : clear ? 0 : 255;
    }
}

/// The rows of `w` by `h` pixels: how many bytes they are, all passes together.
struct Pass { int x0, y0, dx, dy; };
constexpr std::array<Pass, 7> kLaced{{{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}}};
constexpr std::array<Pass, 1> kPlain{{{0, 0, 1, 1}}};
[[nodiscard]] std::span<const Pass> passes(const Head& d) { return d.laced ? std::span<const Pass>(kLaced) : std::span<const Pass>(kPlain); }
[[nodiscard]] std::size_t stride_of(const Head& d, int across) { return (static_cast<std::size_t>(across) * static_cast<std::size_t>(d.channels() * d.depth) + 7) / 8; }
[[nodiscard]] std::size_t raw_size(const Head& d, int w, int h) {
    std::size_t n = 0;
    for (const Pass& p : passes(d))
        if (p.x0 < w && p.y0 < h) n += (stride_of(d, (w - p.x0 + p.dx - 1) / p.dx) + 1) * static_cast<std::size_t>((h - p.y0 + p.dy - 1) / p.dy);
    return n;
}

/// The pixels packed in `z`; the rows it lacks stay see-through.
[[nodiscard]] Picture unpack(const Head& d, int w, int h, Bytes z) {
    // (nothing unpacks to more than 1032 times itself: no room for what can't come)
    std::vector<std::uint8_t> raw(std::min(raw_size(d, w, h), z.size() * 1032));
    const std::size_t got = inflate(z, raw);
    if (got == 0) return {};
    Picture img = blank(w, h);
    if (!img.ok()) return img;
    const auto bpp = static_cast<std::size_t>(std::max(1, d.channels() * d.depth / 8));
    std::size_t at = 0;
    for (const Pass& p : passes(d)) {
        if (p.x0 >= w || p.y0 >= h) continue;
        const int across = (w - p.x0 + p.dx - 1) / p.dx;
        const std::size_t stride = stride_of(d, across);
        const std::vector<std::uint8_t> none(stride);
        const std::uint8_t* above = none.data();
        for (int y = p.y0; y < h; y += p.dy) {
            if (at + stride + 1 > got) return img;
            std::uint8_t* const row = &raw[at + 1];
            const int f = raw[at];
            switch (bpp) {
                case 1: unfilter_row<1>(f, row, above, stride); break;
                case 2: unfilter_row<2>(f, row, above, stride); break;
                case 3: unfilter_row<3>(f, row, above, stride); break;
                case 4: unfilter_row<4>(f, row, above, stride); break;
                case 6: unfilter_row<6>(f, row, above, stride); break;
                default: unfilter_row<8>(f, row, above, stride); break;
            }
            above = row;
            put_row(d, row, &img.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(p.x0)) * 4], across, static_cast<std::size_t>(p.dx) * 4);
            at += stride + 1;
        }
    }
    return img;
}

struct Whole { Head head; std::vector<std::uint8_t> data; };
[[nodiscard]] Whole whole(Bytes b) {
    Whole f{.head = head_of(b), .data = {}};
    chunks(b, [&](std::string_view name, Bytes body) {
        if (name == "PLTE") f.head.palette = body;
        else if (name == "tRNS") f.head.clear = body;
        else if (name == "IDAT") f.data.insert(f.data.end(), body.begin(), body.end());
        return name != "IEND";
    });
    return f;
}

/// One picture of an APNG.
struct Shot {
    int w = 0, h = 0, x = 0, y = 0, ms = 100, after = 0;   // after: 1 its place is cleared, 2 what was there comes back
    bool over = false;   // laid over what is there, not in its place
    std::vector<Bytes> data{};
};

class PngFilm final : public Film {
  public:
    PngFilm(Data b, const Head& d, std::vector<Shot> shots, std::uint32_t times)
        : data_(std::move(b)), head_(d), shots_(std::move(shots)), times_(times), now_(blank(d.w, d.h)) {}
    [[nodiscard]] int w() const noexcept override { return head_.w; }
    [[nodiscard]] int h() const noexcept override { return head_.h; }
    [[nodiscard]] std::optional<Frame> next() override {
        if (at_ == shots_.size()) {
            if (times_ != 0 && ++played_ >= times_) { --played_; return std::nullopt; }
            at_ = 0;
            now_ = blank(head_.w, head_.h);
            back_ = {};
        } else if (at_ > 0) {
            const Shot& before = shots_[at_ - 1];
            if (before.after == 1) each_row(before, [&](std::uint8_t* to, std::size_t) { std::fill_n(to, static_cast<std::size_t>(before.w) * 4, std::uint8_t{0}); });
            else if (before.after == 2 && back_.ok()) now_ = std::move(back_);
        }
        const Shot& s = shots_[at_++];
        back_ = s.after == 2 ? now_ : Picture{};
        std::vector<std::uint8_t> z;
        for (const Bytes part : s.data) z.insert(z.end(), part.begin(), part.end());
        if (const Picture p = unpack(head_, s.w, s.h, z); p.ok())
            each_row(s, [&](std::uint8_t* to, std::size_t y) { lay(&p.rgba[y * static_cast<std::size_t>(p.w) * 4], to, s); });
        return Frame{std::make_shared<const Picture>(now_), s.ms};
    }

  private:
    Data data_;   // (the shots point into it)
    Head head_;
    std::vector<Shot> shots_;
    std::uint32_t times_, played_ = 0;   // 0: for ever
    std::size_t at_ = 0;
    Picture now_, back_{};

    template <class F> void each_row(const Shot& s, F&& f) {
        for (int y = 0; y < s.h; ++y) f(&now_.rgba[(static_cast<std::size_t>(s.y + y) * static_cast<std::size_t>(now_.w) + static_cast<std::size_t>(s.x)) * 4], static_cast<std::size_t>(y));
    }
    static void lay(const std::uint8_t* from, std::uint8_t* to, const Shot& s) {
        const auto n = static_cast<std::size_t>(s.w);
        if (!s.over) { std::memcpy(to, from, n * 4); return; }
        for (std::size_t x = 0; x < n; ++x, from += 4, to += 4) {
            const int a = from[3];
            if (a == 255 || to[3] == 0) { std::memcpy(to, from, 4); continue; }
            if (a == 0) continue;
            const int under = to[3] * (255 - a) / 255, all = a + under;
            for (std::size_t c = 0; c < 3; ++c) to[c] = static_cast<std::uint8_t>((from[c] * a + to[c] * under + all / 2) / all);
            to[3] = static_cast<std::uint8_t>(all);
        }
    }
};

} // namespace

Size png_size(Bytes b) {
    const Head d = head_of(b);
    return d.known() ? sized(d.w, d.h) : std::nullopt;
}

Picture png(Bytes b) {
    const Whole f = whole(b);
    return f.head.known() ? unpack(f.head, f.head.w, f.head.h, f.data) : Picture{};
}

bool png_bomb(Bytes b) {
    const Whole f = whole(b);
    if (!f.head.known()) return f.data.size() * 1032 > 100'000'000;
    const std::size_t room = raw_size(f.head, f.head.w, f.head.h) + 1;
    std::vector<std::uint8_t> raw(std::min(room, f.data.size() * 1032));
    return inflate(f.data, raw) == room;
}

std::unique_ptr<Film> png_film(Data b) {
    Head d = head_of(*b);
    if (!d.known() || !may_move(d.w, d.h)) return nullptr;
    std::vector<Shot> shots;
    bool moves = false, right = true;
    std::uint32_t times = 0;
    chunks(*b, [&](std::string_view name, Bytes body) {
        if (name == "acTL") { moves = true; times = be32(body, 4); }
        else if (name == "IDAT" && !moves) return false;   // (it says so before its picture)
        else if (name == "PLTE") d.palette = body;
        else if (name == "tRNS") d.clear = body;
        else if (name == "fcTL") {
            const std::uint32_t w = be32(body, 4), h = be32(body, 8), x = be32(body, 12), y = be32(body, 16);
            const auto across = static_cast<std::uint32_t>(d.w), down = static_cast<std::uint32_t>(d.h);
            right = w > 0 && h > 0 && w <= across && h <= down && x <= across - w && y <= down - h;
            if (!right) return false;
            Shot s{.w = static_cast<int>(w), .h = static_cast<int>(h), .x = static_cast<int>(x), .y = static_cast<int>(y)};
            const auto n = static_cast<int>(be16(body, 20)), of = static_cast<int>(be16(body, 22));
            const int ms = n * 1000 / (of == 0 ? 100 : of);
            s.ms = ms <= 10 ? 100 : std::max(ms, 20);
            s.after = static_cast<int>(at8(body, 24));
            s.over = at8(body, 25) == 1;
            shots.push_back(std::move(s));
        } else if (name == "IDAT" && !shots.empty()) shots.back().data.push_back(body);
        else if (name == "fdAT" && !shots.empty() && body.size() > 4) shots.back().data.push_back(body.subspan(4));
        return name != "IEND";
    });
    std::erase_if(shots, [](const Shot& s) { return s.data.empty(); });
    if (!moves || shots.size() < 2) return nullptr;
    return std::make_unique<PngFilm>(std::move(b), d, std::move(shots), times);
}

} // namespace eemacs::pictures
