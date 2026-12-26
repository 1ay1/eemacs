// eemacs::app — the faces web pages are drawn in (web_fonts.hpp).

#include "web_fonts.hpp"

#include <algorithm>
#include <map>
#include <memory>
#include <span>

#include <mayag/font/system.hpp>

#include "woff.hpp"

namespace eemacs::app {

[[nodiscard]] std::shared_ptr<mayag::typo::FontStack> fonts();

namespace {

using Names = std::vector<std::string_view>;

[[nodiscard]] std::string lower(std::string_view s) {
    std::string r(s);
    for (char& c : r)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return r;
}

/// The families that stand in for a name: CSS's own generic ones, and the
/// free faces cut to the widths of the ones pages ask for.
[[nodiscard]] const Names& instead_of(const std::string& name) {
    static const std::map<std::string, Names, std::less<>> table{
        {"sans-serif", {"Liberation Sans", "Arimo", "Noto Sans", "DejaVu Sans", "Helvetica", "Arial"}},
        {"arial", {"Liberation Sans", "Arimo"}},
        {"helvetica", {"Liberation Sans", "Arimo"}},
        {"helvetica neue", {"Liberation Sans", "Arimo"}},
        {"serif", {"Liberation Serif", "Tinos", "Noto Serif", "DejaVu Serif", "Times New Roman", "Times"}},
        {"times", {"Liberation Serif", "Tinos"}},
        {"times new roman", {"Liberation Serif", "Tinos"}},
        {"georgia", {"Gelasio"}},
        {"courier new", {"Liberation Mono", "Cousine"}},
        {"courier", {"Liberation Mono", "Cousine"}},
        {"calibri", {"Carlito"}},
        {"cambria", {"Caladea"}},
    };
    static const Names none;
    const auto it = table.find(name);
    return it == table.end() ? none : it->second;
}

/// The names a list has after a web font's files, as families that are here:
/// what is looked in for a letter the web font has none for.
[[nodiscard]] std::string installed(std::string_view css) {
    const auto& db = mayag::typo::system::Database::instance();
    std::string out;
    const auto add = [&](std::string_view family) {
        if (!family.empty()) out.append(out.empty() ? "" : ",").append(family);
    };
    while (!css.empty()) {
        const auto comma = css.find(',');
        std::string_view one = css.substr(0, comma);
        css = comma == std::string_view::npos ? std::string_view() : css.substr(comma + 1);
        if (one.starts_with("files:")) {
            add(one);
            continue;
        }
        const auto from = one.find_first_not_of(" \t\n\"'");
        if (from == std::string_view::npos) continue;
        one = one.substr(from, one.find_last_not_of(" \t\n\"'") - from + 1);
        const std::string name = lower(one);
        const auto first_of = [&](const auto& names) {
            for (const std::string_view n : names)
                if (const auto* e = db.find(n)) {
                    add(e->family);
                    return;
                }
        };
        if (const auto* e = db.find(one)) add(e->family);
        else if (name == "monospace" || name == "ui-monospace") first_of(mayag::typo::system::mono_font_families());
        else first_of(instead_of(name));
    }
    return out;
}

/// Which role plays which family, and since when nobody asked for it.
struct Roles {
    struct Held { std::string family; std::uint64_t asked = 0; };
    std::map<std::string, std::string, std::less<>> by_css;   // a CSS list's family
    std::map<std::string, std::size_t, std::less<>> by_family;
    std::vector<Held>    held;
    std::vector<WebFace> wanted;
    std::uint64_t        now = 0;

    [[nodiscard]] mayag::FontFamily of(std::string_view css) {
        auto it = by_css.find(css);
        if (it == by_css.end()) it = by_css.emplace(std::string(css), css.starts_with("files:") ? std::string(css) : web_family(css)).first;
        const std::string& family = it->second;
        if (family.empty()) return mayag::FontFamily::ui;
        if (family == "mono") return mayag::FontFamily::mono;
        ++now;
        if (const auto at = by_family.find(family); at != by_family.end()) {
            held[at->second].asked = now;
            return mayag::custom_family(at->second);
        }
        std::size_t n = held.size();
        if (n < mayag::custom_family_count) held.emplace_back();
        else {
            n = static_cast<std::size_t>(std::ranges::min_element(held, {}, &Held::asked) - held.begin());
            by_family.erase(held[n].family);
        }
        held[n] = {family, now};
        by_family.emplace(family, n);
        const auto comma = family.starts_with("files:") ? family.find(',') : std::string::npos;
        wanted.push_back({mayag::custom_family(n), family.substr(0, comma), comma == std::string::npos ? std::string() : installed(std::string_view(family).substr(comma + 1))});
        return mayag::custom_family(n);
    }
};

Roles g_window;   // the UI thread's

} // namespace

std::string web_family(std::string_view css) {
    const auto& db = mayag::typo::system::Database::instance();
    while (!css.empty()) {
        const auto comma = css.find(',');
        std::string_view one = css.substr(0, comma);
        css = comma == std::string_view::npos ? std::string_view() : css.substr(comma + 1);
        const auto cut = [&](std::string_view chars) {
            while (!one.empty() && chars.find(one.front()) != std::string_view::npos) one.remove_prefix(1);
            while (!one.empty() && chars.find(one.back()) != std::string_view::npos) one.remove_suffix(1);
        };
        cut(" \t\n\"'");
        const std::string name = lower(one);
        if (name.empty()) continue;
        if (name == "system-ui" || name == "ui-sans-serif" || name == "-apple-system" || name == "blinkmacsystemfont") return {};
        if (name == "monospace" || name == "ui-monospace") return "mono";
        if (const auto* e = db.find(one)) return e->family;
        for (const std::string_view other : instead_of(name))
            if (const auto* e = db.find(other)) return e->family;
        if (name == "sans-serif" || name == "serif") return {};
    }
    const Names& serif = instead_of("serif");   // what a page that says nothing is set in
    for (const std::string_view other : serif)
        if (const auto* e = db.find(other)) return e->family;
    return {};
}

mayag::FontFamily web_face(std::string_view css) { return g_window.of(css); }

std::vector<WebFace> web_faces_wanted() { return std::exchange(g_window.wanted, {}); }
bool web_faces_waiting() noexcept { return !g_window.wanted.empty(); }

namespace {

/// A tab's process has a stack of its own, only to measure with.
struct Measure {
    std::shared_ptr<mayag::typo::FontStack> stack = fonts();
    mayag::typo::StackMeasurer              measurer{*stack};
    Roles                                   roles;

    [[nodiscard]] mayag::FontFamily face(const std::string& family) {
        const mayag::FontFamily role = roles.of(family);
        namespace sys = mayag::typo::system;
        for (const WebFace& f : std::exchange(roles.wanted, {})) {
            if (const auto got = sys::load_family(f.family); !got.empty()) (void)sys::attach_loaded(*stack, f.role, got);
            else stack->unset_family(f.role);
            (void)sys::attach_fallbacks(*stack, f.role, sys::load_fallbacks(f.fallbacks));
        }
        return role;
    }
};
[[nodiscard]] Measure& measure() {
    static Measure m;
    return m;
}

} // namespace

eemacs::elisp::TextMetrics web_text_metrics(const std::string& family, int weight, bool italic) {
    Measure& m = measure();
    const auto fm = m.stack->metrics(1000.0f, m.face(family));
    return {.ascent = static_cast<double>(fm.ascent) / 1000, .descent = static_cast<double>(fm.descent) / 1000, .gap = static_cast<double>(std::max(0.0f, fm.line_gap)) / 1000,
            .x_height = static_cast<double>(fm.x_height) / 1000, .zero = web_text_width("0", family, 1000, weight, italic) / 1000};
}

WebText web_text(const std::string& family) {
    Measure& m = measure();
    return {m.stack.get(), m.face(family)};
}

std::string web_unpack_font(const std::string& bytes) {
    const auto font = unpack_font({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
    return {font.begin(), font.end()};
}

double web_text_width(const std::string& text, const std::string& family, double size, int weight, bool italic) {
    Measure& m = measure();
    mayag::TextStyle st;
    st.family = m.face(family);
    st.size = static_cast<float>(size);
    st.weight = static_cast<mayag::FontWeight>(std::clamp(weight, 100, 900));
    st.italic = italic;
    return static_cast<double>(m.measurer.advance(text, st));
}

} // namespace eemacs::app
