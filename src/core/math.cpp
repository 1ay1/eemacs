#include <eemacs/core/figure.hpp>

#include "math_detail.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

namespace eemacs::core {

namespace {

constexpr float kLargest = 16'000;   // pixels: what is further out is not shown

/// `v` to a thousandth, and no digit more than it needs, whatever the locale.
void number(std::string& out, float v) {
    auto n = std::llround(static_cast<double>(v) * 1000);
    if (n < 0) out += '-', n = -n;
    out += std::to_string(n / 1000);
    if (n %= 1000; n) {
        std::string f = std::to_string(1000 + n).substr(1);
        while (f.back() == '0') f.pop_back();
        out += '.', out += f;
    }
}
[[nodiscard]] std::string hex(int rgb) {
    std::string s = "#000000";
    for (int i = 6; i > 0; --i, rgb >>= 4) s[static_cast<std::size_t>(i)] = "0123456789abcdef"[rgb & 15];
    return s;
}

/// An outline (its M absolute, all else relative) somewhere else; a bar, all h and v, stretched too.
void moved(std::string& out, const char* path, float dx, float dy, float wide, float tall) {
    for (const char* p = path; *p;) {
        char* end = nullptr;
        if (*p == 'M') {
            const long x = std::strtol(p + 1, &end, 10), y = std::strtol(end, &end, 10);
            out += 'M', number(out, static_cast<float>(x) * wide + dx), out += ' ', number(out, static_cast<float>(y) * tall + dy);
        } else if ((*p == 'h' && wide != 1) || (*p == 'v' && tall != 1)) {
            const long by = std::strtol(p + 1, &end, 10);
            out += *p, number(out, static_cast<float>(by) * (*p == 'h' ? wide : tall));
        } else { out += *p++; continue; }
        p = end;
    }
}

struct Extent { float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; };
void reach(Extent& e, const math::Ink& i) {
    const auto to = [&](float ax, float ay, float bx, float by) {
        e.x0 = std::min(e.x0, ax), e.y0 = std::min(e.y0, ay), e.x1 = std::max(e.x1, bx), e.y1 = std::max(e.y1, by);
    };
    if (i.what == math::Ink::letter) {
        const auto& g = math::glyph(i.glyph);
        const float more = i.bold ? 20 * i.scale : 0;
        to(i.x + g.left * i.scale * i.wide - more, i.y + g.bottom * i.scale * i.tall - more, i.x + g.right * i.scale * i.wide + more, i.y + g.top * i.scale * i.tall + more);
    } else if (i.what == math::Ink::rect) to(i.x, i.y, i.x + i.a, i.y + i.b);
    else to(std::min(i.x, i.x + i.a) - i.scale, std::min(i.y, i.y + i.b) - i.scale, std::max(i.x, i.x + i.a) + i.scale, std::max(i.y, i.y + i.b) + i.scale);
}

} // namespace

Figure math_figure(std::string_view tex, bool display, float px, std::string_view ink) {
    Figure f;
    px = std::isfinite(px) ? std::clamp(px, 1.0f, 1000.0f) : 16;
    const math::Parsed parsed = math::parse(tex, px);
    f.error = parsed.error;
    const math::Laid laid = math::lay_out(parsed, display, px);
    const math::Box& box = laid.box;
    const auto also = [&](std::string_view what) { if (!f.error.empty()) f.error += "; "; f.error += what; };
    if (laid.cut) also("the formula is too long");
    if (box.ink.empty()) return f;

    Extent e{.x0 = 0, .y0 = -box.d, .x1 = box.w, .y1 = box.h};
    for (const math::Ink& i : box.ink) reach(e, i);
    const float k = px / 1000, pad = 40 * k;
    float left = -e.x0 * k + pad;
    // the baseline is on a whole pixel, so the text beside it can be too
    f.baseline = std::ceil(std::max(e.y1 * k, 0.0f) + 0.01f);
    f.w = left + e.x1 * k + pad;
    f.h = f.baseline + std::ceil(std::max(-e.y0 * k, 0.0f) + 0.01f);
    if (f.w > kLargest || f.h > kLargest || f.baseline > kLargest) {
        also("the formula is too large");
        f.w = std::min(f.w, kLargest), f.h = std::min(f.h, kLargest), f.baseline = std::min(f.baseline, kLargest), left = std::min(left, kLargest);
    }

    const bool plain = !ink.empty() && ink.size() < 40 && std::ranges::all_of(ink, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || std::string_view("#(),.% -").contains(c);
    });
    const std::string_view text = plain ? ink : "#000000";
    std::string& s = f.svg;
    s.reserve(400 + box.ink.size() * 160);
    s = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"";
    number(s, f.w), s += "\" height=\"", number(s, f.h), s += "\" viewBox=\"0 0 ", number(s, f.w), s += ' ', number(s, f.h);
    s += "\"><g fill=\"", s += text, s += "\">";

    std::map<int, int> used;   // an outline drawn before is only pointed at
    for (std::size_t at = 0; at < box.ink.size(); ++at) {
        const math::Ink& i = box.ink[at];
        const float x = left + i.x * k, y = f.baseline - i.y * k;
        const std::string colour = i.colour >= 0 ? hex(i.colour) : std::string{};
        const auto fill = [&] { if (!colour.empty()) s += " fill=\"", s += colour, s += '"'; };
        if (i.what == math::Ink::letter) {
            const bool pieces = (at + 1 < box.ink.size() && box.ink[at + 1].joined) || i.wide != 1 || i.tall != 1;
            const bool again = !pieces && used[i.glyph]++ > 0;
            s += "<g transform=\"translate(", number(s, x), s += ' ', number(s, y), s += ") scale(";
            const auto scale = std::to_string(std::llround(static_cast<double>(i.scale * k) * 1e6) + 1'000'000'000).substr(1);
            const std::string by = scale.substr(0, 3).substr(scale[0] != '0' ? 0 : scale[1] != '0' ? 1 : 2) + "." + scale.substr(3);
            s += by, s += " -", s += by, s += ")\"", fill();
            if (i.bold) s += " stroke=\"", s += colour.empty() ? text : colour, s += "\" stroke-width=\"36\"";
            const std::string id = "eg" + std::to_string(i.glyph);
            if (pieces) {
                s += "><path d=\"", moved(s, math::glyph(i.glyph).path, 0, 0, i.wide, i.tall);
                for (; at + 1 < box.ink.size() && box.ink[at + 1].joined; ++at) {
                    const math::Ink& p = box.ink[at + 1];
                    moved(s, math::glyph(p.glyph).path, (p.x - i.x) / i.scale, (p.y - i.y) / i.scale, p.wide, p.tall);
                }
                s += "\"/></g>";
            } else if (again) s += "><use href=\"#", s += id, s += "\"/></g>";
            else s += "><path id=\"", s += id, s += "\" d=\"", s += math::glyph(i.glyph).path, s += "\"/></g>";
        } else if (i.what == math::Ink::rect) {
            s += "<rect x=\"", number(s, x), s += "\" y=\"", number(s, y - i.b * k), s += "\" width=\"", number(s, i.a * k), s += "\" height=\"", number(s, i.b * k), s += '"', fill(), s += "/>";
        } else {   // a line of some thickness, as the shape it covers
            const float len = std::max(std::hypot(i.a, i.b), 1.0f), nx = -i.b / len * i.scale * k / 2, ny = -i.a / len * i.scale * k / 2, dx = i.a * k, dy = -i.b * k;
            s += "<path d=\"M", number(s, x + nx), s += ' ', number(s, y + ny), s += 'l', number(s, dx), s += ' ', number(s, dy), s += 'l', number(s, -2 * nx), s += ' ';
            number(s, -2 * ny), s += 'l', number(s, -dx), s += ' ', number(s, -dy), s += "z\"", fill(), s += "/>";
        }
    }
    s += "</g></svg>";
    return f;
}

} // namespace eemacs::core
