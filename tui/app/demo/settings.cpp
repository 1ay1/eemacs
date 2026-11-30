// demo — Settings in the terminal: core's settings table, read from and
// written to this model. Only the settings the terminal's widgets draw are
// offered (no indent guides or inline problems here).

#include "demo/reduce.hpp"

#include <eemacs/core/config.hpp>
#include <eemacs/core/settings.hpp>
#include <eemacs/core/setup.hpp>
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
    case Setting::scroll_bar:    return d.scroll_bar;
    case Setting::file_tabs:     return w && w->tabs.has_value();
    case Setting::breadcrumbs:   return w && w->header_line;
    case Setting::project_panel: return m.sidebar;
    case Setting::emacs_mode:    return !beginner(m);
    default:                     return 0;
    }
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
        each_code_window(m, [&](Window& w) { w.display.fill_column = v ? std::optional<int>(80) : std::nullopt; });
        break;
    case Setting::trailing_ws: each_code_window(m, [&](Window& w) { w.display.trailing_whitespace = v; }); break;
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
    default: break;
    }
}

/// A theme's colours for its preview strip: background, text, then a few accents.
[[nodiscard]] std::vector<maya::Color> swatch(const maya::Theme& t) {
    return {maya::Color(t.background), maya::Color(t.text), maya::Color(t.accent),
            maya::Color(t.primary),    maya::Color(t.success), maya::Color(t.warning)};
}

} // namespace

bool is_page(std::string_view buffer) noexcept { return buffer == "Welcome" || buffer == "Settings"; }

std::vector<Setting> offered_settings() {
    return {Setting::theme, Setting::line_numbers, Setting::hl_line, Setting::fill_column, Setting::trailing_ws,
            Setting::scroll_bar, Setting::file_tabs, Setting::breadcrumbs, Setting::project_panel,
            Setting::emacs_mode};
}

Page settings_page(const Model& m) {
    const bool easy = beginner(m);
    Page p{.title = "Settings",
           .tagline = easy ? "Changes apply right away and to every file."
                           : "Every switch is an ordinary Emacs variable \u2014 the Lisp is shown under each one.",
           .badge = "\uf013",   // nerd-font gear
           .top = m.page_top};
    for (const Setting id : offered_settings()) {
        const auto& d = eemacs::core::info(id);
        if (p.settings.empty() || p.settings.back().heading != d.group) p.settings.push_back({std::string(d.group), {}});
        const int v = get(m, id);
        Page::Setting s{.title = std::string(d.title), .summary = std::string(d.summary), .value = v, .themes = d.themes};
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
        p.settings.back().items.push_back(std::move(s));
    }
    if (easy) {
        p.footer = "Settings are saved for next time.";
    } else {
        p.footer = "Rather write it yourself?";
        p.footer_link = "Open init.el";
        p.actions.push_back({});   // the footer link's slot (PageAction 0)
    }
    return p;
}

void apply_setting(Model& m, int index, int option) {
    const auto ids = offered_settings();
    if (index < 0 || index >= static_cast<int>(ids.size())) return;
    const Setting id = ids[static_cast<std::size_t>(index)];
    const auto& d = eemacs::core::info(id);
    const int v = d.options.empty() && !d.themes ? !get(m, id) : option;
    set(m, id, v);
    if (const auto msg = eemacs::core::setting_message(id, v, beginner(m)); !msg.empty()) message(m, msg);
}

// ── the settings file (shared with the GUI; the theme is "tui.theme") ───────

namespace {
eemacs::core::Config g_base;   // the file as loaded: the GUI's keys survive our saves
eemacs::core::Config g_last;   // what we last wrote
} // namespace

eemacs::core::Config settings_snapshot(const Model& m) {
    eemacs::core::Config c;
    for (const Setting id : offered_settings()) {
        if (id == Setting::theme) {
            const auto all = themes::all();
            if (m.theme < all.size()) c.set("tui.theme", std::string(all[m.theme].name));
        } else {
            c.set(eemacs::core::setting_key(id), std::to_string(get(m, id)));
        }
    }
    return c;
}

bool restore_settings(Model& m, const eemacs::core::Config& c) {
    if (!c.get("emacs_mode")) return false;   // never saved: a first run
    const EchoState keep = m.echo;
    if (const auto v = c.get_int("emacs_mode")) set(m, Setting::emacs_mode, *v);
    for (const Setting id : offered_settings()) {
        if (id == Setting::emacs_mode) continue;
        if (id == Setting::theme) {
            if (const auto name = c.get("tui.theme"))
                for (std::size_t i = 0; i < themes::all().size(); ++i)
                    if (themes::all()[i].name == *name) set(m, id, static_cast<int>(i));
            continue;
        }
        if (const auto v = c.get_int(eemacs::core::setting_key(id))) set(m, id, *v);
    }
    m.echo = keep;
    return true;
}

bool load_settings(Model& m, const std::string& path) {
    if (path.empty()) return false;
    g_base = eemacs::core::load_config(path);
    g_last = g_base;
    return restore_settings(m, g_base);
}

void persist_settings(const Model& m, const std::string& path) {
    if (path.empty() || std::holds_alternative<overlay::Onboarding>(m.overlay)) return;
    auto c = g_base;
    c.merge(settings_snapshot(m));
    if (c == g_last) return;
    if (eemacs::core::save_config(path, c)) g_last = std::move(c);
}

Chooser setup_chooser(int selected) {
    const auto q = eemacs::core::setup_question(false);   // a terminal has no ⌘
    Chooser c{.title = std::string(q.title), .subtitle = std::string(q.subtitle), .selected = selected,
              .hint = std::string(q.hint), .keys_hint = "\u2190\u2192 choose  Enter continue"};
    for (const auto& o : q.options) c.options.push_back({std::string(o.title), std::string(o.summary), o.points});
    return c;
}

void choose_setup(Model& m, int option) {
    m.overlay = overlay::None{};
    set_profile(m, option == 1 ? Profile::emacs : Profile::beginner);
    message(m, eemacs::core::setup_message(option, keys_for(m, Command::execute_command)));
}

} // namespace demo
