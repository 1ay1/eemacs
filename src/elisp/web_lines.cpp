// eemacs::elisp — lines of text on a web page, natively.
// web-layout.el's wl--lines (and wl--items, wl--edges, wl-text-width, which it
// asks for every word): the same boxes with the same places in them, from the
// same data. A box in a line, a float and what is placed elsewhere are laid out
// by the Lisp functions, called from here; that file is the model.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "gc/heap.hpp"
#include "prims/defun.hpp"

namespace el {
Value hash_table_get(Value h, Value k, Value dflt);
void  hash_table_put(Value h, Value k, Value v);
}

namespace eemacs::elisp {

namespace {

using el::Value;

// A box is a vector (web-layout.el's `wb').
enum Slot : std::uint8_t {
    kNode, kStyle, kKind, kKids, kX, kY, kW, kH, kMt, kMr, kMb, kMl, kBt, kBr, kBb, kBl, kPt, kPr, kPb, kPl, kParent, kLines, kAfter, kBaseline, kMin, kMax, kText, kAbs, kSw, kSh, kInfo, kPseudo
};
constexpr std::uint64_t kBoxSize = 39;
constexpr std::size_t kTag = 13;   // of a node (css_match.cpp)

struct Names {
#define X(id, text) Value id = el::intern(text);
    X(inline_, "inline") X(text, "text") X(br, "br") X(replaced, "replaced") X(cell, "cell") X(flex, "flex") X(grid, "grid") X(table, "table") X(button, "button")
    X(absolute, "absolute") X(fixed, "fixed") X(none, "none") X(normal, "normal") X(static_, "static") X(top, "top") X(bottom, "bottom") X(sub, "sub") X(super, "super") X(middle, "middle")
    X(text_top, "text-top") X(text_bottom, "text-bottom") X(percent, "%") X(center, "center") X(own_center, "-center") X(right, "right") X(end, "end") X(justify, "justify")
    X(nowrap, "nowrap") X(pre, "pre") X(pre_wrap, "pre-wrap") X(break_spaces, "break-spaces") X(break_word, "break-word") X(anywhere, "anywhere") X(break_all, "break-all")
    X(visible, "visible") X(clip, "clip") X(ellipsis, "ellipsis") X(newline, "newline") X(space, "space") X(break_, "break")
    X(v_quirks, "wl-quirks") X(l_font, "wl--font") X(l_measured, "wl--measured") X(l_eval, "wc--eval") X(l_split, "wl--split-text") X(split, "eemacs--web-split-text") X(l_lines, "wl--lines/lisp")
    X(l_inside, "wl--lay-inside") X(l_float, "wl--lay-float") X(l_note, "wl--note-absolute") X(l_place, "wl--place-float") X(l_relative, "wl--relative") X(l_ellipsis, "wl--ellipsis") X(l_clamp, "wl--clamp-end")
    X(l_substring, "substring")
#undef X
};
[[nodiscard]] const Names& N() {
    static const Names n;
    return n;
}

/// Where a style has a property (web-css.el's table says).
struct Props {
    static std::size_t of(const char* name) {
        const Value i = el::get(el::intern(name), el::intern("wc-index"));
        if (!el::fixnump(i)) el::xsignal1(el::intern("error"), el::make_string(std::string("No CSS property ") + name, false));
        return static_cast<std::size_t>(el::xfixnum(i));
    }
#define P(id, text) std::size_t id = of(text);
    P(font_size, "font-size") P(font_cache, "font-cache") P(line_height, "line-height") P(letter_spacing, "letter-spacing") P(word_spacing, "word-spacing") P(vertical_align, "vertical-align")
    P(white_space, "white-space") P(position, "position") P(float_, "float") P(display, "display") P(text_indent, "text-indent") P(text_align, "text-align") P(line_clamp, "line-clamp")
    P(overflow_wrap, "overflow-wrap") P(word_break, "word-break") P(overflow_x, "overflow-x") P(text_overflow, "text-overflow") P(was_inline, "was-inline") P(text_transform, "text-transform")
    P(margin_top, "margin-top") P(margin_right, "margin-right") P(margin_bottom, "margin-bottom") P(margin_left, "margin-left") P(border_top, "border-top-width") P(border_right, "border-right-width")
    P(border_bottom, "border-bottom-width") P(border_left, "border-left-width") P(padding_top, "padding-top") P(padding_right, "padding-right") P(padding_bottom, "padding-bottom") P(padding_left, "padding-left")
#undef P
};
[[nodiscard]] const Props& P() {
    static const Props p;
    return p;
}

[[nodiscard]] bool some(Value v) { return !el::nilp(v); }
[[nodiscard]] Value* items_of(Value v) { return el::xvector(v)->items(); }
[[nodiscard]] Value& at(Value v, std::size_t i) { return items_of(v)[i]; }
[[nodiscard]] Value style(Value b) { return at(b, kStyle); }
[[nodiscard]] Value css(Value b, std::size_t prop) { return at(style(b), prop); }
template <class... V> [[nodiscard]] bool any(Value v, V... of) { return ((v == of) || ...); }
template <class... A> Value lisp(Value f, A... a) {
    Value args[] = {a...};
    return el::funcall(f, args, sizeof...(A));
}
[[nodiscard]] Value nth(Value l, int i) {
    while (i-- > 0 && el::consp(l)) l = el::XCDR(l);
    return el::consp(l) ? el::XCAR(l) : Qnil;
}

/// A number as Lisp has it: whole ones stay whole until they meet one that isn't.
struct Num {
    double v = 0;
    bool   whole = true;

    Num() = default;
    Num(int i) : v(i) {}
    Num(double d) : v(d), whole(false) {}
    explicit Num(Value x) {
        if (el::fixnump(x)) v = static_cast<double>(el::xfixnum(x));
        else if (el::floatp(x)) v = el::xfloat(x), whole = false;
        else el::xsignal2(el::intern("wrong-type-argument"), el::intern("numberp"), x);
    }
    [[nodiscard]] Value value() const { return whole ? el::make_fixnum(static_cast<std::int64_t>(v)) : el::make_float(v); }
    friend Num operator+(Num a, Num b) { return {a.v + b.v, a.whole && b.whole}; }
    friend Num operator-(Num a, Num b) { return {a.v - b.v, a.whole && b.whole}; }
    friend Num operator*(Num a, Num b) { return {a.v * b.v, a.whole && b.whole}; }
    friend Num operator-(Num a) { return {-a.v, a.whole}; }
    friend Num over(Num a, double by) { return {a.v / by, false}; }
    friend Num most(Num a, Num b) { return b.v > a.v ? b : a; }
    friend Num least(Num a, Num b) { return b.v < a.v ? b : a; }

  private:
    Num(double d, bool w) : v(d), whole(w) {}
};
[[nodiscard]] Num num(Value b, Slot s) { return Num(at(b, s)); }

/// Length `v` in pixels, 0 for a word (wl--px).
[[nodiscard]] Value px(Value v, Value base) {
    if (el::fixnump(v) || el::floatp(v)) return v;
    if (!el::consp(v)) return el::make_fixnum(0);
    const Num by = el::nilp(base) ? Num() : Num(base);
    if (el::XCAR(v) == N().percent) return over(Num(el::XCDR(v)) * by, 100.0).value();
    const Value r = lisp(N().l_eval, el::XCDR(v), by.value());
    return el::nilp(r) ? el::make_fixnum(0) : r;
}
/// wl--edges.
void edges(Value b, Value cbw) {
    const Props& p = P();
    const Value s = style(b), zero = el::make_fixnum(0);
    const auto set = [&](Slot to, std::size_t prop, Value base) { const Value v = px(at(s, prop), base); at(b, to) = v; };
    set(kMt, p.margin_top, cbw), set(kMr, p.margin_right, cbw), set(kMb, p.margin_bottom, cbw), set(kMl, p.margin_left, cbw);
    set(kBt, p.border_top, zero), set(kBr, p.border_right, zero), set(kBb, p.border_bottom, zero), set(kBl, p.border_left, zero);
    set(kPt, p.padding_top, cbw), set(kPr, p.padding_right, cbw), set(kPb, p.padding_bottom, cbw), set(kPl, p.padding_left, cbw);
    if (at(b, kKind) == N().cell) at(b, kMt) = at(b, kMr) = at(b, kMb) = at(b, kMl) = zero;
}

// ── fonts ───────────────────────────────────────────────────────────────

/// [WIDTHS ASCENT DESCENT FACE] of style `s` (wl--font).
[[nodiscard]] Value font(Value s) {
    const Value had = at(s, P().font_cache);
    return some(had) ? had : lisp(N().l_font, s);
}
[[nodiscard]] Num face(Value s, std::size_t i) { return Num(at(at(font(s), 3), i)); }   // 1: ascent, 2: descent, 5: x-height
/// wl-line-height.
[[nodiscard]] Num line_height(Value s) {
    const Value l = at(s, P().line_height);
    if (l == N().normal) return face(s, 1) + face(s, 2) + face(s, 3);
    if (el::fixnump(l) || el::floatp(l)) return Num(l);
    const Num size(at(s, P().font_size));
    return el::consp(l) ? size * Num(nth(l, 1)) : size;
}
/// wl-text-width.
[[nodiscard]] Num width(Value text, Value s) {
    const Value h = at(font(s), 0);
    Value w = el::hash_table_get(h, text, Qnil);
    if (el::nilp(w)) {
        w = lisp(N().l_measured, text, s);
        el::hash_table_put(h, text, w);
    }
    Num r(w);
    const auto spacing = [&](std::size_t prop) { const Value v = at(s, prop); return el::fixnump(v) || el::floatp(v) ? Num(v) : Num(); };
    if (const Num sp = spacing(P().letter_spacing); sp.v != 0) r = r + sp * Num(static_cast<int>(el::xstring(text)->size));
    if (const Num sp = spacing(P().word_spacing); sp.v != 0) {
        int n = 0;
        const std::string_view b = el::xstring(text)->sv();
        for (std::size_t i = 0; i < b.size(); ++i) n += b[i] == ' ' || (b[i] == '\xC2' && i + 1 < b.size() && b[i + 1] == '\xA0');
        r = r + sp * Num(n);
    }
    return r;
}

// ── lines ───────────────────────────────────────────────────────────────

enum class What : std::uint8_t { open, close, word, space, keep, break_, newline, box, out, text };
[[nodiscard]] bool edge(What w) { return w == What::open || w == What::close; }

struct Item { What what; std::size_t text = 0; Value k = Qnil; };   // `text`: which of the strings kept
/// Something on the line, X from the box's content; ASC and DESC over and under its own baseline, SHIFT how far that is under the line's.
struct Part { Num x, w; What what; std::size_t text; Value k; Num asc, desc, shift; };
/// A piece of a line of text, not yet a vector.
struct Piece { Num x, y, w, h, base; std::string text; bool wide = false; Value k; };

class Lines {
  public:
    Lines(Value b, Value cw, Value ch, Value fl, Value ox, Value oy) : b_(b), bs_(style(b)), cw_v_(cw), ch_(ch), fl_(fl), ox_v_(ox), oy_v_(oy), cw_(cw), ox_(ox), oy_(oy) {
        strings_.push_back(el::make_string(" ", false));
    }
    /// The boxes in it as a flat list; false: Lisp is to do this one.
    [[nodiscard]] bool gather() {
        for (Value k = at(b_, kKids); el::consp(k); k = el::XCDR(k))
            if (!go(el::XCAR(k))) return false;
        return true;
    }
    [[nodiscard]] Value run();

  private:
    [[nodiscard]] bool go(Value k);
    [[nodiscard]] std::string_view said(std::size_t text) const { return el::xstring(strings_[text])->sv(); }
    [[nodiscard]] std::size_t keep(Value s) { strings_.push_back(s); return strings_.size() - 1; }

    void room(Num y, Num h) {
        Num l = -1e9, r = ox_ + cw_;
        const double end = y.v + std::max(h.v, 1.0);
        for (Value f = el::XCAR(fl_); el::consp(f); f = el::XCDR(f)) {
            const Value x = el::XCAR(f);
            const Num top(at(x, 2));
            if (!(top.v < end && top.v + Num(at(x, 4)).v > y.v)) continue;
            if (some(at(x, 0))) l = most(l, Num(at(x, 1)) + Num(at(x, 3)));
            else r = least(r, Num(at(x, 1)));
        }
        left_ = most(0, l - ox_), right_ = least(ox_ + cw_, r) - ox_;
    }
    void new_room() { room(oy_ + y_, strut_); }

    [[nodiscard]] Num shift_of(Value k, Num h, Num asc) const {
        const Names& n = N();
        const Value v = css(k, P().vertical_align), up = at(k, kParent), ps = style(some(up) ? up : b_);
        if (v == n.sub) return Num(1) + over(Num(at(ps, P().font_size)), 5.0);
        if (v == n.super) return -(Num(1) + over(Num(at(ps, P().font_size)), 3.0));
        if (v == n.middle) return asc - over(h, 2.0) - over(face(ps, 5), 2.0);
        if (v == n.text_top) return asc - face(ps, 1);
        if (v == n.text_bottom) return asc + face(ps, 2) - h;
        if (el::fixnump(v) || el::floatp(v)) return -Num(v);
        if (el::consp(v) && el::XCAR(v) == n.percent) return -over(Num(el::XCDR(v)) * line_height(style(k)), 100.0);
        return 0;
    }
    [[nodiscard]] bool to_edge(Value k) const { return any(css(k, P().vertical_align), N().top, N().bottom); }
    /// The shifts of the inline boxes `k` is in, and its own.
    [[nodiscard]] Num up(Value k) const {
        Num s;
        for (; some(k) && at(k, kKind) == N().inline_; k = at(k, kParent)) {
            if (to_edge(k)) continue;
            const Value f = font(style(k));
            const Num a(at(f, 1)), d(at(f, 2));
            s = s + shift_of(k, a + d, a);
        }
        return s;
    }
    void put(Num w, What what, std::size_t text, Value k, Num asc, Num desc, Num shift) {
        line_.push_back({x_, w, what, text, k, asc, desc, shift});
        x_ = x_ + w;
    }
    void put_text(std::size_t text, Num w, Value k) {
        const Value f = font(style(k));
        put(w, What::text, text, k, Num(at(f, 1)), Num(at(f, 2)), up(at(k, kParent)));
    }
    void flush_space() {
        if (some(space_)) put_text(0, space_w_, space_);
        space_ = Qnil;
    }
    void strip_space() {
        std::size_t i = line_.size();
        while (i > 0 && edge(line_[i - 1].what)) --i;
        if (i-- == 0 || line_[i].what != What::text || said(line_[i].text) != " " || any(css(line_[i].k, P().white_space), N().pre, N().pre_wrap, N().break_spaces)) return;
        const Num w = line_[i].w;
        for (std::size_t j = i + 1; j < line_.size(); ++j) line_[j].x = line_[j].x - w;
        line_.erase(line_.begin() + static_cast<std::ptrdiff_t>(i));
        x_ = x_ - w;
    }
    [[nodiscard]] bool fits(Num w) {
        if (x_.v + (some(space_) ? space_w_.v : 0) + w.v <= right_.v + 0.01) return true;
        if (std::ranges::any_of(line_, [](const Part& p) { return p.what != What::open; })) return false;
        while (el::consp(el::XCAR(fl_)) && w.v > right_.v - left_.v && (left_.v > 0 || right_.v < cw_.v)) {
            bool found = false;
            Num next;
            for (Value f = el::XCAR(fl_); el::consp(f); f = el::XCDR(f))
                if (const Num e = Num(at(el::XCAR(f), 2)) + Num(at(el::XCAR(f), 4)) - oy_; e.v > y_.v && (!found || e.v < next.v)) found = true, next = e;
            if (!found) break;
            y_ = next;
            new_room();
            x_ = left_;
        }
        return true;
    }
    /// The words from item `i` to where a break may be, as wide as they are together.
    [[nodiscard]] Num word_run(std::size_t i) const {
        Num w;
        for (; i < items_.size(); ++i) {
            const Item& it = items_[i];
            if (it.what == What::word) w = w + width(strings_[it.text], style(it.k));
            else if (it.what == What::open) w = w + (num(it.k, kBl) + num(it.k, kPl) + num(it.k, kMl));
            else if (it.what == What::close) w = w + (num(it.k, kBr) + num(it.k, kPr) + num(it.k, kMr));
            else if (it.what == What::space && any(css(it.k, P().white_space), N().nowrap, N().pre) && i + 1 < items_.size() && items_[i + 1].what == What::word) w = w + width(strings_[0], style(it.k));
            else break;
        }
        return w;
    }
    [[nodiscard]] Value strut_style() const {
        Value b = b_;
        const auto in_line = [&](Value x) { return css(x, P().display) == N().inline_; };
        while ((el::nilp(at(b, kNode)) || some(at(b, kPseudo)) || in_line(b)) && some(at(b, kParent)) && !(some(at(b, kPseudo)) && !in_line(b))) b = at(b, kParent);
        return style(b);
    }
    enum class Why : std::uint8_t { full, newline, end };
    void finish(Why why);
    void inline_piece(Value k, Num to, bool closed);
    [[nodiscard]] Value vector(std::initializer_list<Value> v) {
        const Value r = el::make_vector(static_cast<std::int64_t>(v.size()), Qnil);
        std::ranges::copy(v, items_of(r));
        return r;
    }

    Value b_, bs_, cw_v_, ch_, fl_, ox_v_, oy_v_;
    Num   cw_, ox_, oy_, x0_, y0_, x_, y_, left_, right_, strut_, space_w_;
    Value space_ = Qnil;             // the text a space not yet put is of
    std::vector<Item>  items_;           // (their boxes are B's: they are kept by it)
    std::size_t        next_ = 0;
    std::vector<Part>  line_;
    std::vector<Piece> all_;
    std::vector<Value> opens_, start_;   // the inline boxes open: here, and where the line began; the last opened last
    el::GcVec          strings_;
    int  n_ = 0, clamp_ = 0;
    bool clamped_ = false, over_ = false, cut_ = false;   // as many lines as may be; no more follow; and there was more
};

bool Lines::go(Value k) {
    const Names& n = N();
    const Value kind = at(k, kKind);
    if (!any(kind, n.text, n.br) && (any(css(k, P().position), n.absolute, n.fixed) || css(k, P().float_) != n.none)) {
        items_.push_back({What::out, 0, k});
    } else if (kind == n.text) {
        const Value s = style(k), text = at(k, kText);
        Value l = css(k, P().text_transform) == n.none ? lisp(n.split, text, at(s, P().white_space)) : lisp(n.l_split, text, s);
        const el::GcRoot held(l);
        for (; el::consp(l); l = el::XCDR(l)) {
            Value x = el::XCAR(l);
            What what = What::word;
            if (x == n.newline) { items_.push_back({What::newline, 0, k}); continue; }
            if (x == n.space) { items_.push_back({What::space, 0, k}); continue; }
            if (x == n.break_) { items_.push_back({What::break_}); continue; }
            if (el::consp(x)) what = What::keep, x = el::XCDR(x);
            if (!el::stringp(x)) return false;
            if (const auto* str = el::xstring(x); !str->multibyte() && std::ranges::any_of(str->sv(), [](char c) { return static_cast<unsigned char>(c) >= 0x80; })) return false;
            items_.push_back({what, keep(x), k});
        }
    } else if (kind == n.br) items_.push_back({What::newline, 0, k});
    else if (kind == n.inline_) {
        items_.push_back({What::open, 0, k});
        for (Value c = at(k, kKids); el::consp(c); c = el::XCDR(c))
            if (!go(el::XCAR(c))) return false;
        items_.push_back({What::close, 0, k});
    } else items_.push_back({What::box, 0, k});
    return true;
}

/// Inline box `k`, open since its info says, up to `to` on this line.
void Lines::inline_piece(Value k, Num to, bool closed) {
    const Value i = at(k, kInfo), f = style(k);
    const Num a = face(f, 1), d = face(f, 2), x(at(i, 0));
    const Num high = num(k, kBt) + num(k, kPt) + num(k, kPb) + num(k, kBb);
    const el::GcRoot ends(el::cons(at(i, 2), el::cons(el::boolv(closed), Qnil)));
    const el::GcRoot v(el::make_vector(8, Qnil));
    at(v.v, 0) = x.value(), at(v.v, 1) = (Num(at(i, 1)) - a - num(k, kBt) - num(k, kPt)).value(), at(v.v, 2) = (to - x).value(), at(v.v, 3) = (a + d + high).value();
    at(v.v, 5) = k, at(v.v, 6) = ends.v, at(v.v, 7) = N().inline_;
    at(k, kLines) = el::cons(v.v, at(k, kLines));
}

/// The line is full: work out its height, put everything on its baseline.
void Lines::finish(Why why) {
    const Names& n = N();
    strip_space();
    const bool quirks = some(el::symbol_value(n.v_quirks));
    Num asc, desc, tall;
    if (!quirks) {
        const Value f = font(strut_style());
        asc = Num(at(f, 1)), desc = Num(at(f, 2));
    }
    std::vector<Part> parts = std::move(line_);
    line_.clear();
    space_ = Qnil;
    const bool shown = why == Why::newline || std::ranges::any_of(parts, [](const Part& p) { return !edge(p.what) || p.w.v != 0; });
    if (shown) {
        if (!quirks) {
            const auto box = [&](Value k) {
                if (to_edge(k)) return;
                const Value f = font(style(k));
                const Num u = up(k);
                asc = most(asc, Num(at(f, 1)) - u), desc = most(desc, Num(at(f, 2)) + u);
            };
            for (const Value k : start_) box(k);
            for (const Part& p : parts)
                if (p.what == What::open) box(p.k);
        }
        for (const Part& p : parts) {
            if (p.what == What::box && to_edge(p.k)) tall = most(tall, p.asc + p.desc);
            else if (!edge(p.what)) asc = most(asc, p.asc - p.shift), desc = most(desc, p.desc + p.shift);
        }
        const Num h = most(asc + desc, tall), free = right_ - x_;
        const Value align = at(bs_, P().text_align);
        const Num dx = any(align, n.center, n.own_center) ? most(0, over(free, 2.0)) : any(align, n.right, n.end) ? most(0, free) : Num();
        Num stretch, grow;
        bool stretched = false;
        if (align == n.justify && why == Why::full && free.v > 0)
            if (const auto spaces = std::ranges::count_if(parts, [&](const Part& p) { return p.what == What::text && said(p.text) == " "; }); spaces > 0) stretched = true, stretch = over(free, static_cast<double>(spaces));
        if (clamp_ == n_ + 1 && !clamped_) clamped_ = true;
        if (el::nilp(at(b_, kBaseline))) at(b_, kBaseline) = (y0_ + y_ + asc).value();
        const auto started = [&](Value k) { return std::ranges::find(start_, k) != start_.end(); };
        const auto open = [&](Value k, Num x) {
            const Num from = x0_ + x + dx + grow;
            const bool fresh = !started(k);
            const Value v = vector({(from + (fresh ? num(k, kMl) : Num())).value(), (y0_ + y_ + asc + up(k)).value(), el::boolv(fresh)});
            at(k, kInfo) = v;
            opens_.push_back(k);
        };
        // the inline boxes open on it get a piece each
        for (std::size_t i = start_.size(); i-- > 0;) open(start_[i], left_);
        for (const Part& p : parts) {
            const Num px = x0_ + p.x + dx + grow;
            const Value k = p.k;
            switch (p.what) {
                case What::text: {
                    const Num base = y0_ + y_ + asc + p.shift;
                    const std::string_view s = said(p.text);
                    const bool wide = el::xstring(strings_[p.text])->multibyte();
                    if (stretched && s == " ") grow = grow + stretch;
                    if (!all_.empty() && !stretched)
                        if (Piece& last = all_.back(); last.k == k && last.base.v == base.v && std::abs(last.x.v + last.w.v - px.v) < 0.02) {
                            last.text += s, last.wide = last.wide || wide, last.w = last.w + p.w;
                            break;
                        }
                    const Value f = style(k);
                    const Num a = face(f, 1);
                    all_.push_back({px, base - a, p.w, a + face(f, 2), base, std::string(s), wide, k});
                    break;
                }
                case What::box: {
                    const Value v = css(k, P().vertical_align);
                    const Num high = num(k, kH) + num(k, kMt) + num(k, kMb);
                    at(k, kX) = (px + num(k, kMl)).value();
                    at(k, kY) = (y0_ + y_ + num(k, kMt) + (v == n.top ? Num() : v == n.bottom ? h - high : asc + p.shift - p.asc)).value();
                    lisp(n.l_relative, k, cw_v_, ch_);
                    break;
                }
                case What::open: open(k, p.x); break;
                case What::close:
                    if (el::vectorp(at(k, kInfo))) inline_piece(k, px + (p.w - num(k, kMr)), true);
                    at(k, kInfo) = Qnil;
                    std::erase(opens_, k);
                    break;
                default: break;
            }
        }
        for (std::size_t i = opens_.size(); i-- > 0;) {
            const Value k = opens_[i], info = at(k, kInfo);
            const Num e = x0_ + x_ + dx + grow;
            if (el::vectorp(info) && e.v > Num(at(info, 0)).v) inline_piece(k, e, false);
        }
        start_ = std::move(opens_);
        opens_.clear();
        y_ = y_ + h, ++n_;
    }
    if (clamped_ && !over_) cut_ = why == Why::full || next_ < items_.size(), next_ = items_.size(), over_ = true;
    new_room();
    x_ = left_;
}

Value Lines::run() {
    const Names& n = N();
    x0_ = num(b_, kBl) + num(b_, kPl), y0_ = num(b_, kBt) + num(b_, kPt);
    strut_ = line_height(bs_);
    room(oy_, 1);
    const Num indent(px(at(bs_, P().text_indent), cw_v_));
    if (const Value c = at(bs_, P().line_clamp); el::stringp(c)) clamp_ = std::atoi(std::string(el::xstring(c)->sv()).c_str());
    x_ = left_ + indent;
    for (const Item& i : items_)
        if (i.what == What::open) edges(i.k, cw_v_), at(i.k, kLines) = Qnil;
    bool may_break = true;
    while (next_ < items_.size()) {
        const Item it = items_[next_++];
        const Value k = it.k;
        switch (it.what) {
            case What::open: {
                const Num w = num(k, kMl) + num(k, kBl) + num(k, kPl);
                if (may_break && !line_.empty()) {
                    if (!fits(word_run(next_ - 1))) {
                        finish(Why::full);
                        if (over_) break;
                    }
                    // (what comes is on this line now; a box still sees to itself)
                    std::size_t i = next_;
                    while (i < items_.size() && edge(items_[i].what)) ++i;
                    if (i < items_.size() && items_[i].what == What::word) may_break = false;
                }
                flush_space();
                put(w, What::open, 0, k, 0, 0, 0);
                break;
            }
            case What::close:
                flush_space();
                put(num(k, kMr) + num(k, kBr) + num(k, kPr), What::close, 0, k, 0, 0, 0);
                break;
            case What::space: {
                if (!line_.empty() && el::nilp(space_)) {
                    std::size_t i = line_.size();
                    while (i > 0 && edge(line_[i - 1].what)) --i;
                    if (i > 0 && !(line_[i - 1].what == What::text && said(line_[i - 1].text) == " ")) space_w_ = width(strings_[0], style(k)), space_ = k;
                }
                may_break = !any(css(k, P().white_space), n.nowrap, n.pre);
                break;
            }
            case What::break_: may_break = true; break;
            case What::keep:
                put_text(it.text, width(strings_[it.text], style(k)), k);
                may_break = css(k, P().white_space) != n.pre;
                break;
            case What::newline:
                space_ = Qnil;
                finish(Why::newline);
                std::erase(start_, k);
                may_break = true;
                break;
            case What::word: {
                const Value st = style(k), ws = at(st, P().white_space);
                const bool whole = any(ws, n.nowrap, n.pre);
                const Num w = width(strings_[it.text], st);
                if (may_break && !fits(!whole && (next_ == items_.size() || items_[next_].what == What::space) ? w : word_run(next_ - 1))) {
                    finish(Why::full);
                    if (over_) break;
                    (void)fits(w);
                }
                flush_space();
                const std::int64_t len = el::xstring(strings_[it.text])->size;
                if (x_.v + w.v > right_.v + 0.01 && len > 1 && !whole && (any(at(st, P().overflow_wrap), n.break_word, n.anywhere) || any(at(st, P().word_break), n.break_all, n.break_word))) {
                    const auto cut = [&](std::int64_t from, std::int64_t to) { return lisp(n.l_substring, strings_[it.text], el::make_fixnum(from), el::make_fixnum(to)); };
                    std::int64_t c = len;
                    const double r = right_.v - x_.v;
                    while (c > 1 && width(cut(0, c), st).v > r) c = c > 40 ? c * 2 / 3 : c - 1;
                    const std::size_t head = keep(cut(0, c));
                    put_text(head, width(strings_[head], st), k);
                    if (c < len) {
                        items_[--next_] = {What::word, keep(cut(c, len)), k};
                        finish(Why::full);
                    }
                } else put_text(it.text, w, k);
                may_break = false;
                break;
            }
            case What::box: {
                lisp(n.l_inside, k, cw_v_, ch_);
                const Num w = num(k, kW) + num(k, kMl) + num(k, kMr), h = num(k, kH) + num(k, kMt) + num(k, kMb);
                Num base = h;
                if (some(at(k, kBaseline)) && (any(css(k, P().overflow_x), n.visible, n.clip) || any(at(k, kKind), n.flex, n.grid, n.table))) base = num(k, kMt) + num(k, kBaseline);
                else if (const Value node = at(k, kNode); some(node) && at(node, kTag) == n.button) base = h - num(k, kMb) - num(k, kPb) - num(k, kBb);
                const bool nowrap = any(at(bs_, P().white_space), n.nowrap, n.pre);
                if (!nowrap && !fits(w)) {
                    finish(Why::full);
                    if (over_) break;
                    (void)fits(w);
                }
                flush_space();
                put(w, What::box, 0, k, base, h - base, shift_of(k, h, base) + up(at(k, kParent)));
                may_break = !nowrap;
                break;
            }
            case What::out:
                if (any(css(k, P().position), n.absolute, n.fixed)) {
                    at(k, kX) = (x0_ + (css(k, P().was_inline) == n.none ? Num() : x_)).value(), at(k, kY) = (y0_ + y_).value(), at(k, kInfo) = n.static_;
                    lisp(n.l_note, k);
                } else {
                    lisp(n.l_float, k, cw_v_, ch_);
                    const Num was = left_;
                    const bool beside = line_.empty() || x_.v + num(k, kW).v + num(k, kMl).v + num(k, kMr).v <= right_.v;
                    lisp(n.l_place, k, fl_, ox_v_, oy_v_, (beside ? y_ : y_ + strut_).value(), cw_v_);
                    at(k, kX) = (x0_ + num(k, kX)).value(), at(k, kY) = (y0_ + num(k, kY)).value();
                    new_room();
                    const Num d = left_ - was;
                    x_ = x_ + d;
                    for (Part& p : line_) p.x = p.x + d;
                    lisp(n.l_relative, k, cw_v_, ch_);
                }
                break;
            case What::text: break;
        }
    }
    if (!line_.empty()) finish(Why::end);
    el::GcRoot lines(Qnil);
    for (std::size_t i = all_.size(); i-- > 0;) {
        const Piece& p = all_[i];
        const el::GcRoot v(el::make_vector(8, Qnil));
        at(v.v, 0) = p.x.value(), at(v.v, 1) = p.y.value(), at(v.v, 2) = p.w.value(), at(v.v, 3) = p.h.value();
        at(v.v, 4) = el::make_string(p.text, p.wide), at(v.v, 5) = p.k, at(v.v, 6) = p.base.value(), at(v.v, 7) = n.text;
        lines.v = el::cons(v.v, lines.v);
    }
    at(b_, kLines) = lines.v;
    if (at(bs_, P().text_overflow) == n.ellipsis && at(bs_, P().overflow_x) != n.visible) lisp(n.l_ellipsis, b_, (x0_ + cw_).value());
    if (cut_) lisp(n.l_clamp, b_);
    return y_.value();
}

[[nodiscard]] bool box_p(Value v) { return el::vectorp(v) && el::xvec(v)->size == kBoxSize && el::vectorp(at(v, kStyle)); }

} // namespace

using namespace el;

EL_INIT(web_lines) {

// Box B's margins, borders and padding, percentages of CBW.
DEFUN("eemacs--web-edges", (Value b, Value cbw) -> Value {
    if (!box_p(b)) xsignal1(intern("wrong-type-argument"), b);
    edges(b, cbw);
    return Qnil;
});
// How wide TEXT is in style S.
DEFUN("eemacs--web-text-width", (Value text, Value s) -> Value {
    if (!stringp(text) || !vectorp(s)) xsignal1(intern("wrong-type-argument"), text);
    return width(text, s).value();
});
// B's text and what is in it, as lines; the height they take.
DEFUN("eemacs--web-lines", (Value b, Value cw, Value ch, Value fl, Value ox, Value oy) -> Value {
    if (!box_p(b) || !consp(fl)) xsignal1(intern("wrong-type-argument"), b);
    Lines l(b, cw, ch, fl, ox, oy);
    return l.gather() ? l.run() : lisp(N().l_lines, b, cw, ch, fl, ox, oy);
});

} // EL_INIT

} // namespace eemacs::elisp
