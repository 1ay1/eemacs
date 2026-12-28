#include <eemacs/core/colour_literals.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

#include <eemacs/core/edit.hpp>

namespace eemacs::core {

namespace {

[[nodiscard]] int hex(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
[[nodiscard]] bool word(char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-' || static_cast<unsigned char>(c) >= 0x80;
}
[[nodiscard]] std::uint8_t byte(double v) noexcept { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0, 255.0))); }

/// The colour at the '#' at `i`: its digits' end goes in `end`.
[[nodiscard]] std::optional<ColourLiteral> hashed(std::string_view s, std::size_t i, bool styles, std::size_t& end) {
    if (i > 0 && (word(s[i - 1]) || s[i - 1] == '&' || s[i - 1] == '#' || s[i - 1] == '/')) return std::nullopt;   // &#160;  a/#top
    std::size_t j = i + 1;
    while (j < s.size() && hex(s[j]) >= 0) ++j;
    const std::size_t n = j - i - 1;
    if ((n != 3 && n != 4 && n != 6 && n != 8) || (j < s.size() && word(s[j]))) return std::nullopt;
    if (n < 6 && !styles) {
        const char q = i > 0 ? s[i - 1] : '\0';
        if ((q != '"' && q != '\'' && q != '`') || j >= s.size() || s[j] != q) return std::nullopt;
    }
    end = j;
    std::array<int, 4> c{0, 0, 0, 255};
    for (std::size_t k = 0; k < (n < 6 ? n : n / 2); ++k)
        c[k] = n < 6 ? hex(s[i + 1 + k]) * 17 : hex(s[i + 1 + 2 * k]) * 16 + hex(s[i + 2 + 2 * k]);
    return ColourLiteral{.r = static_cast<std::uint8_t>(c[0]), .g = static_cast<std::uint8_t>(c[1]), .b = static_cast<std::uint8_t>(c[2]),
                         .a = static_cast<std::uint8_t>(c[3])};
}

/// rgb(...) or hsl(...) at `i`, its arguments all numbers.
[[nodiscard]] std::optional<ColourLiteral> called(std::string_view s, std::size_t i, std::size_t& end) {
    if (i > 0 && (word(s[i - 1]) || s[i - 1] == '.' || s[i - 1] == ':')) return std::nullopt;
    const bool hsl = s.substr(i, 3) == "hsl";
    if (!hsl && s.substr(i, 3) != "rgb") return std::nullopt;
    std::size_t j = i + 3;
    if (j < s.size() && s[j] == 'a') ++j;
    if (j >= s.size() || s[j] != '(') return std::nullopt;
    ++j;
    struct Number { double v = 0; bool percent = false; };
    std::array<Number, 4> num{};
    std::size_t count = 0;
    for (;;) {
        while (j < s.size() && (s[j] == ' ' || s[j] == ',' || s[j] == '/')) ++j;
        if (j >= s.size()) return std::nullopt;
        if (s[j] == ')') break;
        if (count == num.size()) return std::nullopt;
        std::size_t k = j;
        while (k < s.size() && ((s[k] >= '0' && s[k] <= '9') || s[k] == '.' || (k == j && s[k] == '-'))) ++k;
        if (k == j) return std::nullopt;   // a name, a sum: not known here
        Number& n = num[count++];
        n.v = std::strtod(std::string(s.substr(j, k - j)).c_str(), nullptr);
        if (k < s.size() && s[k] == '%') n.percent = true, ++k;
        else if (s.substr(k, 3) == "deg") k += 3;
        if (k < s.size() && word(s[k])) return std::nullopt;
        j = k;
    }
    if (count < 3) return std::nullopt;
    end = j + 1;
    ColourLiteral c;
    c.a = count == 4 ? byte(num[3].percent ? num[3].v * 255 / 100 : num[3].v * 255) : 255;
    if (!hsl) {
        const auto part = [&](std::size_t k) { return byte(num[k].percent ? num[k].v * 255 / 100 : num[k].v); };
        c.r = part(0), c.g = part(1), c.b = part(2);
        return c;
    }
    const double h = std::fmod(std::fmod(num[0].v, 360) + 360, 360) / 30, sat = std::clamp(num[1].v / 100, 0.0, 1.0), light = std::clamp(num[2].v / 100, 0.0, 1.0);
    const double reach = sat * std::min(light, 1 - light);
    const auto part = [&](double n) {
        const double k = std::fmod(n + h, 12);
        return byte(255 * (light - reach * std::max(-1.0, std::min({k - 3, 9 - k, 1.0}))));
    };
    c.r = part(0), c.g = part(8), c.b = part(4);
    return c;
}

} // namespace

bool colours_file(std::string_view file) noexcept {
    const auto dot = file.rfind('.');
    if (dot == std::string_view::npos) return false;
    static constexpr std::string_view kThese[] = {"css", "scss", "sass", "less", "styl", "pcss", "html", "htm", "svg", "vue", "svelte", "astro"};
    return std::ranges::find(kThese, file.substr(dot + 1)) != std::end(kThese);
}

std::vector<ColourLiteral> colour_literals(std::string_view line, bool styles) {
    std::vector<ColourLiteral> out;
    int col = 0;             // the column byte `seen` is at
    std::size_t seen = 0;
    for (std::size_t i = line.find_first_of("#rh"); i != std::string_view::npos; i = line.find_first_of("#rh", i)) {
        std::size_t end = 0;
        auto c = line[i] == '#' ? hashed(line, i, styles, end) : called(line, i, end);
        if (!c) { ++i; continue; }
        c->beg = col += code_points(line.substr(seen, i - seen));
        c->end = col += static_cast<int>(end - i);   // (ASCII)
        seen = i = end;
        out.push_back(*c);
    }
    return out;
}

} // namespace eemacs::core
