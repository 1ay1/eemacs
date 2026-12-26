// eemacs::core — every terminal colour scheme as a theme.
//
// maya ships 615 of them (mbadolato/iTerm2-Color-Schemes, the set every
// terminal emulator offers). A scheme says what its background, its text and
// its six colours are; an editor needs more than that, so the rest is worked
// out here, the same way for all of them: the bars a step behind the text
// area, the lines and the popups a step in front, the in-between hues mixed
// from the ones it has. A scheme the catalogue already draws by hand (Dracula,
// Nord, Tokyo Night...) is left to the catalogue.

#include "scheme_themes.hpp"

#include <maya/style/schemes.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <deque>
#include <string>
#include <unordered_set>

namespace eemacs::core {

namespace {

[[nodiscard]] std::uint32_t hex_of(maya::LitColor c) noexcept {
    const auto x = c.to_rgb();
    return (static_cast<std::uint32_t>(x.r()) << 16) | (static_cast<std::uint32_t>(x.g()) << 8) | static_cast<std::uint32_t>(x.b());
}

[[nodiscard]] std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t) noexcept {
    const auto ch = [&](int shift) {
        const float x = static_cast<float>((a >> shift) & 0xFF), y = static_cast<float>((b >> shift) & 0xFF);
        return static_cast<std::uint32_t>(x + (y - x) * t + 0.5f) << shift;
    };
    return ch(16) | ch(8) | ch(0);
}

/// WCAG relative luminance.
[[nodiscard]] float luminance(std::uint32_t c) noexcept {
    const auto lin = [](std::uint32_t v) {
        const float s = static_cast<float>(v & 0xFF) / 255.0f;
        return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
    };
    return 0.2126f * lin(c >> 16) + 0.7152f * lin(c >> 8) + 0.0722f * lin(c);
}

[[nodiscard]] float contrast(std::uint32_t a, std::uint32_t b) noexcept {
    const float x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05f) / (std::min(x, y) + 0.05f);
}

/// How far a colour is from grey, 0..1.
[[nodiscard]] float chroma(std::uint32_t c) noexcept {
    const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    return static_cast<float>(std::max({r, g, b}) - std::min({r, g, b})) / 255.0f;
}

/// "Tokyo Night Storm" -> "tokyo-night-storm": what `load-theme' is given.
[[nodiscard]] std::string slug(std::string_view title) {
    std::string out;
    for (const char ch : title) {
        const auto u = static_cast<unsigned char>(ch);
        if (std::isalnum(u)) out += static_cast<char>(std::tolower(u));
        else if (ch == '+') out += out.empty() || out.back() == '-' ? "plus" : "-plus";
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    // a name Lisp would read as a number ("3024") isn't a symbol
    if (out.empty() || std::ranges::all_of(out, [](unsigned char c) { return std::isdigit(c) || c == '-'; })) out = "scheme-" + out;
    return out;
}

[[nodiscard]] ThemeSpec from_scheme(std::string_view name, std::string_view title, const maya::Theme& s) {
    constexpr std::uint32_t black = 0x000000, white = 0xFFFFFF;
    std::uint32_t paper = hex_of(s.background), text = hex_of(s.text);
    const bool dark = luminance(paper) < 0.18f;
    // A scheme is a matter of taste until it can't be read. Where no ink reads
    // on its ground (white on a mid red) the ground gives way a step at a
    // time; then its text goes towards white or black until it does. Most
    // schemes are left exactly as they are.
    const std::uint32_t far = dark ? white : black;
    for (int i = 0; i < 24 && contrast(far, paper) < 9.0f; ++i) paper = mix(paper, dark ? black : white, 0.08f);
    for (int i = 0; i < 24 && contrast(text, paper) < 8.3f; ++i) text = mix(text, far, 0.12f);
    ThemeSpec t{.name = name, .title = title, .dark = dark};
    // the text area is the scheme's own background; the bars stand a step
    // behind it, lines and popups a step in front
    t.bg.base = paper;
    if (dark) {
        const bool pitch = luminance(paper) < 0.004f;   // nothing is darker than black: step forward instead
        t.bg.mantle = pitch ? mix(paper, text, 0.045f) : mix(paper, black, 0.18f);
        t.bg.crust = pitch ? paper : mix(paper, black, 0.35f);
        t.bg.overlay = mix(paper, text, pitch ? 0.085f : 0.055f);
    } else {
        t.bg.mantle = mix(paper, text, 0.045f);
        t.bg.crust = mix(paper, text, 0.09f);
        t.bg.overlay = mix(paper, white, 0.55f);
    }
    t.bg.surface0 = mix(paper, text, 0.13f);
    t.bg.surface1 = mix(paper, text, 0.21f);
    t.bg.surface2 = mix(paper, text, 0.31f);
    t.ink.text = text;
    t.ink.subtext = mix(text, paper, 0.22f);
    const std::uint32_t muted = hex_of(s.muted);
    t.ink.muted = contrast(muted, paper) >= 2.6f ? muted : mix(text, paper, 0.48f);
    // the six colours a terminal palette has, each where it usually goes
    const std::uint32_t blue = hex_of(s.primary), magenta = hex_of(s.accent), cyan = hex_of(s.info);
    const std::uint32_t green = hex_of(s.success), yellow = hex_of(s.warning), red = hex_of(s.error);
    // the interface's accent marks things, so the livelier of the two that could be it
    const std::uint32_t lively = chroma(blue) + 0.02f >= chroma(magenta) ? blue : magenta;
    t.hue = ThemeSpec::Hues{.accent = contrast(lively, paper) >= 1.6f ? lively : text,
             .blue = blue, .sky = cyan, .teal = mix(cyan, green, 0.5f), .green = green, .yellow = yellow,
             .peach = mix(yellow, red, 0.42f), .red = red, .pink = magenta, .lavender = mix(magenta, blue, 0.5f)};
    // keywords in the palette's magenta, as terminal editors colour them
    t.syn.keyword = magenta;
    t.syn.builtin = cyan;
    return t;
}

struct Store {
    std::deque<std::string> names;   // the specs' names point in here
    std::vector<ThemeSpec>  specs;
    Store() {
        std::unordered_set<std::string> taken;
        specs.reserve(std::size(maya::theme::schemes));
        for (const auto& s : maya::theme::schemes) {
            std::string name = slug(s.name);
            if (curated_theme(name)) continue;   // drawn by hand already
            bool titled = false;                 // ... under another name ("Mocha"), or spelt apart ("TokyoNight")
            const auto bare = [](std::string_view s) {
                std::string out;
                for (const char ch : s)
                    if (std::isalnum(static_cast<unsigned char>(ch))) out += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                return out;
            };
            const std::string mine = bare(s.name);
            for (const auto& c : curated_themes()) titled |= bare(c.title) == mine || bare(c.name) == mine;
            if (titled) continue;
            while (!taken.insert(name).second) name += "-2";
            const std::string& kept = names.emplace_back(std::move(name));
            specs.push_back(from_scheme(kept, s.name, *s.theme));
        }
    }
};

} // namespace

std::span<const ThemeSpec> scheme_themes() {
    static const Store store;
    return store.specs;
}

} // namespace eemacs::core
