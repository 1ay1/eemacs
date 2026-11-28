// eemacs::gui — themes. Each is a Palette (the scheme's own hues); every
// face is DERIVED from it in one place, so all themes treat region, hl-line,
// matches, bars and popups the same way and only the hues differ.

#include <eemacs/gui/face/face.hpp>

#include <array>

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
};

[[nodiscard]] constexpr Rgb mix(Rgb a, Rgb b, float t) noexcept { return mayag::mix(a, b, t); }

/// `fg` moved in Oklch lightness only as far as it must to read on `bg`
/// (hue kept): every theme is legible by construction, then audited.
[[nodiscard]] constexpr Rgb read(Rgb fg, Rgb bg, float target) noexcept { return mayag::legible(fg, bg, target); }

[[nodiscard]] constexpr EmacsTheme make(const Palette& p) {
    const bool dark = p.mode == mayag::Mode::dark;
    EmacsTheme t{};
    t.name = p.name;

    // mayag's chrome palette, aligned to ours so its controls match.
    t.chrome = mayag::derive({.accent = p.accent, .mode = p.mode, .roundness = 0.9f, .density = 0.9f});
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
    t.match           = mix(p.base, p.peach, dark ? 0.55f : 0.45f);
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
    t.fg_default   = read(read(p.text, p.base, 7.2f), hl, 7.0f);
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
    t.fg_success   = read(p.green, p.base, 4.6f);
    t.fg_warning   = read(p.yellow, p.base, 4.6f);
    t.fg_error     = read(p.red, p.base, 4.6f);
    t.fg_info      = read(p.sky, p.base, 4.6f);
    t.line_number  = read(t.line_number, p.base, 2.2f);
    t.chrome.text_primary = t.fg_default;
    t.chrome.on_accent = t.fg_on_accent;
    return t;
}

// Catppuccin Mocha, accent Mauve — the eemacs house look.
constexpr Palette kMocha{
    .name = "eemacs-mocha", .mode = mayag::Mode::dark,
    .crust = rgb<0x11111B>, .mantle = rgb<0x181825>, .base = rgb<0x1E1E2E>,
    .surface0 = rgb<0x313244>, .surface1 = rgb<0x45475A>, .surface2 = rgb<0x585B70>,
    .overlay = rgb<0x262637>,
    .text = rgb<0xCDD6F4>, .subtext = rgb<0xA6ADC8>, .muted = rgb<0x7F849C>,
    .accent = rgb<0xCBA6F7>, .blue = rgb<0x89B4FA>, .sky = rgb<0x89DCEB>, .teal = rgb<0x94E2D5>,
    .green = rgb<0xA6E3A1>, .yellow = rgb<0xF9E2AF>, .peach = rgb<0xFAB387>, .red = rgb<0xF38BA8>,
    .pink = rgb<0xF5C2E7>, .lavender = rgb<0xB4BEFE>,
};
// Modus Vivendi (Protesilaos Stavrou) — WCAG AAA by design.
constexpr Palette kVivendi{
    .name = "modus-vivendi", .mode = mayag::Mode::dark,
    .crust = rgb<0x000000>, .mantle = rgb<0x0F0F0F>, .base = rgb<0x000000>,
    .surface0 = rgb<0x2F2F2F>, .surface1 = rgb<0x535353>, .surface2 = rgb<0x646464>,
    .overlay = rgb<0x1E1E1E>,
    .text = rgb<0xFFFFFF>, .subtext = rgb<0xC6DAFF>, .muted = rgb<0x989898>,
    .accent = rgb<0xB6A0FF>, .blue = rgb<0x2FAFFF>, .sky = rgb<0x00D3D0>, .teal = rgb<0x6AE4B9>,
    .green = rgb<0x44BC44>, .yellow = rgb<0xD0BC00>, .peach = rgb<0xFEC43F>, .red = rgb<0xFF5F59>,
    .pink = rgb<0xFEACD0>, .lavender = rgb<0x79A8FF>,
};
constexpr Palette kOperandi{
    .name = "modus-operandi", .mode = mayag::Mode::light,
    .crust = rgb<0xE0E0E0>, .mantle = rgb<0xF2F2F2>, .base = rgb<0xFFFFFF>,
    .surface0 = rgb<0xDFDFDF>, .surface1 = rgb<0x9F9F9F>, .surface2 = rgb<0x7F7F7F>,
    .overlay = rgb<0xF8F8F8>,
    .text = rgb<0x000000>, .subtext = rgb<0x193668>, .muted = rgb<0x595959>,
    .accent = rgb<0x531AB6>, .blue = rgb<0x0031A9>, .sky = rgb<0x005E8B>, .teal = rgb<0x00663F>,
    .green = rgb<0x006800>, .yellow = rgb<0x6F5500>, .peach = rgb<0x884900>, .red = rgb<0xA60000>,
    .pink = rgb<0x8F0075>, .lavender = rgb<0x3548CF>,
};
constexpr Palette kTokyo{
    .name = "tokyo-night", .mode = mayag::Mode::dark,
    .crust = rgb<0x13141C>, .mantle = rgb<0x16161E>, .base = rgb<0x1A1B26>,
    .surface0 = rgb<0x292E42>, .surface1 = rgb<0x3B4261>, .surface2 = rgb<0x545C7E>,
    .overlay = rgb<0x1F2335>,
    .text = rgb<0xC0CAF5>, .subtext = rgb<0xA9B1D6>, .muted = rgb<0x737AA2>,
    .accent = rgb<0x7AA2F7>, .blue = rgb<0x7AA2F7>, .sky = rgb<0x7DCFFF>, .teal = rgb<0x73DACA>,
    .green = rgb<0x9ECE6A>, .yellow = rgb<0xE0AF68>, .peach = rgb<0xFF9E64>, .red = rgb<0xF7768E>,
    .pink = rgb<0xBB9AF7>, .lavender = rgb<0xB4F9F8>,
};
constexpr Palette kGruvbox{
    .name = "gruvbox-dark", .mode = mayag::Mode::dark,
    .crust = rgb<0x1D2021>, .mantle = rgb<0x1D2021>, .base = rgb<0x282828>,
    .surface0 = rgb<0x3C3836>, .surface1 = rgb<0x504945>, .surface2 = rgb<0x665C54>,
    .overlay = rgb<0x32302F>,
    .text = rgb<0xEBDBB2>, .subtext = rgb<0xD5C4A1>, .muted = rgb<0x928374>,
    .accent = rgb<0xFE8019>, .blue = rgb<0x83A598>, .sky = rgb<0x8EC07C>, .teal = rgb<0x8EC07C>,
    .green = rgb<0xB8BB26>, .yellow = rgb<0xFABD2F>, .peach = rgb<0xD3869B>, .red = rgb<0xFB4934>,
    .pink = rgb<0xD3869B>, .lavender = rgb<0x83A598>,
};
constexpr Palette kNord{
    .name = "nord", .mode = mayag::Mode::dark,
    .crust = rgb<0x242933>, .mantle = rgb<0x2B303B>, .base = rgb<0x2E3440>,
    .surface0 = rgb<0x3B4252>, .surface1 = rgb<0x434C5E>, .surface2 = rgb<0x4C566A>,
    .overlay = rgb<0x353B49>,
    .text = rgb<0xECEFF4>, .subtext = rgb<0xD8DEE9>, .muted = rgb<0x8A93A6>,
    .accent = rgb<0x88C0D0>, .blue = rgb<0x81A1C1>, .sky = rgb<0x88C0D0>, .teal = rgb<0x8FBCBB>,
    .green = rgb<0xA3BE8C>, .yellow = rgb<0xEBCB8B>, .peach = rgb<0xD08770>, .red = rgb<0xBF616A>,
    .pink = rgb<0xB48EAD>, .lavender = rgb<0x5E81AC>,
};
constexpr Palette kDawn{
    .name = "rose-pine-dawn", .mode = mayag::Mode::light,
    .crust = rgb<0xEFE6DE>, .mantle = rgb<0xFFFAF3>, .base = rgb<0xFAF4ED>,
    .surface0 = rgb<0xF2E9E1>, .surface1 = rgb<0xDFDAD9>, .surface2 = rgb<0xCECACD>,
    .overlay = rgb<0xFFFAF3>,
    .text = rgb<0x575279>, .subtext = rgb<0x797593>, .muted = rgb<0x7D7890>,
    .accent = rgb<0x907AA9>, .blue = rgb<0x286983>, .sky = rgb<0x56949F>, .teal = rgb<0x56949F>,
    .green = rgb<0x286983>, .yellow = rgb<0xB4637A>, .peach = rgb<0xD7827E>, .red = rgb<0xB4637A>,
    .pink = rgb<0xD7827E>, .lavender = rgb<0x907AA9>,
};

} // namespace

namespace themes {
const EmacsTheme eemacs_mocha   = make(kMocha);
const EmacsTheme modus_vivendi  = make(kVivendi);
const EmacsTheme modus_operandi = make(kOperandi);
const EmacsTheme tokyo_night    = make(kTokyo);
const EmacsTheme gruvbox_dark   = make(kGruvbox);
const EmacsTheme nord           = make(kNord);
const EmacsTheme rose_pine_dawn = make(kDawn);

namespace {
const std::array<const EmacsTheme*, 7> kAll{
    &eemacs_mocha, &modus_vivendi, &modus_operandi, &tokyo_night, &gruvbox_dark, &nord, &rose_pine_dawn,
};
}

std::span<const EmacsTheme* const> all() noexcept { return kAll; }

const EmacsTheme* find(std::string_view name) noexcept {
    for (const auto* t : kAll)
        if (t->name == name) return t;
    return nullptr;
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
