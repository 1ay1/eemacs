#include <eemacs/tui/core/lisp_face.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/runs.hpp>

namespace eemacs::tui {

namespace {
[[nodiscard]] maya::Color rgb(std::uint32_t x) noexcept {
    return maya::Color::rgb(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8),
                            static_cast<std::uint8_t>(x));
}
} // namespace

maya::Style lisp_style(const eemacs::core::FaceStyle& f) noexcept {
    maya::Style s{};
    if (f.has_fg) s = s.with_fg(rgb(f.fg));
    if (f.has_bg) s = s.with_bg(rgb(f.bg));
    if (f.bold) s = s.with_bold();
    if (f.italic) s = s.with_italic();
    if (f.underline) s = s.with_underline();
    if (f.strike) s = s.with_strikethrough();
    if (f.dim) s = s.with_dim();
    return s;
}

const eemacs::core::FaceStyle* lisp_face(const eemacs::core::FaceSet* set, std::uint16_t id) noexcept {
    if (!set || id == 0 || id >= set->styles.size()) return nullptr;
    return &set->styles[id];
}

Element FormatRow::view() const {
    return sized([self = *this](int w, int) {
        const maya::Style base = style(self.base);
        Runs row(base);
        const std::string_view t = self.line.text;
        int cp = 0;   // code points so far: the cursor cell is drawn in the cursor face
        const auto add = [&](std::string_view s, maya::Style st) {
            if (self.cursor < 0) { row.add(s, st); return; }
            std::size_t i = 0;
            while (i < s.size()) {
                std::size_t j = i + 1;
                while (j < s.size() && (static_cast<unsigned char>(s[j]) & 0xC0) == 0x80) ++j;
                row.add(s.substr(i, j - i), cp == self.cursor ? st + Face::cursor : st);
                ++cp;
                i = j;
            }
        };
        std::size_t at = 0;
        for (const auto& r : self.line.runs) {
            const std::size_t b = std::min<std::size_t>(r.beg, t.size()), e = std::min<std::size_t>(r.end, t.size());
            if (b < at) continue;
            if (b > at) add(t.substr(at, b - at), {});
            if (e <= b) continue;
            const auto* f = lisp_face(self.faces.get(), r.face);
            add(t.substr(b, e - b), f ? lisp_style(*f) : maya::Style{});
            at = e;
        }
        if (at < t.size()) add(t.substr(at), {});
        if (self.cursor >= cp) {
            row.pad(self.cursor - cp, base);
            row.add(" ", base + Face::cursor);
        }
        row.pad_to(w, base);
        return std::move(row).element();
    }, 1);
}

} // namespace eemacs::tui
