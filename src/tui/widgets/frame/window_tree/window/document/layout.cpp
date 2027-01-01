// Document › layout: each kind of block as rows of cells.

#include <eemacs/tui/widgets/frame/window_tree/window/document/layout.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>

#include <maya/element/text.hpp>

#include <eemacs/core/document.hpp>
#include <eemacs/core/figure.hpp>

#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/face/face.hpp>

namespace eemacs::tui::document {

namespace {

namespace md = eemacs::core::markdown;
using K = md::Block::Kind;
using Segs = std::vector<Seg>;

[[nodiscard]] std::string spaces(int n) { return std::string(static_cast<std::size_t>(std::max(0, n)), ' '); }
[[nodiscard]] std::string repeat(std::string_view s, int n) {
    std::string out;
    for (int i = 0; i < n; ++i) out += s;
    return out;
}

/// `segs` cut to `width` cells, with a mark where something is missing.
void clip(Segs& segs, int width) {
    if (width_of(segs) <= width) return;
    Segs out;
    int w = 0;
    for (auto& s : segs) {
        const int sw = maya::string_width(s.text);
        if (w + sw < width) { w += sw; out.push_back(std::move(s)); continue; }
        Seg cut{{}, s.style, s.act};
        for (std::size_t i = 0; i < s.text.size();) {
            std::size_t n = 1;
            while (i + n < s.text.size() && (static_cast<unsigned char>(s.text[i + n]) & 0xC0) == 0x80) ++n;
            const int gw = maya::string_width(std::string_view(s.text).substr(i, n));
            if (w + gw > width - 1) break;
            cut.text += s.text.substr(i, n);
            w += gw;
            i += n;
        }
        if (width > 0) cut.text += "\u2026";
        out.push_back(std::move(cut));
        break;
    }
    segs = std::move(out);
}

/// Raised or lowered text in the small letters Unicode has ("" when it lacks one).
[[nodiscard]] std::string small_letters(std::string_view s, bool up) {
    static constexpr std::string_view kFrom = "0123456789+-=()abcdefghijklmnopqrstuvwxyz";
    static constexpr std::array<std::string_view, 41> kUp{
        "⁰", "¹", "²", "³", "⁴", "⁵", "⁶", "⁷", "⁸", "⁹", "⁺", "⁻", "⁼", "⁽", "⁾", "ᵃ", "ᵇ", "ᶜ", "ᵈ", "ᵉ", "ᶠ",
        "ᵍ", "ʰ", "ⁱ", "ʲ", "ᵏ", "ˡ", "ᵐ", "ⁿ", "ᵒ", "ᵖ", "",  "ʳ", "ˢ", "ᵗ", "ᵘ", "ᵛ", "ʷ", "ˣ", "ʸ", "ᶻ"};
    static constexpr std::array<std::string_view, 41> kDown{
        "₀", "₁", "₂", "₃", "₄", "₅", "₆", "₇", "₈", "₉", "₊", "₋", "₌", "₍", "₎", "ₐ", "", "", "", "ₑ", "",
        "",  "ₕ", "ᵢ", "ⱼ", "ₖ", "ₗ", "ₘ", "ₙ", "ₒ", "ₚ", "", "ᵣ", "ₛ", "ₜ", "ᵤ", "ᵥ", "", "ₓ", "", ""};
    std::string out;
    for (const char c : s) {
        const auto at = kFrom.find(c);
        const std::string_view g = c == ' ' ? " " : at == std::string_view::npos ? "" : (up ? kUp : kDown)[at];
        if (g.empty()) return {};
        out += g;
    }
    return out;
}

struct Alert { std::string_view name, sign; Face face; };
/// GitHub's five. The signs are of the few every terminal font has.
constexpr std::array<Alert, 5> kAlerts{{{"note", "\u25cf", Face::doc_note}, {"tip", "\u25cb", Face::doc_tip}, {"important", "\u25c6", Face::doc_important},
                                        {"warning", "\u25b2", Face::doc_warning}, {"caution", "\u25a0", Face::doc_caution}}};
[[nodiscard]] const Alert* alert_of(std::string_view name) {
    const auto it = std::ranges::find(kAlerts, name, &Alert::name);
    return it == kAlerts.end() ? nullptr : &*it;
}

[[nodiscard]] bool ordered(const md::Block& b) { return !b.marker.empty() && b.marker[0] >= '0' && b.marker[0] <= '9'; }
[[nodiscard]] bool task(const md::Block& b) { return b.marker == "\u2610" || b.marker == "\u2611"; }

struct Builder {
    const std::vector<md::Block>& doc;
    int                           width;
    const Folds&                  turned;
    const Placing&                placing;
    std::vector<std::string>      keys = fold_keys(doc);
    Layout                        out{};

    // where the block being laid out stands
    Segs lead{};          // what is left of it on every row: room, a quote's bars
    int  room = 0;        // the cells it has
    int  line = 0;        // the line of the text of the row being added
    std::vector<int> marker_w{};                     // per block: its list's widest marker
    std::array<std::vector<int>, 2> text_col{};      // per nesting: where an item's text starts; [1] inside quotes

    [[nodiscard]] bool open(int f) const {
        const auto i = static_cast<std::size_t>(f);
        return doc[i].open != turned.contains(keys[i]);
    }
    [[nodiscard]] bool hidden(const md::Block& b) const {
        for (int f = b.fold; f >= 0; f = doc[static_cast<std::size_t>(f)].fold)
            if (!open(f)) return true;
        return false;
    }

    int act(Act::Kind kind, std::string to, int at = 0) {
        out.acts.push_back({kind, std::move(to), at, -1});
        return static_cast<int>(out.acts.size()) - 1;
    }

    void add(Segs segs) {
        Row row{.segs = lead, .line = line};
        for (auto& s : segs)
            if (!s.text.empty()) row.segs.push_back(std::move(s));
        clip(row.segs, width);
        const int at = static_cast<int>(out.rows.size());
        if (out.marks.empty() || (line > out.marks.back().first && at > out.marks.back().second)) out.marks.emplace_back(line, at);
        for (const auto& s : row.segs)   // (its row is known only now: words were wrapped)
            if (s.act >= 0 && out.acts[static_cast<std::size_t>(s.act)].row < 0) out.acts[static_cast<std::size_t>(s.act)].row = at;
        out.rows.push_back(std::move(row));
    }

    /// The words of a paragraph, a heading, a cell, in their styles, and its pictures, at most `most` cells wide.
    [[nodiscard]] Segs words(const std::vector<md::Span>& spans, maya::Style base, int most) {
        Segs segs;
        for (const auto& s : spans) {
            maya::Style st = base;
            if (s.small) st = st + Face::doc_dim;
            if (s.code) st = st + Face::doc_code;
            if (s.mark) st = st + Face::doc_mark;
            if (s.math) st = st + Face::doc_math;
            if (s.bold) st = st.with_bold();
            if (s.italic) st = st.with_italic();
            if (s.under) st = st.with_underline();
            if (s.strike) st = st.with_strikethrough();
            std::string t = s.math ? inline_math(s.text) : s.text;
            const std::string& to = s.image && !s.to.empty() ? s.to : s.link;
            if (s.image) {
                if (auto p = placing ? placing(s, most) : std::nullopt) {
                    const int a = to.empty() ? -1 : act(Act::Kind::link, to);
                    segs.push_back({spaces(p->box.cols), base, a, static_cast<int>(out.pictures.size()), 0, p->box.rows});
                    out.pictures.push_back(std::move(*p));
                    continue;
                }
                if (t.empty()) t = s.link.substr(s.link.find_last_of('/') + 1);
                t = "\u25a3\u00a0" + t;
            }
            if (s.lift != 0)
                if (auto small = small_letters(t, s.lift > 0); !small.empty()) t = std::move(small);
            if (s.code && t.find('\n') == std::string::npos) t = "\u00a0" + t + "\u00a0";   // (a little ground around it)
            int a = -1;
            if (!to.empty()) {
                a = act(Act::Kind::link, to);
                st = s.lift != 0 ? st.with_fg(fg_of(Face::link)) : st + Face::link;
            }
            if (a >= 0 && !s.code)   // (the space before a footnote's way back is not part of the link)
                for (const std::string_view sp : {" ", "\u00a0"})
                    if (t.starts_with(sp)) segs.push_back({std::string(sp), base}), t.erase(0, sp.size());
            segs.push_back({std::move(t), st, a});
        }
        return segs;
    }

    /// Which list an item is of, for the width of its markers: "9." stands under "10.".
    void measure_markers() {
        marker_w.assign(doc.size(), 1);
        struct List { bool numbers = false; std::vector<std::size_t> items; };
        std::array<std::vector<List>, 2> open_{};
        const auto close = [&](std::vector<List>& v, std::size_t to) {
            for (; v.size() > to; v.pop_back()) {
                int w = 0;
                for (const auto i : v.back().items) w = std::max(w, task(doc[i]) ? 3 : maya::string_width(doc[i].marker));
                for (const auto i : v.back().items) marker_w[i] = w;
            }
        };
        for (std::size_t i = 0; i < doc.size(); ++i) {
            const auto& b = doc[i];
            const std::size_t q = b.quote > 0;
            if (q) close(open_[0], static_cast<std::size_t>(b.outer));
            else close(open_[1], 0);
            if (b.kind != K::item) { close(open_[q], static_cast<std::size_t>(b.indent)); continue; }
            const auto at = static_cast<std::size_t>(std::max(0, b.level));
            close(open_[q], at + 1);
            if (open_[q].size() == at + 1 && open_[q].back().numbers != ordered(b)) close(open_[q], at);
            while (open_[q].size() < at + 1) open_[q].push_back({.numbers = ordered(b)});
            open_[q].back().items.push_back(i);
        }
        close(open_[0], 0);
        close(open_[1], 0);
    }

    [[nodiscard]] int text_at(std::size_t in, int items) const {   // where what is under `items` list items starts
        const auto& v = text_col[in];
        return items <= 0 || v.empty() ? 0 : v[std::min(v.size(), static_cast<std::size_t>(items)) - 1];
    }

    void bars(Segs& to, const md::Block& b, int n) const {
        const auto* al = alert_of(b.alert);
        for (int i = 0; i < n; ++i) to.push_back({"\u258c ", style(al ? al->face : Face::doc_rule)});
    }

    void heading(const md::Block& b) {
        const Face f = b.level <= 2 ? Face::doc_title : b.level <= 4 ? Face::doc_heading : Face::doc_heading_minor;
        for (auto& l : flow(words(b.spans, style(f), room), room, b.side)) add(std::move(l));
        if (b.level == 1) add({{repeat("\u2501", room), style(Face::doc_title_rule)}});
        if (b.level == 2) add({{repeat("\u2500", room), style(Face::doc_rule)}});
    }

    void item(const md::Block& b, std::size_t i) {
        const int w = marker_w[i];
        const int own = task(b) ? 3 : maya::string_width(b.marker);
        Segs sign;
        if (task(b)) {
            const int a = act(Act::Kind::task, {}, b.line);
            const bool done = b.marker == "\u2611";
            sign = {{"[", style(Face::doc_dim), a}, {done ? "\u2713" : " ", style(Face::doc_done), a}, {"]", style(Face::doc_dim), a}, {spaces(w - own + 1)}};
        } else if (ordered(b)) {
            sign = {{spaces(w - own)}, {b.marker, style(Face::doc_marker)}, {" "}};
        } else {
            static constexpr std::array<std::string_view, 3> kDots{"\u2022", "\u25e6", "\u25aa"};
            const bool dot = b.marker == "\u2022";
            sign = {{dot ? std::string(kDots[static_cast<std::size_t>(b.level) % kDots.size()]) : b.marker, style(Face::doc_marker)}, {spaces(w - own + 1)}};
        }
        const bool note = b.anchor.starts_with("fn-");
        auto lines = flow(words(b.spans, note ? style(Face::doc_dim) : style(Face::default_), std::max(1, room - w - 1)), std::max(1, room - w - 1), b.side);
        if (lines.empty()) lines.emplace_back();
        int foot = 0;   // (words beside a picture are at its foot, and so is their marker)
        for (const auto& s : lines[0])
            if (s.pic >= 0) foot = std::max(foot, out.pictures[static_cast<std::size_t>(s.pic)].box.rows - 1);
        for (auto& l : lines) {
            Segs row = foot-- > 0 ? Segs{{spaces(w + 1)}} : std::exchange(sign, Segs{{spaces(w + 1)}});
            row.insert(row.end(), std::make_move_iterator(l.begin()), std::make_move_iterator(l.end()));
            add(std::move(row));
        }
    }

    /// A Mermaid diagram in letters; false: it is shown as its text.
    bool letters(const md::Block& b) {
        namespace core = eemacs::core;
        using T = core::Letters::Tone;
        // (every key typed lays the document out again: a diagram is drawn when it changed)
        static std::map<std::pair<std::string, int>, core::Letters> drawn;
        if (drawn.size() > 60) drawn.clear();
        const auto [it, fresh] = drawn.try_emplace({b.text, room});
        if (fresh) it->second = core::diagram_letters(b.text, room, [](std::string_view s) { return maya::string_width(s); });
        const core::Letters& d = it->second;
        if (!d.ok()) return false;
        const auto look = [](T t) {
            switch (t) {
                case T::line: return style(Face::doc_dim);
                case T::group: return style(Face::doc_rule);
                case T::box: case T::mark: return style(Face::doc_marker);
                case T::strong: return style(Face::default_).with_bold();
                case T::label: return style(Face::doc_dim).with_italic();
                default: return style(Face::default_);
            }
        };
        const int off = std::max(0, (room - d.w) / 2);
        if (!d.title.empty() && maya::string_width(d.title) <= room) {
            add({{spaces((room - maya::string_width(d.title)) / 2)}, {d.title, style(Face::default_).with_bold()}});
            add({});
        }
        for (const auto& r : d.rows) {
            Segs row{{spaces(off)}};
            for (const auto& p : r) row.push_back({p.text, look(p.tone)});
            add(std::move(row));
        }
        if (!d.error.empty()) add({{spaces(off)}, {d.error, style(Face::doc_warning)}});
        return true;
    }

    void code(const md::Block& b) {
        const auto ground = style(Face::doc_code);
        const int pad = room >= 40 ? 2 : 1;
        const std::string lang = b.lang.substr(0, b.lang.find_first_of(" ,{"));
        const bool diagram = lang == "mermaid";
        if (diagram && letters(b)) return;
        // over it, its language in the corner; a diagram says what the code is of
        std::string name = diagram ? "Mermaid diagram" : lang;
        if (maya::string_width(name) > room - 2 * pad) name.clear();
        const int rest = room - pad - maya::string_width(name);
        if (diagram) add({{spaces(pad), ground}, {name, style(Face::doc_diagram)}, {spaces(rest), ground}});
        else add({{spaces(rest), ground}, {name, style(Face::doc_code_label)}, {spaces(pad), ground}});
        const auto text = Text::make(b.text, eemacs::core::lang_named(lang));
        const int first = line;
        for (int li = 0; li < text->line_count(); ++li) {
            const std::string_view s = text->line(li);
            if (li + 1 == text->line_count() && s.empty()) break;   // (the last newline is not a row)
            line = first + 1 + li;
            const auto spans = text->syntax(li);
            std::size_t sp = 0;
            Segs row{{spaces(pad), ground}};
            int x = 0;
            // a diff has no lexer: what went and what came, by its first letter
            const auto plain = lang != "diff" && lang != "patch" ? ground
                               : s.starts_with('+') ? ground.with_fg(fg_of(Face::doc_tip))
                               : s.starts_with('-') ? ground.with_fg(fg_of(Face::doc_caution))
                               : s.starts_with('@') ? ground.with_fg(fg_of(Face::doc_note)) : ground;
            struct Break { Segs row; std::size_t i = 0; int x = 0; } word;   // where the last word began
            const int most = std::max(8, room - 2 * pad);
            const auto end_row = [&] {
                row.push_back({spaces(room - pad - x), ground});
                add(std::exchange(row, Segs{}));
            };
            for (std::size_t i = 0; i < s.size();) {
                std::size_t n = 1;
                while (i + n < s.size() && (static_cast<unsigned char>(s[i + n]) & 0xC0) == 0x80) ++n;
                const std::string_view g = s.substr(i, n);
                const bool tab = g == "\t";
                const int w = tab ? 4 - x % 4 : maya::string_width(g);
                while (sp < spans.size() && spans[sp].end <= i) ++sp;
                const bool in = sp < spans.size() && spans[sp].beg <= i;
                const auto st = in ? ground + face_of(spans[sp].syntax) : plain;
                if (x + w > most) {
                    if (word.x > most / 2 && g != " ") {   // back to where this word began
                        row = std::move(word.row);
                        i = word.i;
                        x = word.x;
                        sp = 0;
                    }
                    word = {};
                    end_row();
                    row = {{spaces(pad), ground}, {"  \u00bb ", style(Face::doc_code_label)}};
                    x = 4;
                    continue;
                }
                if (row.empty() || !(row.back().style == st)) row.push_back({{}, st});
                if (tab) row.back().text += spaces(w);
                else if (w > 0 || static_cast<unsigned char>(g[0]) >= 0x80) row.back().text += g;
                x += w;
                i += n;
                if (g == " " && x > most / 2) word = {row, i, x};
            }
            end_row();
        }
        add({{spaces(room), ground}});
    }

    void table(const md::Block& b, int next_line) {
        std::size_t cols = 1;
        for (const auto& r : b.rows) cols = std::max(cols, r.size());
        const int n = static_cast<int>(cols);
        const auto side = [&](std::size_t k) { return k < b.align.size() ? b.align[k] : 'l'; };
        std::vector<std::vector<Segs>> cells;
        std::vector<int> w(cols, 1), least(cols, 1);
        const int pad = n * 6 + 1 <= room ? 1 : 0;
        const int have = std::max(n, room - (n + 1) - 2 * pad * n);
        for (std::size_t r = 0; r < b.rows.size(); ++r) {
            auto& row = cells.emplace_back(cols);
            for (std::size_t k = 0; k < b.rows[r].size(); ++k) {
                row[k] = words(b.rows[r][k], style(r == 0 && !b.plain_head ? Face::doc_heading : Face::default_), std::max(1, have / n));
                const auto [all, word] = measure(row[k]);
                w[k] = std::max(w[k], all);
                least[k] = std::max(least[k], word);
            }
        }
        // columns as wide as what is in them; too many cells for the page: the widest give
        // first, down to their longest word, then to a few letters
        const auto total = [&] { int t = 0; for (const int x : w) t += x; return t; };
        for (const bool kind : {true, false})
            for (int over = total() - have; over > 0; --over) {
                std::size_t at = cols;
                for (std::size_t k = 0; k < cols; ++k)
                    if (w[k] > (kind ? std::min(least[k], std::max(8, have / n)) : 1) && (at == cols || w[k] > w[at])) at = k;
                if (at == cols) break;
                --w[at];
            }
        const auto border = style(Face::doc_rule);
        const int full = total() + (n + 1) + 2 * pad * n;
        const int left = b.side == 'c' ? (room - full) / 2 : b.side == 'r' ? room - full : 0;
        const auto rule = [&](std::string_view a, std::string_view m, std::string_view z) {
            std::string s(a);
            for (std::size_t k = 0; k < cols; ++k) s += repeat("\u2500", w[k] + 2 * pad) + std::string(k + 1 < cols ? m : z);
            add({{spaces(left)}, {std::move(s), border}});
        };
        std::vector<std::vector<std::vector<Segs>>> wrapped;
        bool tall = false;
        for (std::size_t r = 0; r < cells.size(); ++r) {
            auto& row = wrapped.emplace_back();
            for (std::size_t k = 0; k < cols; ++k) {
                row.push_back(flow(cells[r][k], w[k], side(k)));
                tall |= r > 0 && row.back().size() > 1;
            }
        }
        const int first = line;
        rule("\u250c", "\u252c", "\u2510");
        for (std::size_t r = 0; r < wrapped.size(); ++r) {
            if (r == 1 || (r > 1 && tall)) rule("\u251c", "\u253c", "\u2524");   // (rows of several lines are told apart)
            line = std::min(first + static_cast<int>(r) + (r > 0), std::max(first, next_line - 1));
            std::size_t high = 1;
            for (const auto& c : wrapped[r]) high = std::max(high, c.size());
            for (std::size_t y = 0; y < high; ++y) {
                Segs row{{spaces(left)}, {"\u2502", border}};
                for (std::size_t k = 0; k < cols; ++k) {
                    row.push_back({spaces(pad)});
                    int used = 0;
                    if (y < wrapped[r][k].size()) {
                        used = width_of(wrapped[r][k][y]);
                        std::ranges::move(wrapped[r][k][y], std::back_inserter(row));
                    }
                    row.push_back({spaces(w[k] - used + pad)});
                    row.push_back({"\u2502", border});
                }
                add(std::move(row));
            }
        }
        rule("\u2514", "\u2534", "\u2518");
    }

    void math(const md::Block& b) {
        auto rows = display_math(b.text);
        int w = 0;
        for (const auto& r : rows) w = std::max(w, width_of(r));
        if (w > room) {   // too wide to stack: on one line, wrapped
            for (auto& l : flow({{inline_math(b.text), style(Face::doc_math)}}, room, 'c')) add(std::move(l));
            return;
        }
        for (auto& r : rows) {
            r.insert(r.begin(), {spaces((room - w) / 2)});
            add(std::move(r));
        }
    }

    [[nodiscard]] Layout run() {
        measure_markers();
        const md::Block* before = nullptr;
        out.rows.push_back({});   // a little air over it
        for (std::size_t i = 0; i < doc.size(); ++i) {
            const auto& b = doc[i];
            if (hidden(b)) continue;
            line = b.line;
            int deep = 0;
            for (int f = b.fold; f >= 0; f = doc[static_cast<std::size_t>(f)].fold) deep += 2;
            // left of it: the folds and the list its quotes are in, their bars, the list inside them
            const std::size_t in = b.quote > 0;
            const bool is_item = b.kind == K::item;
            const int inner = is_item && b.level == 0 ? (width >= 40 && !in ? 2 : 0) : text_at(in, is_item ? b.level : b.indent);
            const int most = std::max(0, width - std::min(width, 16));   // (a page deep in lists keeps some room for words)
            const int outer = std::min(deep + (in ? text_at(0, b.outer) : 0), most);
            const int quotes = std::min(b.quote, (most - outer) / 2 + (b.quote > 0));
            const int inside = std::min(inner, std::max(0, most - outer - 2 * quotes));
            if (is_item) {
                auto& v = text_col[in];
                v.resize(static_cast<std::size_t>(std::max(0, b.level)), inner);
                v.push_back(inner + marker_w[i] + 1);
            }

            // the air over it; a quote's bars run on through it
            const bool first_note = is_item && b.anchor.starts_with("fn-") && !(before && before->anchor.starts_with("fn-"));
            const bool goes_on = before && before->quote > 0 && b.quote > 0 && before->alert == b.alert && before->outer == b.outer;
            if (before) {
                const bool list = is_item && before->kind == K::item && !first_note;
                int air = list ? b.loose : b.kind == K::heading && b.level <= 2 ? 2 : 1;
                if (before->kind == K::heading && before->level > 2) air = std::min(air, b.kind == K::heading ? 1 : 0);
                lead.clear();
                if (goes_on) lead.push_back({spaces(outer)}), bars(lead, b, std::min({before->quote, b.quote, quotes}));
                const int to = std::exchange(line, before->line);
                for (int k = 0; k < air; ++k) add({});
                line = to;
            }
            lead.clear();
            if (outer > 0) lead.push_back({spaces(outer)});
            bars(lead, b, quotes);
            if (const auto* al = alert_of(b.alert); al && !goes_on) {
                std::string title(b.alert);
                title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
                add({{std::string(al->sign) + " " + title, style(al->face).with_bold()}});
            }
            if (inside > 0) lead.push_back({spaces(inside)});
            room = std::max(1, width - outer - 2 * quotes - inside);

            const int at = static_cast<int>(out.rows.size());
            if (!b.anchor.empty()) out.anchors.emplace(b.anchor, at);
            for (const auto& n : b.names) out.anchors.emplace(n, at);

            switch (b.kind) {
                case K::heading: heading(b); break;
                case K::item:    item(b, i); break;
                case K::code:    code(b); break;
                case K::math:    math(b); break;
                case K::rule:    add({{repeat("\u2500", room), style(Face::doc_rule)}}); break;
                case K::table: {
                    int next = b.line + 1'000'000;
                    for (std::size_t k = i + 1; k < doc.size(); ++k)
                        if (doc[k].line > b.line) { next = doc[k].line; break; }
                    table(b, next);
                    break;
                }
                case K::fold: {
                    const int a = act(Act::Kind::fold, keys[i], b.line);
                    Segs sign{{open(static_cast<int>(i)) ? "\u25be " : "\u25b8 ", style(Face::doc_marker), a}};
                    auto summary = words(b.spans, style(Face::doc_heading), std::max(1, room - 2));
                    for (auto& s : summary) if (s.act < 0) s.act = a;
                    for (auto& l : flow(summary, std::max(1, room - 2))) {
                        Segs row = std::exchange(sign, Segs{{"  "}});
                        std::ranges::move(l, std::back_inserter(row));
                        add(std::move(row));
                    }
                    if (!sign[0].text.starts_with(' ')) add(std::move(sign));   // (a fold without a summary)
                    break;
                }
                case K::quote:
                case K::paragraph:
                    for (auto& l : flow(words(b.spans, style(b.quote > 0 && b.alert.empty() ? Face::doc_dim : Face::default_), room), room, b.side)) add(std::move(l));
                    break;
            }
            before = &b;
        }
        out.rows.push_back({.line = line});
        int at = 0;   // (one that was cut off is where the one before it is)
        for (auto& a : out.acts) at = a.row = a.row < 0 ? at : a.row;
        return std::move(out);
    }
};

} // namespace

std::vector<std::string> fold_keys(const std::vector<md::Block>& doc) {
    std::vector<std::string> out(doc.size());
    std::map<std::string, int> seen;
    for (std::size_t i = 0; i < doc.size(); ++i) {
        if (doc[i].kind != K::fold) continue;
        for (const auto& s : doc[i].spans) out[i] += s.text;
        out[i] += "#" + std::to_string(seen[out[i]]++);
    }
    return out;
}

Layout lay_out(const std::vector<md::Block>& doc, int width, const Folds& turned, const Placing& placing) {
    return Builder{.doc = doc, .width = std::max(1, width), .turned = turned, .placing = placing}.run();
}

int Layout::row_of(double at) const noexcept {
    if (marks.empty() || at <= 0) return 0;
    const auto next = std::ranges::upper_bound(marks, at, {}, [](const auto& m) { return static_cast<double>(m.first); });
    if (next == marks.begin()) return 0;
    const auto& a = *std::prev(next);
    if (next == marks.end()) return a.second;
    return a.second + static_cast<int>((at - a.first) / (next->first - a.first) * (next->second - a.second));
}

int Layout::act_at(int row, int x) const noexcept {
    if (row < 0 || x < 0 || static_cast<std::size_t>(row) >= rows.size()) return -1;
    for (const auto& s : rows[static_cast<std::size_t>(row)].segs) {
        const int w = maya::string_width(s.text);
        if (x < w) return s.act;
        x -= w;
    }
    return -1;
}

} // namespace eemacs::tui::document
