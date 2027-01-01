// eemacs::gui — a web page (web_view.hpp).

#include <eemacs/gui/widgets/frame/window_tree/window/web_view/web_view.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <mayag/mayag.hpp>
#include <mayag/render/painter.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace {

using mayag::Rect;
using mayag::Vec2;
using K = WebOp::Kind;
using Ink = mayag::Color<mayag::Srgb>;

[[nodiscard]] float num(const WebOp& o, std::size_t i) { return static_cast<float>(o.n[i]); }
[[nodiscard]] Ink plain(std::uint32_t argb) {
    const auto ch = [&](int shift) { return static_cast<float>(argb >> shift & 255u) / 255.0f; };
    return Ink{ch(16), ch(8), ch(0), ch(24)};
}
[[nodiscard]] float grey(const Ink& c) { return 0.2126f * c.c0 + 0.7152f * c.c1 + 0.0722f * c.c2; }
[[nodiscard]] float linear(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }

/// Where the operations at work are: how the page's own coordinates become
/// the pane's, what cuts them, how see-through they are.
struct Place {
    Vec2  off{};
    Rect  clip{};
    float alpha = 1;
    float top = 0;            // of what is in sight, on the page: what sticks, sticks to it
    bool  cuts = false;       // the draw list holds a clip for it
    const WebOp* box = nullptr;   // the scrolled box it began
};

[[nodiscard]] Vec2 scrolled(const WebScrolls& s, int id) {
    const auto it = s.find(id);
    return it == s.end() ? Vec2{} : it->second;
}

/// The place `o` begins, inside `p`.
[[nodiscard]] Place enter(const Place& p, const WebOp& o, const WebScrolls& scrolls) {
    Place q = p;
    q.cuts = false;
    q.box = nullptr;
    switch (o.kind) {
        case K::clip:
            q.clip = p.clip.intersect(Rect{Vec2{num(o, 1) + p.off.x, num(o, 2) + p.off.y}, Vec2{num(o, 3), num(o, 4)}});
            q.cuts = true;
            break;
        case K::scroll: {
            const Vec2 at = scrolled(scrolls, static_cast<int>(o.n[1]));
            q.clip = p.clip.intersect(Rect{Vec2{num(o, 2) + p.off.x, num(o, 3) + p.off.y}, Vec2{num(o, 4), num(o, 5)}});
            q.off = {p.off.x - at.x, p.off.y - at.y};
            q.top = num(o, 3) + at.y;
            q.cuts = true;
            q.box = &o;
            break;
        }
        case K::fixed:
            q.off = {};
            q.top = 0;
            break;
        case K::sticky:
            q.off.y += std::clamp(p.top + num(o, 1) - num(o, 2), 0.0f, std::max(0.0f, num(o, 3)));
            break;
        case K::shift: q.off = {p.off.x + num(o, 1), p.off.y + num(o, 2)}; break;
        case K::opacity: q.alpha *= num(o, 1); break;
        default: break;
    }
    return q;
}
[[nodiscard]] bool begins(K k) {
    return k == K::clip || k == K::scroll || k == K::fixed || k == K::sticky || k == K::shift || k == K::opacity;
}
[[nodiscard]] Place page_place(const WebScrolls& scrolls, Vec2 pane) {
    const Vec2 at = scrolled(scrolls, 0);
    return {.off = {-at.x, -at.y}, .clip = Rect{Vec2{}, pane}, .top = at.y};
}

class Painter {
  public:
    Painter(mayag::DrawList& dl, const Rect& frame, const WebView& v) : dl_(dl), v_(v), origin_(frame.origin) {
        if (const auto* cx = mayag::render::canvas_context(dl)) {
            scale_ = cx->dpi * cx->xf.sx * (v.zoom > 0 ? v.zoom : 1.0f);
            p_.alpha = cx->opacity;
        }
    }
    void run() {
        const float alpha = p_.alpha;
        p_ = page_place(v_.scrolls, v_.pane);
        p_.alpha = alpha;
        const Rect all{origin_, Vec2{v_.pane.x * scale_, v_.pane.y * scale_}};
        dl_.push_clip(all);
        std::vector<Place> outer;
        for (const WebOp& o : v_.scene->ops) {
            if (begins(o.kind)) {
                outer.push_back(p_);
                p_ = enter(p_, o, v_.scrolls);
                if (p_.cuts) dl_.push_clip(Rect{Vec2{origin_.x + p_.clip.origin.x * scale_, origin_.y + p_.clip.origin.y * scale_},
                                                Vec2{p_.clip.size.x * scale_, p_.clip.size.y * scale_}});
            } else if (o.kind == K::pop) {
                if (outer.empty()) continue;
                if (p_.cuts) dl_.pop_clip();
                const WebOp* box = p_.box;
                p_ = outer.back();
                outer.pop_back();
                if (box != nullptr) box_bars(*box);
            } else if (o.kind == K::canvas) {
                const Ink c = plain(static_cast<std::uint32_t>(o.n[1]));
                canvas_ = under_ = grey(c);
                dl_.fill_rect(all, Ink{c.c0, c.c1, c.c2, c.a * p_.alpha});
            }
            else draw(o);
        }
        for (; !outer.empty(); outer.pop_back()) {
            if (p_.cuts) dl_.pop_clip();
            p_ = outer.back();
        }
        const Vec2 at = scrolled(v_.scrolls, 0);
        const Vec2 thumb = web_thumb(v_.pane.y, v_.scene->height, at.y);
        if (thumb.y > 0) bar(Rect{Vec2{v_.pane.x - 9, thumb.x + 2}, Vec2{7, thumb.y - 4}});
        dl_.pop_clip();
    }

  private:
    mayag::DrawList& dl_;
    const WebView&   v_;
    Vec2             origin_;
    float            scale_ = 1;
    Place            p_;

    /// The last boxes painted in one whole colour, for what is seen through
    /// what comes over them; `under_` is what the operation at work is over.
    struct Ground { Rect r; float grey = 1; };
    std::vector<Ground> grounds_;
    float               canvas_ = 1, under_ = 1;

    void look_under(const Rect& r) {
        under_ = canvas_;
        for (std::size_t i = grounds_.size(); i-- > 0;) {
            const Rect& g = grounds_[i].r;
            if (g.origin.x <= r.origin.x + 1 && g.origin.y <= r.origin.y + 1 && g.origin.x + g.size.x >= r.origin.x + r.size.x - 1 && g.origin.y + g.size.y >= r.origin.y + r.size.y - 1) {
                under_ = grounds_[i].grey;
                return;
            }
        }
    }
    [[nodiscard]] Ink tone(std::uint32_t argb, float alpha) const {
        Ink c = plain(argb);
        c.a = seen_alpha(c.a * alpha, grey(c), under_);
        return c;
    }
    [[nodiscard]] Ink tone(const WebOp& o, std::size_t i, float alpha) const { return tone(static_cast<std::uint32_t>(o.n[i]), alpha); }
    [[nodiscard]] Ink faded() const { return Ink{1, 1, 1, seen_alpha(p_.alpha, 0.5f, under_)}; }   // a picture's

    /// A box of the page on the screen, its edges on whole pixels: boxes that
    /// touch leave no seam, and a hairline stays one.
    [[nodiscard]] Rect at(float x, float y, float w, float h) const {
        const float l = std::round(origin_.x + (x + p_.off.x) * scale_), t = std::round(origin_.y + (y + p_.off.y) * scale_);
        float r = std::round(origin_.x + (x + w + p_.off.x) * scale_), b = std::round(origin_.y + (y + h + p_.off.y) * scale_);
        if (w > 0 && r <= l) r = l + 1;
        if (h > 0 && b <= t) b = t + 1;
        return Rect{Vec2{l, t}, Vec2{r - l, b - t}};
    }
    [[nodiscard]] bool seen(float x, float y, float w, float h) const {
        const float l = x + p_.off.x, t = y + p_.off.y;
        const Rect& c = p_.clip;
        return c.size.x > 0 && c.size.y > 0 && l < c.origin.x + c.size.x && t < c.origin.y + c.size.y && l + w > c.origin.x && t + h > c.origin.y;
    }
    [[nodiscard]] mayag::Corners corners(const WebOp& o, std::size_t i) const {
        return {num(o, i) * scale_, num(o, i + 1) * scale_, num(o, i + 2) * scale_, num(o, i + 3) * scale_};
    }

    void draw(const WebOp& o) {
        const float x = num(o, 1), y = num(o, 2);
        if (o.kind == K::text) look_under(at(x, y - 1, std::max(1.0f, num(o, 3)), 2));
        else if (o.kind != K::caret && o.kind != K::line) look_under(at(x, y, num(o, 3), num(o, 4)));
        switch (o.kind) {
            case K::rect:
                if (seen(x, y, num(o, 3), num(o, 4))) {
                    const Rect r = at(x, y, num(o, 3), num(o, 4));
                    dl_.fill_rect(r, tone(o, 5, p_.alpha), corners(o, 6));
                    if (r.size.x * r.size.y > 400) {   // (a mix is a ground too)
                        const Ink c = plain(static_cast<std::uint32_t>(o.n[5]));
                        const float a = c.a * p_.alpha;
                        if (grounds_.size() >= 256) grounds_.erase(grounds_.begin(), grounds_.begin() + 128);
                        grounds_.push_back({r, grey(c) * a + under_ * (1 - a)});
                    }
                }
                break;
            case K::border:
                if (seen(x, y, std::max(1.0f, num(o, 3)), std::max(1.0f, num(o, 4)))) border(o);
                break;
            case K::text: text(o); break;
            case K::image:
            case K::mask:
                if (seen(x, y, num(o, 3), num(o, 4))) image(o);
                break;
            case K::svg:
                if (seen(x, y, num(o, 3), num(o, 4)))
                    if (const std::uint32_t t = v_.texture(o)) picture(at(x, y, num(o, 3), num(o, 4)), Rect{0, 0, 1, 1}, t, num(o, 6) * scale_, faded());
                break;
            case K::gradient:
                if (seen(x, y, num(o, 3), num(o, 4))) gradient(o);
                break;
            case K::shadow: {
                const float far = num(o, 8) * 2 + std::abs(num(o, 9)) + std::max(std::abs(num(o, 6)), std::abs(num(o, 7)));
                if (!seen(x - far, y - far, num(o, 3) + 2 * far, num(o, 4) + 2 * far)) break;
                mayag::Shadow s;
                s.offset = {num(o, 6) * scale_, num(o, 7) * scale_};
                s.blur = num(o, 8) * scale_;
                s.spread = num(o, 9) * scale_;
                s.color = tone(o, 5, p_.alpha);
                s.inset = o.n[10] != 0;
                const Rect box = at(x, y, num(o, 3), num(o, 4));
                const mayag::Corners round(num(o, 11) * scale_);
                if (o.n[12] == 0 || s.inset) { dl_.shadow(box, s, round); break; }
                // the box can be seen through, and its shadow isn't under it: the four sides around it
                const float big = 2 * far * scale_ + 4, l = box.origin.x, t = box.origin.y, w = box.size.x, h = box.size.y;
                for (const Rect& side : {Rect{Vec2{l - big, t - big}, Vec2{w + 2 * big, big}}, Rect{Vec2{l - big, t + h}, Vec2{w + 2 * big, big}},
                                         Rect{Vec2{l - big, t}, Vec2{big, h}}, Rect{Vec2{l + w, t}, Vec2{big, h}}}) {
                    dl_.push_clip(side);
                    dl_.shadow(box, s, round);
                    dl_.pop_clip();
                }
                break;
            }
            case K::caret:
                if (const float w = std::max(4.0f, num(o, 5)), hh = num(o, 3); v_.selected && v_.glow > 0 && seen(x, y, w, hh)) {
                    // (a block lets the letter under it through: what it is drawn in is the letter's own colour)
                    if (v_.look.caret == Look::Caret::bar) dl_.fill_rect(at(x, y, 1.5f, hh), tone(o, 4, p_.alpha * v_.glow));
                    else if (v_.look.caret == Look::Caret::underline) dl_.fill_rect(at(x, y + hh - 2, w, 2), tone(o, 4, p_.alpha * v_.glow));
                    else dl_.fill_rect(at(x, y, w, hh), tone(o, 4, 0.45f * p_.alpha * v_.glow));
                }
                break;
            case K::line: line(o); break;
            default: break;
        }
    }

    void text(const WebOp& o) {
        const float size = num(o, 6), x = num(o, 1), base = num(o, 2);
        if (size <= 0 || !seen(x - size, base - 1.3f * size, num(o, 3) + 2 * size, 1.8f * size)) return;
        constexpr float kLine = 1.2f;
        mayag::TextStyle st;
        st.size = size;
        st.weight = static_cast<mayag::FontWeight>(std::clamp(static_cast<int>(o.n[7]), 100, 900));
        st.italic = o.n[8] != 0;
        st.color = tone(o, 5, p_.alpha);
        st.letter_spacing = num(o, 10);
        st.line_height = kLine;
        st.overflow = mayag::TextOverflow::clip;
        st.family = v_.face(o.family);
        st.set = mayag::text_bits::all;
        const float under = v_.baseline(st.family, size * scale_, size * scale_ * kLine) / scale_;
        // (the canvas places text itself, in its own units: a page shown larger says so here)
        const float z = v_.zoom > 0 ? v_.zoom : 1.0f;
        st.size = size * z;
        st.letter_spacing = num(o, 10) * z;
        mayag::render::canvas_text(dl_, o.text, Rect{Vec2{(x + p_.off.x) * z, (base + p_.off.y - under) * z}, Vec2{(num(o, 3) + 4 * size) * z, size * kLine * z}}, st);
    }

    void line(const WebOp& o) {
        const float x = num(o, 1), y = num(o, 2), w = num(o, 3), thick = num(o, 4);
        if (!seen(x, y, w, thick * 4)) return;
        const Ink c = tone(o, 5, p_.alpha);
        const int style = static_cast<int>(o.n[6]);   // 0 plain, 1 dotted, 2 dashed, 3 wavy, 4 double
        if (style == 0 || style == 4) {
            dl_.fill_rect(at(x, y, w, thick), c);
            if (style == 4) dl_.fill_rect(at(x, y + 2 * thick, w, thick), c);
            return;
        }
        const float dash = style == 2 ? 3 * thick : thick, step = style == 2 ? 5 * thick : 2 * thick;
        int i = 0;
        for (float d = 0; d < w && i < 2000; d += step, ++i)
            dl_.fill_rect(at(x + d, y + (style == 3 && i % 2 != 0 ? thick : 0), std::min(dash, w - d), thick), c);
    }

    void border(const WebOp& o) {
        const Rect r = at(num(o, 1), num(o, 2), num(o, 3), num(o, 4));
        const auto side = [&](std::size_t i) { return o.n[i] <= 0 ? 0.0f : std::max(1.0f, std::floor(num(o, i) * scale_ + 0.01f)); };
        const float t = side(5), rt = side(6), b = side(7), l = side(8);
        if (t == rt && t == b && t == l && o.n[9] == o.n[10] && o.n[9] == o.n[11] && o.n[9] == o.n[12]) {
            dl_.stroke_rect(r, t, tone(o, 9, p_.alpha), corners(o, 13));
            return;
        }
        // each side a slope at the corners it shares, as CSS joins them
        const float x0 = r.origin.x, y0 = r.origin.y, x1 = x0 + r.size.x, y1 = y0 + r.size.y;
        const auto one = [&](float width, std::size_t colour, float next, float other, const Rect& straight, Vec2 p, Vec2 q, Vec2 s, Vec2 u) {
            const Ink c = tone(o, colour, p_.alpha);
            if (width <= 0 || c.a <= 0) return;
            if (next <= 0 && other <= 0) dl_.fill_rect(straight, c);
            else dl_.quad(p, q, s, u, c);
        };
        one(t, 9, l, rt, Rect{Vec2{x0, y0}, Vec2{r.size.x, t}}, {x0, y0}, {x1, y0}, {x1 - rt, y0 + t}, {x0 + l, y0 + t});
        one(rt, 10, t, b, Rect{Vec2{x1 - rt, y0}, Vec2{rt, r.size.y}}, {x1, y0}, {x1, y1}, {x1 - rt, y1 - b}, {x1 - rt, y0 + t});
        one(b, 11, l, rt, Rect{Vec2{x0, y1 - b}, Vec2{r.size.x, b}}, {x1, y1}, {x0, y1}, {x0 + l, y1 - b}, {x1 - rt, y1 - b});
        one(l, 12, t, b, Rect{Vec2{x0, y0}, Vec2{l, r.size.y}}, {x0, y1}, {x0, y0}, {x0 + l, y0 + t}, {x0 + l, y1 - b});
    }

    void picture(const Rect& r, const Rect& uv, std::uint32_t texture, float radius, const Ink& tint) {
        if (radius <= 0) {
            dl_.textured(r, uv, texture, tint);
            return;
        }
        mayag::Instance i{};
        i.kind = static_cast<std::uint32_t>(mayag::ShapeKind::texture);
        i.rect = {r.origin.x, r.origin.y, r.size.x, r.size.y};
        i.uv = {uv.left(), uv.top(), uv.right(), uv.bottom()};
        i.radii = mayag::Corners(radius).clamp_to(r.size).as_vec4();
        i.color = {p_.alpha, p_.alpha, p_.alpha, p_.alpha};
        dl_.push(i, texture);
    }
    void image(const WebOp& o) {
        const std::uint32_t texture = v_.texture(o);
        const float iw = num(o, 8), ih = num(o, 9);
        if (texture == 0 || iw <= 0 || ih <= 0) return;
        // of a box: what of it is in sight, for a small tile over a big page
        const float bx = num(o, 1), by = num(o, 2);
        const float x0 = std::max(bx, p_.clip.origin.x - p_.off.x), y0 = std::max(by, p_.clip.origin.y - p_.off.y);
        const float x1 = std::min(bx + num(o, 3), p_.clip.origin.x + p_.clip.size.x - p_.off.x), y1 = std::min(by + num(o, 4), p_.clip.origin.y + p_.clip.size.y - p_.off.y);
        const bool shape = o.kind == K::mask;   // the picture is white, and drawn in the colour
        const float radius = shape ? 0.0f : num(o, 12) * scale_;
        const Ink tint = shape ? tone(o, 12, p_.alpha) : faded();
        const auto tile = [&](float x, float y) {   // the part of the picture at x, y that is in the box
            const float l = std::max(x, bx), t = std::max(y, by), r = std::min(x + iw, bx + num(o, 3)), b = std::min(y + ih, by + num(o, 4));
            if (r <= l || b <= t) return;
            picture(at(l, t, r - l, b - t), Rect{Vec2{(l - x) / iw, (t - y) / ih}, Vec2{(r - l) / iw, (b - t) / ih}}, texture, radius, tint);
        };
        const bool rx = o.n[10] != 0, ry = o.n[11] != 0;
        const float fx = rx ? num(o, 6) + std::floor((x0 - num(o, 6)) / iw) * iw : num(o, 6);
        const float fy = ry ? num(o, 7) + std::floor((y0 - num(o, 7)) / ih) * ih : num(o, 7);
        int left = 4000;
        for (float y = fy; left > 0; y += ih) {
            for (float x = fx; left > 0; x += iw) {
                tile(x, y);
                --left;
                if (!rx || x + iw >= x1) break;
            }
            if (!ry || y + ih >= y1) break;
        }
    }

    void gradient(const WebOp& o) {
        if (o.stops.empty()) return;
        const Rect r = at(num(o, 1), num(o, 2), num(o, 3), num(o, 4));
        const mayag::Corners round = corners(o, 7);
        const float w = r.size.x, h = r.size.y;
        if (o.stops.size() == 1 || w <= 0 || h <= 0) {
            dl_.fill_rect(r, tone(o.stops[0].first, p_.alpha), round);
            return;
        }
        mayag::Fill f;
        f.interpolate_srgb = true;
        f.stop_count = 2;
        const auto& s = o.stops;
        if (o.n[5] != 0) {   // from the middle to the corners
            f.kind = mayag::FillKind::radial_gradient;
            f.from = {0.5f, 0.5f};
            f.radius = 0.7071f * std::max(0.01f, s.back().second);
            f.stops[0].color = tone(s.front().first, p_.alpha);
            f.stops[1].color = tone(s.back().first, p_.alpha);
            dl_.fill_gradient(r, f, round);
            return;
        }
        f.kind = mayag::FillKind::linear_gradient;
        const float a = num(o, 6), dx = std::sin(a), dy = -std::cos(a);
        const float len = std::max(0.01f, std::abs(w * dx) + std::abs(h * dy));
        const float start = (w * dx + h * dy - len) / 2;   // where 0% is, along the gradient
        // the axis is in shares of the box, where a slope isn't the page's own
        const auto axis = [&](float from, float to) {
            const float span = std::max(1e-3f, (to - from) * len);
            const Vec2 g{w * dx / span, h * dy / span};
            const float gg = std::max(1e-9f, g.x * g.x + g.y * g.y), k = (start + from * len) / span / gg;
            f.from = {g.x * k, g.y * k};
            f.to = {f.from.x + g.x / gg, f.from.y + g.y / gg};
        };
        const bool solid = std::ranges::all_of(s, [](const auto& p) { return p.first >> 24 == 255; }) && p_.alpha >= 1;
        if (s.size() == 2 || !solid) {
            axis(s.front().second, s.back().second);
            f.stops[0].color = tone(s.front().first, p_.alpha);
            f.stops[1].color = tone(s.back().first, p_.alpha);
            if (s.size() == 2) {
                dl_.fill_gradient(r, f, round);
                return;
            }
            // see-through and more than two colours: a band each, when they lie straight
            if (std::abs(dx) > 1e-3f && std::abs(dy) > 1e-3f) {
                dl_.fill_gradient(r, f, round);
                return;
            }
            const bool across = std::abs(dx) > 0.5f, back = across ? dx < 0 : dy < 0;
            for (std::size_t i = 0; i <= s.size(); ++i) {
                const float from = i == 0 ? 0.0f : std::clamp(s[i - 1].second, 0.0f, 1.0f), to = i == s.size() ? 1.0f : std::clamp(s[i].second, 0.0f, 1.0f);
                if (to <= from) continue;
                const float side = across ? w : h;
                const float lo = std::round((back ? 1 - to : from) * side), hi = std::round((back ? 1 - from : to) * side);
                if (hi <= lo) continue;
                f.stops[0].color = tone(s[i == 0 ? 0 : i - 1].first, p_.alpha);
                f.stops[1].color = tone(s[i == s.size() ? i - 1 : i].first, p_.alpha);
                f.from = across ? Vec2{back ? 1.0f : 0.0f, 0} : Vec2{0, back ? 1.0f : 0.0f};
                f.to = across ? Vec2{back ? 0.0f : 1.0f, 0} : Vec2{0, back ? 0.0f : 1.0f};
                dl_.fill_gradient(across ? Rect{Vec2{r.origin.x + lo, r.origin.y}, Vec2{hi - lo, h}} : Rect{Vec2{r.origin.x, r.origin.y + lo}, Vec2{w, hi - lo}}, f);
            }
            return;
        }
        // Each colour over the ones before it, from clear where the last one is
        // whole to whole where it is itself: between two, exactly their mix.
        dl_.fill_rect(r, tone(s.front().first, p_.alpha), round);
        for (std::size_t i = 1; i < s.size(); ++i) {
            axis(s[i - 1].second, s[i].second);
            f.stops[0].color = tone(s[i].first & 0xFFFFFFu, 1);
            f.stops[1].color = tone(s[i].first, 1);
            dl_.fill_gradient(r, f, round);
        }
    }

    /// A scroll bar's thumb, in the pane.
    void bar(const Rect& r) {
        const Rect d{Vec2{origin_.x + r.origin.x * scale_, origin_.y + r.origin.y * scale_}, Vec2{r.size.x * scale_, r.size.y * scale_}};
        dl_.fill_rect(d, Ink{0.5f, 0.5f, 0.5f, 0.55f}, mayag::Corners(d.size.x / 2));
    }
    void box_bars(const WebOp& o) {
        const Vec2 at = scrolled(v_.scrolls, static_cast<int>(o.n[1]));
        const float x = num(o, 2) + p_.off.x, y = num(o, 3) + p_.off.y, w = num(o, 4), h = num(o, 5);
        if (!seen(num(o, 2), num(o, 3), w, h)) return;
        if (const Vec2 t = web_thumb(h, num(o, 7), at.y); t.y > 0) bar(Rect{Vec2{x + w - 7, y + t.x + 1}, Vec2{5, t.y - 2}});
    }
};

} // namespace

float seen_alpha(float a, float over, float under) {
    if (a <= 0 || a >= 1) return a;
    const float so = linear(over), su = linear(under);
    if (std::abs(so - su) < 0.004f) return a;
    return std::clamp((linear(over * a + under * (1 - a)) - su) / (so - su), 0.0f, 1.0f);
}

Vec2 web_thumb(float pane, float all, float at) {
    if (all <= pane + 1 || pane <= 0) return {};
    const float h = std::min(pane, std::max(32.0f, pane * pane / all));
    return {(pane - h) * std::clamp(at / (all - pane), 0.0f, 1.0f), h};
}

WebScroller web_scroller_at(const WebScene& s, const WebScrolls& scrolls, Vec2 pane, Vec2 at, Vec2 delta) {
    WebScroller best{0, {std::max(0.0f, s.width - pane.x), std::max(0.0f, s.height - pane.y)}};
    Place p = page_place(scrolls, pane);
    std::vector<Place> outer;
    for (const WebOp& o : s.ops) {
        if (o.kind == K::pop) {
            if (outer.empty()) continue;
            p = outer.back();
            outer.pop_back();
            continue;
        }
        if (!begins(o.kind)) continue;
        outer.push_back(p);
        p = enter(p, o, scrolls);
        if (o.kind != K::scroll || !p.clip.contains(at)) continue;
        const Vec2 now = scrolled(scrolls, static_cast<int>(o.n[1]));
        const Vec2 most{std::max(0.0f, num(o, 6) - num(o, 4)), std::max(0.0f, num(o, 7) - num(o, 5))};
        const auto can = [](float d, float v, float m) { return (d > 0 && v < m - 0.5f) || (d < 0 && v > 0.5f); };
        const bool down = std::abs(delta.y) >= std::abs(delta.x);
        if (down ? can(delta.y, now.y, most.y) : can(delta.x, now.x, most.x)) best = {static_cast<int>(o.n[1]), most};
    }
    return best;
}

Node WebView::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const float zm = zoom > 0 ? zoom : 1.0f;
    const float w = pane.x > 0 ? pane.x * zm : 800.0f, h = pane.y > 0 ? pane.y * zm : 300.0f, hgt = h;
    std::vector<Node> layers;
    if (scene) {
        mayag::Style st;
        st.layout.width = mayag::px(w);
        st.layout.height = mayag::px(h);
        const mayag::CanvasFn paint = [](mayag::DrawList& dl, const Rect& f, const void* u) { Painter(dl, f, *static_cast<const WebView*>(u)).run(); };
        auto drawn = std::make_shared<WebView>(*this);
        if (selected && look.blink && std::ranges::any_of(scene->ops, [](const WebOp& o) { return o.kind == WebOp::Kind::caret; }))
            drawn->glow = look.caret_glow(c, look.typed);
        layers.push_back(Node::make_canvas(paint, std::shared_ptr<const void>(std::move(drawn)), std::move(st)));
    }
    // (nothing has come yet: a pane that is only empty would look broken)
    if (!scene) layers.push_back((mayag::dsl::h(text<"Opening\u2026"> | font(look.ui) | fg(face::fg_dim)) | center | mayag::dsl::size(w, h) | starting(opacity(0.0f)) | transition()).build());
    Node page = (h_list(std::move(layers)) | mayag::dsl::size(w, h)).build();
    std::vector<Node> stack;
    stack.push_back(std::move(page));
    if (!status.empty())   // as every browser says it: small, in the corner, over the page
        stack.push_back((mayag::dsl::h(text_owned(status) | font(look.ui_small) | fg(face::fg_dim) | ellipsis | shrink() | min_size(0, 0))
                         | pad(3, 8) | radius(corner(5)) | bg(face::bg_popup) | border(1, face::line_border) | max_size(std::min(w * 0.6f, 620.0f), look.ui_small * 1.5f + 8) |
                         absolute(4, hgt - look.ui_small * 1.5f - 12))
                            .build());
    // a scroll viewport, so the wheel finds it and layout measures it (its
    // content is exactly the viewport: what scrolls is moved by the app)
    auto body = z(std::move(stack)) | grow() | min_size(0, 0) | clip | mayag::dsl::cursor(shape) |
                on(target::TextArea{window});
    if (scroll) return (std::move(body) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical)).build();
    return std::move(body).build();
}

} // namespace eemacs::gui
