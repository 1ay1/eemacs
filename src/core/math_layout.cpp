#include "math_detail.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace eemacs::core::math {

namespace {

struct Other { std::uint16_t from, to; };
struct Stretch { std::uint16_t glyph, sizes, sizes_n, parts, parts_n; };
struct Part { std::uint16_t glyph; std::int16_t start, end, full, extends; };
struct Kern { std::uint16_t glyph, corner, at, n; };
struct KernStep { std::int16_t below, value; };
struct Composed { std::uint32_t code, letter, accent; };
struct Struck { std::uint32_t code, sign; };

#include "math_glyphs.inc"

[[nodiscard]] int other(std::span<const Other> all, int glyph) noexcept {
    const auto it = std::ranges::lower_bound(all, glyph, {}, [](const Other& o) { return static_cast<int>(o.from); });
    return it != all.end() && it->from == glyph ? it->to : glyph;
}
[[nodiscard]] const Stretch* stretch_of(std::span<const Stretch> all, int glyph) noexcept {
    const auto it = std::ranges::lower_bound(all, glyph, {}, [](const Stretch& s) { return static_cast<int>(s.glyph); });
    return it != all.end() && it->glyph == glyph ? &*it : nullptr;
}

/// How much nearer a script may stand at `height`; corner: 0 above, 1 below.
[[nodiscard]] float kern(int glyph, int corner, float height) noexcept {
    const auto key = [](const Kern& k) { return k.glyph * 2 + k.corner; };
    const auto it = std::ranges::lower_bound(kKerns, glyph * 2 + corner, {}, key);
    if (glyph < 0 || it == std::end(kKerns) || key(*it) != glyph * 2 + corner) return 0;
    for (int i = it->at; i < it->at + it->n; ++i)
        if (height < static_cast<float>(kKernSteps[i].below)) return static_cast<float>(kKernSteps[i].value);
    return 0;
}

/// The space between two atoms, in mu: TeXbook p. 170. Below zero: none in scripts.
constexpr int kBetween[8][8] = {
    //        ord op  bin rel open close punct inner
    /*ord*/   {0,  3, -4, -5, 0, 0, 0, -3},
    /*op*/    {3,  3,  0, -5, 0, 0, 0, -3},
    /*bin*/   {-4, -4, 0, 0, -4, 0, 0, -4},
    /*rel*/   {-5, -5, 0, 0, -5, 0, 0, -5},
    /*open*/  {0,  0,  0, 0, 0, 0, 0, 0},
    /*close*/ {0,  3, -4, -5, 0, 0, 0, -3},
    /*punct*/ {-3, -3, 0, -3, -3, -3, -3, -3},
    /*inner*/ {-3, 3, -4, -5, -3, 0, -3, -3},
};

struct Style {
    int   level = 1;         // 0 display, 1 text, 2 script, 3 scriptscript
    bool  cramped = false;   // superscripts stay low: under a bar, a root
    float size = 1;          // \large

    [[nodiscard]] float scale() const noexcept {
        return size * (level == 2 ? kMath.ScriptPercentScaleDown / 100.0f : level == 3 ? kMath.ScriptScriptPercentScaleDown / 100.0f : 1);
    }
    [[nodiscard]] Style script(bool below) const noexcept { return {level < 2 ? 2 : 3, cramped || below, size}; }
    [[nodiscard]] Style part(bool below) const noexcept { return {std::min(level + 1, 3), cramped || below, size}; }
    [[nodiscard]] Style under() const noexcept { return {level, true, size}; }
};

class Layout {
public:
    explicit Layout(float px) : thin_(std::min(62.0f, 1000 / std::max(px, 1.0f))) {}

    [[nodiscard]] Laid all(const Parsed& f, bool display) {
        const Style st{.level = display ? 0 : 1};
        Box b = lay(f.root, st);
        if (!f.tag.empty()) {
            Box t = lay(f.tag[0], {});
            const float x = b.w + 2000;
            put(b, std::move(t), x, 0);
        }
        return {std::move(b), cut_};
    }

private:
    float thin_;       // the thinnest rule: a pixel
    int   count_ = 0;
    bool  cut_ = false;

    // ── boxes ───────────────────────────────────────────────────────────────

    /// `b` on `to`, its origin at x, y; `to` grows to hold it.
    static void put(Box& to, Box b, float x, float y) {
        to.w = std::max(to.w, x + b.w), to.h = std::max(to.h, b.h + y), to.d = std::max(to.d, b.d - y);
        for (Ink& i : b.ink) i.x += x, i.y += y;
        if (to.ink.empty()) to.ink = std::move(b.ink);
        else to.ink.insert(to.ink.end(), b.ink.begin(), b.ink.end());
    }
    [[nodiscard]] bool room() noexcept { return ++count_ <= kMaxInk || (cut_ = true, false); }

    void rect(Box& to, float x, float y, float w, float h, int colour, bool under = false) {
        if (w <= 0 || h <= 0 || !room()) return;
        to.ink.insert(under ? to.ink.begin() : to.ink.end(), {.what = Ink::rect, .colour = colour, .x = x, .y = y, .a = w, .b = h});
    }
    void stroke(Box& to, float x, float y, float dx, float dy, float thick, int colour) {
        if (room()) to.ink.push_back({.what = Ink::stroke, .colour = colour, .x = x, .y = y, .a = dx, .b = dy, .scale = thick});
    }
    void letter(Box& to, int g, float x, float y, float scale, int colour, bool bold = false) {
        if (room() && kGlyphs[g].path[0]) to.ink.push_back({.what = Ink::letter, .bold = bold, .glyph = g, .colour = colour, .x = x, .y = y, .scale = scale});
    }
    [[nodiscard]] Box sign(int g, float s, int colour, bool bold = false) {
        const Glyph& q = kGlyphs[g];
        Box b{.w = q.advance * s, .h = q.top * s, .d = -q.bottom * s, .italic = q.italic * s, .glyph = g};
        letter(b, g, 0, 0, s, colour, bold);
        return b;
    }
    [[nodiscard]] float rule(float s, float units = kMath.FractionRuleThickness) const noexcept { return std::max(units * s, thin_); }
    [[nodiscard]] static float axis(Style st) noexcept { return kMath.AxisHeight * st.scale(); }

    // ── signs that grow ─────────────────────────────────────────────────────

    /// The sign `g`, at least `need` long (up, or across), its ink's lower left corner at 0, 0.
    [[nodiscard]] Box grown(int g, float need, bool across, float s, int colour) {
        const auto extent = [&](int i) { const Glyph& q = kGlyphs[i]; return static_cast<float>(across ? q.right - q.left : q.top - q.bottom) * s; };
        const Stretch* all = stretch_of(across ? std::span<const Stretch>(kWide) : std::span<const Stretch>(kTall), g);
        int best = g;
        if (all && extent(g) < need * 0.98f) {
            for (int i = 0; i < all->sizes_n && extent(best) < need * 0.98f; ++i) best = kSizes[all->sizes + i];
            const bool loose = across && extent(best) > need * 1.08f + 60 * s;
            if (all->parts_n && (extent(best) < need * 0.98f || loose)) {
                Box b = joined(*all, need, across, s, colour);
                if (!loose || (across ? b.w : b.h) < extent(best)) return b;
            }
        }
        const Glyph& q = kGlyphs[best];
        Box b{.w = across ? extent(best) : q.advance * s, .h = (q.top - q.bottom) * s};
        letter(b, best, across ? -q.left * s : 0, -q.bottom * s, s, colour);
        return b;
    }

    /// One put together of its pieces. Those that repeat are plain bars: one of them, stretched, fills
    /// the gap, and as nothing overlaps no edge is drawn twice (it would look darker).
    [[nodiscard]] Box joined(const Stretch& all, float need, bool across, float s, int colour) {
        const std::span<const Part> parts(kParts + all.parts, all.parts_n);
        const float want = need / s;
        const auto length = [&](const Part& p) { const Glyph& q = kGlyphs[p.glyph]; return static_cast<float>(across ? q.right - q.left : q.top - q.bottom); };
        float gap = want, bars = 0;
        for (const Part& p : parts) (p.extends ? bars : gap) += p.extends ? 1 : -length(p);
        if (bars > 0 && gap > 0) {
            Box b;
            float at = 0, low = 1e9f;
            for (const Part& p : parts) {
                const Glyph& q = kGlyphs[p.glyph];
                const float by = p.extends ? gap / bars / length(p) : 1, start = (at - static_cast<float>(across ? q.left : q.bottom) * by) * s;
                const auto before = b.ink.size();
                letter(b, p.glyph, across ? start : 0, across ? 0 : start, s, colour);
                if (b.ink.size() > before) (across ? b.ink.back().wide : b.ink.back().tall) = by, b.ink.back().joined = before > 0;
                at += length(p) * by, low = std::min(low, q.bottom * s);
                if (across) b.h = std::max(b.h, q.top * s);
                else b.w = std::max(b.w, q.advance * s);
            }
            if (!across) return b.h = at * s, b;
            for (Ink& i : b.ink) i.y -= low;   // stand on 0
            b.w = at * s, b.h -= low;
            return b;
        }
        // too short for a bar: the ends slide over each other
        float once = kMinOverlap, again = 0;
        for (const Part& p : parts) (p.extends ? again : once) += static_cast<float>(p.full - kMinOverlap);
        const int n = again > 0 ? std::clamp(static_cast<int>(std::ceil((want - once) / again)), 0, 2000) : 0;
        std::vector<const Part*> row;
        for (const Part& p : parts) row.insert(row.end(), p.extends ? static_cast<std::size_t>(n) : 1, &p);
        if (row.empty()) row.push_back(parts.data());
        const float spare = std::max(0.0f, once + again * static_cast<float>(n) - want) / std::max(1.0f, static_cast<float>(row.size()) - 1);   // more overlap at each joint
        Box b;
        float at = 0;
        for (std::size_t i = 0; i < row.size(); ++i) {
            const Glyph& q = kGlyphs[row[i]->glyph];
            if (i) {
                const float most = static_cast<float>(std::min({row[i - 1]->end, row[i]->start, row[i]->full}));
                at -= std::clamp(kMinOverlap + spare, static_cast<float>(kMinOverlap), std::max(most, static_cast<float>(kMinOverlap)));
            }
            if (across) letter(b, row[i]->glyph, (at - q.left) * s, 0, s, colour), b.h = std::max(b.h, q.top * s), b.w = (at + row[i]->full) * s;
            else letter(b, row[i]->glyph, 0, (at - q.bottom) * s, s, colour), b.w = std::max(b.w, q.advance * s), b.h = (at + row[i]->full) * s;
            at += row[i]->full;
        }
        for (std::size_t i = 1; i < b.ink.size(); ++i) b.ink[i].joined = true;
        if (across) {   // stand on 0
            float low = 1e9f;
            for (const Part* p : row) low = std::min(low, static_cast<float>(kGlyphs[p->glyph].bottom) * s);
            for (Ink& i : b.ink) i.y -= low;
            b.h -= low;
        }
        return b;
    }

    /// A delimiter `need` tall about the axis; none: the little space TeX leaves for it.
    [[nodiscard]] Box delimiter(char32_t code, float need, Style st, int colour) {
        int g = code ? glyph_of(code) : -1;
        if ((code == 0x27EE || code == 0x27EF) && need > 1000 * st.scale()) g = glyph_of(code == 0x27EE ? U'(' : U')');   // it has no larger ones
        if (g < 0) return {.w = 120 * st.scale()};
        Box b = grown(g, need, false, st.scale(), colour), out;
        const float low = axis(st) - b.h / 2;
        put(out, std::move(b), 0, low);
        return out;
    }
    /// How tall what stands around `b` is (TeXbook p. 152).
    [[nodiscard]] static float around(const Box& b, Style st) noexcept {
        const float reach = 2 * std::max(b.h - axis(st), b.d + axis(st));
        return std::max(reach * 0.901f, reach - 500 * st.size);
    }

    // ── a row ───────────────────────────────────────────────────────────────

    [[nodiscard]] Box row(const Node& n, Style st) {
        std::vector<Atom> atoms;
        atoms.reserve(n.kids.size());
        std::size_t last = n.kids.size();   // the atom before
        for (std::size_t i = 0; i < n.kids.size(); ++i) {   // a sign with nothing at one side of it joins nothing
            Atom a = n.kids[i].atom;
            atoms.push_back(a);
            if (a == Atom::none) continue;
            const Atom p = last < i ? atoms[last] : Atom::open;
            if (a == Atom::bin && (p == Atom::bin || p == Atom::op || p == Atom::rel || p == Atom::open || p == Atom::punct)) atoms[i] = Atom::ord;
            if (p == Atom::bin && (a == Atom::rel || a == Atom::close || a == Atom::punct)) atoms[last] = Atom::ord;
            last = i;
        }
        if (last < atoms.size() && atoms[last] == Atom::bin) atoms[last] = Atom::ord;

        Box out;
        float x = 0;
        Atom before = Atom::none;
        const bool words = n.kind == Kind::text;
        for (std::size_t i = 0; i < n.kids.size(); ++i) {
            const Node& k = n.kids[i];
            if (k.kind == Kind::style) { st.level = k.n; continue; }
            if (k.kind == Kind::size) { st.size = k.x; continue; }
            if (k.kind == Kind::space) { x += k.x * st.scale(); continue; }
            if (atoms[i] != Atom::none) {
                if (before != Atom::none && !words) {
                    const int mu = kBetween[static_cast<int>(before)][static_cast<int>(atoms[i])];
                    if (mu > 0 || st.level < 2) x += static_cast<float>(std::abs(mu)) * 1000 / 18 * st.scale();
                }
                before = atoms[i];
            }
            Box b = lay(k, st);
            if (n.kids.size() == 1) return b;
            const float w = b.w + (words && i + 1 < n.kids.size() ? 0 : b.italic);
            put(out, std::move(b), x, 0);
            x += w;
            if (cut_) break;
        }
        out.w = x;
        return out;
    }

    // ── each kind ───────────────────────────────────────────────────────────

    [[nodiscard]] Box lay(const Node& n, Style st) {
        const float s = st.scale();
        if (cut_) return {};
        switch (n.kind) {
            case Kind::list: case Kind::text: return row(n, st);
            case Kind::symbol: return symbol(n, st);
            case Kind::space: return {.w = n.x * s};
            case Kind::style: case Kind::size: return {};
            case Kind::scripts: return scripts(n, st);
            case Kind::fraction: return fraction(n, st);
            case Kind::root: return root(n, st);
            case Kind::fenced: return fenced(n, st);
            case Kind::fence: return delimiter(n.code, n.x * s, st, n.colour);
            case Kind::accent: return accent(n, st);
            case Kind::line: {
                Box b = lay(n.kids[0], n.flag ? st : st.under());
                b.w += b.italic, b.italic = 0, b.glyph = -1;
                const float t = rule(s);
                if (n.flag) {
                    b.d += 120 * s + t;   // as TeX has it: the font would have it further off
                    rect(b, 0, -b.d, b.w, t, n.colour);
                    b.d += kMath.UnderbarExtraDescender * s;
                } else {
                    b.h += 120 * s + t;
                    rect(b, 0, b.h - t, b.w, t, n.colour);
                    b.h += kMath.OverbarExtraAscender * s;
                }
                return b;
            }
            case Kind::brace: return brace(n, st);
            case Kind::arrow: return arrow(n, st);
            case Kind::stack: {
                Box b = lay(n.kids[0], st);
                b.w += b.italic, b.italic = 0;
                return stacked(std::move(b), n.has_sup ? &n.kids[1] : nullptr, n.has_sub ? &n.kids[2] : nullptr, st);
            }
            case Kind::framed: return framed(n, st);
            case Kind::phantom: {
                Box b = lay(n.kids[0], st);
                b.w += b.italic, b.italic = 0, b.glyph = -1;
                if (n.n & 1) b.ink.clear();
                if (n.n & 2) b.w = 0;
                if (n.n & 4) b.h = 0;
                if (n.n & 8) b.d = 0;
                return b;
            }
            case Kind::lap: {
                Box b = lay(n.kids[0], st), out;
                const float w = b.w + b.italic;
                put(out, std::move(b), n.n < 0 ? -w : n.n == 0 ? -w / 2 : 0, 0);
                out.w = 0;
                return out;
            }
            case Kind::raised: {
                Box b = lay(n.kids[0], st), out{.h = -1e9f, .d = -1e9f};
                put(out, std::move(b), 0, n.x * s);
                return out;
            }
            case Kind::rule: {
                Box b{.w = n.x * s, .h = (n.y + n.z) * s, .d = -n.z * s};
                rect(b, 0, n.z * s, b.w, n.y * s, n.colour);
                return b;
            }
            case Kind::negated: {
                Box b = lay(n.kids[0], st);
                const int g = glyph_of(0x338);
                const Glyph& q = kGlyphs[g];
                letter(b, g, (b.w + b.italic) / 2 - (q.left + q.right) * s / 2, (b.h - b.d) / 2 - (q.top + q.bottom) * s / 2, s, n.colour);
                b.h = std::max(b.h, 700 * s), b.d = std::max(b.d, 170 * s), b.glyph = -1;
                return b;
            }
            case Kind::choice: return lay(n.kids[static_cast<std::size_t>(std::clamp(st.level, 0, 3))], st);
            case Kind::table: return table(n, st);
            case Kind::missing: {
                Box b{.w = 600 * s, .h = 680 * s};
                const float t = rule(s, 50), x = 60 * s, w = 480 * s, h = b.h;
                rect(b, x, 0, w, t, n.colour), rect(b, x, h - t, w, t, n.colour), rect(b, x, 0, t, h, n.colour), rect(b, x + w - t, 0, t, h, n.colour);
                return b;
            }
        }
        return {};
    }

    [[nodiscard]] Box symbol(const Node& n, Style st) {
        const float s = st.scale();
        if (!n.big) return sign(st.level < 2 ? n.glyph : other(kScript, n.glyph), s, n.colour, n.bold);
        int g = n.glyph;
        if (const Stretch* all = stretch_of(kTall, g); all && st.level == 0 && all->sizes_n > 1) g = kSizes[all->sizes + 1];
        Box b = sign(g, s, n.colour, n.bold), out;
        const float back = b.italic, up = axis(st) - (b.h - b.d) / 2, h = b.h + up, d = b.d - up;
        put(out, std::move(b), 0, up);
        out.h = h, out.d = d, out.back = back;
        return out;
    }

    /// `base` with small ones centred over and under it.
    [[nodiscard]] Box stacked(Box base, const Node* above, const Node* below, Style st) {
        const float s = st.scale(), slant = base.back / 2, h = base.h, d = base.d;
        Box up = above ? lay(*above, st.script(false)) : Box{}, low = below ? lay(*below, st.script(true)) : Box{};
        up.w += up.italic, low.w += low.italic;
        const float mid = base.w / 2, left = std::min({0.0f, mid + slant - up.w / 2, mid - slant - low.w / 2});
        const float right = std::max({base.w, mid + slant + up.w / 2, mid - slant + low.w / 2});
        Box out{.h = h, .d = d};
        put(out, std::move(base), -left, 0);
        if (above) {
            const float y = h + std::max(kMath.UpperLimitGapMin * s + up.d, kMath.UpperLimitBaselineRiseMin * s);
            put(out, std::move(up), mid + slant - up.w / 2 - left, y);
        }
        if (below) {
            const float y = d + std::max(kMath.LowerLimitGapMin * s + low.h, kMath.LowerLimitBaselineDropMin * s);
            put(out, std::move(low), mid - slant - low.w / 2 - left, -y);
        }
        out.w = right - left;
        return out;
    }

    [[nodiscard]] Box scripts(const Node& n, Style st) {
        const Node& nucleus = n.kids[0];
        const float s = st.scale();
        Box b = lay(nucleus, st);
        if (nucleus.limits == Limits::always || (nucleus.limits == Limits::display && st.level == 0))
            return stacked(std::move(b), n.has_sup ? &n.kids[2] : nullptr, n.has_sub ? &n.kids[1] : nullptr, st);
        Box sup = n.has_sup ? lay(n.kids[2], st.script(false)) : Box{}, sub = n.has_sub ? lay(n.kids[1], st.script(true)) : Box{};
        sup.w += sup.italic, sub.w += sub.italic;
        const int g = b.glyph;
        // beside a letter they stand at their usual heights, beside anything else by its corners
        float u = g >= 0 ? 0 : b.h - kMath.SuperscriptBaselineDropMax * s, v = g >= 0 ? 0 : b.d + kMath.SubscriptBaselineDropMin * s;
        u = std::max({u, (st.cramped ? kMath.SuperscriptShiftUpCramped : kMath.SuperscriptShiftUp) * s, sup.d + kMath.SuperscriptBottomMin * s});
        v = std::max({v, kMath.SubscriptShiftDown * s, sub.h - kMath.SubscriptTopMax * s});
        if (n.has_sup && n.has_sub) {
            const float gap = (u - sup.d) - (sub.h - v);
            if (gap < kMath.SubSuperscriptGapMin * s) {
                v += kMath.SubSuperscriptGapMin * s - gap;
                const float rise = kMath.SuperscriptBottomMaxWithSubscript * s - (u - sup.d);
                if (rise > 0) u += rise, v -= rise;
            }
        }
        const float w = b.w, italic = b.italic, back = b.back, h = b.h, d = b.d;
        Box out;
        put(out, std::move(b), 0, 0);
        float right = w + (n.has_sup || !n.has_sub ? italic : 0);
        if (n.has_sup) {
            const float x = w + italic + std::max(kern(g, 0, (u - sup.d) / s), kern(g, 0, h / s)) * s;
            right = std::max(right, x + sup.w + kMath.SpaceAfterScript * s);
            put(out, std::move(sup), x, u);
        }
        if (n.has_sub) {
            const float x = w - back + std::max(kern(g, 1, (sub.h - v) / s), kern(g, 1, -d / s)) * s;
            right = std::max(right, x + sub.w + kMath.SpaceAfterScript * s);
            put(out, std::move(sub), x, -v);
        }
        out.w = right;
        return out;
    }

    [[nodiscard]] Box fraction(const Node& n, Style st) {
        if (n.n >= 0) st.level = n.n;
        const float s = st.scale(), a = axis(st);
        const bool display = st.level == 0;
        Box num = lay(n.kids[0], st.part(false)), den = lay(n.kids[1], st.part(true));
        num.w += num.italic, den.w += den.italic;
        if (n.flag) num.h = std::max(num.h, 850 * s), num.d = std::max(num.d, 350 * s), den.h = std::max(den.h, 700 * s);
        const float t = n.x < 0 ? rule(s) : n.x > 0 ? rule(1, n.x) : 0;
        float u = 0, v = 0;
        if (t > 0) {
            // beside words the font would have them far from the bar: there, Computer Modern's heights
            u = display ? kMath.FractionNumeratorDisplayStyleShiftUp * s : 400 * s, v = display ? kMath.FractionDenominatorDisplayStyleShiftDown * s : 350 * s;
            const float gap = (display ? kMath.FractionNumDisplayStyleGapMin : 90) * s;
            u = std::max(u, a + t / 2 + gap + num.d), v = std::max(v, den.h + gap - (a - t / 2));
        } else {
            u = (display ? 677 : 444) * s, v = (display ? 686 : 345) * s;
            const float gap = (display ? kMath.StackDisplayStyleGapMin : kMath.StackGapMin) * s, is = (u - num.d) - (den.h - v);
            if (is < gap) u += (gap - is) / 2, v += (gap - is) / 2;
        }
        const float w = std::max(num.w, den.w);
        const auto at = [&](float of) { return (w - of) * (1 + n.y) / 2; };
        Box mid;
        const float nx = at(num.w), dx = (w - den.w) / 2;
        put(mid, std::move(num), nx, u), put(mid, std::move(den), dx, -v);
        if (t > 0) rect(mid, 0, a - t / 2, w, t, n.colour);
        mid.w = w;
        const float need = n.code || n.code2 ? std::max((display ? 2390 : 1010) * s, around(mid, st)) : 0;
        Box out = delimiter(n.code, need, st, n.colour), close = delimiter(n.code2, need, st, n.colour);
        const float x = out.w;
        put(out, std::move(mid), x, 0);
        put(out, std::move(close), x + w, 0);
        return out;
    }

    [[nodiscard]] Box root(const Node& n, Style st) {
        const float s = st.scale(), t = kMath.RadicalRuleThickness * s;
        Box b = lay(n.kids[0], st.under());
        b.w += b.italic;
        b.h = std::max(b.h, 430 * s), b.d = std::max(b.d, 0.0f);
        float gap = (st.level == 0 ? kMath.RadicalDisplayStyleVerticalGap : kMath.RadicalVerticalGap) * s;
        Box r = grown(glyph_of(0x221A), b.h + b.d + gap + t, false, s, n.colour);
        gap += std::max(0.0f, r.h - (b.h + b.d + gap + t)) / 2;
        const float top = b.h + gap + t, low = top - r.h, rw = r.w, rh = r.h, bw = b.w;
        Box out;
        float x = 0;
        if (n.flag) {
            Box deg = lay(n.kids[1], {3, st.cramped, st.size});
            deg.w += deg.italic;
            x = std::max(0.0f, kMath.RadicalKernBeforeDegree * s + deg.w + kMath.RadicalKernAfterDegree * s);
            // over the hook of a small one, which is wide for its height
            const float dx = x - kMath.RadicalKernAfterDegree * s - deg.w, dy = low + rh * (rh < 1300 * s ? 0.62f : kMath.RadicalDegreeBottomRaisePercent / 100.0f) + deg.d;
            put(out, std::move(deg), dx, dy);
        }
        put(out, std::move(r), x, low);
        put(out, std::move(b), x + rw, 0);
        rect(out, x + rw - 10 * s, top - t, bw + 40 * s, t, n.colour);
        out.w = x + rw + bw + 40 * s, out.h = std::max(out.h, top + kMath.RadicalExtraAscender * s);
        return out;
    }

    [[nodiscard]] Box fenced(const Node& n, Style st) {
        std::vector<Box> parts;
        Box all;
        for (const Node& k : n.kids) {
            parts.push_back(k.kind == Kind::fence ? Box{} : lay(k, st));
            all.h = std::max(all.h, parts.back().h), all.d = std::max(all.d, parts.back().d);
        }
        const float need = around(all, st);
        Box out = delimiter(n.code, need, st, n.colour);
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (n.kids[i].kind == Kind::fence) parts[i] = delimiter(n.kids[i].code, need, st, n.kids[i].colour);
            const float x = out.w, w = parts[i].w + parts[i].italic;
            put(out, std::move(parts[i]), x, 0);
            out.w = x + w;
        }
        const float x = out.w;
        put(out, delimiter(n.code2, need, st, n.colour), x, 0);
        return out;
    }

    [[nodiscard]] Box accent(const Node& n, Style st) {
        const float s = st.scale();
        Box b = lay(n.kids[0], st.under());
        int mark = glyph_of(n.code);
        if (mark < 0) return b;
        const bool one = b.glyph >= 0 && b.ink.size() == 1;
        if (one && n.code < 0x327)   // an i under an accent has no dot
            if (const int bare = other(kDotless, n.kids[0].kids.empty() ? b.glyph : n.kids[0].kids[0].glyph); bare >= 0 && bare != b.glyph && kGlyphs[bare].code == 0) b.ink[0].glyph = b.glyph = bare, b.h = kGlyphs[bare].top * b.ink[0].scale;
        const float w = b.w + b.italic;
        if (n.flag)
            if (const Stretch* all = stretch_of(kWide, mark))
                for (int i = 0; i < all->sizes_n; ++i)
                    if (const int g = kSizes[all->sizes + i]; static_cast<float>(kGlyphs[g].right - kGlyphs[g].left) * s <= w * 1.05f) mark = g;
        const Glyph& q = kGlyphs[mark];
        const float to = one && kGlyphs[b.glyph].accent != kNoAccent ? kGlyphs[b.glyph].accent * s : one ? (kGlyphs[b.glyph].left + kGlyphs[b.glyph].right) * s / 2 : w / 2;
        const float from = (q.accent != kNoAccent ? static_cast<float>(q.accent) : (q.left + q.right) / 2.0f) * s;
        const bool under = q.top <= 0;
        const float y = under ? 0 : std::max(0.0f, b.h - kMath.AccentBaseHeight * s);
        letter(b, mark, to - from, y, s, n.colour);
        b.h = std::max(b.h, y + q.top * s), b.d = std::max(b.d, -q.bottom * s);
        return b;
    }

    [[nodiscard]] Box brace(const Node& n, Style st) {
        const float s = st.scale(), gap = (n.limits == Limits::always ? 100 : 70) * s;
        Box b = lay(n.kids[0], n.flag ? st : st.under()), out;
        const float w = b.w + b.italic, h = b.h, d = b.d;
        const int g = glyph_of(n.code);
        if (g < 0) return b;
        Box over = grown(g, std::max(w, 300 * s), true, s, n.colour);
        const float all = std::max(w, over.w), ow = over.w, oh = over.h;
        put(out, std::move(b), (all - w) / 2, 0);
        put(out, std::move(over), (all - ow) / 2, n.flag ? -d - gap - oh : h + gap);
        out.w = all;
        return out;
    }

    [[nodiscard]] Box arrow(const Node& n, Style st) {
        const float s = st.scale(), a = axis(st);
        Box up = lay(n.kids[0], st.script(false)), low = lay(n.kids[1], st.script(true)), out;
        up.w += up.italic, low.w += low.italic;
        const float w = std::max(std::max(up.w, low.w) + 800 * s, 1000 * s);
        float half = 40 * s;   // how far from the axis the shaft reaches
        const auto shaft = [&](char32_t c, float from, float wide, float y) {
            Box b = grown(glyph_of(c), wide, true, s, n.colour);
            const float bw = b.w, bh = b.h;
            put(out, std::move(b), from + (wide - bw) / 2, y - bh / 2);
        };
        switch (n.code) {
            case U'=':
                half = 136 * s;
                rect(out, 0, a - half, w, rule(s), n.colour), rect(out, 0, a + half - rule(s), w, rule(s), n.colour);
                out.h = a + half;
                break;
            case 0x21CC: case 0x21CB: case 0x21C4: {
                const bool barbs = n.code != 0x21C4, right = n.code != 0x21CB;
                half = 230 * s;
                shaft(barbs ? (right ? 0x21C0 : 0x21BC) : 0x2192, 0, w, a + (barbs ? 160 : 200) * s), shaft(barbs ? (right ? 0x21BD : 0x21C1) : 0x2190, 0, w, a - (barbs ? 160 : 200) * s);
                if (!barbs) half = 330 * s;
                break;
            }
            case 0x21A0: shaft(0x2192, 0, w, a), shaft(0x2192, 0, w - 170 * s, a); break;
            case 0x219E: shaft(0x2190, 0, w, a), shaft(0x2190, 170 * s, w - 170 * s, a); break;
            case 0x21D2: case 0x21D0: case 0x21D4: half = 150 * s; [[fallthrough]];
            case 0x21C0: case 0x21C1: case 0x21BC: case 0x21BD: {   // a half arrow's shaft is the axis, not its middle
                Box b = grown(glyph_of(n.code), w, true, s, n.colour);
                const float y = n.code >= 0x21D0 ? a - b.h / 2 : n.code == 0x21C0 || n.code == 0x21BC ? a - 34 * s : a + 34 * s - b.h;
                put(out, std::move(b), 0, y);
                break;
            }
            default: shaft(n.code, 0, w, a);
        }
        const float gap = 100 * s, ux = (w - up.w) / 2, lx = (w - low.w) / 2, uy = a + half + gap + up.d, ly = a - half - gap - low.h;
        if (!up.ink.empty()) put(out, std::move(up), ux, uy);
        if (!low.ink.empty()) put(out, std::move(low), lx, ly);
        out.w = std::max(out.w, w);
        return out;
    }

    [[nodiscard]] Box framed(const Node& n, Style st) {
        const float s = st.scale();
        Box b = lay(n.kids[0], st), out;
        b.w += b.italic, b.italic = 0, b.glyph = -1;
        if (n.n & (kBox | kGround)) {
            const float t = n.n & kBox ? rule(s, 40) : 0, pad = 300 * s + t, w = b.w + 2 * pad, h = b.h + pad, d = b.d + pad;
            put(out, std::move(b), pad, 0);
            out.w = w, out.h = h, out.d = d;
            if (t > 0) rect(out, 0, -d, w, t, n.colour), rect(out, 0, h - t, w, t, n.colour), rect(out, 0, -d, t, h + d, n.colour), rect(out, w - t, -d, t, h + d, n.colour);
            if (n.n & kGround && n.colour2 >= 0) rect(out, 0, -d, w, h + d, n.colour2, true);
            return out;
        }
        const float t = rule(s, 50), more = 90 * s, y0 = -b.d - more, y1 = b.h + more;
        if (n.n & kCancel) stroke(b, 0, y0, b.w, y1 - y0, t, n.colour);
        if (n.n & kBackCancel) stroke(b, 0, y1, b.w, y0 - y1, t, n.colour);
        if (n.n & kStrike) rect(b, 0, 230 * s, b.w, t, n.colour);
        if (n.n & (kCancel | kBackCancel)) b.h += more, b.d += more;
        return b;
    }

    // ── tables ──────────────────────────────────────────────────────────────

    [[nodiscard]] Box table(const Node& n, Style st) {
        const Table& t = *n.table;
        Style in = st;
        if (t.level >= 0) in.level = st.level >= 2 ? std::max(st.level, t.level) : t.level;
        const float s = st.scale(), line = rule(s, 50), strut_h = 840 * t.stretch * s, strut_d = 360 * t.stretch * s;
        const std::size_t cols = t.columns.size() - 1;
        struct Laid_row { std::vector<Box> cells; Box tag; float h = 0, d = 0, y = 0; };
        std::vector<Laid_row> rows;
        std::vector<float> wide(cols, 0.0f);
        float tag = 0;
        for (const Row& r : t.rows) {
            Laid_row& l = rows.emplace_back();
            if (r.cells.empty()) continue;
            l.h = strut_h, l.d = strut_d + std::max(0.0f, r.gap * s);
            for (std::size_t i = 0; i < r.cells.size() && i < cols; ++i) {
                Box b = lay(r.cells[i], in);
                b.w += b.italic;
                l.h = std::max(l.h, b.h), l.d = std::max(l.d, b.d), wide[i] = std::max(wide[i], b.w);
                l.cells.push_back(std::move(b));
            }
            if (!r.tag.empty()) l.tag = lay(r.tag[0], {.size = st.size}), tag = std::max(tag, l.tag.w);
            l.d += t.jot * s + std::min(0.0f, r.gap * s);
            if (cut_) break;
        }
        if (!rows.empty() && !t.rows[rows.size() - 1].cells.empty()) rows.back().d -= t.jot * s;
        float down = 0;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            down += rows[i].h + static_cast<float>(t.rows[i].lines > 1 ? (t.rows[i].lines - 1) * 200 : 0) * s;
            rows[i].y = down;
            down += rows[i].d;
        }
        const float top = axis(st) + down / 2;

        std::vector<float> at(cols, 0.0f);
        float x = 0;
        Box grid;
        const auto rules = [&](const Column& c, float mid) {
            const float all = static_cast<float>(c.lines - 1) * 200 * s;
            for (int k = 0; k < std::min(c.lines, 20); ++k) {
                const float lx = mid - all / 2 + static_cast<float>(k) * 200 * s - line / 2;
                if (!c.dashed) rect(grid, lx, top - down, line, down, n.colour);
                else for (float y = 0; y < down && !cut_; y += 400 * s) rect(grid, lx, top - std::min(y + 200 * s, down), line, std::min(200 * s, down - y), n.colour);
            }
        };
        for (std::size_t i = 0; i < cols; ++i) {
            const Column& c = t.columns[i];
            const float gap = c.before * s;
            rules(c, i == 0 ? line / 2 : x + gap / 2);
            x += gap;
            at[i] = x, x += wide[i];
        }
        x += t.columns[cols].before * s;
        rules(t.columns[cols], x - line / 2);
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const Row& r = t.rows[i];
            for (int k = 0; k < std::min(r.lines, 20); ++k) {
                const float y = top - (rows[i].y - rows[i].h) + static_cast<float>(k * 200) * s - line / 2;
                if (!r.dashed) rect(grid, 0, y, x, line, n.colour);
                else for (float lx = 0; lx < x && !cut_; lx += 400 * s) rect(grid, lx, y, std::min(200 * s, x - lx), line, n.colour);
            }
            for (std::size_t k = 0; k < rows[i].cells.size(); ++k) {
                Box& b = rows[i].cells[k];
                const char align = t.columns[k].align;
                const float free = wide[k] - b.w;
                put(grid, std::move(b), at[k] + (align == 'r' ? free : align == 'c' ? free / 2 : 0), top - rows[i].y);
            }
        }
        grid.w = x, grid.h = std::max(top, 0.0f), grid.d = std::max(down - top, 0.0f);
        if (t.left || t.right) {
            const float need = around(grid, st);
            Box out = delimiter(t.left, need, st, n.colour);
            const float pad = 80 * s, w = out.w + pad;
            put(out, std::move(grid), w, 0);
            put(out, delimiter(t.right, need, st, n.colour), w + x + (t.right ? pad : 0), 0);
            return out;
        }
        if (tag > 0) {
            for (Laid_row& r : rows) {
                const float w = r.tag.w;
                if (w > 0) put(grid, std::move(r.tag), x + 2000 * s + tag - w, top - r.y);
            }
        }
        return grid;
    }
};

} // namespace

const Glyph& glyph(int i) noexcept { return kGlyphs[i]; }
int glyph_of(char32_t code) noexcept {
    const auto all = std::span(kGlyphs).first(kCoded);
    const auto it = std::ranges::lower_bound(all, static_cast<std::uint32_t>(code), {}, &Glyph::code);
    return it != all.end() && it->code == code ? static_cast<int>(it - all.begin()) : -1;
}
int roundhand(int g) noexcept { return other(kRoundhand, g); }
int small_form(int g) noexcept { return other(kSmall, g); }
Pair composed(char32_t code) noexcept {
    const auto it = std::ranges::lower_bound(kComposed, static_cast<std::uint32_t>(code), {}, &Composed::code);
    return it != std::end(kComposed) && it->code == code ? Pair{it->letter, it->accent} : Pair{};
}
char32_t struck(char32_t code) noexcept {
    const auto it = std::ranges::lower_bound(kStruck, static_cast<std::uint32_t>(code), {}, &Struck::code);
    return it != std::end(kStruck) && it->code == code ? it->sign : 0;
}

Laid lay_out(const Parsed& formula, bool display, float px) { return Layout(px).all(formula, display); }

} // namespace eemacs::core::math
