#pragma once
// eemacs::tui — file icons (nerd-icons style), tinted by theme role.

#include <string_view>

#include <eemacs/tui/face/face.hpp>
#include <eemacs/tui/core/glyphs.hpp>

namespace eemacs::tui {

struct Icon {
    std::string_view glyph;
    Face             face;
};

[[nodiscard]] constexpr Icon icon_for(std::string_view name) noexcept {
    auto ends = [&](std::string_view s) { return name.ends_with(s); };
    if (name.starts_with('*'))                      return {glyph::emacs, Face::icon_mauve};
    if (ends(".cpp") || ends(".cc") || ends(".cxx")) return {glyph::cpp, Face::icon_blue};
    if (ends(".hpp") || ends(".h"))                  return {glyph::hpp, Face::icon_mauve};
    if (ends(".el"))                                 return {glyph::elisp, Face::icon_mauve};
    if (ends(".md") || ends(".org"))                 return {glyph::markdown, Face::icon_teal};
    if (ends("CMakeLists.txt") || ends(".cmake"))    return {glyph::cmake, Face::icon_green};
    if (name.find('.') == std::string_view::npos)    return {glyph::folder, Face::icon_peach};
    return {glyph::file, Face::icon_muted};
}

} // namespace eemacs::tui
