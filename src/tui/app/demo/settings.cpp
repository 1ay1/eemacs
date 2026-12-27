// demo — Settings in the terminal: core's settings table, read from and
// written to this model. Only the settings the terminal's widgets draw are
// offered (no indent guides here).

#include "demo/reduce.hpp"

#include <eemacs/core/frame_plan.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/settings.hpp>
#include <eemacs/core/settings_store.hpp>
#include <eemacs/core/quit.hpp>
#include <eemacs/core/setup.hpp>
#include <eemacs/core/layout.hpp>
#include <eemacs/core/tabs.hpp>
#include <eemacs/tui/core/glyphs.hpp>

namespace demo {

namespace {

using eemacs::core::Setting;

[[nodiscard]] const Window* code_window(const Model& m) {
    if (const Window* w = find_window(m.tree.root, m.selected); w && !is_page(w->buffer.name)) return w;
    const Window* out = nullptr;
    for_each_window(m.tree.root, [&](const Window& w) { if (!out && !is_page(w.buffer.name)) out = &w; });
    return out;
}

template <class F> void each_code_window(Model& m, F&& f) {
    // for_each_window gives const access; walk the ids and look each one up
    std::vector<WindowId> ids;
    for_each_window(m.tree.root, [&](const Window& w) { if (!is_page(w.buffer.name)) ids.push_back(w.id); });
    for (const WindowId id : ids)
        if (Window* w = find_window(m.tree.root, id)) f(*w);
}

[[nodiscard]] Display shown(const Model& m) {
    const Window* w = code_window(m);
    return w ? w->display : Display{};
}

[[nodiscard]] int get(const Model& m, Setting s) {
    const Display d = shown(m);
    const Window* w = code_window(m);
    switch (s) {
    case Setting::theme:         return static_cast<int>(m.theme);
    case Setting::line_numbers:  return d.numbers == LineNumbers::relative ? 0 : d.numbers == LineNumbers::absolute ? 1 : 2;
    case Setting::hl_line:       return d.hl_line;
    case Setting::fill_column:   return d.fill_column.has_value();
    case Setting::trailing_ws:   return d.trailing_whitespace;
    case Setting::sideline:      return d.sideline;
    case Setting::scroll_bar:    return d.scroll_bar;
    case Setting::file_tabs:     return w && w->tabs.has_value();
    case Setting::breadcrumbs:   return w && w->header_line;
    case Setting::project_panel: return m.sidebar;
    case Setting::emacs_mode:    return !beginner(m);
    case Setting::menu_bar:       return m.prefs.menu_bar;
    case Setting::workspace_tabs: return m.prefs.workspace_tabs;
    case Setting::status_bar:     return m.prefs.status_bar;
    case Setting::hover_cards:    return m.prefs.hover_cards;
    case Setting::which_key:      return m.prefs.which_key;
    case Setting::fill_width:     return m.prefs.fill_width;
    case Setting::panel_width:    return m.prefs.panel_width;
    case Setting::cursor_style:   return d.caret == Display::Caret::bar ? 1 : d.caret == Display::Caret::underline ? 2 : 0;
    case Setting::cursor_blink:   return g_caret.blink ? 1 : 0;
    default: break;
    }
    if (const auto& info = eemacs::core::info(s); info.lisp) {
        const auto it = m.lisp_prefs.find(s);
        return it != m.lisp_prefs.end() ? it->second : info.fallback;
    }
    return 0;
}

void set(Model& m, Setting s, int v) {
    switch (s) {
    case Setting::theme: apply_theme(m, static_cast<std::size_t>(v)); break;
    case Setting::line_numbers:
        each_code_window(m, [&](Window& w) {
            w.display.numbers = v == 0 ? LineNumbers::relative : v == 1 ? LineNumbers::absolute : LineNumbers::off;
        });
        break;
    case Setting::hl_line:     each_code_window(m, [&](Window& w) { w.display.hl_line = v; }); break;
    case Setting::fill_column:
        each_code_window(m, [&](Window& w) { w.display.fill_column = v ? std::optional<int>(fill_column_of(m)) : std::nullopt; });
        break;
    case Setting::trailing_ws: each_code_window(m, [&](Window& w) { w.display.trailing_whitespace = v; }); break;
    case Setting::sideline:    each_code_window(m, [&](Window& w) { w.display.sideline = v; }); break;
    case Setting::scroll_bar:  each_code_window(m, [&](Window& w) { w.display.scroll_bar = v; }); break;
    case Setting::file_tabs: {
        std::vector<TabLine::Tab> tabs;
        for (const auto& b : m.buffers)
            if (!hidden_for(m, b)) tabs.push_back({b.info.name, b.info.modified});
        each_code_window(m, [&](Window& w) { if (v) { if (!w.tabs) w.tabs = tabs; } else w.tabs.reset(); });
        break;
    }
    case Setting::breadcrumbs:   each_code_window(m, [&](Window& w) { w.header_line = v; }); break;
    case Setting::project_panel: m.sidebar = v; break;
    case Setting::emacs_mode:    set_profile(m, v ? Profile::emacs : Profile::beginner); break;
    case Setting::menu_bar:       m.prefs.menu_bar = v; break;
    case Setting::workspace_tabs: m.prefs.workspace_tabs = v; break;
    case Setting::status_bar:     m.prefs.status_bar = v; break;
    case Setting::hover_cards:    m.prefs.hover_cards = v; if (!v) clear_hover(m); break;
    case Setting::which_key:      m.prefs.which_key = v; break;
    case Setting::fill_width:
        m.prefs.fill_width = v;
        each_code_window(m, [&](Window& w) { if (w.display.fill_column) w.display.fill_column = fill_column_of(m); });
        break;
    case Setting::panel_width:    m.prefs.panel_width = v; break;
    case Setting::cursor_style:
        g_caret.shape = v == 1 ? CaretShape::bar : v == 2 ? CaretShape::underline : CaretShape::block;
        each_code_window(m, [&](Window& w) {
            w.display.caret = v == 1 ? Display::Caret::bar : v == 2 ? Display::Caret::underline : Display::Caret::block;
        });
        break;
    case Setting::cursor_blink:   g_caret.blink = v != 0; break;
    default:
        if (const auto& d = eemacs::core::info(s); d.lisp) {
            m.lisp_prefs[s] = v;
            if (g_tell_lisp) g_tell_lisp("(eemacs--setting '" + std::string(d.symbol) + " " + eemacs::core::setting_value(s, v) + ")");
        }
        break;
    }
}

/// A theme's colours for its preview strip: background, text, then a few accents.
[[nodiscard]] std::vector<maya::Color> swatch(const maya::Theme& t) {
    return {maya::Color(t.background), maya::Color(t.text), maya::Color(t.accent),
            maya::Color(t.primary),    maya::Color(t.success), maya::Color(t.warning)};
}

} // namespace

bool is_page(std::string_view buffer) noexcept { return eemacs::core::is_page(buffer); }

std::vector<Setting> offered_settings() {
    return eemacs::core::offered_settings(eemacs::core::Frontend::tui);
}

Page settings_page(const Model& m) {
    const bool easy = beginner(m);
    Page p{.title = "Settings",
           .tagline = easy ? "Changes apply right away and to every file."
                           : "Every switch is an ordinary Emacs variable \u2014 the Lisp is shown under each one.",
           .badge = "\uf013",   // nerd-font gear
           .top = m.page_top};
    const auto tabs = eemacs::core::setting_tabs();
    const std::size_t tab = static_cast<std::size_t>(std::clamp(m.settings_tab, 0, static_cast<int>(tabs.size()) - 1));
    for (const auto t : tabs) p.tabs.emplace_back(t);
    p.tab = static_cast<int>(tab);
    p.tab_summary = std::string(eemacs::core::setting_tab_summary(tab));
    const auto ids = offered_settings();
    for (std::size_t flat = 0; flat < ids.size(); ++flat) {
        const Setting id = ids[flat];
        const auto& d = eemacs::core::info(id);
        if (d.tab != tabs[tab]) continue;   // another tab's
        if (p.settings.empty() || p.settings.back().heading != d.group) p.settings.push_back({std::string(d.group), {}});
        const int v = get(m, id);
        Page::Setting s{.title = std::string(d.title), .summary = std::string(d.summary), .value = v, .themes = d.themes,
                        .index = static_cast<int>(flat)};
        if (id == Setting::fill_width && !get(m, Setting::fill_column)) s.disabled = true;
        if (id == Setting::panel_width && !m.sidebar) s.disabled = true;
        if (d.themes) {
            for (const auto& e : themes::all()) {
                s.options.emplace_back(e.name);
                s.swatches.push_back(swatch(*e.theme));
            }
        } else {
            for (auto o : d.options) s.options.emplace_back(o);
        }
        if (!easy) {
            const auto all = themes::all();
            const auto vi = static_cast<std::size_t>(v);
            s.lisp = eemacs::core::lisp_for(id, v, d.themes && vi < all.size() ? all[vi].name : std::string_view{});
        }
        if (const auto it = m.locks.find(id); it != m.locks.end()) s.locked = eemacs::core::lock_note(it->second);
        p.settings.back().items.push_back(std::move(s));
    }
    // the footer link opens init.el (PageAction 0); a beginner sees it only
    // when init.el already decides something here
    if (!easy || !m.locks.empty()) {
        p.footer = easy ? "Some settings come from init.el." : "Saved to custom.el. Rather write it yourself?";
        p.footer_link = "Open init.el";
        p.actions.push_back({});
    } else {
        p.footer = "Settings are saved for next time.";
    }
    return p;
}

void apply_setting(Model& m, int index, int option) {
    const auto ids = offered_settings();
    if (index < 0 || index >= static_cast<int>(ids.size())) return;
    const Setting id = ids[static_cast<std::size_t>(index)];
    if (const auto it = m.locks.find(id); it != m.locks.end()) {
        message(m, eemacs::core::lock_note(it->second) + " \u2014 change it there");
        return;
    }
    const auto& d = eemacs::core::info(id);
    const int v = d.options.empty() && !d.themes ? !get(m, id) : option;
    set(m, id, v);
    if (const auto msg = eemacs::core::setting_message(id, v, beginner(m)); !msg.empty()) message(m, msg);
}

void show_settings_tab(Model& m, int tab) {
    const int n = static_cast<int>(eemacs::core::setting_tabs().size());
    m.settings_tab = ((tab % n) + n) % n;
    m.page_top = 0;   // the new tab starts at its top
}

int setting_index(Setting s) {
    const auto ids = offered_settings();
    const auto it = std::ranges::find(ids, s);
    return it == ids.end() ? -1 : static_cast<int>(it - ids.begin());
}

void change_setting(Model& m, Setting s, int value) {
    if (!m.locks.contains(s)) set(m, s, value);
}

int fill_column_of(const Model& m) {
    constexpr int cols[] = {72, 80, 100, 120};
    return cols[std::clamp(m.prefs.fill_width, 0, 3)];
}

int sidebar_width_of(const Model& m) {
    constexpr int w[] = {22, 28, 36};
    return w[std::clamp(m.prefs.panel_width, 0, 2)];
}

bool show_tab_bar(const Model& m) {
    switch (m.prefs.workspace_tabs) {
    case 1:  return true;
    case 2:  return false;
    default: return !beginner(m) || m.tabs.names.size() > 1;   // automatic: once there's a second one
    }
}

bool frame_status_bar(const Model& m) {
    return m.prefs.status_bar == 1 || (m.prefs.status_bar == 0 && beginner(m));
}

std::optional<std::chrono::milliseconds> hover_delay(const Model& m) {
    constexpr int ms[] = {0, 200, 450, 1000};
    if (m.prefs.hover_cards <= 0) return std::nullopt;
    return std::chrono::milliseconds{ms[std::clamp(m.prefs.hover_cards, 1, 3)]};
}

// ── custom.el / init.el (the logic is eemacs::core's; here, this model's access) ──

namespace {
eemacs::core::Config g_base;   // custom.el as loaded: the GUI's entries survive our saves
eemacs::core::Config g_last;   // what we last wrote

[[nodiscard]] eemacs::core::SettingsAccess access(Model& m) {
    static const std::vector<Setting> ids = offered_settings();
    eemacs::core::SettingsAccess a{.frontend = eemacs::core::Frontend::tui, .offered = ids};
    a.get = [&m](Setting s) { return get(m, s); };
    a.set = [&m](Setting s, int v) { set(m, s, v); };
    for (const auto& e : themes::all()) a.theme_names.emplace_back(e.name);
    return a;
}
} // namespace

eemacs::core::Config settings_snapshot(const Model& m) {
    return eemacs::core::snapshot_settings(access(const_cast<Model&>(m)), m.locks);
}

bool restore_settings(Model& m, const eemacs::core::Config& c) {
    const EchoState keep = m.echo;
    const bool r = eemacs::core::restore_settings(access(m), c);
    m.echo = keep;
    return r;
}

void restore_tabs(Model& m, const eemacs::core::Config& c) {
    if (auto t = eemacs::core::restore_tabs(c, eemacs::core::Frontend::tui)) {
        m.tabs = std::move(*t);
        m.tab_layouts.clear();             // the windows on screen are the current tab's
        m.shown_tab = m.tabs.current_id();
        restore_tab_layouts(m, eemacs::core::restore_layouts(c, eemacs::core::Frontend::tui));
    }
}

bool load_settings(Model& m, const std::string& dir) {
    if (dir.empty()) return false;
    g_base = eemacs::core::load_custom(dir);
    g_last = g_base;
    const bool restored = restore_settings(m, g_base);
    restore_tabs(m, g_base);   // after the profile: Emacs Mode's switch would reset them
    // init.el loads after custom.el: what it sets wins, and is locked
    const EchoState keep = m.echo;
    const auto init = eemacs::core::read_init(dir);
    m.locks = eemacs::core::apply_init(access(m), init.sets);
    m.echo = keep;
    // like Emacs: the first error ends init.el, and the echo area says where
    if (init.error) message(m, eemacs::core::init_error_message(*init.error, beginner(m)), echo::Severity::error);
    else if (!init.messages.empty()) message(m, init.messages.back());
    return restored;
}

void persist_settings(const Model& m, const std::string& dir) {
    if (dir.empty() || std::holds_alternative<overlay::Onboarding>(m.overlay)) return;
    auto c = eemacs::core::merged_for_save(g_base, access(const_cast<Model&>(m)), m.locks);
    eemacs::core::save_tabs(c, m.tabs, eemacs::core::Frontend::tui);   // the open tabs, for next time
    eemacs::core::save_layouts(c, tab_layouts_for_save(m), eemacs::core::Frontend::tui);   // and each one's panes
    if (c == g_last) return;
    if (eemacs::core::save_custom(dir, c)) g_last = std::move(c);
}

Chooser setup_chooser(int selected) {
    const auto q = eemacs::core::setup_question(false);   // a terminal has no ⌘
    Chooser c{.title = std::string(q.title), .subtitle = std::string(q.subtitle), .selected = selected,
              .hint = std::string(q.hint), .keys_hint = "\u2190\u2192 choose  Enter continue"};
    for (const auto& o : q.options) c.options.push_back({std::string(o.title), std::string(o.summary), o.points});
    return c;
}

std::vector<std::string> unsaved_files(const Model& m) {
    std::vector<std::string> out;
    if (!m.undo.unsaved()) return out;
    for (const auto& step : m.undo.done())
        if (std::ranges::find(out, step.after.info.name) == out.end()) out.push_back(step.after.info.name);
    if (out.empty()) out.push_back("your files");   // undone past the save: the file differs from what was saved
    return out;
}

Chooser quit_chooser(const Model& m, int selected) {
    const auto files = unsaved_files(m);
    const auto q = eemacs::core::quit_question(files, beginner(m));
    Chooser c{.title = std::string(q.title), .subtitle = std::string(q.subtitle), .selected = selected,
              .hint = std::string(q.hint), .keys_hint = "\u2190\u2192 choose  Enter confirm"};
    for (const auto& o : q.options) c.options.push_back({std::string(o.title), std::string(o.summary), o.points});
    return c;
}

void choose_setup(Model& m, int option) {
    m.overlay = overlay::None{};
    set_profile(m, option == 1 ? Profile::emacs : Profile::beginner);
    message(m, eemacs::core::setup_message(option, keys_for(m, Command::execute_command)));
}

} // namespace demo
