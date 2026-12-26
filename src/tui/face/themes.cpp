// eemacs::tui — themes: core's catalogue as maya::Theme slots (themes.hpp).

#include <eemacs/tui/face/themes.hpp>

#include <cstdint>

namespace eemacs::tui::themes {

namespace {

[[nodiscard]] auto c(std::uint32_t h) noexcept {
    return maya::Color::rgb(static_cast<std::uint8_t>(h >> 16), static_cast<std::uint8_t>(h >> 8), static_cast<std::uint8_t>(h));
}

[[nodiscard]] std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t) noexcept {
    const auto ch = [&](int shift) {
        const float x = static_cast<float>((a >> shift) & 0xFF), y = static_cast<float>((b >> shift) & 0xFF);
        return static_cast<std::uint32_t>(x + (y - x) * t + 0.5f) << shift;
    };
    return ch(16) | ch(8) | ch(0);
}

struct Table {
    std::vector<maya::Theme> made;
    std::vector<Entry>       all;
    Table() {
        const auto specs = eemacs::core::theme_specs();
        made.reserve(specs.size());
        for (const bool dark : {true, false})
            for (const auto& s : specs) {
                if (s.dark != dark) continue;
                if (s.name == "eemacs-mocha") all.push_back({s.name, &eemacs_mocha});
                else all.push_back({s.name, &made.emplace_back(of_spec(s))});
            }
        all.push_back({"terminal (native)", &native});
    }
};

[[nodiscard]] const Table& table() {
    static const Table t;
    return t;
}

} // namespace

maya::Theme of_spec(const eemacs::core::ThemeSpec& s) {
    const auto or_ = [](std::uint32_t own, std::uint32_t usual) { return own ? own : usual; };
    const std::uint32_t base = s.bg.base;
    maya::Theme t{};
    t.primary = c(s.hue.blue);
    t.secondary = c(s.hue.pink);
    t.accent = c(s.hue.accent);
    t.success = c(s.hue.green);
    t.error = c(s.hue.red);
    t.warning = c(s.hue.yellow);
    t.info = c(s.hue.sky);
    t.text = c(s.ink.text);
    t.inverse_text = c(s.dark ? s.bg.crust : s.bg.base);
    t.muted = c(s.ink.muted);
    t.surface = c(mix(base, s.ink.text, 0.05f));               // hl-line: one step from the text area
    t.background = c(base);
    t.border = c(s.bg.surface1);
    t.diff_added = c(mix(base, s.hue.green, 0.20f));
    t.diff_removed = c(mix(base, s.hue.red, 0.20f));
    t.diff_changed = c(mix(base, s.hue.yellow, 0.18f));
    t.highlight = c(mix(base, s.hue.accent, 0.34f));
    t.selection = c(mix(base, s.hue.accent, s.dark ? 0.26f : 0.20f));   // the region
    t.cursor = c(s.ink.text);
    t.link = c(s.hue.sky);
    t.placeholder = c(s.bg.surface2);
    t.shadow = c(s.bg.mantle);                                 // bars, inactive chrome
    t.overlay = c(s.dark ? s.bg.surface0 : s.bg.mantle);       // popups
    t.syn_keyword = c(or_(s.syn.keyword, s.hue.accent));
    t.syn_string = c(or_(s.syn.string, s.hue.green));
    t.syn_number = c(or_(s.syn.number, s.hue.peach));
    t.syn_comment = c(or_(s.syn.comment, s.ink.muted));
    t.syn_function = c(or_(s.syn.function, s.hue.blue));
    t.syn_type = c(or_(s.syn.type, s.hue.yellow));
    t.syn_constant = c(or_(s.syn.number, s.hue.peach));
    t.syn_operator = c(or_(s.syn.op, s.hue.sky));
    t.syn_punctuation = c(s.ink.muted);
    return t;
}

maya::Theme of_faces(const eemacs::core::FaceSet& fs, const maya::Theme& fallback) {
    const auto* def = fs.find("default");
    if (!def || !def->has_bg || !def->has_fg) return fallback;
    const std::uint32_t base = def->bg, text = def->fg;
    const auto lum = [](std::uint32_t h) { return ((h >> 16) & 0xFF) * 299 + ((h >> 8) & 0xFF) * 587 + (h & 0xFF) * 114; };
    const bool dark = lum(base) < lum(text);
    const auto fg = [&](const char* face, std::uint32_t dflt) {
        const auto* f = fs.find(face);
        return f && f->has_fg ? f->fg : dflt;
    };
    const auto bg = [&](const char* face, std::uint32_t dflt) {
        const auto* f = fs.find(face);
        return f && f->has_bg ? f->bg : dflt;
    };
    const std::uint32_t accent = fg("font-lock-keyword-face", fg("minibuffer-prompt", mix(text, base, 0.2f)));
    const std::uint32_t muted = fg("shadow", fg("font-lock-comment-face", mix(text, base, 0.5f)));
    const std::uint32_t green = fg("success", fg("font-lock-string-face", text));
    const std::uint32_t red = fg("error", text), yellow = fg("warning", text);
    maya::Theme t{};
    t.primary = c(fg("font-lock-function-name-face", text));
    t.secondary = c(fg("font-lock-preprocessor-face", accent));
    t.accent = c(accent);
    t.success = c(green);
    t.error = c(red);
    t.warning = c(yellow);
    t.info = c(fg("font-lock-type-face", fg("link", text)));
    t.text = c(text);
    t.inverse_text = c(base);
    t.muted = c(muted);
    t.surface = c(bg("hl-line", mix(base, text, 0.05f)));
    t.background = c(base);
    t.border = c(mix(base, text, 0.22f));
    t.diff_added = c(mix(base, green, 0.20f));
    t.diff_removed = c(mix(base, red, 0.20f));
    t.diff_changed = c(mix(base, yellow, 0.18f));
    t.highlight = c(mix(base, accent, 0.34f));
    t.selection = c(bg("region", mix(base, accent, 0.26f)));
    t.cursor = c(text);
    t.link = c(fg("link", accent));
    t.placeholder = c(mix(base, text, 0.32f));
    t.shadow = c(bg("mode-line-inactive", mix(base, dark ? 0x000000u : text, dark ? 0.18f : 0.05f)));
    t.overlay = c(mix(base, text, dark ? 0.10f : 0.05f));
    return t;
}

std::span<const Entry> all() noexcept { return table().all; }

const Entry* find(std::string_view name) noexcept {
    if (const auto* s = eemacs::core::theme_spec(name)) name = s->name;
    for (const auto& e : table().all)
        if (e.name == name) return &e;
    return nullptr;
}

} // namespace eemacs::tui::themes
