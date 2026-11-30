#include <eemacs/core/palette.hpp>

namespace eemacs::core {

PaletteText palette_text(PaletteFor f) noexcept {
    switch (f) {
    case PaletteFor::command:
        return {"Type a command \u2014 save, split, theme, git\u2026",
                "Search matches names, descriptions and Lisp symbols", "run"};
    case PaletteFor::buffer: return {"Switch to an open file", "", "switch"};
    case PaletteFor::theme: return {"Pick a theme", "", "apply"};
    case PaletteFor::file:
        return {"Search files by name \u2014 try \u201Ctac\u201D",
                "Type letters from the name, in order: \u201Ctac\u201D finds text_area.cpp", "open"};
    case PaletteFor::problem:
        return {"Filter problems \u2014 try \u201Cunused\u201D", "Errors first, then warnings", "go to"};
    }
    return {};
}

std::string result_count(int n) {
    if (n <= 0) return {};
    return std::to_string(n) + (n == 1 ? " result" : " results");
}

std::string palette_keys(PaletteFor f) {
    return "\u2191\u2193 select \u00B7 Enter " + std::string(palette_text(f).action) + " \u00B7 Esc close";
}

} // namespace eemacs::core
