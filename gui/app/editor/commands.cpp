// eemacs::app — command table, menus, key maps, popup contents.

#include "editor/backend.hpp"
#include "editor/reduce.hpp"   // tab layouts are saved with the settings

#include <eemacs/core/config.hpp>
#include <eemacs/core/frame_plan.hpp>
#include <eemacs/core/fuzzy.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/settings.hpp>
#include <eemacs/core/settings_store.hpp>
#include <eemacs/core/quit.hpp>
#include <eemacs/core/setup.hpp>
#include <eemacs/core/layout.hpp>
#include <eemacs/core/tabs.hpp>

#include <cstdlib>
#include <cstring>
#include <filesystem>

#include <algorithm>
#include <cctype>

namespace eemacs::app {

namespace {

struct Builder {
    const Model& m;
    MenuSpec s;
    /// An item named by the command table, in the profile's words and keys.
    Builder& add(Command c, menu::Check ck = menu::Check::none, bool en = true) {
        return add(c, info(c).title, ck, en);
    }
    Builder& add(Command c, std::string_view label, menu::Check ck = menu::Check::none, bool en = true) {
        s.entries.emplace_back(menu::Item{std::string(label), keys_for(m, c), en, ck, false});
        s.actions.emplace_back(c);
        return *this;
    }
    Builder& sep() { s.entries.emplace_back(menu::Separator{}); s.actions.emplace_back(); return *this; }
    Builder& header(std::string_view h) {
        s.entries.emplace_back(menu::Header{std::string(h)});
        s.actions.emplace_back();
        return *this;
    }
};

[[nodiscard]] menu::Check on(bool b) { return b ? menu::Check::on : menu::Check::off; }

[[nodiscard]] const Window* sel(const Model& m) { return find_window(m.tree, m.selected); }

} // namespace

eemacs::core::Naming naming(const Model& m) noexcept {
    // a GUI has ⌘: on a Mac keyboard beginners get ⌘ shortcuts; the editor
    // (the engine runs eemacs-zed-mode) gives them Zed's keys on a PC too
    auto n = eemacs::core::naming(m.profile, m.keymap == mayag::Keymap::mac, true);
    n.zed_keys = m.snapshot != nullptr && n.beginner();
    return n;
}

std::optional<Command> accelerator(const Model& m, const mayag::KeyEvent& k) {
    if (!k.mods.super || k.mods.ctrl || k.mods.alt) return std::nullopt;
    // Cmd only (see core::keys_for): every Emacs C-/M- key keeps working.
    char ch = 0;
    if (k.key >= mayag::Key::a && k.key <= mayag::Key::z)
        ch = static_cast<char>('a' + (std::to_underlying(k.key) - std::to_underlying(mayag::Key::a)));
    else if (k.key == mayag::Key::backslash) ch = '\\';
    else if (k.key == mayag::Key::comma) ch = ',';
    else return std::nullopt;
    return eemacs::core::accelerator(naming(m), ch, k.mods.shift);
}

std::span<const std::string_view> menu_titles(const Model& m) noexcept {
    return beginner(m) ? std::span<const std::string_view>(kBeginnerMenuTitles)
                       : std::span<const std::string_view>(kMenuTitles);
}

MenuSpec menu_spec(const Model& m, MenuId id) {
    const Window* w = sel(m);
    const bool region = w && w->vp.mark.has_value();
    const bool easy = beginner(m);
    Builder b{m};
    switch (std::to_underlying(id)) {
    case 0:
        if (easy) {
            b.add(Command::quick_open).add(Command::find_file).add(Command::switch_buffer).sep()
             .add(Command::save_buffer).add(Command::kill_buffer).sep()
             .add(Command::new_tab).add(Command::close_tab).sep()
             .add(Command::quit);
        } else {
            b.add(Command::find_file, "Visit New File\u2026").add(Command::save_buffer, "Save")
             .add(Command::kill_buffer, "Close").sep()
             .add(Command::new_tab, "New Tab").add(Command::close_tab, "Close Tab").sep()
             .add(Command::split_below, "Split Window Below").add(Command::split_right, "Split Window Right")
             .add(Command::delete_window, "Remove Window").sep()
             .add(Command::quit, "Quit");
        }
        break;
    case 1:
        b.add(Command::undo).add(Command::redo).sep()
         .add(Command::cut, menu::Check::none, region)
         .add(Command::copy, menu::Check::none, region)
         .add(Command::paste).sep()
         .add(Command::mark_whole_buffer);
        break;
    case 2:
        if (easy) b.add(Command::toggle_sidebar, on(m.sidebar)).sep();
        b.header("DISPLAY")
         .add(Command::toggle_line_numbers, "Line Numbers", on(w && w->display.numbers != LineNumbers::off))
         .add(Command::toggle_hl_line, "Highlight Current Line", on(w && w->display.hl_line))
         .add(Command::toggle_indent_guides, "Indent Guides", on(w && w->display.indent_guides))
         .add(Command::toggle_sideline, "Inline Diagnostics", on(w && w->display.sideline))
         .add(Command::toggle_scroll_bar, "Scroll Bar", on(w && w->display.scroll_bar))
         .add(Command::toggle_tab_line, "Tab Line", on(m.snapshot ? m.file_tabs : (w && w->tabs.has_value())))
         .add(Command::toggle_header_line, "Breadcrumbs", on(m.snapshot ? m.breadcrumbs : (w && w->header_line)))
         .sep().header("APPEARANCE")
         .add(Command::load_theme, "Choose Theme\u2026").add(Command::next_theme, "Next Theme");
        if (easy) b.sep().add(Command::split_right).add(Command::split_below).add(Command::delete_window);
        b.sep().add(Command::settings);
        break;
    case 3:
        b.header(easy ? "OPEN FILES" : "BUFFERS");
        if (m.snapshot) {   // Lisp's buffers: a beginner sees files; Emacs Mode sees every buffer
            for (const auto& buf : m.snapshot->all_buffers) {
                if (easy && (buf.file.empty() && !is_page(buf.name))) continue;
                const bool cur = w && w->buffer.name == buf.name;
                b.s.entries.emplace_back(menu::Item{buf.name, buf.modified ? (easy ? "unsaved" : "modified") : "", true,
                                                    cur ? menu::Check::radio_on : menu::Check::radio_off});
                b.s.actions.emplace_back(Command::switch_buffer);
            }
        } else
        for (const auto& buf : m.buffers) {
            if (hidden_for(m, buf)) continue;
            const bool cur = w && w->buffer.name == buf.info.name;
            b.s.entries.emplace_back(menu::Item{buf.info.name, buf.info.modified ? (easy ? "unsaved" : "modified") : "", true,
                                                cur ? menu::Check::radio_on : menu::Check::radio_off});
            b.s.actions.emplace_back(Command::switch_buffer);
        }
        b.sep().add(Command::switch_buffer, easy ? "Switch Open File\u2026" : "Switch to Buffer\u2026");
        if (easy) b.add(Command::quick_open);
        break;
    case 4:
        if (easy) {
            b.add(Command::execute_command).sep()
             .add(Command::go_to_definition).add(Command::find_references).add(Command::rename_symbol)
             .add(Command::code_actions).add(Command::format_buffer).sep()
             .add(Command::magit_status).add(Command::complete_at_point).add(Command::eldoc).add(Command::show_problems)
             .add(Command::next_problem).add(Command::prev_problem).sep()
             .add(Command::vc_diff).add(Command::next_change).add(Command::prev_change).sep()
             .add(Command::record_macro, on(m.macro));
        } else {
            b.add(Command::go_to_definition, "Find Definition (xref)").add(Command::find_references, "Find References (xref)")
             .add(Command::rename_symbol, "Rename (eglot)").add(Command::code_actions, "Code Actions (eglot)")
             .add(Command::format_buffer, "Format Buffer (eglot)").sep()
             .add(Command::magit_status, "Version Control").add(Command::complete_at_point, "Complete at Point")
             .add(Command::eldoc, "Documentation at Point").add(Command::show_problems, "List Errors (Flymake)")
             .add(Command::next_problem, "Next Error").add(Command::prev_problem, "Previous Error")
             .add(Command::vc_diff, "Show Changes (vc-diff)").add(Command::next_change, "Next Hunk").add(Command::prev_change, "Previous Hunk")
             .add(Command::record_macro, "Record Keyboard Macro", on(m.macro)).sep()
             .add(Command::execute_command, "Execute Command\u2026");
        }
        break;
    default:
        b.add(Command::welcome).add(Command::describe_mouse).sep()
         .add(Command::toggle_profile, easy ? menu::Check::off : menu::Check::on).add(Command::choose_setup).sep()
         .add(Command::about);
        break;
    }
    return std::move(b.s);
}

MenuSpec context_spec(const Model& m) {
    const Window* w = sel(m);
    const bool region = w && w->vp.mark.has_value();
    Builder b{m};
    b.add(Command::undo).sep()
     .add(Command::cut, menu::Check::none, region)
     .add(Command::copy, menu::Check::none, region)
     .add(Command::paste).add(Command::mark_whole_buffer).sep()
     .add(Command::complete_at_point, "Complete Here").add(Command::eldoc, "Show Documentation").sep()
     .add(Command::split_right, "Split Right").add(Command::split_below, "Split Below");
    return std::move(b.s);
}

const std::vector<MagitGroup>& magit_groups() {
    static const std::vector<MagitGroup> g{
        {"Arguments", {{"-a", "Stage all modified", "--all", 0}, {"-e", "Allow empty", "--allow-empty", 1},
                       {"-v", "Show diff", "--verbose", 2}}},
        {"Create", {{"c", "Commit", "", {}}, {"e", "Extend", "", {}}, {"w", "Reword", "", {}}}},
        {"Edit HEAD", {{"a", "Amend", "", {}}, {"f", "Fixup", "", {}}, {"s", "Squash", "", {}}}},
        {"Transfer", {{"F", "Pull", "", {}}, {"P", "Push", "", {}}, {"f", "Fetch", "", {}}}},
    };
    return g;
}

const std::vector<CompletionItem>& corfu_items() {
    static const std::vector<CompletionItem> items{
        {"first", CompletionKind::variable, "const int", {0, 1}, "The first visible line, from the scroll offset."},
        {"floor", CompletionKind::function, "(float) -> float", {0}, "std::floor — round toward negative infinity."},
        {"font", CompletionKind::function, "(float) -> Font", {0}, "mayag::dsl::font — set the text size of an element."},
        {"FaceSpan", CompletionKind::type, "struct", {0}, "A face over bytes [beg, beg+len) of one line."},
        {"fill_column", CompletionKind::field, "std::optional<int>", {0}, "Display::fill_column — draw a rule at this column."},
        {"for", CompletionKind::keyword, "keyword", {0}, std::nullopt},
        {"format", CompletionKind::module, "<format>", {0}, std::nullopt},
        {"fori", CompletionKind::snippet, "for (int i = 0; i < n; ++i)", {0}, "Snippet: an indexed for loop."},
        {"frame", CompletionKind::function, "(const Model&) -> Frame", {0}, "Project the model into the widget tree."},
        {"fragment", CompletionKind::text, "dabbrev", {0}, std::nullopt},
    };
    return items;
}

bool hidden_for(const Model& m, const Buffer& b) noexcept {
    // Internal *buffers* and Lisp files are Emacs plumbing: a beginner never
    // needs to see them (Help › Emacs Mode brings them back).
    return beginner(m) && (b.info.name.starts_with('*') || b.text->lang() == Lang::elisp);
}

std::vector<Command> welcome_commands(const Model& m) {
    std::vector<Command> out{Command::execute_command, Command::find_file, Command::quick_open,
                             Command::split_right, Command::settings, Command::magit_status};
    out.push_back(Command::toggle_profile);   // the footer link
    (void)m;
    return out;
}

std::vector<const Buffer*> welcome_recent(const Model& m) {
    std::vector<const Buffer*> out;
    for (const auto& b : m.buffers)
        if (!hidden_for(m, b) && !is_page(b.info.name)) out.push_back(&b);
    return out;
}

Page welcome_page(const Model& m) {
    using I = mayag::dsl::Icon;
    const bool easy = beginner(m);
    Page p{.title = "Welcome to eemacs",
           .tagline = easy ? "A fast, beautiful editor with the power of Emacs underneath. "
                             "Everything is a click or a search away \u2014 no Lisp required."
                           : "Emacs, drawn on the GPU. Every key, every command, every buffer \u2014 "
                             "with a modern face."};
    const auto cmds = welcome_commands(m);
    const I icons[] = {I::command, I::folder_open, I::files, I::split_h, I::settings, I::git_branch};
    for (std::size_t i = 0; i + 1 < cmds.size(); ++i) {
        const CommandInfo& ci = info(cmds[i]);
        std::string title(easy ? ci.title : ci.name);
        if (easy && title.ends_with("\u2026")) title.resize(title.size() - 3);
        p.actions.push_back({icons[i], std::move(title), std::string(easy ? ci.summary : ci.doc),
                             keys_for(m, cmds[i])});
    }
    if (m.snapshot) {   // recentf: what was opened last time, and this time
        for (const auto& f : m.snapshot->recent) {
            const std::filesystem::path fp(f);
            std::string where = fp.parent_path().string();
            if (g_project) {
                std::error_code ec;
                const auto rel = std::filesystem::relative(fp.parent_path(), g_project->root(), ec);
                if (!ec && !rel.native().starts_with("..")) where = rel == "." ? g_project->name() : rel.string();
            }
            if (const char* home = std::getenv("HOME"); home && where.starts_with(home)) where = "~" + where.substr(std::strlen(home));
            p.recent.push_back({fp.filename().string(), where});
        }
    } else {
        for (const Buffer* b : welcome_recent(m)) {
            std::string where;
            for (const auto& d : b->info.dirs) where += (where.empty() ? "" : "/") + d;
            p.recent.push_back({b->info.name, where.empty() ? "open" : where});
        }
    }
    p.footer = easy ? "Coming from Emacs?" : "Prefer plain names and \u2318 shortcuts?";
    p.footer_link = easy ? "Turn on Emacs Mode" : "Turn off Emacs Mode";
    p.footer_action = static_cast<int>(cmds.size()) - 1;
    return p;
}

bool is_page(std::string_view buffer) noexcept { return eemacs::core::is_page(buffer); }

std::vector<std::string> unsaved_files(const Model& m) {
    std::vector<std::string> out;
    if (!m.undo.unsaved()) return out;
    for (const auto& step : m.undo.done())
        if (std::ranges::find(out, step.after.info.name) == out.end()) out.push_back(step.after.info.name);
    if (out.empty()) out.push_back("your files");   // undone past the save: the file differs from what was saved
    return out;
}

Chooser quit_chooser(const Model& m, int selected) {
    using I = mayag::dsl::Icon;
    const auto files = unsaved_files(m);
    const auto q = eemacs::core::quit_question(files, beginner(m));
    Chooser c{.title = std::string(q.title), .subtitle = std::string(q.subtitle), .selected = selected,
              .hint = std::string(q.hint)};
    const I icons[] = {I::pencil, I::power};
    for (std::size_t i = 0; i < q.options.size() && i < 2; ++i)
        c.options.push_back({icons[i], std::string(q.options[i].title), std::string(q.options[i].summary),
                             q.options[i].points});
    return c;
}

Chooser setup_chooser(const Model& m, int selected) {
    using I = mayag::dsl::Icon;
    const auto q = eemacs::core::setup_question(m.keymap == mayag::Keymap::mac);
    Chooser c{.title = std::string(q.title), .subtitle = std::string(q.subtitle), .selected = selected,
              .hint = std::string(q.hint)};
    const I icons[] = {I::sparkles, I::terminal};
    for (std::size_t i = 0; i < q.options.size() && i < 2; ++i)
        c.options.push_back({icons[i], std::string(q.options[i].title), std::string(q.options[i].summary),
                             q.options[i].points});
    return c;
}

void choose_setup(Model& m, int option) {
    m.overlay = overlay::None{};
    set_profile(m, option == 1 ? Profile::emacs : Profile::beginner);
    message(m, eemacs::core::setup_message(option, keys_for(m, Command::execute_command)), echo::Severity::success);
}

std::vector<Command> page_commands(const Model& m, std::string_view page) {
    if (page == "Settings") return {Command::open_config};
    return welcome_commands(m);
}

namespace {

// ── settings: what they are lives in eemacs::core; here, how each one reads
// and writes this model. Writes go to every code pane (pages keep their look).

using eemacs::core::Setting;

/// The pane settings are read from: the selected one if it shows code, else the first that does.
[[nodiscard]] const Window* code_window(const Model& m) {
    if (const Window* w = find_window(m.tree, m.selected); w && !is_page(w->buffer.name)) return w;
    const Window* out = nullptr;
    for_each_window(m.tree, [&](const Window& w) { if (!out && !is_page(w.buffer.name)) out = &w; });
    return out;
}

template <class F> void each_code_window(Model& m, F&& f) {
    for_each_window(m.tree, [&](Window& w) { if (!is_page(w.buffer.name)) f(w); });
}

[[nodiscard]] Display shown(const Model& m) {
    const Window* w = code_window(m);
    return w ? w->display : Display{};
}

/// The settings this frontend offers, in page order (PageSetting::index).
[[nodiscard]] std::vector<Setting> offered() {
    return eemacs::core::offered_settings(eemacs::core::Frontend::gui);
}

[[nodiscard]] int get(const Model& m, Setting s) {
    const Display d = shown(m);
    const Window* w = code_window(m);
    switch (s) {
    case Setting::theme:         return static_cast<int>(m.theme);
    case Setting::line_numbers:  return d.numbers == LineNumbers::relative ? 0 : d.numbers == LineNumbers::absolute ? 1 : 2;
    case Setting::hl_line:       return d.hl_line;
    case Setting::indent_guides: return d.indent_guides;
    case Setting::fill_column:   return d.fill_column.has_value();
    case Setting::trailing_ws:   return d.trailing_whitespace;
    case Setting::sideline:      return d.sideline;
    case Setting::scroll_bar:    return d.scroll_bar;
    case Setting::file_tabs:     return m.snapshot ? m.file_tabs : (w && w->tabs.has_value());
    case Setting::breadcrumbs:   return m.snapshot ? m.breadcrumbs : (w && w->header_line);
    case Setting::project_panel: return m.sidebar;
    case Setting::emacs_mode:    return !beginner(m);
    case Setting::menu_bar:       return m.prefs.menu_bar;
    case Setting::workspace_tabs: return m.prefs.workspace_tabs;
    case Setting::status_bar:     return m.prefs.status_bar;
    case Setting::hover_cards:    return m.prefs.hover_cards;
    case Setting::which_key:      return m.prefs.which_key;
    case Setting::fill_width:     return m.prefs.fill_width;
    case Setting::panel_width:    return m.prefs.panel_width;
    case Setting::ui_font_size:   return m.prefs.ui_font_size;
    case Setting::code_font_size: return m.prefs.code_font_size;
    case Setting::line_spacing:   return m.prefs.line_spacing;
    case Setting::corners:        return m.prefs.corners;
    case Setting::shadows:        return m.prefs.shadows;
    case Setting::animations:     return m.prefs.animations;
    case Setting::cursor_style:   return m.prefs.cursor_style;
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
    case Setting::hl_line:       each_code_window(m, [&](Window& w) { w.display.hl_line = v; }); break;
    case Setting::indent_guides: each_code_window(m, [&](Window& w) { w.display.indent_guides = v; }); break;
    case Setting::fill_column:
        each_code_window(m, [&](Window& w) { w.display.fill_column = v ? std::optional<int>(fill_column_of(m)) : std::nullopt; });
        break;
    case Setting::trailing_ws:   each_code_window(m, [&](Window& w) { w.display.trailing_whitespace = v; }); break;
    case Setting::sideline:      each_code_window(m, [&](Window& w) { w.display.sideline = v; }); break;
    case Setting::scroll_bar:    each_code_window(m, [&](Window& w) { w.display.scroll_bar = v; }); break;
    case Setting::file_tabs: {
        m.file_tabs = v;
        if (m.snapshot) { apply_snapshot(m, m.snapshot); break; }   // redraw the engine's windows with it
        std::vector<TabLine::Tab> tabs;
        for (const auto& b : m.buffers)
            if (!hidden_for(m, b)) tabs.push_back({b.info.name, b.info.modified});
        for_each_window(m.tree, [&](Window& w) { if (v) { if (!w.tabs) w.tabs = tabs; } else w.tabs.reset(); });
        break;
    }
    case Setting::breadcrumbs:
        m.breadcrumbs = v;
        if (m.snapshot) { apply_snapshot(m, m.snapshot); break; }
        each_code_window(m, [&](Window& w) { w.header_line = v; });
        break;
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
    case Setting::ui_font_size:   m.prefs.ui_font_size = v; break;
    case Setting::code_font_size: m.prefs.code_font_size = v; break;
    case Setting::line_spacing:   m.prefs.line_spacing = v; break;
    case Setting::corners:        m.prefs.corners = v; break;
    case Setting::shadows:        m.prefs.shadows = v; break;
    case Setting::animations:     m.prefs.animations = v; break;
    case Setting::cursor_style:   m.prefs.cursor_style = v; break;
    }
}

[[nodiscard]] std::string theme_name(std::size_t i) {
    const auto all = themes::all();
    return i < all.size() ? std::string(all[i]->name) : std::string();
}

} // namespace

Page settings_page(const Model& m) {
    const bool easy = beginner(m);
    Page p{.title = "Settings",
           .tagline = easy ? "Changes apply right away and to every file."
                           : "Every switch here is an ordinary Emacs variable \u2014 the Lisp is shown under each one."};
    p.badge = mayag::dsl::Icon::settings;
    const auto tabs = eemacs::core::setting_tabs();
    const int ntabs = settings_tab_count(m);
    const std::size_t tab = static_cast<std::size_t>(std::clamp(m.settings_tab, 0, ntabs - 1));
    for (const auto t : tabs) p.tabs.emplace_back(t);
    if (ntabs > static_cast<int>(tabs.size())) p.tabs.emplace_back("Packages");
    p.tab = static_cast<int>(tab);
    if (tab >= tabs.size()) {   // Packages: Customize's options for one group, as Lisp declares them
        p.tab_summary = easy ? "Options of the parts of the editor in use, from their own definitions."
                             : "Customize groups (defcustom), set with customize-set-variable and saved to custom.el.";
        const auto* cp = m.snapshot ? m.snapshot->custom.get() : nullptr;
        if (!cp) return p;
        Page::Group chooser{"Show options for", {}};
        Page::Setting pick{.title = "Package", .summary = easy ? "What to set up" : "A Customize group",
                           .index = kCustomFirst - 1};
        for (std::size_t i = 0; i < cp->groups.size() && i < 8; ++i) {
            pick.options.push_back(cp->groups[i].second);
            if (cp->groups[i].first == cp->group) pick.value = static_cast<int>(i);
        }
        chooser.items.push_back(std::move(pick));
        p.settings.push_back(std::move(chooser));
        std::string heading = cp->group;
        for (const auto& [g, t] : cp->groups) if (g == cp->group) heading = t;
        Page::Group items{heading, {}};
        for (std::size_t i = 0; i < cp->items.size() && i < 54; ++i) {
            const auto& it = cp->items[i];
            using K = eemacs::core::Snapshot::CustomPage::Item::Kind;
            Page::Setting s{.title = it.title + (it.changed ? "  \u2022" : ""), .summary = it.doc,
                            .index = kCustomFirst + static_cast<int>(i)};
            if (it.kind == K::toggle) s.value = it.value;
            else if (it.kind == K::choice) { s.options = it.options; s.value = it.value; }
            else {
                s.summary += (s.summary.empty() ? "" : "  ") + std::string("Now: ") + it.text;
                s.options = {easy ? "Edit\u2026" : "Customize\u2026"};
                s.value = -1;
            }
            if (!easy) s.lisp = "(setopt " + it.symbol + " " + it.lisp + ")";
            items.items.push_back(std::move(s));
        }
        p.settings.push_back(std::move(items));
        p.footer = easy ? "Changes are saved automatically." : "Saved to custom.el, as Customize would.";
        return p;
    }
    p.tab_summary = std::string(eemacs::core::setting_tab_summary(tab));
    const auto ids = offered();
    for (std::size_t flat = 0; flat < ids.size(); ++flat) {
        const Setting id = ids[flat];
        const auto& d = eemacs::core::info(id);
        if (d.tab != tabs[tab]) continue;   // another tab's
        if (p.settings.empty() || p.settings.back().heading != d.group) p.settings.push_back({std::string(d.group), {}});
        const int v = get(m, id);
        Page::Setting s{.title = std::string(d.title), .summary = std::string(d.summary), .value = v, .themes = d.themes,
                        .index = static_cast<int>(flat)};
        // the guide column only matters while the guide is on
        if (id == Setting::fill_width && !get(m, Setting::fill_column)) s.disabled = true;
        if (id == Setting::panel_width && !m.sidebar) s.disabled = true;
        if (d.themes) for (const auto* t : themes::all()) s.options.emplace_back(t->name);
        else for (auto o : d.options) s.options.emplace_back(o);
        if (!easy) s.lisp = eemacs::core::lisp_for(id, v, theme_name(static_cast<std::size_t>(v)));
        // init.el sets it: show where, and lock the control (init.el loads last and wins)
        if (const auto it = m.locks.find(id); it != m.locks.end()) {
            s.locked = eemacs::core::lock_note(it->second);
            s.edit_action = 0;   // page_commands("Settings")[0] opens init.el
        }
        p.settings.back().items.push_back(std::move(s));
    }
    if (!easy) {
        p.footer = "Saved to custom.el. Rather write it yourself?";
        p.footer_link = "Open init.el";
        p.footer_action = 0;
    } else {
        p.footer = g_config_path.empty() ? "Settings apply to this session." : "Settings are saved automatically.";
    }
    return p;
}

void set_setting(Model& m, Setting s, int value) { set(m, s, value); }

void apply_setting(Model& m, int index, int option) {
    if (index >= kCustomFirst - 1) {   // the Packages tab: Lisp's Customize options
        const auto* cp = m.snapshot ? m.snapshot->custom.get() : nullptr;
        if (!cp || !g_engine) return;
        if (index == kCustomFirst - 1) {   // the group chooser
            if (option >= 0 && option < static_cast<int>(cp->groups.size()))
                g_engine->post("(eemacs-custom-page '" + cp->groups[static_cast<std::size_t>(option)].first + ")");
            return;
        }
        const auto i = static_cast<std::size_t>(index - kCustomFirst);
        if (i >= cp->items.size()) return;
        g_engine->post("(eemacs-custom-set '" + cp->items[i].symbol + " " + std::to_string(option) + ")");
        if (cp->items[i].kind != eemacs::core::Snapshot::CustomPage::Item::Kind::other) {
            m.custom_pending.insert(cp->items[i].symbol);   // saved once Lisp's new value arrives
            m.custom_pending_tick = cp->tick;              // ... on a page newer than this one
        }
        return;
    }
    const auto ids = offered();
    if (index < 0 || index >= static_cast<int>(ids.size())) return;
    const Setting id = ids[static_cast<std::size_t>(index)];
    if (const auto it = m.locks.find(id); it != m.locks.end()) {
        message(m, eemacs::core::lock_note(it->second) + " \u2014 change it there", echo::Severity::hint);
        return;
    }
    const auto& d = eemacs::core::info(id);
    const int v = d.options.empty() && !d.themes ? !get(m, id) : option;
    set(m, id, v);
    if (const auto msg = eemacs::core::setting_message(id, v, beginner(m)); !msg.empty())
        message(m, msg, echo::Severity::success);
}

// ── custom.el / init.el (the logic is eemacs::core's; here, this model's access) ──

int settings_tab_count(const Model& m) {
    return static_cast<int>(eemacs::core::setting_tabs().size()) + (m.snapshot && g_engine ? 1 : 0);
}

void show_settings_tab(Model& m, int tab) {
    const int n = settings_tab_count(m);
    m.settings_tab = ((tab % n) + n) % n;
    if (m.settings_tab >= static_cast<int>(eemacs::core::setting_tabs().size()) && g_engine)
        g_engine->post("(eemacs-custom-page)");   // the options as they are now
    for_each_window(m.tree, [&](Window& w) {   // the new tab starts at its top
        if (w.buffer.name == "Settings" && w.vp.scroll) w.vp.scroll->offset = {0, 0};
    });
}

int setting_index(eemacs::core::Setting s) {
    const auto ids = eemacs::core::offered_settings(eemacs::core::Frontend::gui);
    const auto it = std::ranges::find(ids, s);
    return it == ids.end() ? -1 : static_cast<int>(it - ids.begin());
}

void change_setting(Model& m, eemacs::core::Setting s, int value) {
    if (m.locks.contains(s)) return;
    set(m, s, value);
}

int fill_column_of(const Model& m) {
    constexpr int cols[] = {72, 80, 100, 120};
    return cols[std::clamp(m.prefs.fill_width, 0, 3)];
}

float sidebar_width_of(const Model& m) {
    constexpr float w[] = {184, 224, 288};
    return w[std::clamp(m.prefs.panel_width, 0, 2)];
}

Look::Prefs look_prefs(const Model& m) {
    constexpr float ui[] = {12, 13, 14, 16};
    constexpr float code[] = {12, 13, 14, 16, 18};
    constexpr float spacing[] = {1.3f, 1.55f, 1.85f};
    const auto& p = m.prefs;
    return {.ui = ui[std::clamp(p.ui_font_size, 0, 3)],
            .code = code[std::clamp(p.code_font_size, 0, 4)],
            .spacing = spacing[std::clamp(p.line_spacing, 0, 2)],
            .corners = p.corners,
            .caret = static_cast<Look::Caret>(std::clamp(p.cursor_style, 0, 2)),
            .shadows = p.shadows,
            .sidebar_w = sidebar_width_of(m)};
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

namespace {
eemacs::core::Config g_config_base;   // custom.el as loaded (the terminal's entries survive a save)
eemacs::core::Config g_config_last;   // what we last wrote

[[nodiscard]] eemacs::core::SettingsAccess access(Model& m) {
    static const std::vector<Setting> ids = offered();
    eemacs::core::SettingsAccess a{.frontend = eemacs::core::Frontend::gui, .offered = ids};
    a.get = [&m](Setting s) { return get(m, s); };
    a.set = [&m](Setting s, int v) { set(m, s, v); };
    for (const auto* t : themes::all()) a.theme_names.emplace_back(t->name);
    return a;
}
} // namespace

eemacs::core::Config settings_snapshot(const Model& m) {
    return eemacs::core::snapshot_settings(access(const_cast<Model&>(m)), m.locks);
}

bool restore_settings(Model& m, const eemacs::core::Config& c) {
    const EchoState keep = m.echo;   // restoring is not news
    const bool r = eemacs::core::restore_settings(access(m), c);
    m.echo = keep;
    return r;
}

void restore_tabs(Model& m, const eemacs::core::Config& c) {
    if (auto t = eemacs::core::restore_tabs(c, eemacs::core::Frontend::gui)) {
        m.tabs = std::move(*t);
        m.tab_layouts.clear();             // the windows on screen are the current tab's
        m.shown_tab = m.tabs.current_id();
        restore_tab_layouts(m, eemacs::core::restore_layouts(c, eemacs::core::Frontend::gui));
    }
}

bool load_settings(Model& m) {
    if (g_config_path.empty()) return false;
    m.loading_settings = true;
    struct Done { Model& m; ~Done() { m.loading_settings = false; } } done{m};
    const std::filesystem::path dir = g_config_path;
    g_config_base = eemacs::core::load_custom(dir);
    const bool restored = restore_settings(m, g_config_base);
    restore_tabs(m, g_config_base);   // after the profile: switching it reshapes the layout
    if (g_engine) m.tabs = {}, m.tab_layouts.clear();   // the editor: Lisp's windows, not a saved bench layout
    // init.el loads after custom.el: what it sets wins, and is locked
    const EchoState keep = m.echo;
    const auto init = g_init_result ? std::move(*g_init_result) : eemacs::core::read_init(dir);
    g_init_result.reset();
    m.locks = eemacs::core::apply_init(access(m), init.sets);
    m.echo = keep;
    // like Emacs: the first error ends init.el, and the echo area says where
    if (init.error) message(m, eemacs::core::init_error_message(*init.error, beginner(m)), echo::Severity::error);
    else if (!init.messages.empty()) message(m, init.messages.back());
    g_config_last = g_config_base;
    return restored;
}

void persist_settings(const Model& m) {
    // nothing to write: no folder (tests, snapshots), or the first-run question is still up
    if (g_config_path.empty() || std::holds_alternative<overlay::Onboarding>(m.overlay)) return;
    auto c = eemacs::core::merged_for_save(g_config_base, access(const_cast<Model&>(m)), m.locks);
    if (!m.snapshot) {   // the bench's own panes; the editor's windows and tabs are Lisp's
        eemacs::core::save_tabs(c, m.tabs, eemacs::core::Frontend::gui);   // the open tabs, for next time
        eemacs::core::save_layouts(c, tab_layouts_for_save(m), eemacs::core::Frontend::gui);   // and each one's panes
    }
    if (c == g_config_last) return;
    if (eemacs::core::save_custom(g_config_path, c)) g_config_last = std::move(c);
}

void save_custom_option(Model& m, const std::string& symbol, const std::string& lisp) {
    g_config_base.set(symbol, lisp);   // custom.el keeps it beside eemacs's own settings
    persist_settings(m);
}


std::string welcome_text(const Model& m) {
    const auto k = [&](Command c) { return keys_for(m, c); };
    const auto row = [](std::string keys, std::string_view what) {
        const int pad = std::max(2, 14 - col_count(keys));
        return "    " + keys + std::string(static_cast<std::size_t>(pad), ' ') + std::string(what) + "\n";
    };
    std::string s = "# Welcome to eemacs\n\n"
                    "A fast, modern editor with the power of Emacs underneath.\n"
                    "Everything is in the menus and the command palette \u2014 no Lisp required.\n\n"
                    "## Get started\n\n";
    s += row(k(Command::execute_command), "Search every command");
    s += row(k(Command::find_file), "Open a file");
    s += row(k(Command::quick_open), "Find a file in the project");
    s += row(k(Command::save_buffer), "Save");
    s += row(k(Command::undo), "Undo");
    s += "\n## Panes\n\n";
    s += row(k(Command::split_right), "Split right");
    s += row("Drag", "a divider to resize it; double-click to even out");
    s += "\n## Tips\n\n"
         "- Right-click anywhere for actions on the spot.\n"
         "- Hover over anything to see what it does and its shortcut.\n"
         "- Esc always cancels.\n\n"
         "## Coming from Emacs?\n\n"
         "Turn on Help \u203A Emacs Mode for Lisp command names, C-x key notation\n"
         "and your *scratch* buffer. Every Emacs key works in both modes.\n";
    return s;
}

std::vector<eemacs::core::SampleProblem> problems_now(const Model& m) {
    const Buffer* b = buffer_named(m, "text_area.cpp");
    if (!b) {
        const auto all = eemacs::core::sample_problems(eemacs::core::Frontend::gui);
        return {all.begin(), all.end()};
    }
    return live_problems_of(*b);
}

std::vector<Candidate> candidates(const Model& m) {
    std::vector<Candidate> out;
    if (!m.minibuffer) return out;
    const auto& mb = *m.minibuffer;
    const bool easy = beginner(m);
    switch (mb.reading) {
    case Reading::command:
        for (auto& r : eemacs::core::search_commands(naming(m), mb.input))
            out.push_back({std::move(r.text), std::move(r.annotation), std::move(r.keys), std::move(r.group),
                           std::move(r.matches)});
        break;
    case Reading::buffer:
        for (const auto& b : m.buffers)
            if (auto hits = orderless(b.info.name, mb.input); hits && !hidden_for(m, b))
                out.push_back({b.info.name,
                               (easy ? friendly_mode(b.info.major_mode) : b.info.major_mode) + " \u00B7 " +
                                   std::to_string(b.text->line_count()) + " lines",
                               std::nullopt, std::string(easy ? "OPEN FILES" : "BUFFERS"), std::move(*hits)});
        for (std::string_view f : {"gui/CMakeLists.txt", "gui/include/eemacs/gui/gui.hpp", "gui/src/frame/frame.cpp",
                                   "tui/src/frame/frame.cpp"})
            if (auto hits = orderless(f, mb.input))
                out.push_back({std::string(f), "~/Projects/eemacs", std::nullopt, std::string("RECENT FILES"),
                               std::move(*hits)});
        break;
    case Reading::file: {
        // Quick Open: the whole project, fuzzy-matched on the path (so "gsta"
        // finds gui/src/.../text_area.cpp), best first; the name leads, the
        // folder follows quietly. Open files sort ahead on ties (core ranks them).
        const auto open = [](std::string_view name, const void* ctx) {
            return buffer_named(*static_cast<const Model*>(ctx), name) != nullptr;
        };
        for (auto& h : eemacs::core::search_files(project_tree(), mb.input, open, &m))
            out.push_back(Candidate{h.file.name, h.file.dir.empty() ? std::string(easy ? "project root" : "./") : h.file.dir,
                                    std::nullopt, std::nullopt, std::move(h.matches)});
        break;
    }
    case Reading::theme:
        for (const auto* t : themes::all())
            if (auto hits = orderless(t->name, mb.input))
                out.push_back({std::string(t->name), t->chrome.mode == mayag::Mode::dark ? "dark" : "light",
                               std::nullopt, std::nullopt, std::move(*hits)});
        break;
    case Reading::problem: {
        // the Problems list: core's search, worst first, grouped for beginners
        const auto live = problems_now(m);
        for (auto& h : eemacs::core::search_problems(live, mb.input)) {
            const auto& p = *h.problem;
            std::string where = eemacs::core::problem_location("text_area.cpp", p.line);
            if (!easy) where += "  " + std::string(eemacs::core::problem_label(p.severity, false));
            out.push_back(Candidate{std::string(p.message), std::move(where), std::nullopt,
                                    easy ? std::optional<std::string>(eemacs::core::problem_group(p.severity)) : std::nullopt,
                                    std::move(h.matches)});
        }
        break;
    }
    }
    return out;
}

} // namespace eemacs::app
