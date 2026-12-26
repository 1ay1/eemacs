// eemacs::gui — themes. Each is a Palette (the scheme's own hues); every
// face is DERIVED from it in one place, so all themes treat region, hl-line,
// matches, bars and popups the same way and only the hues differ.

#include <eemacs/gui/face/face.hpp>

#include <eemacs/core/themes.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <unistd.h>
#include <unordered_map>
#include <vector>

#include <mayag/widget/sheet.hpp>

namespace eemacs::gui {

namespace {

using mayag::rgb;

struct Palette {
    std::string_view name;
    mayag::Mode      mode;
    // surfaces, back to front
    Rgb crust, mantle, base, surface0, surface1, surface2, overlay;
    // text
    Rgb text, subtext, muted;
    // hues
    Rgb accent, blue, sky, teal, green, yellow, peach, red, pink, lavender;
    /// One of mayag's stock looks: its metrics (corners, spacing, depth,
    /// motion) come along with its colours.
    const mayag::Theme* look = nullptr;
};

[[nodiscard]] constexpr Rgb mix(Rgb a, Rgb b, float t) noexcept { return mayag::mix(a, b, t); }

/// `fg` moved in Oklch lightness only as far as it must to read on `bg`
/// (hue kept): every theme is legible by construction, then audited.
[[nodiscard]] constexpr Rgb read(Rgb fg, Rgb bg, float target) noexcept { return mayag::legible(fg, bg, target); }

/// `bg` tinted towards `hue` by `t`, or by as much less as keeps `ink` reading on it.
[[nodiscard]] constexpr Rgb wash(Rgb bg, Rgb hue, float t, Rgb ink, float need) noexcept {
    Rgb out = mix(bg, hue, t);
    for (int i = 0; i < 12 && mayag::contrast_ratio(ink, out) < need; ++i) out = mix(bg, hue, t *= 0.85f);
    return out;
}

/// The ink for text on `accent`: the darker or the lighter of the two,
/// whichever reads better there.
[[nodiscard]] constexpr Rgb on_accent(Rgb dark_ink, Rgb light_ink, Rgb accent) noexcept {
    const Rgb pick = mayag::contrast_ratio(dark_ink, accent) >= mayag::contrast_ratio(light_ink, accent) ? dark_ink : light_ink;
    return read(pick, accent, 4.6f);
}

[[nodiscard]] constexpr EmacsTheme make(const Palette& p) {
    const bool dark = p.mode == mayag::Mode::dark;
    EmacsTheme t{};
    t.name = p.name;

    // mayag's chrome palette, aligned to ours so its controls match.
    t.chrome = p.look ? *p.look : mayag::derive({.accent = p.accent, .mode = p.mode, .roundness = 0.9f, .density = 0.9f});
    t.chrome.background     = p.base;
    t.chrome.surface        = p.mantle;
    t.chrome.surface_raised = p.surface0;
    t.chrome.overlay        = p.overlay;
    t.chrome.text_primary   = p.text;
    t.chrome.text_secondary = p.subtext;
    t.chrome.text_disabled  = p.muted;
    t.chrome.border         = p.surface0;
    t.chrome.border_strong  = p.surface1;
    t.chrome.accent         = p.accent;
    t.chrome.focus_ring     = p.accent;
    t.chrome.success        = p.green;
    t.chrome.warning        = p.yellow;
    t.chrome.danger         = p.red;
    t.chrome.info           = p.sky;

    t.bg_frame      = p.crust;
    t.bg_window     = p.base;
    t.bg_window_dim = mix(p.base, p.mantle, 0.55f);
    t.bg_bar        = p.mantle;
    t.bg_bar_active = mix(p.mantle, p.accent, dark ? 0.10f : 0.08f);
    t.bg_popup      = p.overlay;
    t.bg_hover      = mix(p.overlay, p.text, dark ? 0.06f : 0.05f);
    t.bg_selected   = mix(p.overlay, p.accent, dark ? 0.24f : 0.16f);
    t.line_border   = p.surface0;
    t.line_strong   = p.surface1;

    t.fg_default   = p.text;
    t.fg_dim       = p.subtext;
    t.fg_faint     = p.muted;
    t.fg_accent    = p.accent;
    t.fg_on_accent = dark ? p.crust : p.base;
    t.fg_link      = p.sky;
    t.fg_success   = p.green;
    t.fg_warning   = p.yellow;
    t.fg_error     = p.red;
    t.fg_info      = p.sky;

    t.region          = mix(p.base, p.accent, dark ? 0.26f : 0.20f);
    t.region_dim      = mix(p.base, p.surface2, 0.35f);
    t.hl_line         = mix(p.base, p.text, dark ? 0.035f : 0.04f);
    t.cursor          = p.accent;
    t.match           = mix(p.base, p.peach, dark ? 0.42f : 0.45f);
    t.lazy_highlight  = mix(p.base, p.yellow, dark ? 0.18f : 0.22f);
    t.paren_match     = mix(p.base, p.teal, dark ? 0.35f : 0.30f);
    t.trailing_ws     = mix(p.base, p.red, 0.30f);
    t.fill_column     = mix(p.base, p.text, 0.07f);
    t.line_number     = mix(p.base, p.muted, 0.75f);
    t.line_number_cur = p.accent;
    t.git_added       = p.green;
    t.git_modified    = p.blue;
    t.git_removed     = p.red;

    t.fl_keyword      = p.accent;
    t.fl_type         = p.yellow;
    t.fl_function     = p.blue;
    t.fl_string       = p.green;
    t.fl_number       = p.peach;
    t.fl_comment      = p.muted;
    t.fl_constant     = p.peach;
    t.fl_operator     = p.sky;
    t.fl_punctuation  = mix(p.subtext, p.muted, 0.5f);
    t.fl_preprocessor = p.pink;
    t.fl_property     = p.lavender;
    // Faces that carry reading text are lifted to their contrast targets
    // against the surfaces they sit on (AAA for body text, AA for code).
    const Rgb hl = t.hl_line;
    t.fg_default   = read(read(read(p.text, p.base, 7.2f), hl, 7.0f), p.overlay, 7.0f);
    t.fg_dim       = read(p.subtext, p.mantle, 4.8f);
    t.fg_faint     = read(p.muted, p.base, 3.2f);
    t.fg_on_accent = read(dark ? p.crust : p.base, p.accent, 4.6f);
    t.fl_keyword   = read(p.accent, p.base, 4.6f);
    t.fl_type      = read(p.yellow, p.base, 4.6f);
    t.fl_function  = read(p.blue, p.base, 4.6f);
    t.fl_string    = read(p.green, p.base, 4.6f);
    t.fl_number    = read(p.peach, p.base, 4.6f);
    t.fl_constant  = read(p.peach, p.base, 4.6f);
    t.fl_operator  = read(p.sky, p.base, 4.6f);
    t.fl_comment   = read(p.muted, p.base, 3.2f);
    t.fl_preprocessor = read(p.pink, p.base, 4.6f);
    t.fl_property  = read(p.lavender, p.base, 4.6f);
    t.fl_builtin   = read(p.red, p.base, 4.6f);
    t.fl_heading   = t.fl_keyword;
    t.fg_accent    = read(p.accent, p.base, 3.2f);
    t.fg_on_accent = on_accent(dark ? p.crust : p.text, dark ? p.text : p.base, t.fg_accent);
    // washes of the accent stay dark (or light) enough for the text on them
    t.region      = wash(p.base, p.accent, dark ? 0.26f : 0.20f, t.fg_default, 4.6f);
    t.bg_selected = wash(p.overlay, p.accent, dark ? 0.24f : 0.16f, t.fg_default, 4.6f);
    t.fg_success   = read(p.green, p.base, 4.6f);
    t.fg_warning   = read(p.yellow, p.base, 4.6f);
    t.fg_error     = read(p.red, p.base, 4.6f);
    t.fg_info      = read(p.sky, p.base, 4.6f);
    t.line_number  = read(t.line_number, p.base, 2.2f);
    t.chrome.text_primary = t.fg_default;
    t.chrome.on_accent = t.fg_on_accent;
    // the accents Settings offers: blue, teal, green, yellow, orange, red, pink, purple, each as
    // light (on a dark theme) or as deep (on a light one) as reads there (Oklch: all equally strong)
    {
        constexpr float kHue[] = {255, 195, 148, 95, 58, 25, 350, 300};
        for (std::size_t i = 0; i < t.hues.size(); ++i)
            t.hues[i] = mayag::gamut_map(mayag::oklch(dark ? 0.78f : 0.52f, dark ? 0.13f : 0.15f, kHue[i]));
    }
    return t;
}

/// A catalogue theme's colours as a Palette.
[[nodiscard]] constexpr Palette palette_of(const eemacs::core::ThemeSpec& s) noexcept {
    const auto c = [](std::uint32_t h) {
        return mayag::rgb8(static_cast<std::uint8_t>(h >> 16), static_cast<std::uint8_t>(h >> 8), static_cast<std::uint8_t>(h));
    };
    return {
        .name = s.name, .mode = s.dark ? mayag::Mode::dark : mayag::Mode::light,
        .crust = c(s.bg.crust), .mantle = c(s.bg.mantle), .base = c(s.bg.base),
        .surface0 = c(s.bg.surface0), .surface1 = c(s.bg.surface1), .surface2 = c(s.bg.surface2), .overlay = c(s.bg.overlay),
        .text = c(s.ink.text), .subtext = c(s.ink.subtext), .muted = c(s.ink.muted),
        .accent = c(s.hue.accent), .blue = c(s.hue.blue), .sky = c(s.hue.sky), .teal = c(s.hue.teal),
        .green = c(s.hue.green), .yellow = c(s.hue.yellow), .peach = c(s.hue.peach), .red = c(s.hue.red),
        .pink = c(s.hue.pink), .lavender = c(s.hue.lavender),
    };
}

/// A catalogue theme: every face from its palette, then the syntax colours
/// the scheme paints its own way (each still lifted until it reads).
[[nodiscard]] constexpr EmacsTheme of_spec(const eemacs::core::ThemeSpec& s) {
    const Palette p = palette_of(s);
    EmacsTheme t = make(p);
    const auto own = [&](Rgb EmacsTheme::*f, std::uint32_t h, float target) {
        if (h) t.*f = read(mayag::rgb8(static_cast<std::uint8_t>(h >> 16), static_cast<std::uint8_t>(h >> 8),
                                       static_cast<std::uint8_t>(h)), p.base, target);
    };
    own(&EmacsTheme::fl_keyword, s.syn.keyword, 4.6f);
    own(&EmacsTheme::fl_heading, s.syn.keyword, 4.6f);
    own(&EmacsTheme::fl_function, s.syn.function, 4.6f);
    own(&EmacsTheme::fl_string, s.syn.string, 4.6f);
    own(&EmacsTheme::fl_type, s.syn.type, 4.6f);
    own(&EmacsTheme::fl_number, s.syn.number, 4.6f);
    own(&EmacsTheme::fl_constant, s.syn.number, 4.6f);
    own(&EmacsTheme::fl_operator, s.syn.op, 4.6f);
    own(&EmacsTheme::fl_property, s.syn.property, 4.6f);
    own(&EmacsTheme::fl_builtin, s.syn.builtin, 4.6f);
    own(&EmacsTheme::fl_comment, s.syn.comment, 3.2f);
    return t;
}

[[nodiscard]] EmacsTheme named(std::string_view name) { return of_spec(*eemacs::core::theme_spec(name)); }

} // namespace

namespace themes {
/// One of mayag's stock themes as an editor's: its surfaces and accent as
/// they are, and the hues code is coloured in at the lightness that reads on
/// them (Oklch, so every hue is as strong as the next).
[[nodiscard]] constexpr Palette of_mayag(std::string_view name, const mayag::Theme& th) {
    const bool dark = th.mode == mayag::Mode::dark;
    const auto hue = [dark](float h) { return mayag::gamut_map(mayag::oklch(dark ? 0.80f : 0.50f, 0.12f, h)); };
    constexpr Rgb black = rgb<0x000000>;
    return {
        .name = name, .mode = th.mode,
        .crust = dark ? mix(th.background, black, 0.35f) : th.overlay,
        .mantle = dark ? mix(th.background, black, 0.18f) : th.surface,
        .base = th.background,
        .surface0 = th.border, .surface1 = th.border_strong, .surface2 = mix(th.border_strong, th.text_primary, 0.2f),
        .overlay = dark ? th.surface : th.surface_raised,
        .text = th.text_primary, .subtext = th.text_secondary, .muted = th.text_disabled,
        .accent = th.accent, .blue = hue(255), .sky = hue(220), .teal = hue(185), .green = hue(145), .yellow = hue(90),
        .peach = hue(55), .red = hue(25), .pink = hue(350), .lavender = hue(290),
        .look = &th,
    };
}

const EmacsTheme eemacs_mocha   = named("eemacs-mocha");
const EmacsTheme modus_vivendi  = named("modus-vivendi");
const EmacsTheme modus_operandi = named("modus-operandi");
const EmacsTheme tokyo_night    = named("tokyo-night");
const EmacsTheme gruvbox_dark   = named("gruvbox-dark");
const EmacsTheme nord           = named("nord");
const EmacsTheme rose_pine_dawn = named("rose-pine-dawn");
// mayag's stock themes: six palettes, and three looks (a shape as well as colours)
const EmacsTheme midnight = make(of_mayag("eemacs-midnight", mayag::themes::midnight));
const EmacsTheme ember    = make(of_mayag("eemacs-ember", mayag::themes::ember));
const EmacsTheme forest   = make(of_mayag("eemacs-forest", mayag::themes::forest));
const EmacsTheme orchid   = make(of_mayag("eemacs-orchid", mayag::themes::orchid));
const EmacsTheme daylight = make(of_mayag("eemacs-daylight", mayag::themes::daylight));
const EmacsTheme paper    = make(of_mayag("eemacs-paper", mayag::themes::paper));
const EmacsTheme square   = make(of_mayag("eemacs-square", mayag::themes::square));
const EmacsTheme soft     = make(of_mayag("eemacs-soft", mayag::themes::soft));
const EmacsTheme compact  = make(of_mayag("eemacs-compact", mayag::themes::compact));

namespace {
/// mayag's looks (a shape and a sheet of their own as well as colours): made
/// once, since a theme keeps a pointer to the one it wears.
[[nodiscard]] const mayag::Theme& look_glass()    { static const mayag::Theme t = mayag::looks::glass();    return t; }
[[nodiscard]] const mayag::Theme& look_refined()  { static const mayag::Theme t = mayag::looks::refined();  return t; }
[[nodiscard]] const mayag::Theme& look_terminal() { static const mayag::Theme t = mayag::looks::terminal(); return t; }
[[nodiscard]] const mayag::Theme& look_brutal()   { static const mayag::Theme t = mayag::looks::brutal();   return t; }

/// Every theme. Its names are known at once; a theme's colours are worked
/// out the first time it is asked for (there are some seven hundred, and a
/// start shows one). In order: the catalogue's own dark themes, mayag's dark
/// looks, the catalogue's light themes, mayag's light looks, then every
/// terminal colour scheme by name.
struct Table {
    struct Entry {
        std::string_view               name;
        bool                           dark = true;
        Kind                           kind = Kind::editor;
        const EmacsTheme*              fixed = nullptr;                // made already (the named ones)
        const eemacs::core::ThemeSpec* spec = nullptr;                 // ... or made from this
        const mayag::Theme&          (*look)() = nullptr;              // ... or from this look of mayag's
    };
    std::vector<Entry>                                 entries;
    std::unordered_map<std::string_view, std::size_t>  by_name;
    mutable std::mutex                                 m;
    mutable std::vector<std::unique_ptr<EmacsTheme>>   made;
    mutable std::vector<const EmacsTheme*>             everything;     // all(), once asked for

    Table() {
        const auto specs = eemacs::core::theme_specs();
        const std::size_t own = eemacs::core::curated_theme_count();
        static constexpr const EmacsTheme* kNamed[] = {&eemacs_mocha, &modus_vivendi, &modus_operandi, &tokyo_night,
                                                       &gruvbox_dark, &nord, &rose_pine_dawn};
        const auto add = [&](bool dark) {
            for (std::size_t i = 0; i < own; ++i) {
                const auto& s = specs[i];
                if (s.dark != dark) continue;
                const EmacsTheme* have = nullptr;
                for (const auto* n : kNamed)
                    if (n->name == s.name) have = n;
                entries.push_back({.name = s.name, .dark = dark, .kind = Kind::editor, .fixed = have, .spec = &s});
            }
        };
        const auto stock = [&](const EmacsTheme* t) {
            entries.push_back({.name = t->name, .dark = t->chrome.mode == mayag::Mode::dark, .kind = Kind::look, .fixed = t});
        };
        add(true);
        for (const auto* t : {&midnight, &ember, &forest, &orchid, &square, &compact}) stock(t);
        entries.push_back({.name = "eemacs-glass", .dark = true, .kind = Kind::look, .look = &look_glass});
        entries.push_back({.name = "eemacs-refined", .dark = true, .kind = Kind::look, .look = &look_refined});
        entries.push_back({.name = "eemacs-terminal", .dark = true, .kind = Kind::look, .look = &look_terminal});
        add(false);
        for (const auto* t : {&daylight, &paper, &soft}) stock(t);
        entries.push_back({.name = "eemacs-brutal", .dark = false, .kind = Kind::look, .look = &look_brutal});
        for (std::size_t i = own; i < specs.size(); ++i)
            entries.push_back({.name = specs[i].name, .dark = specs[i].dark, .kind = Kind::scheme, .spec = &specs[i]});
        made.resize(entries.size());
        for (std::size_t i = 0; i < entries.size(); ++i) by_name.emplace(entries[i].name, i);
    }

    [[nodiscard]] const EmacsTheme& at(std::size_t i) const {
        const Entry& e = entries[i % entries.size()];
        if (e.fixed) return *e.fixed;
        std::lock_guard lk(m);
        auto& slot = made[i % entries.size()];
        if (!slot) slot = std::make_unique<EmacsTheme>(e.spec ? of_spec(*e.spec) : make(of_mayag(e.name, e.look())));
        return *slot;
    }
};
[[nodiscard]] const Table& table() {
    static const Table t;
    return t;
}
} // namespace

std::size_t count() noexcept { return table().entries.size(); }
std::string_view name(std::size_t i) noexcept { return table().entries[i % table().entries.size()].name; }
bool dark(std::size_t i) noexcept { return table().entries[i % table().entries.size()].dark; }
Kind kind(std::size_t i) noexcept { return table().entries[i % table().entries.size()].kind; }
const EmacsTheme& at(std::size_t i) { return table().at(i); }

std::optional<std::size_t> index_of(std::string_view name) noexcept {
    if (const auto* s = eemacs::core::theme_spec(name)) name = s->name;   // a name it used to have
    const auto& t = table();
    const auto it = t.by_name.find(name);
    return it == t.by_name.end() ? std::nullopt : std::optional(it->second);
}

std::span<const EmacsTheme* const> all() noexcept {
    const auto& t = table();
    {
        std::lock_guard lk(t.m);
        if (!t.everything.empty()) return t.everything;
    }
    std::vector<const EmacsTheme*> every;
    every.reserve(t.entries.size());
    for (std::size_t i = 0; i < t.entries.size(); ++i) every.push_back(&t.at(i));
    std::lock_guard lk(t.m);
    if (t.everything.empty()) t.everything = std::move(every);
    return t.everything;
}

const EmacsTheme* find(std::string_view name) noexcept {
    const auto i = index_of(name);
    return i ? &at(*i) : nullptr;
}

EmacsTheme accented(EmacsTheme t, Rgb accent) {
    const bool dark = t.chrome.mode == mayag::Mode::dark;
    t.fg_accent = read(accent, t.bg_window, 3.2f);
    t.cursor = t.line_number_cur = accent;
    t.bg_bar_active = mix(t.bg_bar, accent, dark ? 0.10f : 0.08f);
    t.bg_selected = wash(t.bg_popup, accent, dark ? 0.24f : 0.16f, t.fg_default, 4.6f);
    t.region = wash(t.bg_window, accent, dark ? 0.26f : 0.20f, t.fg_default, 4.6f);
    t.fg_on_accent = on_accent(dark ? t.bg_frame : t.fg_default, dark ? t.fg_default : t.bg_window, t.fg_accent);
    t.chrome.accent = t.chrome.focus_ring = t.fg_accent;
    t.chrome.on_accent = t.fg_on_accent;
    return t;
}

EmacsTheme contrasted(EmacsTheme t) {
    // lines that part panels read at a glance; secondary text a step nearer the text
    t.line_border = mix(t.line_border, t.fg_default, 0.30f);
    t.line_strong = mix(t.line_strong, t.fg_default, 0.38f);
    t.fg_dim = mix(t.fg_dim, t.fg_default, 0.55f);
    t.fg_faint = mix(t.fg_faint, t.fg_default, 0.40f);
    t.line_number = mix(t.line_number, t.fg_default, 0.35f);
    t.fl_comment = mix(t.fl_comment, t.fg_default, 0.30f);
    t.chrome.border = t.line_border;
    t.chrome.border_strong = t.line_strong;
    t.chrome.text_secondary = t.fg_dim;
    t.chrome.line_hairline = 1.0f;
    t.chrome.line_focus = 2.5f;
    return t;
}

EmacsTheme translucent(EmacsTheme t, float opacity) {
    // the surfaces that fill the window let the desktop through; popups stay solid
    const auto see = [&](Rgb c) { c.a *= opacity; return c; };
    t.bg_frame = see(t.bg_frame);
    t.bg_bar = see(t.bg_bar);
    t.bg_window = see(t.bg_window);
    t.bg_window_dim = see(t.bg_window_dim);
    t.bg_bar_active = see(t.bg_bar_active);
    t.chrome.window_opacity = opacity;
    // frosted, where the desktop can: what shows through is blurred, so text stays readable over it
    t.chrome.window_blur = 24.0f;
    return t;
}

namespace {

[[nodiscard]] std::uint32_t hex_of(Rgb c) noexcept {
    auto ch = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return ch(c.c0) << 16 | ch(c.c1) << 8 | ch(c.c2);
}
[[nodiscard]] Rgb rgb_of(std::uint32_t h) noexcept {
    return mayag::rgb8(static_cast<std::uint8_t>(h >> 16), static_cast<std::uint8_t>(h >> 8), static_cast<std::uint8_t>(h));
}
[[nodiscard]] std::string lisp_hex(Rgb c) {
    char b[16];
    std::snprintf(b, sizeof b, "\"#%06x\"", hex_of(c));
    return b;
}

/// The faces a house theme sets: (face, foreground, background). Null = unset.
struct FaceRule { const char* face; Rgb EmacsTheme::*fg; Rgb EmacsTheme::*bg; };
constexpr FaceRule kRules[] = {
    {"default", &EmacsTheme::fg_default, &EmacsTheme::bg_window},
    {"region", nullptr, &EmacsTheme::region},
    {"hl-line", nullptr, &EmacsTheme::hl_line},
    {"cursor", nullptr, &EmacsTheme::cursor},
    {"fringe", &EmacsTheme::line_number, &EmacsTheme::bg_window},
    {"mode-line", &EmacsTheme::fg_default, &EmacsTheme::bg_bar_active},
    {"mode-line-inactive", &EmacsTheme::fg_dim, &EmacsTheme::bg_bar},
    {"header-line", &EmacsTheme::fg_dim, &EmacsTheme::bg_bar},
    {"vertical-border", &EmacsTheme::line_border, nullptr},
    {"line-number", &EmacsTheme::line_number, nullptr},
    {"line-number-current-line", &EmacsTheme::line_number_cur, nullptr},
    {"isearch", &EmacsTheme::fg_default, &EmacsTheme::match},
    {"lazy-highlight", nullptr, &EmacsTheme::lazy_highlight},
    {"show-paren-match", nullptr, &EmacsTheme::paren_match},
    {"highlight", nullptr, &EmacsTheme::bg_hover},
    {"trailing-whitespace", nullptr, &EmacsTheme::trailing_ws},
    {"fill-column-indicator", &EmacsTheme::fill_column, nullptr},
    {"minibuffer-prompt", &EmacsTheme::fg_accent, nullptr},
    {"link", &EmacsTheme::fg_link, nullptr},
    {"shadow", &EmacsTheme::fg_faint, nullptr},
    {"error", &EmacsTheme::fg_error, nullptr},
    {"warning", &EmacsTheme::fg_warning, nullptr},
    {"success", &EmacsTheme::fg_success, nullptr},
    {"font-lock-keyword-face", &EmacsTheme::fl_keyword, nullptr},
    {"font-lock-type-face", &EmacsTheme::fl_type, nullptr},
    {"font-lock-function-name-face", &EmacsTheme::fl_function, nullptr},
    {"font-lock-string-face", &EmacsTheme::fl_string, nullptr},
    {"font-lock-number-face", &EmacsTheme::fl_number, nullptr},
    {"font-lock-comment-face", &EmacsTheme::fl_comment, nullptr},
    {"font-lock-doc-face", &EmacsTheme::fl_comment, nullptr},
    {"font-lock-constant-face", &EmacsTheme::fl_constant, nullptr},
    {"font-lock-builtin-face", &EmacsTheme::fl_builtin, nullptr},
    {"font-lock-preprocessor-face", &EmacsTheme::fl_preprocessor, nullptr},
    {"font-lock-variable-name-face", &EmacsTheme::fl_property, nullptr},
    {"font-lock-property-name-face", &EmacsTheme::fl_property, nullptr},
    {"font-lock-operator-face", &EmacsTheme::fl_operator, nullptr},
    {"font-lock-punctuation-face", &EmacsTheme::fl_punctuation, nullptr},
};

} // namespace

std::string theme_lisp(const EmacsTheme& t) {
    const std::string n(t.name);
    std::string s = ";;; " + n + "-theme.el --- eemacs house theme  -*- lexical-binding: t -*-\n"
                    ";; Generated by eemacs from its native palette; loads in GNU Emacs too.\n\n"
                    "(deftheme " + n + " \"The eemacs " + n + " theme.\")\n\n"
                    "(custom-theme-set-faces\n '" + n + "\n";
    for (const auto& r : kRules) {
        s += " '(" + std::string(r.face) + " ((t (";
        if (r.fg) s += ":foreground " + lisp_hex(t.*r.fg);
        if (r.fg && r.bg) s += ' ';
        if (r.bg) s += ":background " + lisp_hex(t.*r.bg);
        s += "))))\n";
    }
    // what a program in the terminal prints in colour: the theme's own, so
    // blue is readable on a dark window (Emacs's are for a white one)
    struct Ansi { std::string_view name; Rgb EmacsTheme::* ink; };
    static constexpr Ansi kAnsi[] = {
        {"black", &EmacsTheme::fg_faint},     {"red", &EmacsTheme::fg_error},        {"green", &EmacsTheme::fg_success},
        {"yellow", &EmacsTheme::fg_warning},  {"blue", &EmacsTheme::fl_function},    {"magenta", &EmacsTheme::fl_keyword},
        {"cyan", &EmacsTheme::fg_info},       {"white", &EmacsTheme::fg_default},
    };
    for (const std::string_view bright : {"", "bright-"})
        for (const auto& a : kAnsi)
            s += " '(ansi-color-" + std::string(bright) + std::string(a.name) + " ((t (:foreground " + lisp_hex(t.*a.ink) +
                 " :background " + lisp_hex(t.*a.ink) + "))))\n";
    s += ")\n\n(provide-theme '" + n + ")\n";
    return s;
}

bool write_theme_files(const std::string& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return false;
    // the themes as one number: files are rewritten only when one changed.
    // From their names and colours, and one file's text (it changes whenever
    // what a face is given does): writing 700 texts to find nothing changed
    // would be most of a start.
    std::uint64_t h = eemacs::core::theme_stamp();
    const auto mix_in = [&](std::string_view s) {
        for (const unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    };
    for (std::size_t i = 0; i < count(); ++i) mix_in(name(i));
    mix_in(theme_lisp(eemacs_mocha));
    mix_in(theme_lisp(midnight));
    const std::string stamp = std::to_string(h);
    {
        std::ifstream in(std::filesystem::path(dir) / ".themes");
        std::string old((std::istreambuf_iterator<char>(in)), {});
        if (old == stamp) return true;
    }
    for (std::size_t i = 0; i < count(); ++i) {
        const auto* t = &at(i);
        const auto path = std::filesystem::path(dir) / (std::string(t->name) + "-theme.el");
        const std::string text = theme_lisp(*t);
        // atomically: another eemacs may be loading this file right now
        const auto tmp = path.string() + "." + std::to_string(::getpid()) + ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << text;
            if (!out) return false;
        }
        std::filesystem::rename(tmp, path, ec);
        if (ec) { std::filesystem::remove(tmp, ec); return false; }
    }
    std::ofstream(std::filesystem::path(dir) / ".themes") << stamp;
    return true;
}

const EmacsTheme* house_for(const eemacs::core::FaceSet& fs) noexcept {
    const auto* t = find(fs.theme);
    const auto* d = fs.find("default");
    if (!t || !d || !d->has_bg || !d->has_fg) return nullptr;
    return d->bg == hex_of(t->bg_window) && d->fg == hex_of(t->fg_default) ? t : nullptr;
}

EmacsTheme from_faces(const eemacs::core::FaceSet& fs, const EmacsTheme& fallback) {
    if (const auto* house = house_for(fs)) return *house;   // its native palette, exactly
    const auto* def = fs.find("default");
    if (fs.stock || !def || !def->has_bg || !def->has_fg) return fallback;
    auto fg = [&](const char* face, Rgb dflt) {
        const auto* f = fs.find(face);
        return f && f->has_fg ? rgb_of(f->fg) : dflt;
    };
    const Rgb base = rgb_of(def->bg), text = rgb_of(def->fg);
    const bool dark = mayag::luminance(base) < mayag::luminance(text);
    const Rgb deep = dark ? mayag::colors::black : mix(base, mayag::colors::black, 0.6f);
    Palette p{
        .name = fs.theme.empty() ? std::string_view("custom") : std::string_view(fs.theme),
        .mode = dark ? mayag::Mode::dark : mayag::Mode::light,
        .crust = mix(base, deep, dark ? 0.35f : 0.12f),
        .mantle = mix(base, deep, dark ? 0.18f : 0.06f),
        .base = base,
        .surface0 = mix(base, text, 0.12f),
        .surface1 = mix(base, text, 0.22f),
        .surface2 = mix(base, text, 0.32f),
        .overlay = mix(base, text, dark ? 0.06f : 0.03f),
        .text = text,
        .subtext = mix(text, base, 0.25f),
        .muted = fg("shadow", fg("font-lock-comment-face", mix(text, base, 0.5f))),
        .accent = fg("font-lock-keyword-face", fg("minibuffer-prompt", fallback.fg_accent)),
        .blue = fg("font-lock-function-name-face", fallback.fl_function),
        .sky = fg("link", fg("font-lock-builtin-face", fallback.fg_link)),
        .teal = fg("font-lock-type-face", fallback.fl_type),
        .green = fg("font-lock-string-face", fg("success", fallback.fl_string)),
        .yellow = fg("warning", fg("font-lock-type-face", fallback.fg_warning)),
        .peach = fg("font-lock-constant-face", fallback.fl_constant),
        .red = fg("error", fallback.fg_error),
        .pink = fg("font-lock-preprocessor-face", fallback.fl_preprocessor),
        .lavender = fg("font-lock-variable-name-face", fallback.fl_property),
    };
    EmacsTheme t = make(p);
    // Lisp's realized faces are drawn as they are (one owner per field).
    static constexpr FaceRule kFrom[] = {
        {"default", &EmacsTheme::fg_default, &EmacsTheme::bg_window},
        {"region", nullptr, &EmacsTheme::region},
        {"hl-line", nullptr, &EmacsTheme::hl_line},
        {"cursor", nullptr, &EmacsTheme::cursor},
        {"mode-line", nullptr, &EmacsTheme::bg_bar_active},
        {"mode-line-inactive", nullptr, &EmacsTheme::bg_bar},
        {"vertical-border", &EmacsTheme::line_border, nullptr},
        {"line-number", &EmacsTheme::line_number, nullptr},
        {"line-number-current-line", &EmacsTheme::line_number_cur, nullptr},
        {"isearch", nullptr, &EmacsTheme::match},
        {"lazy-highlight", nullptr, &EmacsTheme::lazy_highlight},
        {"show-paren-match", nullptr, &EmacsTheme::paren_match},
        {"trailing-whitespace", nullptr, &EmacsTheme::trailing_ws},
        {"fill-column-indicator", &EmacsTheme::fill_column, nullptr},
        {"minibuffer-prompt", &EmacsTheme::fg_accent, nullptr},
        {"link", &EmacsTheme::fg_link, nullptr},
        {"shadow", &EmacsTheme::fg_faint, nullptr},
        {"error", &EmacsTheme::fg_error, nullptr},
        {"warning", &EmacsTheme::fg_warning, nullptr},
        {"success", &EmacsTheme::fg_success, nullptr},
        {"font-lock-keyword-face", &EmacsTheme::fl_keyword, nullptr},
        {"font-lock-type-face", &EmacsTheme::fl_type, nullptr},
        {"font-lock-function-name-face", &EmacsTheme::fl_function, nullptr},
        {"font-lock-string-face", &EmacsTheme::fl_string, nullptr},
        {"font-lock-number-face", &EmacsTheme::fl_number, nullptr},
        {"font-lock-comment-face", &EmacsTheme::fl_comment, nullptr},
        {"font-lock-constant-face", &EmacsTheme::fl_constant, nullptr},
        {"font-lock-builtin-face", &EmacsTheme::fl_builtin, nullptr},
        {"font-lock-preprocessor-face", &EmacsTheme::fl_preprocessor, nullptr},
        {"font-lock-property-name-face", &EmacsTheme::fl_property, nullptr},
        {"font-lock-operator-face", &EmacsTheme::fl_operator, nullptr},
        {"font-lock-punctuation-face", &EmacsTheme::fl_punctuation, nullptr},
    };
    for (const auto& r : kFrom) {
        const auto* f = fs.find(r.face);
        if (!f) continue;
        if (r.fg && f->has_fg) t.*r.fg = rgb_of(f->fg);
        if (r.bg && f->has_bg) t.*r.bg = rgb_of(f->bg);
    }
    // The chrome draws `default' text on bars, region, matches: a Lisp
    // background is kept only where that text still reads (Emacs pairs them
    // with their own foreground, which the native chrome doesn't use);
    // other foregrounds are lifted until they read on the text area.
    const EmacsTheme derived = make(p);
    for (Rgb EmacsTheme::*bgf : {&EmacsTheme::region, &EmacsTheme::hl_line, &EmacsTheme::bg_bar, &EmacsTheme::bg_bar_active,
                                 &EmacsTheme::match, &EmacsTheme::lazy_highlight, &EmacsTheme::paren_match})
        if (mayag::contrast_ratio(t.fg_default, t.*bgf) < 3.0f) t.*bgf = derived.*bgf;
    for (Rgb EmacsTheme::*fgf : {&EmacsTheme::fl_keyword, &EmacsTheme::fl_type, &EmacsTheme::fl_function, &EmacsTheme::fl_string,
                                 &EmacsTheme::fl_number, &EmacsTheme::fl_constant, &EmacsTheme::fl_builtin,
                                 &EmacsTheme::fl_preprocessor, &EmacsTheme::fl_property, &EmacsTheme::fl_operator,
                                 &EmacsTheme::fg_accent, &EmacsTheme::fg_link, &EmacsTheme::fg_error, &EmacsTheme::fg_warning,
                                 &EmacsTheme::fg_success})
        if (mayag::contrast_ratio(t.*fgf, t.bg_window) < 3.0f) t.*fgf = read(t.*fgf, t.bg_window, 3.2f);   // unreadable leftovers only
    for (Rgb EmacsTheme::*fgf : {&EmacsTheme::fl_comment, &EmacsTheme::fg_faint, &EmacsTheme::fl_punctuation,
                                 &EmacsTheme::line_number, &EmacsTheme::line_number_cur})
        if (mayag::contrast_ratio(t.*fgf, t.bg_window) < 2.0f) t.*fgf = read(t.*fgf, t.bg_window, 2.2f);
    for (Rgb EmacsTheme::*fgf : {&EmacsTheme::line_border, &EmacsTheme::fill_column})
        if (mayag::contrast_ratio(t.*fgf, t.bg_window) > 2.0f) t.*fgf = derived.*fgf;   // hairlines stay quiet
    if (mayag::contrast_ratio(t.cursor, t.bg_window) < 2.0f) t.cursor = derived.cursor;
    t.fg_on_accent = mayag::contrast_ratio(mayag::colors::black, t.fg_accent) > mayag::contrast_ratio(mayag::colors::white, t.fg_accent)
                         ? mayag::colors::black : mayag::colors::white;
    t.chrome.on_accent = t.fg_on_accent;
    t.chrome.accent = t.chrome.focus_ring = t.fg_accent;
    t.chrome.text_primary = t.fg_default;
    t.chrome.background = t.bg_window;
    return t;
}
} // namespace themes

std::vector<ContrastIssue> audit_contrast(const EmacsTheme& t) {
    struct Rule { std::string_view face; Rgb fg, bg; float need; };
    const Rule rules[] = {
        {"fg on window", t.fg_default, t.bg_window, 7.0f},
        {"fg on region", t.fg_default, t.region, 4.5f},
        {"fg on hl-line", t.fg_default, t.hl_line, 7.0f},
        {"fg-dim on bar", t.fg_dim, t.bg_bar, 4.5f},
        {"fg on popup", t.fg_default, t.bg_popup, 7.0f},
        {"fg on selected", t.fg_default, t.bg_selected, 4.5f},
        {"comment on window", t.fl_comment, t.bg_window, 3.0f},
        {"keyword on window", t.fl_keyword, t.bg_window, 4.5f},
        {"string on window", t.fl_string, t.bg_window, 4.5f},
        {"line-number on window", t.line_number, t.bg_window, 2.0f},
        {"on-accent on accent", t.fg_on_accent, t.fg_accent, 4.5f},
    };
    std::vector<ContrastIssue> out;
    for (const auto& r : rules) {
        const float c = mayag::contrast_ratio(r.fg, r.bg);
        if (c < r.need) out.push_back({r.face, c, r.need});
    }
    return out;
}

} // namespace eemacs::gui
