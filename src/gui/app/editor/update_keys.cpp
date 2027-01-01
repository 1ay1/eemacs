// eemacs::app — keyboard (KeyEvent for keys and chords, TextEvent for typed text).

#include "editor/reduce.hpp"
#include <eemacs/core/mouse.hpp>
#include "editor/backend.hpp"

namespace eemacs::app {

namespace {

using mayag::Key;

[[nodiscard]] bool plain(const mayag::KeyEvent& k, Key key) { return k.key == key && !k.mods.ctrl && !k.mods.alt; }
[[nodiscard]] bool ctrl(const mayag::KeyEvent& k, Key key) { return k.key == key && k.mods.ctrl && !k.mods.alt; }
[[nodiscard]] bool meta(const mayag::KeyEvent& k, Key key) { return k.key == key && k.mods.alt && !k.mods.ctrl; }

/// A key as Emacs writes it ("C-f", "o", "+"), for prefix maps.
[[nodiscard]] std::string key_name(const mayag::KeyEvent& k) {
    std::string base;
    const auto u = std::to_underlying(k.key);
    if (k.key == Key::equal && k.mods.shift) base = "+";
    else if (k.key == Key::n9 && k.mods.shift) base = "(";
    else if (k.key == Key::n1 && k.mods.shift) base = "!";
    else if (k.key == Key::slash && !k.mods.shift) base = "/";
    else if (k.key == Key::equal && !k.mods.shift) base = "=";
    else if (k.key == Key::bracket_left && !k.mods.shift) base = "[";
    else if (k.key == Key::bracket_right && !k.mods.shift) base = "]";
    else if (k.key >= Key::a && k.key <= Key::z)   // Shift+O is "O" (C-x t O); C- keys stay lowercase
        base = std::string(1, static_cast<char>((k.mods.shift && !k.mods.ctrl ? 'A' : 'a') + (u - std::to_underlying(Key::a))));
    else if (k.key >= Key::n0 && k.key <= Key::n9)
        base = std::string(1, static_cast<char>('0' + (u - std::to_underlying(Key::n0))));
    else return {};
    return (k.mods.ctrl ? "C-" : "") + base;
}

void move_selection(int& sel, int& offset, int n, int delta, int rows) {
    if (n == 0) { sel = 0; offset = 0; return; }
    sel = (sel + delta + n) % n;
    if (sel < offset) offset = sel;
    if (sel >= offset + rows) offset = sel - rows + 1;
}

[[nodiscard]] Cmd minibuffer_key(Model& m, const mayag::KeyEvent& k) {
    auto& mb = *m.minibuffer;
    const int n = static_cast<int>(candidates(m).size());
    if (plain(k, Key::escape) || ctrl(k, Key::g)) { m.minibuffer.reset(); message(m, "Quit", echo::Severity::hint); return {}; }
    if (plain(k, Key::enter)) return accept(m);
    if (plain(k, Key::down) || ctrl(k, Key::n) || plain(k, Key::tab)) { move_selection(mb.selected, mb.offset, n, +1, 10); return {}; }
    if (plain(k, Key::up) || ctrl(k, Key::p)) { move_selection(mb.selected, mb.offset, n, -1, 10); return {}; }
    if (plain(k, Key::left))  { mb.cursor = std::max(0, mb.cursor - 1); return {}; }
    if (plain(k, Key::right)) { mb.cursor = std::min(col_count(mb.input), mb.cursor + 1); return {}; }
    if (plain(k, Key::backspace) && mb.cursor > 0) {
        const auto a = byte_of_col(mb.input, mb.cursor - 1), b = byte_of_col(mb.input, mb.cursor);
        mb.input.erase(a, b - a);
        --mb.cursor;
        mb.selected = 0;
        mb.offset = 0;
    }
    return {};
}

/// The first item of menu `id` one can choose: where the keyboard starts in it.
[[nodiscard]] std::optional<int> first_menu_item(const Model& m, MenuId id) {
    const auto spec = menu_spec(m, id);
    for (std::size_t i = 0; i < spec.entries.size(); ++i)
        if (const auto* it = std::get_if<menu::Item>(&spec.entries[i]); it && it->enabled) return static_cast<int>(i);
    return std::nullopt;
}

[[nodiscard]] Cmd menu_key(Model& m, const mayag::KeyEvent& k) {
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
        Menu::reveal(spec.entries, i, m.look, *m.menu_scroll);
    };
    const auto titles = static_cast<int>(kMenuTitles.size());
    const auto shift = [&](int d) {
        m.open_menu = MenuId{static_cast<std::uint8_t>((std::to_underlying(id) + titles + d) % titles)};
        m.menu_sel = first_menu_item(m, *m.open_menu);
        m.menu_scroll->offset = {};
    };
    if (plain(k, Key::escape) || ctrl(k, Key::g) || plain(k, Key::f10)) { m.open_menu.reset(); m.menu_sel.reset(); }
    else if (plain(k, Key::down)) step(+1);
    else if (plain(k, Key::up)) step(-1);
    else if (plain(k, Key::right)) shift(+1);
    else if (plain(k, Key::left)) shift(-1);
    else if (plain(k, Key::enter) && m.menu_sel) return activate_menu(m, id, *m.menu_sel);
    return {};
}

[[nodiscard]] Cmd prefix_key(Model& m, const mayag::KeyEvent& k) {
    const std::string prefix = m.keys;
    const std::string key = key_name(k);
    if (k.key == Key::escape || (k.key == Key::g && k.mods.ctrl)) {   // before the empty-key check: Esc has no name
        m.keys.clear();
        m.overlay = overlay::None{};
        message(m, "Quit", echo::Severity::hint);
        return {};
    }
    if (key.empty()) return {};   // a bare modifier: keep waiting
    m.keys.clear();
    m.swallow_text = true;        // its TextEvent follows: it belongs to this key sequence
    m.overlay = overlay::None{};
    const KeyStyle ks = key_style(m);
    const std::string seq = prefix + " " + key;
    // core's prefix maps: a command runs, a nested prefix waits with its own popup
    if (const auto* b = eemacs::core::binding_for(prefix, key)) {
        if (b->command) return run(m, *b->command);
        if (!eemacs::core::prefix_map(seq).empty()) {
            m.keys = seq;
            m.overlay = overlay::WhichKey{seq};
            return {};
        }
        message(m, beginner(m) ? std::string(b->title) + " isn't available in this preview yet"
                               : seq + " (prefix) is not on the widget bench",
                echo::Severity::hint);
        return {};
    }
    message(m, beginner(m) ? pretty_keys(seq, ks) + " doesn't do anything yet" : seq + " is undefined",
            echo::Severity::warning);
    return {};
}

[[nodiscard]] Cmd buffer_key(Model& m, const mayag::KeyEvent& k) {
    Window* w = selected_window(m);
    if (!w) return {};
    auto& p = w->vp.point;
    const Text& t = *w->vp.text;
    const auto moved = [&] {
        if (k.mods.shift && !w->vp.mark) w->vp.mark = p;
        if (!k.mods.shift && w->vp.mark && !k.mods.ctrl) w->vp.mark.reset();
    };
    const int page = std::max(1, static_cast<int>(w->vp.scroll->viewport.y / m.look.line_h) - 2);
    if (plain(k, Key::up) || ctrl(k, Key::p))              { moved(); --p.line; }
    else if (plain(k, Key::down) || ctrl(k, Key::n))       { moved(); ++p.line; }
    else if (plain(k, Key::left) || ctrl(k, Key::b))       { moved(); --p.col; }
    else if (plain(k, Key::right) || ctrl(k, Key::f))      { moved(); ++p.col; }
    else if (plain(k, Key::home) || ctrl(k, Key::a))       { moved(); p.col = 0; }
    else if (plain(k, Key::end) || ctrl(k, Key::e))        { moved(); p.col = col_count(t.line(p.line)); }
    else if (plain(k, Key::page_down) || ctrl(k, Key::v))  { p.line += page; }
    else if (plain(k, Key::page_up) || meta(k, Key::v))    { p.line -= page; }
    else if (ctrl(k, Key::space))                          { w->vp.mark = p; message(m, "Mark set"); }
    else return {};
    if (p.col < 0 && p.line > 0) { --p.line; p.col = col_count(t.line(p.line)); }
    p.line = std::clamp(p.line, 0, std::max(0, t.line_count() - 1));
    p.col = std::clamp(p.col, 0, col_count(t.line(p.line)));
    reveal(*w, m.look);
    if (std::holds_alternative<overlay::Corfu>(m.overlay) || std::holds_alternative<overlay::Eldoc>(m.overlay))
        m.overlay = overlay::None{};
    return {};
}

} // namespace

Cmd update(Model& m, const KeyMsg& key) {
    const auto& k = key.ev;
    m.swallow_text = false;   // only the text right after a prefix-finishing key is swallowed
    clear_hover(m);
    if (auto* q = std::get_if<overlay::QuitPrompt>(&m.overlay)) {
        // modal: arrows / Tab move, Enter picks, Esc / C-g keep editing; quitting again means quit
        const auto acc = accelerator(m, k);
        if (plain(k, Key::left) || plain(k, Key::up) || plain(k, Key::tab) || plain(k, Key::right) || plain(k, Key::down))
            q->selected = 1 - q->selected;
        else if (ctrl(k, Key::q) || acc == Command::quit || (plain(k, Key::enter) && q->selected == 1))
            return run(m, Command::quit);
        else if (plain(k, Key::enter) || plain(k, Key::escape) || ctrl(k, Key::g)) {
            m.overlay = overlay::None{};
            message(m, beginner(m) ? "Still here \u2014 save to keep your changes" : "Quit cancelled", echo::Severity::hint);
        }
        return {};
    }
    if (ctrl(k, Key::q)) return run(m, Command::quit);
    // the project panel has the keys (nothing else is up: any press or other key took them back)
    if (!m.minibuffer && !m.open_menu && m.keys.empty() && std::holds_alternative<overlay::None>(m.overlay))
        if (auto done = tree_key(m, k)) return std::move(*done);
    if (on_engine(m) && page_scroll_key(m, k, true)) return {};
    // Beginner: the platform's ⌘ shortcuts work everywhere (they never clash
    // with an Emacs key); while a menu or prompt is up they close it first.
    if (const auto acc = accelerator(m, k)) {
        dismiss(m);
        return run(m, *acc);
    }
    if (m.minibuffer) return minibuffer_key(m, k);
    if (auto* o = std::get_if<overlay::Onboarding>(&m.overlay)) {
        if (plain(k, Key::left) || plain(k, Key::up) || plain(k, Key::tab) || plain(k, Key::right) ||
            plain(k, Key::down))
            o->selected = 1 - o->selected;
        else if (plain(k, Key::enter)) choose_setup(m, o->selected);
        else if (plain(k, Key::escape)) choose_setup(m, beginner(m) ? 0 : 1);   // keep the current setup
        return {};
    }
    if (m.open_menu) return menu_key(m, k);
    if (m.snapshot && m.snapshot->lisp_menu) {   // Lisp's menu (context-menu-mode): arrows, Enter, Escape
        using MK = eemacs::core::mouse::MenuKey;
        const MK mk = plain(k, Key::escape) || ctrl(k, Key::g) ? MK::close
                    : plain(k, Key::down) ? MK::down : plain(k, Key::up) ? MK::up
                    : plain(k, Key::enter) || plain(k, Key::right) ? MK::choose : MK::other;
        auto r = eemacs::core::mouse::lisp_menu_key(*m.snapshot->lisp_menu, m.menu_sel, mk);
        m.menu_sel = r.selected;
        if (m.menu_sel) Menu::reveal(lisp_menu_entries(m), *m.menu_sel, m.look, *m.menu_scroll);
        if (!r.post.empty() && g_engine) g_engine->post(r.post);
        return {};
    }
    if (m.keys.empty() && tree_filter_key(m, k)) return {};   // typing into the project panel's filter
    if (m.keys.empty() && theme_search_key(m, k)) return {};  // ... or into Settings' theme search
    if (!m.keys.empty()) return prefix_key(m, k);

    if (auto* c = std::get_if<overlay::Corfu>(&m.overlay)) {
        const int n = static_cast<int>(corfu_items().size());
        if (plain(k, Key::down) || ctrl(k, Key::n)) { move_selection(c->selected, c->offset, n, +1, 8); return {}; }
        if (plain(k, Key::up) || ctrl(k, Key::p))   { move_selection(c->selected, c->offset, n, -1, 8); return {}; }
        if (plain(k, Key::enter) || plain(k, Key::tab)) {
            message(m, "Inserted \u2018" + corfu_items()[static_cast<std::size_t>(c->selected)].label + "\u2019",
                    echo::Severity::success);
            m.overlay = overlay::None{};
            return {};
        }
    }
    if (std::holds_alternative<overlay::Magit>(m.overlay) && !k.mods.ctrl && !k.mods.alt && k.key >= Key::a &&
        k.key <= Key::z) {
        m.overlay = overlay::None{};
        message(m, "magit: " + key_name(k) + " (widget bench)");
        return {};
    }
    if (plain(k, Key::escape) || ctrl(k, Key::g)) {
        dismiss(m);
        if (Window* w = selected_window(m)) w->vp.mark.reset();
        message(m, "Quit", echo::Severity::hint);
        return {};
    }
    if (plain(k, Key::f10)) { m.open_menu = MenuId{0}; m.menu_sel = first_menu_item(m, MenuId{0}); m.menu_scroll->offset = {}; return {}; }
    if (plain(k, Key::f8)) return run(m, k.mods.shift ? Command::prev_problem : Command::next_problem);
    if (meta(k, Key::g)) { m.keys = "M-g"; m.overlay = overlay::WhichKey{"M-g"}; return {}; }
    if (ctrl(k, Key::x)) { m.keys = "C-x"; m.overlay = overlay::WhichKey{"C-x"}; return {}; }
    if (ctrl(k, Key::c)) { m.keys = "C-c"; m.overlay = overlay::WhichKey{"C-c"}; return {}; }
    if (meta(k, Key::x)) return run(m, Command::execute_command);
    if (meta(k, Key::w)) return run(m, Command::copy);
    if (k.key == Key::slash && k.mods.ctrl && !k.mods.alt) return run(m, k.mods.shift ? Command::redo : Command::undo);   // C-/ and C-?   // kill-ring-save: also the system clipboard
    if (meta(k, Key::slash)) return run(m, Command::complete_at_point);
    // editing keys (typed text arrives as a TextEvent: update(Typed))
    if (const Window* sw = selected_window(m); sw && sw->buffer.name == "Settings" && k.key == Key::tab &&
                                               !k.mods.alt) {   // Tab / Shift+Tab, Ctrl+Tab: the next section
        show_settings_tab(m, m.settings_tab + (k.mods.shift ? -1 : 1));
        return {};
    }
    if (const Window* sw = selected_window(m); sw && is_page(sw->buffer.name)) return buffer_key(m, k);
    if (plain(k, Key::enter)) return newline(m);
    if (plain(k, Key::tab) && !k.mods.shift) return indent(m);
    if (plain(k, Key::backspace)) return delete_char(m, false);
    if (plain(k, Key::del) || ctrl(k, Key::d)) return delete_char(m, true);
    if (ctrl(k, Key::w)) return run(m, Command::cut);
    if (ctrl(k, Key::y)) return run(m, Command::paste);
    return buffer_key(m, k);
}

Cmd update(Model& m, const Typed& t) {
    if (std::exchange(m.swallow_text, false)) return {};   // the text of a key that finished a prefix
    if (!m.minibuffer && m.keys.empty() && !m.open_menu && std::holds_alternative<overlay::None>(m.overlay))
        if (auto done = tree_text(m, t.text)) return std::move(*done);
    if (!m.minibuffer && m.keys.empty() && tree_filter_text(m, t.text)) return {};
    if (!m.minibuffer && m.keys.empty() && theme_search_text(m, t.text)) return {};
    if (m.minibuffer) {
        auto& mb = *m.minibuffer;
        mb.input.insert(byte_of_col(mb.input, mb.cursor), t.text);
        mb.cursor += col_count(t.text);
        mb.selected = 0;
        mb.offset = 0;
        return {};
    }
    if (!m.keys.empty() || m.open_menu || std::holds_alternative<overlay::Magit>(m.overlay)) return {};
    return type_text(m, t.text);
}

} // namespace eemacs::app
