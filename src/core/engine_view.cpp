// eemacs::core — keys as Emacs names them.

#include <eemacs/core/engine_view.hpp>

#include <utility>

namespace eemacs::core {

std::string_view key_name(NamedKey k) noexcept {
    static constexpr std::string_view names[] = {
        "return", "tab", "backtab", "backspace", "delete", "insert", "escape", "left", "right", "up", "down",
        "home", "end", "prior", "next",
        "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12",
    };
    const auto i = static_cast<std::size_t>(k);
    return i < std::size(names) ? names[i] : std::string_view{};
}

std::optional<Key> make_key(std::optional<NamedKey> named, char32_t ch, KeyMods mods) {
    Key out;
    out.ctrl = mods.ctrl;
    out.meta = mods.meta;
    out.super = mods.super;
    if (named) {
        // S-TAB is Emacs's <backtab>
        if (*named == NamedKey::backtab) { out.name = "backtab"; return out; }
        out.name = std::string(key_name(*named));
        out.shift = mods.shift;
        return out;
    }
    if (ch == 0) return std::nullopt;                                   // a bare modifier
    if (!mods.ctrl && !mods.meta && !mods.super) return std::nullopt;   // its text comes as text
    out.ch = ch;
    return out;
}

std::optional<Key> Key::parse(std::string_view s) {
    Key k;
    while (s.size() > 2 && s[1] == '-') {
        switch (s[0]) {
            case 'C': k.ctrl = true; break;
            case 'M': k.meta = true; break;
            case 'S': k.shift = true; break;
            case 's': k.super = true; break;
            case 'H': k.hyper = true; break;
            case 'A': k.alt = true; break;
            default: return std::nullopt;
        }
        s.remove_prefix(2);
    }
    if (s.size() > 2 && s.front() == '<' && s.back() == '>') {
        k.name = std::string(s.substr(1, s.size() - 2));
        return k;
    }
    static constexpr std::pair<std::string_view, char32_t> named[] = {
        {"RET", '\r'}, {"SPC", ' '}, {"TAB", '\t'}, {"ESC", 27}, {"DEL", 127}, {"LFD", '\n'}, {"NUL", 0}};
    for (const auto& [n, c] : named)
        if (s == n) {
            k.ch = c;
            return k;
        }
    // exactly one UTF-8 character
    if (s.empty()) return std::nullopt;
    const auto c = static_cast<unsigned char>(s[0]);
    const std::size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (s.size() != n) return std::nullopt;
    char32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
    for (std::size_t i = 1; i < n; ++i) cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
    k.ch = cp;
    return k;
}

} // namespace eemacs::core
