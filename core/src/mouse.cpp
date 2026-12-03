#include <eemacs/core/mouse.hpp>

namespace eemacs::core::mouse {

const FormatLine::Click* click_at(const FormatLine& l, std::uint32_t byte) noexcept {
    for (const auto& c : l.clicks)
        if (byte >= c.beg && byte < c.end) return &c;
    return nullptr;
}

std::string lisp_str(std::string_view v) {
    std::string s = "\"";
    for (const char c : v) {
        if (c == '"' || c == '\\') s += '\\';
        s += c;
    }
    return s + "\"";
}

std::string at(int window, int line, int col, std::string_view fn, std::string_view extra) {
    std::string s = "(" + std::string(fn) + " " + std::to_string(window) + " " + std::to_string(line) + " " +
                    std::to_string(col);
    if (!extra.empty()) s += " " + std::string(extra);
    return s + ")";
}

std::string press(int window, int line, int col, Button b, bool context_menu_mode) {
    switch (b) {
        case Button::left:   return at(window, line, col, "eemacs-click");
        case Button::middle: return at(window, line, col, "eemacs-middle-click");
        case Button::right:
            return at(window, line, col, context_menu_mode ? "eemacs-context-menu" : "eemacs-click");
    }
    return {};
}

std::string click(int window, int line, int col, int count) {
    if (count >= 2) return at(window, line, col, "eemacs-select-word-or-line", count == 2 ? "2" : "3");
    return at(window, line, col, "eemacs-click-follow");
}

std::string drag(int window, int line, int col) { return at(window, line, col, "eemacs-click", "t"); }

std::string scroll_to(int window, int top) {
    return "(eemacs-scroll-to " + std::to_string(window) + " " + std::to_string(top < 0 ? 0 : top) + ")";
}

std::string format_line(int window, Line l, int charpos, Button b) {
    const char* line = l == Line::tab ? " 'tab-line " : l == Line::header ? " 'header-line " : " 'mode-line ";
    const char* btn = b == Button::right ? "mouse-3" : b == Button::middle ? "mouse-2" : "mouse-1";
    return "(eemacs-format-line-click " + std::to_string(window) + line + std::to_string(charpos) + " '" + btn + ")";
}

std::string tab(int window, std::string_view buffer, bool close) {
    return "(eemacs-tab " + std::to_string(window) + " " + lisp_str(buffer) + (close ? " t)" : ")");
}

std::string menu_choose(int n) { return "(eemacs-menu-choose " + std::to_string(n) + ")"; }
std::string menu_close() { return "(eemacs-menu-close)"; }

MenuStep lisp_menu_key(const std::vector<Snapshot::MenuItemView>& items, std::optional<int> selected, MenuKey k) {
    const int n = static_cast<int>(items.size());
    const auto step = [&](int d) -> std::optional<int> {
        if (n == 0) return std::nullopt;
        int i = selected.value_or(d > 0 ? -1 : n);
        for (int tries = 0; tries < n; ++tries) {
            i = (i + d + n) % n;
            const auto& it = items[static_cast<std::size_t>(i)];
            if (it.kind != Snapshot::MenuItemView::Kind::separator && it.enabled) break;
        }
        return i;
    };
    switch (k) {
        case MenuKey::close:  return {std::nullopt, menu_close()};
        case MenuKey::down:   return {step(+1), {}};
        case MenuKey::up:     return {step(-1), {}};
        case MenuKey::choose:
            if (selected) return {std::nullopt, menu_choose(*selected)};
            return {selected, {}};
        case MenuKey::other:  break;
    }
    return {selected, {}};
}
std::string menu_bar_open(std::string_view key) { return "(eemacs-menu-bar-open '" + std::string(key) + ")"; }

std::string mode_line_segment(int window, std::string_view segment) {
    return "(eemacs-mode-line-click " + std::to_string(window) + " '" + std::string(segment) + ")";
}
std::string crumb(int window, std::string_view dir) {
    return "(eemacs-crumb-click " + std::to_string(window) + " " + (dir.empty() ? std::string("nil") : lisp_str(dir)) + ")";
}
std::string crumb_dir(const std::string& project_root, const std::vector<std::string>& dirs, std::size_t index) {
    if (project_root.empty() || index >= dirs.size()) return {};
    std::string p = project_root;
    for (std::size_t i = 0; i <= index; ++i) {
        if (p.empty() || p.back() != '/') p += '/';
        p += dirs[i];
    }
    return p + "/";
}
std::string workspace(int index, bool close) {
    return std::string("(eemacs-workspace '") + (close ? "close " : "select ") + std::to_string(index) + ")";
}
std::string workspace_new() { return "(eemacs-workspace 'new 0)"; }
std::string candidate(int index, bool accept) {
    return std::string(accept ? "(eemacs-complete-accept " : "(eemacs-complete-select ") + std::to_string(index) + ")";
}
std::string popup_insert(int index) { return "(eemacs-popup-insert " + std::to_string(index) + ")"; }
std::string definition_at(int window, int line, int col) { return at(window, line, col, "eemacs-definition-at"); }
std::string cursor_add_at(int window, int line, int col) { return at(window, line, col, "eemacs-mc-add-at"); }
std::string select_line(int window, int line) { return at(window, line, 0, "eemacs-select-word-or-line", "3"); }
std::string completion_wheel(bool down) { return down ? "(eemacs-complete-next)" : "(eemacs-complete-previous)"; }

} // namespace eemacs::core::mouse
