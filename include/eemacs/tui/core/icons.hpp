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

/// Endings (lower case, space-separated) and the Nerd Font glyph they get.
struct IconRow { std::string_view endings; Icon icon; };
inline constexpr IconRow kIcons[] = {
    {"cpp cc cxx c++ cppm ixx", {glyph::cpp, Face::icon_blue}},
    {"hpp hh h hxx inl ipp", {glyph::hpp, Face::icon_mauve}},
    {"c", {"\ue61e", Face::icon_blue}},
    {"el scm rkt lisp", {glyph::elisp, Face::icon_mauve}},
    {"md markdown mdx org rst", {glyph::markdown, Face::icon_teal}},
    {"cmake", {glyph::cmake, Face::icon_green}},
    {"csv tsv xlsx ods", {"\uf0ce", Face::icon_green}},
    {"pdf", {"\uf1c1", Face::icon_pink}},
    {"ipynb", {"\uf02d", Face::icon_peach}},
    {"html htm xhtml", {"\ue736", Face::icon_peach}},
    {"css scss sass less", {"\ue749", Face::icon_blue}},
    {"js mjs cjs jsx", {"\ue60c", Face::icon_peach}},
    {"ts mts cts tsx", {"\ue628", Face::icon_blue}},
    {"py pyi pyw", {"\ue606", Face::icon_peach}},
    {"rs", {"\ue7a8", Face::icon_peach}},
    {"go", {"\ue627", Face::icon_teal}},
    {"java kt kts", {"\ue738", Face::icon_peach}},
    {"rb erb", {"\ue739", Face::icon_pink}},
    {"php", {"\ue73d", Face::icon_mauve}},
    {"lua", {"\ue620", Face::icon_blue}},
    {"swift", {"\ue755", Face::icon_peach}},
    {"hs", {"\ue777", Face::icon_mauve}},
    {"ex exs", {"\ue62d", Face::icon_mauve}},
    {"sh bash zsh fish", {"\uf489", Face::icon_green}},
    {"json jsonc jsonl", {"\ue60b", Face::icon_peach}},
    {"toml yml yaml ini conf cfg", {"\ue615", Face::icon_muted}},
    {"sql db sqlite sqlite3", {"\ue706", Face::icon_peach}},
    {"mmd mermaid dot", {"\uf0e8", Face::icon_teal}},
    {"png apng jpg jpeg jfif gif webp svg bmp ico avif heic heif jxl tif tiff xpm xbm pnm ppm pgm pbm", {"\uf1c5", Face::icon_mauve}},
    {"mp4 mkv webm mov avi m4v ogv", {"\uf1c8", Face::icon_pink}},
    {"mp3 wav flac ogg oga opus m4a aac", {"\uf1c7", Face::icon_mauve}},
    {"ttf otf woff woff2 ttc", {"\uf031", Face::icon_muted}},
    {"zip tar gz tgz xz bz2 zst 7z rar", {"\uf1c6", Face::icon_peach}},
    {"diff patch", {"\uf440", Face::icon_green}},
    {"lock", {glyph::lock, Face::icon_muted}},
    {"gitignore gitmodules gitattributes", {"\ue702", Face::icon_peach}},
};

[[nodiscard]] constexpr Icon icon_for(std::string_view name) noexcept {
    if (name.starts_with('*')) return {glyph::emacs, Face::icon_mauve};
    if (name.ends_with("CMakeLists.txt")) return {glyph::cmake, Face::icon_green};
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos) return {glyph::folder, Face::icon_peach};
    const std::string_view end = name.substr(dot + 1);
    const auto same = [&](std::string_view e) {
        if (e.size() != end.size()) return false;
        for (std::size_t i = 0; i < e.size(); ++i)
            if ((end[i] >= 'A' && end[i] <= 'Z' ? static_cast<char>(end[i] + 32) : end[i]) != e[i]) return false;
        return true;
    };
    for (const auto& row : kIcons)
        for (std::string_view left = row.endings; !left.empty();) {
            const auto cut = left.find(' ');
            if (same(left.substr(0, cut))) return row.icon;
            left = cut == std::string_view::npos ? std::string_view() : left.substr(cut + 1);
        }
    return {glyph::file, Face::icon_muted};
}
static_assert(icon_for("a.PDF").glyph == "\uf1c1" && icon_for("x.c").glyph != icon_for("x.cc").glyph && icon_for("notes.txt").glyph == glyph::file);

} // namespace eemacs::tui
