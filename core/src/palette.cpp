#include <eemacs/core/palette.hpp>

#include <algorithm>

#include <eemacs/core/edit.hpp>
#include <eemacs/core/engine_view.hpp>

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

PaletteText palette_text_for(std::string_view category) noexcept {
    if (category == "command") return palette_text(PaletteFor::command);
    if (category == "project-file") return palette_text(PaletteFor::file);
    if (category == "buffer") return palette_text(PaletteFor::buffer);
    if (category == "theme") return palette_text(PaletteFor::theme);
    if (category == "file") return {"Open a file \u2014 type a path", "", "open"};
    if (category == "search") return {"Search every file in the project", "", "go to"};
    return {"", "", "choose"};
}

std::string prompt_placeholder(std::string_view prompt) {
    while (!prompt.empty() && (prompt.back() == ' ' || prompt.back() == ':')) prompt.remove_suffix(1);
    return std::string(prompt);
}

std::string result_count(int n) {
    if (n <= 0) return {};
    return std::to_string(n) + (n == 1 ? " result" : " results");
}

std::string palette_keys(PaletteFor f) {
    return palette_keys(palette_text(f).action);
}

std::string palette_keys(std::string_view action) {
    return "\u2191\u2193 select \u00B7 Enter " + std::string(action) + " \u00B7 Esc close";
}

namespace {
/// "buffer-menu-open" → "Buffer menu open": a symbol, readable.
[[nodiscard]] std::string readable(std::string_view sym) {
    std::string s(sym);
    for (char& c : s)
        if (c == '-') c = ' ';
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 32);
    return s;
}
} // namespace

std::vector<PaletteRow> palette_rows(const MinibufferView& mb, const Naming& n) {
    std::vector<PaletteRow> out;
    if (mb.total == 0) return out;
    const bool easy = n.beginner();
    const bool plain = easy && mb.category == "command";
    for (const auto& r : mb.rows) {
        PaletteRow row{.text = r.text, .annotation = r.annotation, .keys = {}, .group = {}, .matches = r.matches};
        if (mb.category == "search") {
            // "file:line:col:text" -> under a FILE heading: the line's text, "line N" beside it
            const auto c1 = r.text.find(':'), c2 = c1 == std::string::npos ? c1 : r.text.find(':', c1 + 1);
            if (c2 != std::string::npos) {
                std::size_t body = c2 + 1;
                if (const auto c3 = r.text.find(':', body);
                    c3 != std::string::npos && c3 > body &&
                    std::all_of(r.text.begin() + static_cast<std::ptrdiff_t>(body), r.text.begin() + static_cast<std::ptrdiff_t>(c3),
                                [](char ch) { return ch >= '0' && ch <= '9'; }))
                    body = c3 + 1;
                while (body < r.text.size() && (r.text[body] == ' ' || r.text[body] == '\t')) ++body;
                row.group = r.text.substr(0, c1);
                row.annotation = (easy ? "line " : "") + r.text.substr(c1 + 1, c2 - c1 - 1);
                row.text = r.text.substr(body);
                const int skip = code_points(std::string_view(r.text).substr(0, body));
                row.matches.clear();
                for (const int i : r.matches)
                    if (i >= skip) row.matches.push_back(i - skip);
            }
        }
        if (plain) {
            const auto known = command_named(r.text);
            row.text = known ? std::string(label_for(n, *known)) : readable(r.text);
            if (known) row.annotation = std::string(info(*known).summary);
            row.matches = orderless(row.text, mb.input).value_or(std::vector<int>{});
        }
        if (!r.keys.empty()) row.keys = easy ? pretty_keys(r.keys, n.style) : r.keys;
        out.push_back(std::move(row));
    }
    return out;
}

} // namespace eemacs::core
