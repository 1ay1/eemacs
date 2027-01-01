// eemacs::pictures — GIF: every picture in it, laid over the ones before.

#include "parts.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace eemacs::pictures {

namespace {

/// One picture of a GIF, and what is to be done with it.
struct Part {
    int left = 0, top = 0, w = 0, h = 0;
    bool laced = false;
    int clear_index = -1, ms = 100, after = 0;   // after: 2 its place is cleared, 3 what was there comes back
    Bytes colours{};
    std::size_t data = 0;   // where its codes begin
};

/// Walks a GIF from one picture to the next.
class Reader {
  public:
    explicit Reader(Bytes b) : in_(b) {
        if (b.size() < 13 || !text(b).starts_with("GIF8")) return;
        w = static_cast<int>(le16(b, 6));
        h = static_cast<int>(le16(b, 8));
        p_ = 13;
        if ((b[10] & 0x80) != 0) shared_ = table(b[10]);
        first_ = p_;
    }
    int w = 0, h = 0;
    int again = 0;   // times more, once it was shown; -1: for ever

    void rewind() { p_ = first_; }
    [[nodiscard]] std::optional<Part> next() {
        Part part;
        while (p_ < in_.size()) {
            const std::uint32_t kind = in_[p_++];
            if (kind == 0x21) {
                const std::uint32_t what = at8(in_, p_);
                if (what == 0xF9 && at8(in_, p_ + 1) == 4) {
                    const std::uint32_t flags = at8(in_, p_ + 2);
                    part.clear_index = (flags & 1) != 0 ? static_cast<int>(at8(in_, p_ + 5)) : -1;
                    part.after = static_cast<int>(flags >> 2 & 7);
                    const int hundredths = static_cast<int>(le16(in_, p_ + 3));
                    part.ms = hundredths <= 1 ? 100 : hundredths * 10;   // (as browsers: "as fast as you can" is a tenth)
                } else if (what == 0xFF && p_ + 17 < in_.size() && in_[p_ + 1] == 11 && text(in_.subspan(p_ + 2, 11)) == "NETSCAPE2.0" && in_[p_ + 14] == 1) {
                    const auto n = static_cast<int>(le16(in_, p_ + 15));
                    again = n == 0 ? -1 : n;
                }
                ++p_;
                skip();
                continue;
            }
            if (kind != 0x2C || p_ + 10 > in_.size()) return std::nullopt;
            part.left = static_cast<int>(le16(in_, p_));
            part.top = static_cast<int>(le16(in_, p_ + 2));
            part.w = static_cast<int>(le16(in_, p_ + 4));
            part.h = static_cast<int>(le16(in_, p_ + 6));
            const std::uint8_t flags = in_[p_ + 8];
            part.laced = (flags & 0x40) != 0;
            p_ += 9;
            part.colours = (flags & 0x80) != 0 ? table(flags) : shared_;
            part.data = p_++;
            skip();
            return part;
        }
        return std::nullopt;
    }

  private:
    Bytes in_, shared_{};
    std::size_t p_ = 0, first_ = 0;

    [[nodiscard]] Bytes table(std::uint8_t flags) {
        const std::size_t n = std::min<std::size_t>(3u << ((flags & 7) + 1), in_.size() - p_);
        const Bytes t = in_.subspan(p_, n);
        p_ += n;
        return t;
    }
    void skip() {   // the blocks of data here
        while (p_ < in_.size() && in_[p_] != 0) p_ += in_[p_] + 1u;
        ++p_;
    }
};

/// Draws `part` over `img`. Its work is the picture's size at the most: codes
/// that fall outside are not followed.
void draw(Bytes in, const Part& part, Picture& img) {
    const int start_bits = static_cast<int>(at8(in, part.data));
    if (start_bits < 1 || start_bits > 11 || part.left >= img.w || part.top >= img.h || !fits(part.w, part.h)) return;
    std::array<std::array<std::uint8_t, 4>, 256> colours{};
    for (std::size_t i = 0; i < std::min<std::size_t>(256, part.colours.size() / 3); ++i)
        if (static_cast<int>(i) != part.clear_index) colours[i] = {part.colours[i * 3], part.colours[i * 3 + 1], part.colours[i * 3 + 2], 255};

    int y = 0, pass = 0;
    std::vector<std::uint8_t> row(static_cast<std::size_t>(part.w));
    std::size_t x = 0;
    const auto visible = static_cast<std::size_t>(std::min(part.w, img.w - part.left));
    /// The row is full: onto the picture. False after the last that is seen.
    const auto line = [&] {
        if (const int to = part.top + y; y < part.h && to < img.h) {
            std::uint8_t* o = &img.rgba[(static_cast<std::size_t>(to) * static_cast<std::size_t>(img.w) + static_cast<std::size_t>(part.left)) * 4];
            for (std::size_t i = 0; i < visible; ++i, o += 4)
                if (const auto& c = colours[row[i]]; c[3] != 0) std::copy_n(c.data(), 4, o);
        }
        x = 0;
        if (!part.laced) return ++y < part.h && part.top + y < img.h;
        constexpr std::array<int, 4> kStep{8, 8, 4, 2}, kFrom{0, 4, 2, 1};
        y += kStep[static_cast<std::size_t>(pass)];
        while (y >= part.h && pass < 3) y = kFrom[static_cast<std::size_t>(++pass)];
        return y < part.h;
    };

    std::array<std::uint16_t, 4097> before{}, length{};
    std::array<std::uint8_t, 4097> last{}, head{};
    const int clear = 1 << start_bits;
    for (std::size_t i = 0; i < static_cast<std::size_t>(clear); ++i) {
        last[i] = head[i] = static_cast<std::uint8_t>(i);
        length[i] = 1;
    }
    std::array<std::uint8_t, 4097> run{};
    int size = start_bits + 1, next = clear + 2, old = -1;
    std::uint32_t bits = 0;
    int held = 0;
    for (std::size_t p = part.data + 1; p < in.size() && in[p] != 0; p += in[p] + 1u) {
        for (const std::uint8_t b : in.subspan(p + 1, std::min<std::size_t>(in[p], in.size() - p - 1))) {
            bits |= static_cast<std::uint32_t>(b) << held;
            held += 8;
            while (held >= size) {
                const int code = static_cast<int>(bits & ((1u << size) - 1));
                bits >>= size;
                held -= size;
                if (code == clear) { size = start_bits + 1; next = clear + 2; old = -1; continue; }
                if (code == clear + 1 || code > next || (old < 0 && code >= clear)) return;   // the end, or broken: what there is
                if (old >= 0 && next < 4096) {
                    const auto n = static_cast<std::size_t>(next), o = static_cast<std::size_t>(old);
                    before[n] = static_cast<std::uint16_t>(old);
                    length[n] = static_cast<std::uint16_t>(length[o] + 1);
                    head[n] = head[o];
                    last[n] = head[static_cast<std::size_t>(code == next ? old : code)];
                    if (++next == 1 << size && size < 12) ++size;
                }
                const std::size_t n = length[static_cast<std::size_t>(code)];
                for (std::size_t i = n, c = static_cast<std::size_t>(code); i > 0; c = before[c]) run[--i] = last[c];
                for (std::size_t i = 0; i < n;) {
                    const std::size_t some = std::min(n - i, row.size() - x);
                    std::copy_n(&run[i], some, &row[x]);
                    i += some;
                    x += some;
                    if (x == row.size() && !line()) return;
                }
                old = code;
            }
        }
    }
}

void clear_place(Picture& img, const Part& part) {
    const int right = std::min(img.w, part.left + part.w);
    for (int y = part.top; y < std::min(img.h, part.top + part.h) && part.left < right; ++y) {
        const auto from = img.rgba.begin() + (static_cast<std::ptrdiff_t>(y) * img.w + part.left) * 4;
        std::fill(from, from + static_cast<std::ptrdiff_t>(right - part.left) * 4, std::uint8_t{0});
    }
}

class GifFilm final : public Film {
  public:
    explicit GifFilm(Data b) : data_(std::move(b)), in_(*data_), now_(blank(in_.w, in_.h)) {}
    [[nodiscard]] int w() const noexcept override { return in_.w; }
    [[nodiscard]] int h() const noexcept override { return in_.h; }
    [[nodiscard]] std::optional<Frame> next() override {
        auto part = in_.next();
        if (!part) {
            if (in_.again >= 0 && ++played_ > in_.again) return std::nullopt;
            in_.rewind();
            now_ = blank(in_.w, in_.h);
            back_ = {};
            last_.reset();
            part = in_.next();
            if (!part) return std::nullopt;
        }
        if (last_) {
            if (last_->after == 2) clear_place(now_, *last_);
            else if (last_->after == 3 && back_.ok()) now_ = std::move(back_);
        }
        back_ = part->after == 3 ? now_ : Picture{};
        draw(*data_, *part, now_);
        last_ = part;
        return Frame{std::make_shared<const Picture>(now_), std::max(part->ms, 20)};
    }

  private:
    Data data_;
    Reader in_;
    Picture now_, back_{};
    std::optional<Part> last_;
    long long played_ = 0;
};

} // namespace

Size gif_size(Bytes b) {
    const Reader r(b);
    return sized(r.w, r.h);
}

Picture gif(Bytes b) {
    Reader r(b);
    const auto part = r.next();
    Picture p = part ? blank(r.w, r.h) : Picture{};
    if (p.ok()) draw(b, *part, p);
    return p;
}

std::unique_ptr<Film> gif_film(Data b) {
    Reader r(*b);
    if (!may_move(r.w, r.h) || !r.next() || !r.next()) return nullptr;
    return std::make_unique<GifFilm>(std::move(b));
}

} // namespace eemacs::pictures
