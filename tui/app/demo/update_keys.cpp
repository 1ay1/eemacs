// demo — keyboard.

#include "demo/reduce.hpp"

#include <maya/device/keys.hpp>

namespace demo {

namespace {

using maya::SpecialKey;

[[nodiscard]] std::optional<char32_t> char_of(const maya::KeyEvent& k) {
    if (const auto* c = std::get_if<maya::CharKey>(&k.key)) return c->codepoint;
    return std::nullopt;
}
[[nodiscard]] bool special(const maya::KeyEvent& k, SpecialKey s) {
    const auto* sk = std::get_if<SpecialKey>(&k.key);
    return sk && *sk == s;
}
[[nodiscard]] bool ctrl(const maya::KeyEvent& k, char c) {
    const auto ch = char_of(k);
    return k.mods.ctrl && ch && (*ch == static_cast<char32_t>(c) || *ch == static_cast<char32_t>(c - 32));
}
[[nodiscard]] bool meta(const maya::KeyEvent& k, char c) {
    const auto ch = char_of(k);
    return k.mods.alt && ch && *ch == static_cast<char32_t>(c);
}

void encode_utf8(std::string& out, char32_t cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

void move_selection(int& sel, int& offset, int n, int delta, int rows) {
    if (n == 0) { sel = 0; offset = 0; return; }
    sel = (sel + delta + n) % n;
    if (sel < offset) offset = sel;
    if (sel >= offset + rows) offset = sel - rows + 1;
}

[[nodiscard]] Cmd minibuffer_key(Model& m, const maya::KeyEvent& k) {
    auto& mb = *m.minibuffer;
    const int n = static_cast<int>(candidates(m).size());
    if (special(k, SpecialKey::Escape) || ctrl(k, 'g')) { m.minibuffer.reset(); message(m, "Quit", echo::Severity::hint); return {}; }
    if (special(k, SpecialKey::Enter)) return accept(m);
    if (special(k, SpecialKey::Down) || ctrl(k, 'n') || special(k, SpecialKey::Tab))
        { move_selection(mb.selected, mb.offset, n, +1, 9); return {}; }
    if (special(k, SpecialKey::Up) || ctrl(k, 'p')) { move_selection(mb.selected, mb.offset, n, -1, 9); return {}; }
    if (special(k, SpecialKey::Left))  { mb.cursor = std::max(0, mb.cursor - 1); return {}; }
    if (special(k, SpecialKey::Right)) { mb.cursor = std::min(col_count(mb.input), mb.cursor + 1); return {}; }
    if (special(k, SpecialKey::Backspace) && mb.cursor > 0) {
        const auto a = byte_of_col(mb.input, mb.cursor - 1), b = byte_of_col(mb.input, mb.cursor);
        mb.input.erase(a, b - a);
        --mb.cursor;
    } else if (const auto ch = char_of(k); ch && !k.mods.ctrl && !k.mods.alt && *ch >= 0x20) {
        std::string s;
        encode_utf8(s, *ch);
        mb.input.insert(byte_of_col(mb.input, mb.cursor), s);
        ++mb.cursor;
    } else {
        return {};
    }
    mb.selected = 0;
    mb.offset = 0;
    return {};
}

[[nodiscard]] Cmd menu_key(Model& m, const maya::KeyEvent& k) {
    const auto id = *m.open_menu;
    const auto spec = menu_spec(m, id);
    const int n = static_cast<int>(spec.entries.size());
    const auto step = [&](int d) {
        int i = m.menu_sel.value_or(d > 0 ? -1 : n);
        for (int tries = 0; tries < n; ++tries) {
            i = (i + d + n) % n;
            if (const auto* it = std::get_if<menu::Item>(&spec.entries[static_cast<std::size_t>(i)]); it && it->enabled) break;
        }
        m.menu_sel = i;
    };
    const int titles = static_cast<int>(kMenuTitles.size());
    if (special(k, SpecialKey::Escape) || ctrl(k, 'g')) { m.open_menu.reset(); m.menu_sel.reset(); }
    else if (special(k, SpecialKey::Down)) step(+1);
    else if (special(k, SpecialKey::Up)) step(-1);
    else if (special(k, SpecialKey::Right)) { m.open_menu = MenuId{static_cast<std::uint8_t>((std::to_underlying(id) + 1) % titles)}; m.menu_sel.reset(); }
    else if (special(k, SpecialKey::Left))  { m.open_menu = MenuId{static_cast<std::uint8_t>((std::to_underlying(id) + titles - 1) % titles)}; m.menu_sel.reset(); }
    else if (special(k, SpecialKey::Enter) && m.menu_sel) return activate_menu(m, id, *m.menu_sel);
    return {};
}

/// A key after a prefix (m.keys = "C-x-", "C-x p-", "M-g-", "C-c-"), looked up in
/// core's prefix maps: a command runs, a nested prefix (C-x p) waits for its key
/// with its own which-key popup, anything else says it's undefined.
[[nodiscard]] Cmd prefix_key(Model& m, const maya::KeyEvent& k) {
    const std::string prefix = m.keys.substr(0, m.keys.size() - 1);   // drop the trailing '-'
    m.keys.clear();
    m.overlay = overlay::None{};
    if (special(k, SpecialKey::Escape) || ctrl(k, 'g')) { message(m, "Quit", echo::Severity::hint); return {}; }
    std::string key;
    if (const auto ch = char_of(k)) {
        if (k.mods.ctrl) key = "C-";
        encode_utf8(key, *ch >= 'A' && *ch <= 'Z' && k.mods.ctrl ? *ch + 32 : *ch);
    }
    const std::string seq = prefix + " " + key;
    if (const auto* b = eemacs::core::binding_for(prefix, key)) {
        if (b->command) return run(m, *b->command);
        if (!eemacs::core::prefix_map(seq).empty()) {   // a prefix of its own: wait, and show what follows
            m.keys = seq + "-";
            m.overlay = overlay::WhichKey{seq};
            return {};
        }
        message(m, beginner(m) ? std::string(b->title) + " isn't available in this preview yet"
                               : seq + " (prefix) is not wired in the UI demo",
                echo::Severity::hint);
        return {};
    }
    message(m, beginner(m) ? pretty_keys(seq, key_style(m)) + " doesn't do anything yet" : seq + " is undefined",
            echo::Severity::warning);
    return {};
}

[[nodiscard]] Cmd buffer_key(Model& m, const maya::KeyEvent& k) {
    Window* w = selected_window(m);
    if (!w) return {};
    const int rows = rows_of(w->id);
    auto& p = w->vp.point;
    const bool shift = k.mods.shift;
    const auto moved = [&] {
        if (shift && !w->vp.mark) w->vp.mark = p;
        if (!shift && w->vp.mark && !k.mods.ctrl) w->vp.mark.reset();
    };
    if (special(k, SpecialKey::Up) || ctrl(k, 'p'))         { moved(); --p.line; }
    else if (special(k, SpecialKey::Down) || ctrl(k, 'n'))  { moved(); ++p.line; }
    else if (special(k, SpecialKey::Left) || ctrl(k, 'b'))  { moved(); --p.col; }
    else if (special(k, SpecialKey::Right) || ctrl(k, 'f')) { moved(); ++p.col; }
    else if (special(k, SpecialKey::Home) || ctrl(k, 'a'))  { moved(); p.col = 0; }
    else if (special(k, SpecialKey::End) || ctrl(k, 'e'))   { moved(); p.col = col_count(w->vp.text->line(p.line)); }
    else if (special(k, SpecialKey::PageDown) || ctrl(k, 'v')) { p.line += rows - 2; w->vp.top += rows - 2; }
    else if (special(k, SpecialKey::PageUp) || meta(k, 'v'))   { p.line -= rows - 2; w->vp.top -= rows - 2; }
    else if (k.mods.ctrl && char_of(k) == U' ')  { w->vp.mark = p; message(m, "Mark set"); }
    // the Settings page: Tab / Shift+Tab move between its sections; pages take no typing
    else if (w->buffer.name == "Settings" && (special(k, SpecialKey::Tab) || special(k, SpecialKey::BackTab)))
        { show_settings_tab(m, m.settings_tab + (special(k, SpecialKey::BackTab) || shift ? -1 : 1)); return {}; }
    else if (is_page(w->buffer.name)) return {};
    // typing: each key is an edit (point, view and undo are handled there)
    else if (special(k, SpecialKey::Enter) && !k.mods.alt) return newline(m);
    else if (special(k, SpecialKey::Tab) && !k.mods.ctrl && !k.mods.alt) return indent(m);
    else if (special(k, SpecialKey::Backspace)) return delete_char(m, false);
    else if (special(k, SpecialKey::Delete) || ctrl(k, 'd')) return delete_char(m, true);
    else if (ctrl(k, 'w')) return run(m, Command::cut);
    else if (ctrl(k, 'y')) return run(m, Command::paste);
    else if (const auto ch = char_of(k); ch && !k.mods.ctrl && !k.mods.alt && *ch >= 0x20 && *ch != 0x7F) {
        std::string s;
        encode_utf8(s, *ch);
        return type_text(m, s);
    }
    else return {};
    if (p.col < 0 && p.line > 0) { --p.line; p.col = col_count(w->vp.text->line(p.line)); }
    clamp_view(*w, rows);
    if (std::holds_alternative<overlay::Corfu>(m.overlay)) m.overlay = overlay::None{};
    return {};
}

} // namespace

Cmd update(Model& m, const Paste& p) {
    clear_hover(m);
    std::string text = p.text;
    std::erase(text, '\r');
    if (text.empty()) return {};
    if (m.minibuffer) {   // one line, at the cursor
        auto& mb = *m.minibuffer;
        std::ranges::replace(text, '\n', ' ');
        mb.input.insert(byte_of_col(mb.input, mb.cursor), text);
        mb.cursor += col_count(text);
        mb.selected = 0;
        mb.offset = 0;
        return {};
    }
    if (m.open_menu || !std::holds_alternative<overlay::None>(m.overlay) || !m.keys.empty()) return {};
    m.edit_run.reset();   // a paste is its own undo step
    Cmd c = type_text(m, text);
    m.edit_run.reset();
    return c;
}

Cmd update(Model& m, Key key) {
    const auto& k = key.ev;
    clear_hover(m);   // typing dismisses a hover card
    if (auto* q = std::get_if<overlay::QuitPrompt>(&m.overlay)) {
        // modal: arrows / Tab move, Enter picks, Esc / C-g keep editing; C-q again means quit
        if (special(k, SpecialKey::Left) || special(k, SpecialKey::Right) || special(k, SpecialKey::Up) ||
            special(k, SpecialKey::Down) || special(k, SpecialKey::Tab))
            q->selected = 1 - q->selected;
        else if (ctrl(k, 'q') || (special(k, SpecialKey::Enter) && q->selected == 1)) return run(m, Command::quit);
        else if (special(k, SpecialKey::Enter) || special(k, SpecialKey::Escape) || ctrl(k, 'g')) {
            m.overlay = overlay::None{};
            message(m, beginner(m) ? "Still here \u2014 save with Ctrl+X, Ctrl+S" : "Quit cancelled", echo::Severity::hint);
        }
        return {};
    }
    if (ctrl(k, 'q')) return run(m, Command::quit);

    if (m.minibuffer) return minibuffer_key(m, k);
    if (auto* o = std::get_if<overlay::Onboarding>(&m.overlay)) {
        // the setup dialog is modal: arrows / Tab move, Enter picks, Esc keeps the current setup
        if (special(k, SpecialKey::Left) || special(k, SpecialKey::Right) || special(k, SpecialKey::Up) ||
            special(k, SpecialKey::Down) || special(k, SpecialKey::Tab))
            o->selected = 1 - o->selected;
        else if (special(k, SpecialKey::Enter)) choose_setup(m, o->selected);
        else if (special(k, SpecialKey::Escape) || ctrl(k, 'g')) choose_setup(m, beginner(m) ? 0 : 1);
        return {};
    }
    if (auto* cm = std::get_if<overlay::ChangeMenu>(&m.overlay)) {
        // a change mark's menu: ↑/↓ over the enabled items, Enter picks, anything else closes it
        const auto entries = change_menu_entries(m, cm->window, cm->line);
        const int n = static_cast<int>(entries.size());
        const auto step = [&](int d) {
            int i = cm->selected >= 0 ? cm->selected : (d > 0 ? -1 : n);
            for (int tries = 0; tries < n; ++tries) {
                i = (i + d + n) % n;
                const auto* it = std::get_if<menu::Item>(&entries[static_cast<std::size_t>(i)]);
                if (it && it->enabled) { cm->selected = i; return; }
            }
        };
        if (special(k, SpecialKey::Down)) step(1);
        else if (special(k, SpecialKey::Up)) step(-1);
        else if (special(k, SpecialKey::Enter) && cm->selected >= 0) return activate_change_menu(m, cm->selected);
        else m.overlay = overlay::None{};
        return {};
    }
    if (auto* t = std::get_if<overlay::TreeMenu>(&m.overlay)) {
        // ↑/↓ skip the header and rules, Enter picks, anything else closes it
        const auto entries = tree_menu_entries(m, t->row);
        const int n = static_cast<int>(entries.size());
        const auto step = [&](int d) {
            int i = t->selected >= 0 ? t->selected : (d > 0 ? -1 : n);
            for (int tries = 0; tries < n; ++tries) {
                i = (i + d + n) % n;
                if (std::holds_alternative<menu::Item>(entries[static_cast<std::size_t>(i)])) { t->selected = i; return; }
            }
        };
        if (special(k, SpecialKey::Down)) step(1);
        else if (special(k, SpecialKey::Up)) step(-1);
        else if (special(k, SpecialKey::Enter) && t->selected >= 0) return activate_tree_menu(m, t->row, t->selected);
        else m.overlay = overlay::None{};
        return {};
    }
    if (m.open_menu) return menu_key(m, k);
    if (m.keys.empty() && tree_filter_key(m, k)) return {};   // typing into the project panel's filter
    if (!m.keys.empty()) return prefix_key(m, k);

    if (auto* c = std::get_if<overlay::Corfu>(&m.overlay)) {
        const int n = static_cast<int>(corfu_items().size());
        if (special(k, SpecialKey::Down) || ctrl(k, 'n')) { move_selection(c->selected, c->offset, n, +1, 7); return {}; }
        if (special(k, SpecialKey::Up) || ctrl(k, 'p'))   { move_selection(c->selected, c->offset, n, -1, 7); return {}; }
        if (special(k, SpecialKey::Enter) || special(k, SpecialKey::Tab)) {
            message(m, "Inserted \u2018" + corfu_items()[static_cast<std::size_t>(c->selected)].label + "\u2019");
            m.overlay = overlay::None{};
            return {};
        }
    }
    if (std::holds_alternative<overlay::Magit>(m.overlay)) {
        if (const auto ch = char_of(k)) {
            m.overlay = overlay::None{};
            if (*ch == 'c') message(m, "magit: commit (UI demo)");
            return {};
        }
    }

    if (special(k, SpecialKey::Escape) || ctrl(k, 'g')) {
        dismiss(m);
        if (Window* w = selected_window(m)) w->vp.mark.reset();
        message(m, "Quit", echo::Severity::hint);
        return {};
    }
    if (special(k, SpecialKey::F10)) { m.open_menu = MenuId{0}; m.menu_sel.reset(); return {}; }
    if (special(k, SpecialKey::F8)) return run(m, k.mods.shift ? Command::prev_problem : Command::next_problem);
    if (meta(k, 'g')) { m.keys = "M-g-"; m.overlay = overlay::WhichKey{"M-g"}; return {}; }
    if (ctrl(k, 'x')) { m.keys = "C-x-"; m.overlay = overlay::WhichKey{"C-x"}; return {}; }
    if (meta(k, 'x')) return run(m, Command::execute_command);
    if (meta(k, 'w')) return run(m, Command::copy);
    if (ctrl(k, '/')) return run(m, Command::undo);   // C-/ (C-? for redo can't be typed in a terminal: the menu has it)   // kill-ring-save: also the system clipboard (OSC 52)
    if (meta(k, '/')) return run(m, Command::complete_at_point);
    if (ctrl(k, 'c')) { m.keys = "C-c-"; m.overlay = overlay::WhichKey{"C-c"}; return {}; }
    return buffer_key(m, k);
}

} // namespace demo
