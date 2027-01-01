#include <eemacs/core/palette.hpp>

#include <algorithm>

#include <eemacs/core/edit.hpp>
#include <eemacs/core/engine_view.hpp>

namespace eemacs::core {

PaletteText palette_text(PaletteFor f) noexcept {
    switch (f) {
    case PaletteFor::command:
        return {"Type a command \u2014 save, split, theme, git\u2026",
                "Search matches names and descriptions", "run"};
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
    if (category == "project-file" || category == "quick-open") return palette_text(PaletteFor::file);
    if (category == "buffer") return palette_text(PaletteFor::buffer);
    if (category == "theme") return palette_text(PaletteFor::theme);
    if (category == "file") return {"Open a file \u2014 type a path", "", "open"};
    if (category == "search") return {"Search every file in the project", "", "go to"};
    if (category == "uses") return {"", "", "go to"};
    if (category == "task") return {"", "Pick one, or type any command", "run"};
    if (category == "symbol") return {"", "", "go to"};
    return {"", "", "choose"};
}

std::string prompt_placeholder(std::string_view prompt) {
    while (!prompt.empty() && (prompt.back() == ' ' || prompt.back() == ':')) prompt.remove_suffix(1);
    // Emacs's own prompts, in the words the menus use
    static constexpr std::pair<std::string_view, std::string_view> kPlain[] = {
        {"Goto line", "Go to line"}, {"Query replace", "Replace"}, {"Write file", "Save as"},
        {"Find file", "Open file"},  {"Index item", "Go to symbol"}, {"Pick an action", "Quick fixes"},
    };
    for (const auto& [emacs, plain] : kPlain)
        if (prompt.starts_with(emacs)) {
            auto rest = prompt.substr(emacs.size());
            if (rest.starts_with(" (default")) rest = {};   // the list has it selected
            return std::string(plain) + std::string(rest);
        }
    return std::string(prompt);
}

std::string plain_buffer_name(std::string_view name) {
    if (name == "*vc-dir*") return "Git";
    if (name == "*Group*") return "Mail and News";
    if (name.starts_with("*Ediff Control Panel")) return "Compare";
    // "*Flymake diagnostics for `main.cpp'*": the list Problems… opens
    if (name.starts_with("*Flymake diagnostics for ")) {
        std::string_view of = name.substr(25);
        if (of.ends_with("*")) of.remove_suffix(1);
        if (of.ends_with("'")) of.remove_suffix(1);
        if (of.starts_with("`")) of.remove_prefix(1);
        if (of.ends_with("\u2019")) of.remove_suffix(3);   // (format-message's curved quotes)
        if (of.starts_with("\u2018")) of.remove_prefix(3);
        return of.empty() ? "Problems" : "Problems: " + std::string(of);
    }
    if (name == "*Flymake diagnostics*" || name.starts_with("*Flymake diag")) return "Problems";
    // Gnus: "*Summary nnimap+me@x.org:INBOX*" is the folder, "*Article ...*" a message in it
    if (name.starts_with("*Article ")) return "Message";
    if (name.starts_with("*Summary ") && name.ends_with("*")) {
        std::string_view g = name.substr(9, name.size() - 10);
        if (const auto c = g.rfind(':'); c != std::string_view::npos) g = g.substr(c + 1);
        return g == "INBOX" ? "Inbox" : std::string(g);
    }
    if (name.starts_with("*unsent ")) return "New " + std::string(name.substr(8, name.size() - 8 - (name.ends_with("*") ? 1 : 0)));
    // Emacs's own "*shell*" reads "Shell" and a new file "Untitled"; any other name is somebody's words (a web page's title): as they are
    const bool emacs = name.starts_with("*") && name.ends_with("*") && name.size() > 2;
    if (emacs) name = name.substr(1, name.size() - 2);
    std::string s(name);
    // a second buffer of a name is "name<2>" to Emacs: two tabs of one page are called the same
    if (!emacs && !s.starts_with("untitled") && s.ends_with(">"))
        if (const auto lt = s.rfind('<'); lt != std::string::npos && lt > 0 && lt + 2 < s.size() + 1 &&
                                          std::all_of(s.begin() + static_cast<std::ptrdiff_t>(lt) + 1, s.end() - 1, [](char c) { return c >= '0' && c <= '9'; }) && lt + 1 < s.size() - 1)
            s.erase(lt);
    if ((emacs || s.starts_with("untitled")) && !s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 32);
    return s;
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
    // with nothing typed the list is parted: what was run lately, the editor's own, the rest of
    // Emacs. Typed, the editor's own lead and need no heading.
    const bool browsing = plain && mb.input.empty();
    bool plain_seen = mb.offset > 0;
    for (const auto& r : mb.rows) {
        PaletteRow row{.text = r.text, .annotation = r.annotation, .keys = {}, .group = {}, .matches = r.matches, .command = {}};
        if (mb.category == "search" || mb.category == "uses") {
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
        if (easy && mb.category == "quick-open") {   // the name, then its folder
            const auto slash = r.text.rfind('/');
            if (slash != std::string::npos) {
                const int skip = code_points(std::string_view(r.text).substr(0, slash + 1));
                row.text = r.text.substr(slash + 1);
                row.annotation = r.text.substr(0, slash);
                row.matches.clear();
                for (const int i : r.matches)
                    if (i >= skip) row.matches.push_back(i - skip);
            }
        }
        if (plain) {
            const auto known = command_named(r.text);
            row.text = known ? std::string(label_for(n, *known)) : !r.title.empty() ? r.title : readable(r.text);
            if (known) row.annotation = std::string(info(*known).summary);
            const bool own = known || !r.title.empty();
            // Emacs's own commands, in Emacs's words, come under a heading
            row.command = known;
            if (r.recent) row.group = "Recently used";
            else if (own && browsing) row.group = "Commands";
            else if (!own && (plain_seen || browsing)) row.group = "More commands";
            plain_seen |= own;
            row.matches = orderless(row.text, mb.input).value_or(std::vector<int>{});
        }
        // Emacs describes Ctrl+Shift+I and Ctrl+Shift+M as the control characters they are
        const std::string_view keys = !easy ? std::string_view(r.keys) : r.keys == "S-TAB" ? "C-S-i" : r.keys == "S-RET" ? "C-S-m" : std::string_view(r.keys);
        if (!keys.empty()) row.keys = easy ? pretty_keys(keys, n.style) : std::string(keys);
        out.push_back(std::move(row));
    }
    return out;
}

} // namespace eemacs::core
