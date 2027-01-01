// core › DocPage: a document's blocks set for a width.

#include <eemacs/gui/core/doc_page.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>

#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace {

namespace md = eemacs::core::markdown;
using K = md::Block::Kind;
using Ink = DocPage::Ink;
using mayag::dsl::Icon;

[[nodiscard]] Ink ink(mayag::var::Token t) { return Ink(t); }
[[nodiscard]] bool trail(char c) noexcept { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

/// May a line end after the letter that starts at `i`? (Chinese, Japanese and
/// Korean have no spaces to end it at.)
[[nodiscard]] bool wide(std::string_view s, std::size_t i) noexcept {
    const auto c = static_cast<unsigned char>(s[i]);
    return c >= 0xE3 && c <= 0xED && !(c == 0xE3 && i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0x80);
}

class Setter {
public:
    Setter(const Ctx& c, const DocPage::Options& o) : c_(c), o_(o), l_(o.look), body_(o.compact ? o.look.ui : o.look.ui + 1.5f), lead_(o.compact ? 1.42f : 1.55f) {}

    [[nodiscard]] DocPage all(const std::vector<md::Block>& doc) {
        p_.width = o_.column;
        std::vector<char> shut(doc.size(), 0);   // folds that are closed, or in one
        float y = 0;
        const md::Block* last = nullptr;
        int fold = 0;
        for (std::size_t i = 0; i < doc.size(); ++i) {
            const auto& b = doc[i];
            const bool hidden = b.fold >= 0 && shut[static_cast<std::size_t>(b.fold)];
            bool open = false;
            if (b.kind == K::fold) {
                open = b.open != (o_.folds && o_.folds->contains(fold));
                shut[i] = hidden || !open;
                ++fold;
            }
            if (hidden) continue;
            const float above = last ? air(*last, b) : 0.0f;
            auto& part = p_.parts.emplace_back();
            part.line = b.line;
            part.run = count(p_.runs);
            part.box = count(p_.boxes);
            part.pic = count(p_.pics);
            part.sign = count(p_.signs);
            const bool goes_on = last && b.quote > 0 && last->quote > 0 && last->alert == b.alert && last->outer == b.outer;
            y += above;
            part.top = y;
            for (const auto& n : b.names) p_.anchors.emplace(n, y);
            if (!b.anchor.empty()) p_.anchors.emplace(b.anchor, y);
            if (b.kind == K::fold) {
                part.fold = fold - 1;
                y = summary(b, open, y);
            } else y = block(b, y, goes_on ? last->quote : 0, above);
            p_.parts.back().bottom = y;
            p_.words += '\n';
            last = &b;
        }
        p_.height = y;
        DocPage::Part end;
        end.line = p_.parts.empty() ? 0 : p_.parts.back().line + 1;
        end.top = end.bottom = y;
        end.run = count(p_.runs);
        end.box = count(p_.boxes);
        end.pic = count(p_.pics);
        end.sign = count(p_.signs);
        p_.parts.push_back(std::move(end));
        return std::move(p_);
    }

private:
    const Ctx&              c_;
    const DocPage::Options& o_;
    const Look&             l_;
    float                   body_, lead_;
    DocPage                 p_;

    [[nodiscard]] static std::uint32_t count(const auto& v) { return static_cast<std::uint32_t>(v.size()); }

    // ── the room between blocks, and beside them ──
    [[nodiscard]] float air(const md::Block& a, const md::Block& b) const {
        const bool small = o_.compact;
        if (b.kind == K::heading) return small ? 10.0f : b.level <= 2 ? 28.0f : 22.0f;
        if (a.kind == K::item && b.kind == K::item && a.quote == b.quote) return b.loose && !small ? 9.0f : small ? 2.0f : 4.0f;
        if (a.kind == K::heading) return small ? 6.0f : 12.0f;
        return small ? 8.0f : 14.0f;
    }
    [[nodiscard]] float item_in(int level) const { return (o_.compact ? 2.0f : 8.0f) + (o_.compact ? 16.0f : 22.0f) * static_cast<float>(level); }
    [[nodiscard]] float item_mark() const { return o_.compact ? 18.0f : 24.0f; }

    // ── words ──
    struct Style {
        float px = 14;
        Ink   ink{};
        bool  mono = false, semi = false, bold = false, italic = false, strike = false, under = false, mark = false, chip = false;
        int   lift = 0, link = -1;
        friend bool operator==(const Style&, const Style&) = default;
    };
    struct Bit {              // letters of one style, or a picture, that no line ends in
        int           style = 0;
        std::uint32_t at = 0, len = 0;
        float         w = 0, bare = 0;        // with and without the space it ends in
        int           pic = -1;
        bool          ends = false;           // a line may end after it
        bool          brk = false;            // ...and does
    };
    struct Words {
        std::vector<Style>        styles;
        std::vector<Bit>          bits;
        std::vector<DocPage::Pic> pics;       // r: only its size
        std::vector<float>        stand;      // a picture's height over the line, -1: all of it
        std::vector<char>         lone;       // a formula on lines of its own
    };
    [[nodiscard]] mayag::TextStyle type(const Style& s) const {
        DocPage::Run r;
        r.px = s.px;
        r.mono = s.mono;
        r.semi = s.semi;
        r.bold = s.bold;
        r.italic = s.italic;
        return DocPage::style(r);
    }
    [[nodiscard]] float measure(const Style& s, std::string_view t) const { return t.empty() ? 0.0f : c_.measurer().advance(t, type(s)); }
    static constexpr float kChip = 4;   // the ground of `code` goes this far past it

    /// The spans as bits, measured, their words added to the page's.
    [[nodiscard]] Words read(const std::vector<md::Span>& spans, float px, Ink base, int weight) {
        Words w;
        for (const auto& s : spans) {
            int link = -1;
            const std::string& to = s.image ? s.to : s.link;
            if (!to.empty() && !s.math) {
                p_.links.push_back(to);
                link = static_cast<int>(p_.links.size()) - 1;
            }
            Style st{.px = px, .ink = base, .bold = s.bold || weight == 2, .italic = s.italic, .strike = s.strike, .under = s.under, .mark = s.mark, .link = link};
            st.semi = weight == 1 && !s.bold;
            if (s.small || s.lift != 0) st.px = std::max(8.0f, px * (s.lift != 0 ? 0.74f : 0.86f));
            st.lift = s.lift;
            if (link >= 0) st.ink = ink(face::fg_accent), st.under = s.lift == 0 && !to.starts_with("#fnref-");
            if (s.image || s.math) {
                const std::string name = s.math ? DocPage::math_name(s.text, s.code) : picture(s);
                const DocPicture* pic = o_.pictures && o_.pictures->contains(name) ? &o_.pictures->at(name) : nullptr;
                if (pic && pic->w > 0 && !pic->failed) {
                    float pw = s.percent && s.w > 0 ? o_.column * std::min(s.w, 100.0f) / 100.0f : s.w, ph = s.h;
                    if (s.math) pw = pic->w, ph = pic->h;
                    else if (pw > 0 && ph > 0) {}
                    else if (pw > 0) ph = pic->h * pw / pic->w;
                    else if (ph > 0) pw = pic->w * ph / pic->h;
                    else pw = pic->w, ph = pic->h;
                    Bit b;
                    b.pic = static_cast<int>(w.pics.size());
                    b.at = count(p_.words);
                    p_.words += s.math ? (s.code ? "$$" + s.text + "$$" : "$" + s.text + "$") : s.text;
                    b.len = count(p_.words) - b.at;
                    b.w = b.bare = pw;
                    b.ends = !s.math || s.code;
                    if (s.math && s.code && !w.bits.empty()) w.bits.back().brk = w.bits.back().ends = true;   // $$ in a line stands on one of its own
                    b.brk = s.math && s.code;
                    w.pics.push_back({.r = {0, 0, pw, ph}, .name = name, .tip = s.math ? pic->error : s.text, .at = b.at, .len = b.len, .link = link, .whole = s.math});
                    w.stand.push_back(s.math ? pic->baseline : -1);
                    w.lone.push_back(s.math && s.code);
                    st.chip = false;
                    b.style = style(w, st);
                    w.bits.push_back(b);
                    continue;
                }
                if (s.math) { st.mono = true; st.px = px * 0.9f; add(w, st, s.text); continue; }
                // a picture that can't be drawn: what stands for it leads to it
                if (link < 0) {
                    p_.links.push_back(s.link);
                    st.link = static_cast<int>(p_.links.size()) - 1;
                }
                st.px = px * 0.86f;
                st.ink = ink(face::fg_dim);
                st.under = false;
                st.chip = true;
                std::string says = s.text;
                std::ranges::replace(says, ' ', '\x01');   // (all in one place: \x01 is a space no line ends at)
                add(w, st, says);
                if (!w.bits.empty()) w.bits.back().ends = true;
                continue;
            }
            if (s.code) {
                st.mono = st.chip = true;
                st.px *= 0.9f;
                if (link < 0) st.ink = ink(face::fg_default);
            }
            add(w, st, s.text);
        }
        return w;
    }
    [[nodiscard]] std::string picture(const md::Span& s) const {
        const auto& g = l_.theme->bg_window;
        return !s.dark.empty() && 0.299f * g.c0 + 0.587f * g.c1 + 0.114f * g.c2 < 0.5f ? s.dark : s.link;
    }
    static int style(Words& w, const Style& s) {
        for (std::size_t i = w.styles.size(); i-- > 0;) if (w.styles[i] == s) return static_cast<int>(i);
        w.styles.push_back(s);
        return static_cast<int>(w.styles.size()) - 1;
    }
    void add(Words& w, const Style& st, std::string_view text) {
        const int k = style(w, st);
        std::size_t from = 0;
        const auto cut = [&](std::size_t to, bool ends, bool brk) {
            if (to > from || brk) {
                Bit b;
                b.style = k;
                b.at = count(p_.words);
                std::string t(text.substr(from, to - from));
                std::ranges::replace(t, '\x01', ' ');
                p_.words += t;
                b.len = count(p_.words) - b.at;
                const auto last = t.find_last_not_of(' ');
                b.w = measure(st, t);
                b.bare = last == std::string::npos ? 0.0f : last + 1 == t.size() ? b.w : measure(st, std::string_view(t).substr(0, last + 1));
                b.ends = ends || brk;
                b.brk = brk;
                w.bits.push_back(b);
            }
            from = to;
        };
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '\n') { cut(i, true, true); from = i + 1; p_.words += '\n'; }
            else if (text[i] == ' ' && (i + 1 == text.size() || text[i + 1] != ' ')) cut(i + 1, true, false);
            else if (wide(text, i)) { std::size_t e = i + 1; while (e < text.size() && trail(text[e])) ++e; cut(e, true, false); i = e - 1; }
            else if ((text[i] == '/' || text[i] == '-') && i > from + 3 && i + 1 < text.size() && std::isalnum(static_cast<unsigned char>(text[i + 1])) && text.size() - from > 24) cut(i + 1, true, false);
        }
        cut(text.size(), false, false);
    }

    struct Need { float least = 0, most = 0; };
    /// How narrow words can be without cutting one, and how wide they are on one line.
    [[nodiscard]] static Need need(const Words& w) {
        Need n;
        float line = 0, word = 0;
        for (const auto& b : w.bits) {
            const float edge = w.styles[static_cast<std::size_t>(b.style)].chip ? 2 * kChip : 0.0f;
            // (a picture can be drawn smaller, a word or a formula can't)
            const bool gives = b.pic >= 0 && !w.pics[static_cast<std::size_t>(b.pic)].whole;
            n.least = std::max(n.least, gives ? std::min(b.bare, 64.0f) : word + b.bare + edge);
            n.most = std::max(n.most, line + b.bare + edge);
            line += b.w + edge;
            word = b.ends || gives ? 0.0f : word + b.w + edge;
            if (b.brk) line = 0;
        }
        return n;
    }

    [[nodiscard]] float rise(const Style& s, float line_h) const {   // from a line's top to its letters' foot
        const auto m = c_.measurer().vmetrics(type(s));
        return (line_h - (m.ascent + m.descent)) / 2 + m.ascent;
    }

    /// Set words in lines from (x, y), `width` wide; where they end.
    float set(Words w, float x, float y, float width, float px, char side) {
        if (w.bits.empty()) return y + px * lead_;
        std::vector<Bit> line;
        float at = 0;
        Style plain;
        plain.px = px;
        const float line_h = std::round(px * lead_), foot = rise(plain, line_h);
        const auto edge = [&](const Bit& b, const Bit* prev) {   // room at the ends of code's ground
            if (b.pic >= 0 || !w.styles[static_cast<std::size_t>(b.style)].chip) return 0.0f;
            return prev && prev->pic < 0 && prev->style == b.style && prev->at + prev->len == b.at ? 0.0f : 2 * kChip;
        };
        const auto flush = [&] {
            if (line.empty()) { y += line_h; return; }
            float up = foot, down = line_h - foot, used = 0;
            for (std::size_t i = 0; i < line.size(); ++i) {
                const Bit& b = line[i];
                used += edge(b, i ? &line[i - 1] : nullptr) + (i + 1 == line.size() ? b.bare : b.w);
                if (b.pic < 0) continue;
                const auto n = static_cast<std::size_t>(b.pic);
                const float h = w.pics[n].r.height(), over = w.stand[n] < 0 ? h : w.stand[n];
                up = std::max(up, over + 2);
                down = std::max(down, h - over + 2);
            }
            const bool lone = line.size() == 1 && line[0].pic >= 0 && w.lone[static_cast<std::size_t>(line[0].pic)];
            const char s = lone ? 'c' : side;
            float gx = x + (s == 'c' ? (width - used) / 2 : s == 'r' ? width - used : 0.0f);
            if (lone) y += 4;
            const float base = std::round(y + up);
            for (std::size_t i = 0; i < line.size();) {
                const Bit& b = line[i];
                const Style& st = w.styles[static_cast<std::size_t>(b.style)];
                gx += edge(b, i ? &line[i - 1] : nullptr) / 2;
                if (b.pic >= 0) {
                    auto pic = w.pics[static_cast<std::size_t>(b.pic)];
                    const float h = pic.r.height(), over = w.stand[static_cast<std::size_t>(b.pic)] < 0 ? h : w.stand[static_cast<std::size_t>(b.pic)];
                    pic.r = {std::round(gx), std::round(base - over), pic.r.width(), h};
                    p_.pics.push_back(std::move(pic));
                    gx += b.w;
                    ++i;
                    continue;
                }
                // letters of one style beside each other are one run
                DocPage::Run r;
                r.at = b.at;
                std::size_t e = i;
                while (e < line.size() && line[e].pic < 0 && line[e].style == b.style && line[e].at == r.at + r.len) r.len += line[e++].len;
                const auto text = std::string_view(p_.words).substr(r.at, r.len);
                const bool last = e == line.size();
                r.px = st.px;
                r.h = std::round(st.px * 1.5f);
                r.x = gx;
                r.w = e - i == 1 ? b.w : measure(st, text);
                r.y = base - rise(st, r.h) - (st.lift > 0 ? px * 0.36f : st.lift < 0 ? -px * 0.14f : 0.0f);
                r.ink = st.ink;
                r.link = st.link;
                r.mono = st.mono;
                r.semi = st.semi;
                r.bold = st.bold;
                r.italic = st.italic;
                r.strike = st.strike;
                r.under = st.under;
                const float seen = last || text.ends_with(' ') ? measure(st, text.substr(0, text.find_last_not_of(' ') + 1)) : r.w;
                if (st.chip) {
                    const float h = std::round(st.px * 1.42f);
                    p_.boxes.push_back({.r = {gx - kChip, std::round(r.y + (r.h - h) / 2), (last ? seen : r.w) + 2 * kChip, h}, .fill = ink(face::fade(face::fg_default, 0.09f)), .radius = 4});
                    r.w += kChip;
                } else if (st.mark) p_.boxes.push_back({.r = {gx - 1, r.y + 1, seen + 2, r.h - 2}, .fill = ink(face::fade(face::fg_warning, 0.32f)), .radius = 3});
                gx += r.w;
                p_.runs.push_back(r);
                i = e;
            }
            y += up + down + (lone ? 4.0f : 0.0f);
            line.clear();
            at = 0;
        };
        for (std::size_t i = 0; i < w.bits.size();) {
            // what no line ends in goes to the next one whole
            std::size_t e = i;
            float need_ = 0, bare = 0;
            const Bit* prev = line.empty() ? nullptr : &line.back();
            for (;; ++e) {
                const float room = edge(w.bits[e], prev);
                bare = need_ + room + w.bits[e].bare;
                need_ += room + w.bits[e].w;
                prev = &w.bits[e];
                if (w.bits[e].ends || e + 1 == w.bits.size()) break;
            }
            if (at + bare > width + 0.5f && !line.empty()) flush();
            if (bare > width + 0.5f) {   // wider than any line: cut where it must be
                for (std::size_t k = i; k <= e; ++k) {
                    Bit b = w.bits[k];
                    if (b.pic >= 0) {   // a picture is made to fit
                        auto& r = w.pics[static_cast<std::size_t>(b.pic)].r;
                        const float s = std::min(1.0f, width / std::max(1.0f, r.width()));
                        r = {0, 0, r.width() * s, r.height() * s};
                        if (auto& up = w.stand[static_cast<std::size_t>(b.pic)]; up > 0) up *= s;
                        b.w = b.bare = r.width();
                        if (at + b.w > width + 0.5f && !line.empty()) flush();
                        at += b.w;
                        line.push_back(b);
                        continue;
                    }
                    const Style& st = w.styles[static_cast<std::size_t>(b.style)];
                    const float pad = st.chip ? 2 * kChip : 0.0f;
                    while (b.len > 0) {
                        const auto t = std::string_view(p_.words).substr(b.at, b.len);
                        std::size_t lo = 0, hi = t.size();   // the most letters that fit
                        while (lo < hi) {
                            std::size_t mid = (lo + hi + 1) / 2;
                            while (mid < t.size() && trail(t[mid])) ++mid;
                            if (at + pad + measure(st, t.substr(0, mid)) <= width) lo = mid;
                            else { hi = (lo + hi + 1) / 2 - 1; while (hi > lo && hi < t.size() && trail(t[hi])) --hi; }
                        }
                        if (lo == 0) {
                            if (!line.empty()) { flush(); continue; }
                            lo = 1;
                            while (lo < t.size() && trail(t[lo])) ++lo;
                        }
                        Bit part = b;
                        part.len = static_cast<std::uint32_t>(lo);
                        part.w = part.bare = measure(st, t.substr(0, lo));
                        at += part.w + pad;
                        line.push_back(part);
                        b.at += part.len;
                        b.len -= part.len;
                        if (b.len > 0) flush();
                    }
                }
            } else {
                line.insert(line.end(), w.bits.begin() + static_cast<std::ptrdiff_t>(i), w.bits.begin() + static_cast<std::ptrdiff_t>(e) + 1);
                at += need_;
            }
            if (w.bits[e].brk) flush();
            i = e + 1;
        }
        if (!line.empty()) flush();
        return y;
    }

    void one(std::string_view text, float x, float y, float h, const Style& st) {   // a few letters on a line of their own height
        DocPage::Run r;
        r.at = count(p_.words);
        p_.words += text;
        r.len = count(p_.words) - r.at;
        r.x = x;
        r.y = y;
        r.h = h;
        r.w = measure(st, text);
        r.px = st.px;
        r.ink = st.ink;
        r.mono = st.mono;
        r.semi = st.semi;
        r.bold = st.bold;
        r.italic = st.italic;
        p_.runs.push_back(r);
    }

    // ── blocks ──
    [[nodiscard]] mayag::var::Token violet() const {   // the theme's nearest to it: "important" is not to be taken for "caution"
        const auto& t = *l_.theme;
        const auto far = [](const Ink& c) { return std::min(c.c0, c.c2) - c.c1; };
        mayag::var::Token best = face::fl_keyword;
        float most = far(t.fl_keyword);
        for (const auto& [ink_, token] : {std::pair{t.fl_function, face::fl_function}, {t.fl_constant, face::fl_constant}, {t.fl_type, face::fl_type}, {t.fl_number, face::fl_number}})
            if (far(ink_) > most) most = far(ink_), best = token;
        return best;
    }
    [[nodiscard]] mayag::var::Token tone(std::string_view alert) const {
        return alert == "tip" ? face::fg_success : alert == "important" ? violet() : alert == "warning" ? face::fg_warning : alert == "caution" ? face::fg_error : face::fg_info;
    }
    /// `on`: how many of its quotes the block before it was in too.
    float block(const md::Block& b, float y, int on, float above) {
        const bool goes_on = on > 0;
        const float quote_w = o_.compact ? 13.0f : 18.0f;
        float x = b.outer > 0 ? item_in(b.outer - 1) + item_mark() : 0.0f;
        const float bars = x, top = y;
        x += quote_w * static_cast<float>(b.quote);
        if (b.quote > 0 && !b.alert.empty() && !goes_on) {   // an alert says what it is
            const float h = std::round(body_ * lead_);
            const Ink is = ink(tone(b.alert));
            p_.signs.push_back({x, y + (h - body_ - 2) / 2, body_ + 2,
                                b.alert == "tip" ? Icon::lightbulb : b.alert == "important" ? Icon::circle_alert : b.alert == "warning" ? Icon::triangle_alert
                                : b.alert == "caution" ? Icon::circle_x : Icon::info, is});
            std::string title = b.alert;
            title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
            one(title, x + body_ + 9, y, h, {.px = body_, .ink = is, .semi = true});
            p_.words += '\n';
            y += h + (b.kind == K::quote && b.spans.empty() ? 0.0f : 4.0f);
        }
        if (b.indent > 0) x += item_in(b.indent - 1) + item_mark();
        const float width = std::max(80.0f, o_.column - x);
        const Ink words = ink(o_.compact || (b.quote > 0 && b.alert.empty()) ? face::fg_dim : face::fg_default);
        switch (b.kind) {
            case K::heading: {
                static constexpr float kSize[] = {27, 21.5f, 18, 15.5f, 14.5f, 14};
                static constexpr float kCard[] = {2.5f, 2, 1, 0.5f, 0, 0};
                const int lv = std::clamp(b.level, 1, 6) - 1;
                const float px = o_.compact ? l_.ui + kCard[lv] : kSize[lv] + (l_.ui - 13);
                const float lead = std::exchange(lead_, o_.compact ? lead_ : 1.3f);
                y = set(read(b.spans, px, ink(lv == 5 && !o_.compact ? face::fg_dim : face::fg_default), o_.compact ? 1 : 2), x, y, width, px, b.side);
                lead_ = lead;
                if (b.level <= 2 && !o_.compact && !b.spans.empty()) {
                    y += 7;
                    p_.boxes.push_back({.r = {x, y, width, 1}, .fill = ink(face::line_border)});
                    y += 1;
                }
                break;
            }
            case K::paragraph: case K::quote:
                if (!b.spans.empty()) y = set(read(b.spans, body_, words, 0), x, y, width, body_, b.side);
                break;
            case K::item: {
                const float in = x + item_in(b.level), h = std::round(body_ * lead_);
                const bool done = b.marker == "\u2611", task = done || b.marker == "\u2610";
                if (task) {
                    const float side = std::round(body_);
                    auto& part = p_.parts.back();
                    part.check = {in, y + std::round((h - side) / 2), side, side};
                    part.done = done;
                    p_.words += done ? "[x] " : "[ ] ";
                } else if (b.marker == "\u2022") {
                    const float d = o_.compact ? 4.0f : 5.0f;
                    const float left = in + (o_.compact ? 3.0f : 5.0f), mid = y + h / 2 + 0.5f;
                    p_.words += "\u2022 ";
                    if (b.level == 1) p_.boxes.push_back({.r = {left, mid - d / 2, d, d}, .line = ink(face::fg_dim), .radius = d / 2, .border = 1.2f});
                    else p_.boxes.push_back({.r = {left, mid - d / 2, d, d}, .fill = ink(face::fg_dim), .radius = b.level > 1 ? 0.0f : d / 2});
                } else if (!b.marker.empty()) {   // numbers end where the words begin
                    const Style st{.px = body_, .ink = ink(face::fg_dim)};
                    const float w = measure(st, b.marker), room = item_mark() - (o_.compact ? 4.0f : 6.0f);
                    one(b.marker, w > room ? in : in + room - w, y, h, st);
                    p_.words += ' ';
                }
                float over = 0;   // (a number wider than its place moves the words)
                if (!task && b.marker.size() > 3) over = std::max(0.0f, measure({.px = body_}, b.marker) + 6 - item_mark());
                const float left = in + item_mark() + over;
                y = set(read(b.spans, body_, words, 0), left, y, std::max(60.0f, o_.column - left), body_, b.side);
                break;
            }
            case K::code: y = code(b.text, b.lang, x, y, width); break;
            case K::math: {
                const std::string name = DocPage::math_name(b.text, true);
                const DocPicture* pic = o_.pictures && o_.pictures->contains(name) ? &o_.pictures->at(name) : nullptr;
                if (!pic || pic->w <= 0) { y = code(b.text, "latex", x, y, width); break; }
                y = drawing(*pic, name, "$$\n" + b.text + "\n$$", x, y, width);
                break;
            }
            case K::rule: p_.boxes.push_back({.r = {x, y + 5, width, o_.compact ? 1.0f : 2.0f}, .fill = ink(face::line_border)}); y += 12; break;
            case K::table: y = table(b, x, y, width); break;
            case K::fold: break;
        }
        y = std::round(y);   // (whole pixels: a quote's bars meet without a seam)
        for (int q = 0; q < b.quote; ++q)
            p_.boxes.push_back({.r = {bars + quote_w * static_cast<float>(q), q < on ? top - above : top, 3, y - top + (q < on ? above : 0.0f)},
                                .fill = b.alert.empty() || q + 1 < b.quote ? ink(face::fade(face::fg_default, 0.2f)) : ink(tone(b.alert)), .radius = 0});
        return y;
    }

    float summary(const md::Block& b, bool open, float y) {
        const float x = item_in(0) - 8 + (b.indent > 0 ? item_in(b.indent - 1) + item_mark() : 0.0f), h = std::round(body_ * lead_);
        p_.signs.push_back({x + 1, y + (h - 14) / 2, 14, open ? Icon::chevron_down : Icon::chevron_right, ink(face::fg_dim)});
        const float end = b.spans.empty() ? set(read({md::Span{.text = "Details"}}, body_, ink(face::fg_default), 1), x + 22, y, o_.column - x - 22, body_, 'l')
                                          : set(read(b.spans, body_, ink(face::fg_default), 1), x + 22, y, o_.column - x - 22, body_, 'l');
        p_.parts.back().fold_at = {x - 4, y - 2, o_.column - x + 4, end - y + 4};
        return end;
    }

    /// A formula or a diagram, in the middle of the page.
    float drawing(const DocPicture& pic, const std::string& name, std::string says, float x, float y, float width) {
        const float k = std::min(1.0f, width / pic.w), w = pic.w * k, h = pic.h * k;
        DocPage::Pic p{.r = {std::round(x + (width - w) / 2), std::round(y + 4), w, h}, .name = name, .tip = pic.error, .at = count(p_.words), .whole = true};
        p_.words += says;
        p.len = count(p_.words) - p.at;
        p_.pics.push_back(std::move(p));
        return y + h + 8;
    }

    float code(const std::string& text, const std::string& lang, float x, float y, float width) {
        const auto name = std::string_view(lang).substr(0, std::min(lang.find_first_of(" {,"), lang.size()));
        auto& part = p_.parts.back();
        part.code = text;
        const float from = y;
        if (name == "mermaid" && o_.pictures) {
            const std::string is = DocPage::diagram_name(text);
            if (const auto it = o_.pictures->find(is); it != o_.pictures->end()) {
                if (it->second.w > 0) {
                    y = drawing(it->second, is, text, x, y, width);
                    if (o_.document) part.copy = {x + width - 34, from + 2, 26, 24};
                    return y;
                }
                if (!it->second.error.empty()) {   // what is wrong with it, over its text
                    y = set(read({md::Span{.text = it->second.error}}, body_ - 1.5f, ink(face::fg_warning), 0), x, y, width, body_ - 1.5f, 'l') + 6;
                    p_.words += '\n';
                }
            }
        }
        const float top = y;
        const float px = o_.compact ? l_.code - 1 : l_.code * 0.95f;
        const float row_h = o_.compact ? std::round(px * 1.45f) : l_.line_h, pad_y = o_.compact ? 6.0f : 12.0f, pad_x = o_.compact ? 10.0f : 14.0f;
        // what follows ``` is a language's name as often as a file's ending: "python", "c++", "javascript"
        const auto t = Text::of(eemacs::core::Document::from(text, eemacs::core::lang_named(name)));
        const auto box = p_.boxes.size();
        p_.boxes.push_back({.fill = ink(face::fade(face::fg_default, 0.05f)), .line = ink(face::line_border), .radius = o_.compact ? 6.0f : 8.0f, .border = o_.compact ? 0.0f : 1.0f});
        y += pad_y;
        Style plain{.px = px, .ink = ink(face::fg_default), .mono = true};
        const float cell = measure(plain, "0");
        const int most = cell > 0 ? static_cast<int>((width - 2 * pad_x) / cell) : 0;
        const bool diff = name == "diff" || name == "patch";
        for (int i = 0; i < t->line_count(); ++i) {
            const std::string_view s = t->line(i);
            if (i + 1 == t->line_count() && s.empty() && i > 0) break;   // the text's last newline is not a row
            if (diff && !s.empty() && (s[0] == '+' || s[0] == '-'))
                p_.boxes.push_back({.r = {x + 1, y, width - 2, row_h}, .fill = ink(face::fade(s[0] == '+' ? face::git_added : face::git_removed, 0.13f))});
            // a long line goes on under itself, indented
            std::vector<std::size_t> cuts{0};
            if (most > 12) {
                int cols = 0, room = most;
                std::size_t start = 0, brk = std::string_view::npos;
                for (std::size_t k = 0; k < s.size(); ++k) {
                    if (trail(s[k])) continue;
                    if (cols >= room) {
                        const std::size_t cut = brk != std::string_view::npos && brk > start ? brk : k;
                        cuts.push_back(cut);
                        cols = 0;
                        for (std::size_t j = cut; j < k; ++j) cols += !trail(s[j]);
                        start = cut;
                        brk = std::string_view::npos;
                        room = most - 4;
                    }
                    cols += s[k] == '\t' ? 4 : 1;
                    if (s[k] == ' ' || s[k] == ',') brk = k + 1;
                }
            }
            cuts.push_back(s.size());
            const auto spans = t->syntax(i);
            const std::uint32_t base = count(p_.words);
            p_.words += s;
            for (std::size_t n = 0; n + 1 < cuts.size(); ++n) {
                const std::size_t lo = cuts[n], hi = cuts[n + 1];
                float at = x + pad_x + (n > 0 ? 4 * cell : 0.0f);
                std::size_t next = lo;
                const auto run = [&](std::size_t a, std::size_t e, mayag::var::Token tok, bool slanted) {
                    if (e <= a) return;
                    DocPage::Run r;
                    r.at = base + static_cast<std::uint32_t>(a);
                    r.len = static_cast<std::uint32_t>(e - a);
                    r.px = px;
                    r.mono = true;
                    r.italic = slanted;
                    r.ink = ink(tok);
                    r.x = at;
                    r.y = y;
                    r.h = row_h;
                    r.w = c_.measurer().advance(s.substr(a, e - a), DocPage::style(r));
                    at += r.w;
                    p_.runs.push_back(r);
                };
                for (const auto& sp : spans) {
                    const std::size_t a = std::max<std::size_t>(sp.beg, next), e = std::min<std::size_t>(sp.end, hi);
                    if (e <= a) continue;
                    run(next, a, face::fg_default, false);
                    run(a, e, token_of(sp.syntax), sp.syntax == Syn::comment);
                    next = e;
                }
                run(next, hi, face::fg_default, false);
                y += row_h;
            }
            p_.words += '\n';
        }
        if (p_.words.ends_with('\n')) p_.words.pop_back();
        y += pad_y;
        p_.boxes[box].r = {x, top, width, y - top};
        if (o_.document) p_.parts.back().copy = {x + width - 34, top + 7, 26, 24};
        return y;
    }

    float table(const md::Block& b, float x, float y, float width) {
        std::size_t cols = 1;
        for (const auto& r : b.rows) cols = std::max(cols, r.size());
        const float px = body_ - (o_.compact ? 0.0f : 0.5f), pad_y = o_.compact ? 4.0f : 7.0f;
        float pad_x = o_.compact ? 9.0f : 13.0f;
        // columns as wide as what is in them asks for; when that is too much,
        // each gives up what it can without cutting a word
        std::vector<Need> want(cols);
        {
            const auto words = p_.words.size(), links = p_.links.size();
            for (std::size_t r = 0; r < b.rows.size(); ++r)
                for (std::size_t k = 0; k < b.rows[r].size(); ++k) {
                    const Need n = need(read(b.rows[r][k], px, {}, r == 0 && !b.plain_head ? 1 : 0));
                    want[k].least = std::max(want[k].least, n.least);
                    want[k].most = std::max(want[k].most, n.most);
                }
            p_.words.resize(words);
            p_.links.resize(links);
        }
        const auto sum = [&](auto f) { float s = 0; for (const auto& n : want) s += f(n) + 1 + 2 * pad_x; return s; };
        float most = sum([](const Need& n) { return n.most; });
        if (most > width) pad_x = 8;
        most = sum([](const Need& n) { return n.most; });
        const float least = sum([](const Need& n) { return n.least; });
        std::vector<float> w(cols);
        // the widest a column may be for all to fit: a short one keeps its line, a long one wraps
        float cap = most;
        if (most > width && least < width)
            for (float lo = 0, hi = most; hi - lo > 0.25f;) {
                cap = (lo + hi) / 2;
                (sum([&](const Need& n) { return std::clamp(cap, n.least, std::max(n.least, n.most)); }) > width ? hi : lo) = cap;
                cap = lo;
            }
        for (std::size_t k = 0; k < cols; ++k) {
            const Need& n = want[k];
            if (least < width || most <= width) w[k] = std::clamp(cap, n.least, std::max(n.least, n.most)) + 1 + 2 * pad_x;
            else w[k] = std::max(2 * pad_x + 12, (n.least + 1 + 2 * pad_x) * width / least);
            w[k] = std::floor(w[k]) + (most <= width ? 1.0f : 0.0f);
        }
        float total = 0;
        for (const float k : w) total += k;
        if (b.side == 'c' && total < width) x += (width - total) / 2;
        const auto frame = p_.boxes.size();
        p_.boxes.push_back({.line = ink(face::line_border), .radius = 7, .border = 1});
        const float top = y;
        for (std::size_t r = 0; r < b.rows.size(); ++r) {
            const bool head = r == 0 && !b.plain_head;
            const auto ground = p_.boxes.size();
            if (head || r % 2 == 0) p_.boxes.push_back({.fill = ink(face::fade(face::fg_default, head ? 0.07f : 0.025f)), .radius = 0});
            float end = y + pad_y, cx = x;
            for (std::size_t k = 0; k < cols; ++k) {
                if (k > 0) p_.words += '\t';
                if (k < b.rows[r].size() && !b.rows[r][k].empty())
                    end = std::max(end, set(read(b.rows[r][k], px, ink(face::fg_default), head ? 1 : 0), cx + pad_x, y + pad_y, std::max(8.0f, w[k] - 2 * pad_x), px,
                                            k < b.align.size() ? b.align[k] : 'l'));
                else end = std::max(end, y + pad_y + std::round(px * lead_));
                cx += w[k];
            }
            end += pad_y;
            if (head || r % 2 == 0) p_.boxes[ground].r = {x + 1, y, total - 2, end - y};
            if (r > 0) p_.boxes.push_back({.r = {x, y, total, 1}, .fill = ink(face::line_border)});
            y = end;
            if (r + 1 < b.rows.size()) p_.words += '\n';
        }
        float cx = x;
        for (std::size_t k = 0; k + 1 < cols; ++k) {
            cx += w[k];
            p_.boxes.push_back({.r = {cx, top, 1, y - top}, .fill = ink(face::line_border)});
        }
        p_.boxes[frame].r = {x, top, total, y - top};
        return y;
    }
};

} // namespace

DocPage DocPage::of(const Ctx& c, const std::vector<md::Block>& doc, const Options& o) { return Setter(c, o).all(doc); }

std::string DocPage::math_name(std::string_view tex, bool display) { return (display ? "\x02$$" : "\x02$") + std::string(tex); }
std::string DocPage::diagram_name(std::string_view source) { return "\x02mermaid\n" + std::string(source); }

mayag::TextStyle DocPage::style(const Run& r) {
    mayag::TextStyle st;
    st.size = r.px;
    if (r.mono) {
        st.family = mayag::FontFamily::mono;
        st.ligatures = false;
    }
    if (r.bold) st.weight = mayag::FontWeight::bold;
    else if (r.semi) st.weight = mayag::FontWeight::semi_bold;
    st.italic = r.italic;
    return st;
}

int DocPage::part_at(float y) const {
    if (parts.size() < 2) return -1;
    const auto it = std::ranges::upper_bound(parts.begin(), parts.end() - 1, y, {}, &Part::top);
    return static_cast<int>(std::max<std::ptrdiff_t>(0, it - parts.begin() - 1));
}

std::uint32_t DocPage::letter(const Ctx& c, mayag::Vec2 at) const {
    const int first = part_at(at.y);
    if (first < 0) return 0;
    float best = 1e12f;
    std::uint32_t is = 0;
    for (int k = first; k <= std::min(first + 1, static_cast<int>(parts.size()) - 2); ++k) {
        const auto& a = parts[static_cast<std::size_t>(k)];
        const auto& e = parts[static_cast<std::size_t>(k) + 1];
        const auto far = [&](const mayag::Rect& r) {   // a line above or below counts more than any distance along it
            const float dy = at.y < r.top() ? r.top() - at.y : at.y > r.bottom() ? at.y - r.bottom() : 0.0f;
            const float dx = at.x < r.left() ? r.left() - at.x : at.x > r.right() ? at.x - r.right() : 0.0f;
            return dy * 1000 + dx;
        };
        for (auto i = a.run; i < e.run; ++i) {
            const Run& r = runs[i];
            const float d = far({r.x, r.y, r.w, r.h});
            if (d >= best) continue;
            best = d;
            const std::string_view t = std::string_view(words).substr(r.at, r.len);
            const auto st = style(r);
            std::size_t lo = 0;
            float was = 0;
            const float x = at.x - r.x;
            while (lo < t.size()) {   // past a letter once the pointer is past its middle
                std::size_t n = lo + 1;
                while (n < t.size() && trail(t[n])) ++n;
                const float w = c.measurer().advance(t.substr(0, n), st);
                if (x < (was + w) / 2) break;
                was = w;
                lo = n;
            }
            is = r.at + static_cast<std::uint32_t>(lo);
        }
        for (auto i = a.pic; i < e.pic; ++i)
            if (const float d = far(pics[i].r); d < best) best = d, is = pics[i].at + (at.x > pics[i].r.center().x ? pics[i].len : 0);
        if (best < 1000) break;
    }
    return is;
}

std::vector<mayag::Rect> DocPage::behind(const Ctx& c, std::uint32_t from, std::uint32_t to, float top, float bottom) const {
    std::vector<mayag::Rect> out;
    if (from > to) std::swap(from, to);
    if (from == to) return out;
    for (const auto& r : runs) {
        if (r.at + r.len <= from || r.at >= to || r.y > bottom || r.y + r.h < top) continue;
        const std::string_view t = std::string_view(words).substr(r.at, r.len);
        const std::size_t a = from > r.at ? from - r.at : 0, e = std::min<std::size_t>(to - r.at, r.len);
        const auto st = style(r);
        const float x0 = a ? c.measurer().advance(t.substr(0, a), st) : 0.0f, x1 = e == r.len ? r.w : c.measurer().advance(t.substr(0, e), st);
        if (!out.empty() && std::abs(out.back().top() - r.y) < 3 && std::abs(out.back().right() - (r.x + x0)) < 10)   // one ground along a line
            out.back() = {out.back().left(), std::min(out.back().top(), r.y), r.x + x1 - out.back().left(), std::max(out.back().height(), r.h)};
        else out.push_back({r.x + x0, r.y, x1 - x0, r.h});
    }
    for (const auto& p : pics)
        if (p.at + p.len > from && p.at < to && p.r.top() < bottom && p.r.bottom() > top) out.push_back(p.r);
    return out;
}

float DocPage::y_of(double line) const {
    const Part* a = nullptr;
    for (const auto& p : parts) {
        if (static_cast<double>(p.line) > line) {
            if (!a) return 0;
            const float far = static_cast<float>((line - a->line) / std::max(1, p.line - a->line));
            return a->top + (p.top - a->top) * far;
        }
        a = &p;
    }
    return a ? a->top : 0.0f;
}
double DocPage::line_of(float y) const {
    const int k = part_at(y);
    if (k < 0) return 0;
    const auto& a = parts[static_cast<std::size_t>(k)];
    const auto& n = parts[static_cast<std::size_t>(k) + 1];
    const float far = n.top > a.top ? std::clamp((y - a.top) / (n.top - a.top), 0.0f, 1.0f) : 0.0f;
    return a.line + static_cast<double>(far) * std::max(0, n.line - a.line);
}

std::pair<std::uint32_t, std::uint32_t> DocPage::word(std::uint32_t at) const {
    const auto is = [&](std::size_t i) { const auto ch = static_cast<unsigned char>(words[i]); return std::isalnum(ch) || ch == '_' || ch >= 0x80; };
    std::size_t a = std::min<std::size_t>(at, words.size()), e = a;
    if (a == words.size() || !is(a)) { if (a > 0 && is(a - 1)) --a; else return {at, std::min<std::uint32_t>(at + 1, static_cast<std::uint32_t>(words.size()))}; }
    e = a;
    while (a > 0 && is(a - 1)) --a;
    while (e < words.size() && is(e)) ++e;
    return {static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(e)};
}
std::pair<std::uint32_t, std::uint32_t> DocPage::block(std::uint32_t at) const {
    if (words.empty()) return {0, 0};
    const auto a = at == 0 ? std::string::npos : words.rfind('\n', at - 1), e = words.find('\n', at);
    return {a == std::string::npos ? 0 : static_cast<std::uint32_t>(a + 1), static_cast<std::uint32_t>(e == std::string::npos ? words.size() : e)};
}

} // namespace eemacs::gui
