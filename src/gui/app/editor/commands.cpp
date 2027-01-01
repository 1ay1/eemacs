// eemacs::app — command table, menus, key maps, popup contents.

#include "editor/warm.hpp"
#include "editor/fonts.hpp"
#include "editor/backend.hpp"
#include "editor/reduce.hpp"   // tab layouts are saved with the settings

#include <eemacs/gui/core/command_icon.hpp>
#include <eemacs/core/remote.hpp>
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
#include <eemacs/core/welcome.hpp>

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

/// The pane settings are read from: the selected one if it shows code, else the first that does
/// (a page or a terminal has no line numbers to speak for the files').
[[nodiscard]] bool shows_code(const Window& w) { return !is_page(w.buffer.name) && !is_terminal(w.buffer.name); }
[[nodiscard]] const Window* code_window(const Model& m) {
    if (const Window* w = find_window(m.tree, m.selected); w && shows_code(*w)) return w;
    const Window* out = nullptr;
    for_each_window(m.tree, [&](const Window& w) { if (!out && shows_code(w)) out = &w; });
    return out;
}

[[nodiscard]] Display shown(const Model& m) {
    if (m.snapshot) return m.code_display;   // the engine's windows are all drawn from it
    const Window* w = code_window(m);
    return w ? w->display : m.code_display;
}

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
            b.add(Command::new_file).add(Command::quick_open).add(Command::find_file).add(Command::switch_buffer)
             .add(Command::reopen_closed).sep()
             .add(Command::open_folder).add(Command::open_project).add(Command::connect_server).add(Command::new_window).sep()
             .add(Command::save_buffer).add(Command::save_as).add(Command::save_all).sep()
             .add(Command::kill_buffer).add(Command::close_others).add(Command::close_all).sep()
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
         .add(Command::mark_whole_buffer).sep()
         .add(Command::find_text).add(Command::replace_text).add(Command::search_project).add(Command::replace_project).sep()
         .add(Command::toggle_comment).add(Command::duplicate_line);
        if (easy) b.add(Command::delete_line).add(Command::join_lines).sep()
                   .add(Command::expand_selection).add(Command::shrink_selection);
        break;
    case 2:
        if (easy) {
            bool term = false;
            for_each_window(m.tree, [&](const Window& w) { term |= w.panel && is_terminal(w.buffer.name); });
            b.add(Command::toggle_sidebar, on(m.sidebar && m.panel == "files")).add(Command::outline_panel, on(m.sidebar && m.panel == "outline"))
             .add(Command::toggle_terminal, on(term)).add(Command::new_terminal).sep();
        }
        b.header("DISPLAY")
         .add(Command::toggle_line_numbers, "Line Numbers", on(shown(m).numbers != LineNumbers::off))
         .add(Command::toggle_hl_line, "Highlight Current Line", on(shown(m).hl_line))
         .add(Command::toggle_indent_guides, "Indent Guides", on(shown(m).indent_guides))
         .add(Command::toggle_sideline, easy ? "Inline Problems" : "Inline Diagnostics", on(shown(m).sideline))
         .add(Command::toggle_scroll_bar, "Scroll Bar", on(shown(m).scroll_bar))
         .add(Command::toggle_tab_line, easy ? "File Tabs" : "Tab Line", on(m.snapshot ? m.file_tabs : (w && w->tabs.has_value())))
         .add(Command::toggle_header_line, "Breadcrumbs", on(m.snapshot ? m.breadcrumbs : (w && w->header_line)));
        if (easy) b.add(Command::toggle_wrap).add(Command::preview).sep().add(Command::zoom_in).add(Command::zoom_out).add(Command::zoom_reset);
        b.sep().header("APPEARANCE")
         .add(Command::load_theme, "Choose Theme\u2026").add(Command::next_theme, "Next Theme");
        if (easy) b.sep().header("PANES").add(Command::split_right).add(Command::split_below).add(Command::split_left)
                   .add(Command::split_up).add(Command::zoom_pane).add(Command::delete_window);
        b.sep().add(Command::extensions).add(Command::settings);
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
        if (easy) b.add(Command::quick_open).sep()
                   .add(Command::go_to_line).add(Command::go_to_symbol).add(Command::project_symbols).add(Command::go_to_definition);
        break;
    case 4:
        if (easy) {
            b.add(Command::execute_command).sep()
             .add(Command::go_to_definition).add(Command::find_references).add(Command::rename_symbol)
             .add(Command::code_actions).add(Command::format_buffer).add(Command::choose_language).sep()
             .add(Command::run_test).add(Command::run_task).add(Command::run_again).sep()
             .add(Command::magit_status).add(Command::complete_at_point).add(Command::eldoc).add(Command::show_problems)
             .add(Command::next_problem).add(Command::prev_problem).sep()
             .add(Command::vc_diff).add(Command::next_change).add(Command::prev_change)
             .add(Command::git_set_aside).add(Command::git_bring_back).add(Command::git_undo_commit).sep()
             .add(Command::compare_files).add(Command::web_browser).add(Command::mail).add(Command::record_macro, on(m.macro));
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
        b.add(Command::welcome).add(Command::keyboard_shortcuts).add(Command::describe_mouse).sep()
         .add(Command::toggle_profile, easy ? menu::Check::off : menu::Check::on).add(Command::choose_setup).sep()
         .add(Command::about);
        break;
    }
    return std::move(b.s);
}

std::vector<menu::Entry> lisp_menu_entries(const Model& m) {
    std::vector<menu::Entry> entries;
    if (!m.snapshot || !m.snapshot->lisp_menu) return entries;
    for (const auto& it : *m.snapshot->lisp_menu) {
        using MI = eemacs::core::Snapshot::MenuItemView;
        if (it.kind == MI::Kind::separator) { entries.push_back(menu::Separator{}); continue; }
        const auto check = it.check == MI::Check::on ? menu::Check::on : it.check == MI::Check::off ? menu::Check::off
                         : it.check == MI::Check::radio_on ? menu::Check::radio_on
                         : it.check == MI::Check::radio_off ? menu::Check::radio_off : menu::Check::none;
        entries.push_back(menu::Item{.label = it.label, .keys = beginner(m) ? eemacs::core::pretty_keys(it.keys, key_style(m)) : it.keys, .enabled = it.enabled, .check = check,
                                     .submenu = it.kind == MI::Kind::submenu});
    }
    return entries;
}

MenuSpec context_spec(const Model& m) {
    const Window* w = sel(m);
    const bool region = w && w->vp.mark.has_value();
    Builder b{m};
    if (beginner(m)) {
        // a page (Settings, Welcome, Extensions, Find in Project) has no text to act on
        const bool page = w && is_page(w->buffer.name);
        if (!page) {   // Zed's: where it leads, what changes it, the clipboard, the file
            b.add(Command::go_to_definition).add(Command::find_references).sep()
             .add(Command::rename_symbol).add(Command::format_buffer).add(Command::code_actions).sep()
             .add(Command::cut, menu::Check::none, region)
             .add(Command::copy, menu::Check::none, region)
             .add(Command::paste).add(Command::mark_whole_buffer).sep()
             .add(Command::search_project).add(Command::find_in_folder).add(Command::send_to_terminal).sep()
             .add(Command::copy_path).add(Command::reveal_file).add(Command::terminal_here).sep();
        }
        if (w && w->preview_offer != eemacs::core::BufferView::Offer::none) b.add(Command::preview).sep();
        b.add(Command::split_right, "Split Right").add(Command::split_below, "Split Down");
        return std::move(b.s);
    }
    b.add(Command::undo).sep()
     .add(Command::cut, menu::Check::none, region)
     .add(Command::copy, menu::Check::none, region)
     .add(Command::paste).add(Command::mark_whole_buffer).sep()
     .add(Command::complete_at_point, "Complete Here").add(Command::eldoc, "Show Documentation").sep()
     .add(Command::split_right, "Split Right").add(Command::split_below, "Split Down");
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
    std::vector<Command> out;   // core::welcome's rows, then the footer link
    for (const auto& r : eemacs::core::welcome(naming(m), false).rows) out.push_back(r.command);
    out.push_back(Command::toggle_profile);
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
    const auto wc = eemacs::core::welcome(naming(m), false);
    Page p{.title = "Welcome to eemacs", .tagline = wc.tagline};
    const auto cmds = welcome_commands(m);
    const auto icon = [](Command c) {
        return c == Command::execute_command ? I::command : c == Command::find_file ? I::file : c == Command::quick_open ? I::search : eemacs::gui::command_icon(c);
    };
    for (std::size_t i = 0; i < wc.rows.size(); ++i)
        p.actions.push_back({icon(wc.rows[i].command), wc.rows[i].title, wc.rows[i].summary, wc.rows[i].keys});
    if (m.snapshot) {   // recentf: what was opened last time, and this time
        for (const auto& f : m.snapshot->recent) {
            const std::filesystem::path fp(f);
            std::string where = fp.parent_path().string();
            if (const auto far = eemacs::core::remote::place(where)) {
                where = far->path;
                if (const auto i = eemacs::core::remote::info(far->host); i && !i->home.empty() && (where + "/").starts_with(i->home + "/")) where = "~" + where.substr(i->home.size());
                where = std::string(eemacs::core::remote::host_label(far->host)) + ": " + where;
            }
            if (g_project) {
                std::error_code ec;
                const auto rel = eemacs::core::remote::place(f) ? fp.parent_path().lexically_relative(g_project->root()) : std::filesystem::relative(fp.parent_path(), g_project->root(), ec);
                if (!ec && !rel.empty() && !rel.native().starts_with("..")) where = rel == "." ? g_project->name() : rel.string();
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
    p.footer = wc.footer;
    p.footer_link = wc.footer_link;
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
    if (option != 1) set_setting(m, eemacs::core::Setting::cursor_style, 1);   // a bar, as every other editor's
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

/// The settings that only say how the window looks: kept as they are chosen
/// (Model::look_opts), read by look_prefs() and view().
[[nodiscard]] bool is_look_opt(Setting s) noexcept { return s >= Setting::density && s <= Setting::fade_unused; }

template <class F> void each_code_window(Model& m, F&& f) {
    Window kept;   // the look every file opened from now on is drawn in
    kept.display = m.code_display;
    f(kept);
    m.code_display = kept.display;
    for_each_window(m.tree, [&](Window& w) { if (shows_code(w)) f(w); });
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
    case Setting::typing_boost:   return m.prefs.typing_boost;
    case Setting::fill_width:     return m.prefs.fill_width;
    case Setting::panel_width:    return m.prefs.panel_width;
    case Setting::ui_font_size:   return m.prefs.ui_font_size;
    case Setting::code_font_size: return m.prefs.code_font_size;
    case Setting::line_spacing:   return m.prefs.line_spacing;
    case Setting::corners:        return m.prefs.corners;
    case Setting::shadows:        return m.prefs.shadows;
    case Setting::animations:     return m.prefs.animations;
    case Setting::cursor_style:   return m.prefs.cursor_style;
    case Setting::cursor_blink:   return m.prefs.cursor_blink;
    case Setting::soft_wrap:      return m.prefs.soft_wrap;
    case Setting::restore_session: return m.prefs.restore_session;
    case Setting::accent:         return m.prefs.accent;
    case Setting::code_font:      return m.prefs.code_font;
    case Setting::panel_side:     return m.prefs.panel_side;
    default: break;
    }
    if (const auto& about = eemacs::core::info(s); about.lisp) {
        const auto it = m.lisp_prefs.find(s);
        if (it != m.lisp_prefs.end()) return it->second;
        // Emacs pairs nothing until asked to; a beginner's brackets close themselves
        return s == Setting::auto_pairs && !beginner(m) ? 0 : about.fallback;
    } else if (const auto it = m.look_opts.find(s); it != m.look_opts.end()) {
        return it->second;   // a choice about the look (density, what a bar shows...)
    } else if (is_look_opt(s)) {
        // Emacs Mode is as Emacs draws: these are a beginner's until asked for
        if ((s == Setting::sticky_scroll || s == Setting::selection_whitespace) && !beginner(m)) return 0;
        return about.fallback;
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
    case Setting::typing_boost:
        m.prefs.typing_boost = v;
        g_warm_mode.store(v, std::memory_order_relaxed);
        break;
    case Setting::fill_width:
        m.prefs.fill_width = v;
        each_code_window(m, [&](Window& w) { if (w.display.fill_column) w.display.fill_column = fill_column_of(m); });
        break;
    case Setting::panel_width:    m.prefs.panel_width = v; m.prefs.panel_px = 0; break;   // the setting wins over a dragged width
    case Setting::ui_font_size:   m.prefs.ui_font_size = v; break;
    case Setting::code_font_size: m.prefs.code_font_size = v; break;
    case Setting::line_spacing:   m.prefs.line_spacing = v; break;
    case Setting::corners:        m.prefs.corners = v; break;
    case Setting::shadows:        m.prefs.shadows = v; break;
    case Setting::animations:     m.prefs.animations = v; break;
    case Setting::cursor_style:   m.prefs.cursor_style = v; break;
    case Setting::cursor_blink:   m.prefs.cursor_blink = v; break;
    case Setting::accent:         m.prefs.accent = v; break;
    case Setting::code_font:      m.prefs.code_font = v; if (m.loading_settings) use_code_font(v); break;
    case Setting::panel_side:     m.prefs.panel_side = v; break;
    // Lisp's to act on: it hears now, not at the next start
    case Setting::soft_wrap:
        m.prefs.soft_wrap = v;
        if (g_engine) g_engine->post(v ? "(setq eemacs-soft-wrap t)" : "(setq eemacs-soft-wrap nil)");
        break;
    case Setting::restore_session:
        m.prefs.restore_session = v;
        if (g_engine) g_engine->post(v ? "(setq eemacs-restore-session t)" : "(setq eemacs-restore-session nil)");
        break;
    default:
        if (const auto& d = eemacs::core::info(s); d.lisp) {
            m.lisp_prefs[s] = v;
            if (g_engine) g_engine->post("(eemacs--setting '" + std::string(d.symbol) + " " + eemacs::core::setting_value(s, v) + ")");
        } else if (is_look_opt(s)) {
            m.look_opts[s] = v;   // drawn from the next frame (look_prefs, view)
            if (s == Setting::ui_font && m.loading_settings) use_ui_font(v);
        }
        break;
    }
}

[[nodiscard]] std::string theme_name(std::size_t i) {
    return i < themes::count() ? std::string(themes::name(i)) : std::string();
}

/// Every theme as what a search looks through: its title and its name, lower case.
[[nodiscard]] const std::vector<std::string>& theme_keys() {
    static const std::vector<std::string> keys = [] {
        std::vector<std::string> out;
        out.reserve(themes::count());
        for (std::size_t i = 0; i < themes::count(); ++i) {
            std::string k = eemacs::core::friendly_theme(themes::name(i)) + " " + std::string(themes::name(i));
            for (char& ch : k) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            out.push_back(std::move(k));
        }
        return out;
    }();
    return keys;
}

/// The themes the search and the mode leave, by their place: what starts with
/// what was typed first, then what only holds it.
[[nodiscard]] std::vector<int> theme_matches(const Model& m) {
    const auto& b = m.theme_browse;
    const int total = static_cast<int>(themes::count());
    std::string q = b.query;
    for (char& ch : q) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    std::vector<std::string_view> words;
    for (std::size_t i = 0; i < q.size();) {
        while (i < q.size() && q[i] == ' ') ++i;
        std::size_t j = i;
        while (j < q.size() && q[j] != ' ') ++j;
        if (j > i) words.emplace_back(q.data() + i, j - i);
        i = j;
    }
    const auto& keys = theme_keys();
    std::vector<int> first, rest;
    for (int i = 0; i < total; ++i) {
        const auto u = static_cast<std::size_t>(i);
        if (b.mode == 1 && !themes::dark(u)) continue;
        if (b.mode == 2 && themes::dark(u)) continue;
        bool ok = true;
        for (const auto w : words) ok = ok && keys[u].find(w) != std::string::npos;
        if (!ok) continue;
        (!words.empty() && keys[u].starts_with(q) ? first : rest).push_back(i);
    }
    first.insert(first.end(), rest.begin(), rest.end());
    return first;
}

/// The theme row of Settings: the dropdown's button, and a few favourites as tiles.
void browse_themes(const Model& m, Page::Setting& s, bool easy) {
    const int total = static_cast<int>(themes::count());
    const auto called = [&](int i) {
        const auto name = themes::name(static_cast<std::size_t>(i));
        return easy ? eemacs::core::friendly_theme(name) : std::string(name);
    };
    s.theme_name = s.value >= 0 && s.value < total ? called(s.value) : std::string();
    s.theme_open = m.theme_browse.typing;
    s.theme_trying = m.hover_theme ? static_cast<int>(*m.hover_theme) : -1;
    // the ones most people know, a click each; the one in use is always among them
    for (const std::string_view f : {"eemacs-mocha", "one-dark", "tokyo-night", "dracula", "nord", "gruvbox-dark",
                                     "github-dark", "catppuccin-latte", "one-light", "github-light"})
        if (const auto i = themes::index_of(f)) s.ids.push_back(static_cast<int>(*i));
    if (!s.ids.empty() && std::ranges::find(s.ids, s.value) == s.ids.end() && s.value >= 0 && s.value < total) s.ids.back() = s.value;
    for (const int i : s.ids) s.options.push_back(called(i));
}

/// Keep `at` (a place among the matches) in the dropdown's sight.
void theme_menu_show(Model& m, int at, int matches) {
    auto& b = m.theme_browse;
    if (at < b.offset) b.offset = at;
    if (at >= b.offset + ThemeMenu::kRows) b.offset = at - ThemeMenu::kRows + 1;
    b.offset = std::clamp(b.offset, 0, std::max(0, matches - ThemeMenu::kRows));
}
} // namespace

Page extensions_page(const Model& m) {
    Page p{.title = "Extensions",
           .tagline = beginner(m) ? "Languages, themes and tools \u2014 install with a click, no setup to write."
                                  : "package.el's archives: install, delete, load a theme, toggle a mode."};
    p.badge = mayag::dsl::Icon::plug;
    p.search = Page::Search{.placeholder = "Search extensions\u2026"};
    const auto* x = m.snapshot ? m.snapshot->extensions.get() : nullptr;
    if (!x) {   // the widget bench, or Lisp hasn't answered yet
        p.tabs = {"All", "Installed", "Themes", "Languages"};
        return p;
    }
    p.search->text = x->query;
    p.search->count = x->count;
    p.search->note = x->note;
    p.tabs = x->filters;
    p.tab = x->filter;
    p.selected = x->selected;
    p.extensions.reserve(x->rows.size());
    for (const auto& r : x->rows)
        p.extensions.push_back({.name = r.name, .version = r.version, .summary = r.summary, .source = r.source,
                                .state = r.state, .extra = r.extra, .on = r.on});
    return p;
}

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
        if (d.themes) browse_themes(m, s, easy);
        else if (id == Setting::code_font || id == Setting::ui_font) {
            // the families installed here, by their place among the setting's options
            s.ids = id == Setting::code_font ? installed_code_fonts() : installed_ui_fonts();
            if (std::ranges::find(s.ids, v) == s.ids.end()) s.ids.push_back(v);   // the saved one, gone since
            for (const int o : s.ids) s.options.emplace_back(d.options[static_cast<std::size_t>(o)]);
        } else for (auto o : d.options) s.options.emplace_back(o);
        if (id == Setting::accent) {
            // a dot of each: the theme's own accent, then its hues
            const EmacsTheme& th = m.lisp_theme ? *m.lisp_theme : themes::at(m.theme);
            s.colors.push_back(th.fg_accent);
            for (const Rgb h : th.hues) s.colors.push_back(h);
        }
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
        if (option == SettingRow::kEdit) {   // its "Edit" link: to the line that sets it
            if (g_engine && on_engine(m)) g_engine->post("(eemacs-open-init-line " + std::to_string(std::max(1, it->second.line)) + ")");
            else (void)run(m, Command::open_config);
            return;
        }
        message(m, eemacs::core::lock_note(it->second) + " \u2014 change it there", echo::Severity::hint);
        return;
    }
    const auto& d = eemacs::core::info(id);
    if (d.themes && option >= ThemeGrid::kFirstOption) {   // the dropdown's own parts
        auto& b = m.theme_browse;
        switch (option) {
            case ThemeGrid::kDropdown: {
                // the click that closed it (a click outside does) isn't one to open it again
                const bool just_closed = std::chrono::steady_clock::now() - b.closed < std::chrono::milliseconds(350);
                if (b.typing || just_closed) { stop_theme_browse(m); break; }
                b = {.typing = true, .window = m.selected, .index = index};
                const auto all = theme_matches(m);   // it opens on the theme in use
                if (const auto it = std::ranges::find(all, static_cast<int>(m.theme)); it != all.end())
                    b.offset = std::clamp(static_cast<int>(it - all.begin()) - 3, 0, std::max(0, static_cast<int>(all.size()) - ThemeMenu::kRows));
                break;
            }
            case ThemeGrid::kAll:   b.mode = 0, b.offset = 0; break;
            case ThemeGrid::kDark:  b.mode = 1, b.offset = 0; break;
            case ThemeGrid::kLight: b.mode = 2, b.offset = 0; break;
            default: break;   // the search box, the ground: nothing to do
        }
        return;
    }
    if (d.themes) stop_theme_browse(m);   // a theme was taken: the dropdown closes
    const int v = d.options.empty() && !d.themes ? !get(m, id) : option;
    set(m, id, v);
    if (const auto msg = eemacs::core::setting_message(id, v, beginner(m)); !msg.empty())
        message(m, msg, echo::Severity::success);
}

// ── looking for a theme ──────────────────────────────────────────────────

std::optional<std::size_t> theme_pick(std::string_view pick) {
    if (const auto i = themes::index_of(pick)) return i;   // its name
    for (std::size_t i = 0; i < themes::count(); ++i)      // ... or what it is called
        if (eemacs::core::friendly_theme(themes::name(i)) == pick) return i;
    return std::nullopt;
}

bool theme_setting_at(int index) {
    const auto ids = offered();
    return index >= 0 && index < static_cast<int>(ids.size()) && eemacs::core::info(ids[static_cast<std::size_t>(index)]).themes;
}

void stop_theme_browse(Model& m) {
    if (m.theme_browse.typing) m.theme_browse.closed = std::chrono::steady_clock::now();
    m.theme_browse.typing = false;
    m.hover_theme.reset();
}


std::optional<std::pair<ThemeMenu, Target>> theme_menu(const Model& m) {
    const auto& b = m.theme_browse;
    if (!b.typing) return std::nullopt;
    const Window* w = find_window(m.tree, b.window);
    if (!w || w->buffer.name != "Settings") return std::nullopt;
    const auto all = theme_matches(m);
    const int n = static_cast<int>(all.size());
    ThemeMenu menu{.window = b.window, .index = static_cast<std::uint8_t>(b.index), .query = b.query, .mode = b.mode,
                   .total = static_cast<int>(themes::count()), .matches = n,
                   .offset = std::clamp(b.offset, 0, std::max(0, n - ThemeMenu::kRows)),
                   .chosen = static_cast<int>(m.theme), .trying = m.hover_theme ? static_cast<int>(*m.hover_theme) : -1};
    for (int k = menu.offset; k < n && k < menu.offset + ThemeMenu::kRows; ++k) {
        const auto i = static_cast<std::size_t>(all[static_cast<std::size_t>(k)]);
        menu.ids.push_back(static_cast<int>(i));
        menu.names.push_back(beginner(m) ? eemacs::core::friendly_theme(themes::name(i)) : std::string(themes::name(i)));
        menu.notes.emplace_back(themes::kind(i) == themes::Kind::look     ? (themes::dark(i) ? "dark look" : "light look")
                                : themes::kind(i) == themes::Kind::scheme ? (themes::dark(i) ? "dark scheme" : "light scheme")
                                                                          : (themes::dark(i) ? "dark" : "light"));
    }
    return std::pair{std::move(menu), Target{target::PageSetting{b.window, static_cast<std::uint8_t>(b.index), ThemeGrid::kDropdown}}};
}

bool theme_menu_wheel(Model& m, const std::optional<Target>& under, int rows) {
    const auto ps = as<target::PageSetting>(under);
    if (!m.theme_browse.typing || !ps || !theme_setting_at(ps->index)) return false;
    const int n = static_cast<int>(theme_matches(m).size());
    m.theme_browse.offset = std::clamp(m.theme_browse.offset + rows, 0, std::max(0, n - ThemeMenu::kRows));
    return true;
}

bool theme_search_text(Model& m, std::string_view text) {
    if (!m.theme_browse.typing) return false;
    for (const char ch : text)
        if (static_cast<unsigned char>(ch) >= 0x20 && ch != 0x7F) m.theme_browse.query += ch;
    m.theme_browse.offset = 0;
    m.hover_theme.reset();   // the rows under what was tried on are others now
    return true;
}

bool theme_search_key(Model& m, const mayag::KeyEvent& k) {
    auto& b = m.theme_browse;
    if (!b.typing) return false;
    using mayag::Key;
    if (k.key == Key::escape || (k.key == Key::g && k.mods.ctrl)) {   // first what was typed goes, then the list
        if (b.query.empty()) stop_theme_browse(m);
        b.query.clear(), b.offset = 0;
        m.hover_theme.reset();
        return true;
    }
    if (k.mods.ctrl || k.mods.alt || k.mods.super) return false;
    if (k.key == Key::backspace) {
        while (!b.query.empty() && (static_cast<unsigned char>(b.query.back()) & 0xC0) == 0x80) b.query.pop_back();
        if (!b.query.empty()) b.query.pop_back();
        b.offset = 0;
        m.hover_theme.reset();
        return true;
    }
    const int step = k.key == Key::down || k.key == Key::tab ? 1 : k.key == Key::up ? -1
                   : k.key == Key::page_down ? ThemeMenu::kRows : k.key == Key::page_up ? -ThemeMenu::kRows : 0;
    if (step == 0 && k.key != Key::enter) return k.key == Key::left || k.key == Key::right || k.key == Key::home || k.key == Key::end;
    const auto all = theme_matches(m);
    if (all.empty()) return true;
    const int n = static_cast<int>(all.size());
    // where the keys are: the one tried on, else the one in use, else above the first
    const auto find = [&](std::size_t id) {
        const auto it = std::ranges::find(all, static_cast<int>(id));
        return it == all.end() ? -1 : static_cast<int>(it - all.begin());
    };
    const int at = m.hover_theme ? find(*m.hover_theme) : -1;
    if (k.key == Key::enter) {   // Enter keeps the one tried on (or the best match of what was typed)
        const int keep = at >= 0 ? all[static_cast<std::size_t>(at)] : !b.query.empty() ? all.front() : -1;
        stop_theme_browse(m);
        if (keep >= 0) change_setting(m, eemacs::core::Setting::theme, keep);
        return true;
    }
    const int from = at >= 0 ? at : b.query.empty() && find(m.theme) >= 0 ? find(m.theme) : (step > 0 ? -1 : n);
    const int to = std::clamp(from + step, 0, n - 1);
    m.hover_theme = static_cast<std::size_t>(all[static_cast<std::size_t>(to)]);
    theme_menu_show(m, to, n);
    return true;
}

void try_theme_under(Model& m, const std::optional<Target>& under) {
    std::optional<std::size_t> trying;
    if (const auto ps = as<target::PageSetting>(under); ps && theme_setting_at(ps->index)) {
        if (ps->option < ThemeGrid::kFirstOption && ps->option < themes::count()) trying = ps->option;   // a theme
        else if (ps->option != ThemeGrid::kDropdown) trying = m.hover_theme;                            // between two
    }
    m.hover_theme = trying;
}


// ── custom.el / init.el (the logic is eemacs::core's; here, this model's access) ──

int settings_tab_count(const Model& m) {
    // Packages is Customize, in its authors' words: Emacs Mode's
    return static_cast<int>(eemacs::core::setting_tabs().size()) + (m.snapshot && g_engine && !beginner(m) ? 1 : 0);
}

void show_settings_tab(Model& m, int tab) {
    const int n = settings_tab_count(m);
    m.settings_tab = ((tab % n) + n) % n;
    stop_theme_browse(m);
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

int current_setting(const Model& m, eemacs::core::Setting s) { return get(m, s); }

int fill_column_of(const Model& m) {
    constexpr int cols[] = {72, 80, 100, 120};
    return cols[std::clamp(m.prefs.fill_width, 0, 3)];
}

float sidebar_width_of(const Model& m) {
    if (m.prefs.panel_px > 0) return static_cast<float>(m.prefs.panel_px);   // dragged to size
    constexpr float w[] = {184, 224, 288};
    constexpr float room[] = {0.92f, 1.0f, 1.1f};   // a roomier look gets a roomier panel
    return std::round(w[std::clamp(m.prefs.panel_width, 0, 2)] * room[std::clamp(get(m, Setting::density), 0, 2)]);
}

Look::Prefs look_prefs(const Model& m) {
    constexpr float ui[] = {12, 13, 14, 16};
    constexpr float code[] = {12, 13, 14, 16, 18};
    constexpr float spacing[] = {1.3f, 1.55f, 1.85f};
    constexpr float indent[] = {8, 12, 18};
    const auto& p = m.prefs;
    using S = Setting;
    return {.ui = ui[std::clamp(p.ui_font_size, 0, 3)],
            .code = code[std::clamp(p.code_font_size, 0, 4)],
            .spacing = spacing[std::clamp(p.line_spacing, 0, 2)],
            .corners = p.corners,
            .caret = static_cast<Look::Caret>(std::clamp(p.cursor_style, 0, 2)),
            .blink = g_caret_blinks && p.cursor_blink != 0,
            .blink_smooth = p.cursor_blink == 2,
            .typed = m.typed.at,
            .shadows = p.shadows,
            .sidebar_w = sidebar_width_of(m),
            .sidebar_right = p.panel_side == 1,
            .density = std::clamp(look_opt(m, S::density), 0, 2),
            .tab_icons = look_opt(m, S::tab_icons) != 0,
            .tab_close = static_cast<Look::TabClose>(std::clamp(look_opt(m, S::tab_close), 0, 2)),
            .tree_icons = look_opt(m, S::tree_icons) != 0,
            .tree_git = look_opt(m, S::tree_git) != 0,
            .tree_indent = indent[std::clamp(look_opt(m, S::tree_indent), 0, 2)],
            .backdrop = look_opt(m, S::backdrop) != 0,
            .palette_centred = look_opt(m, S::palette_position) == 1,
            .ligatures = look_opt(m, S::ligatures) != 0,
            .fade_unused = look_opt(m, S::fade_unused) != 0,
            .selection_ws = look_opt(m, S::selection_whitespace) != 0,
            .sticky = look_opt(m, S::sticky_scroll) != 0,
            .minimap = look_opt(m, S::minimap) != 0};
}

int look_opt(const Model& m, eemacs::core::Setting s) { return get(m, s); }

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
constexpr std::string_view kPanelPx = "eemacs-project-panel-pixels";   // the panel's dragged width, in custom.el
eemacs::core::Config g_config_base;   // custom.el as loaded (the terminal's entries survive a save)
eemacs::core::Config g_config_last;   // what we last wrote

[[nodiscard]] eemacs::core::SettingsAccess access(Model& m) {
    static const std::vector<Setting> ids = offered();
    eemacs::core::SettingsAccess a{.frontend = eemacs::core::Frontend::gui, .offered = ids};
    a.get = [&m](Setting s) { return get(m, s); };
    a.set = [&m](Setting s, int v) { set(m, s, v); };
    for (std::size_t i = 0; i < themes::count(); ++i) a.theme_names.emplace_back(themes::name(i));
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
    m.said.reset();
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
    // the project panel as it was dragged to (after the setting, which resets it)
    if (const auto px = g_config_base.get(kPanelPx)) m.prefs.panel_px = std::clamp(std::atoi(px->c_str()), 0, 2000);
    restore_tabs(m, g_config_base);   // after the profile: switching it reshapes the layout
    if (g_engine) m.tabs = {}, m.tab_layouts.clear();   // the editor: Lisp's windows, not a saved bench layout
    // init.el loads after custom.el: what it sets wins, and is locked
    const EchoState keep = m.echo;
    const auto init = g_init_result ? std::move(*g_init_result) : eemacs::core::read_init(dir);
    g_init_result.reset();
    m.locks = eemacs::core::apply_init(access(m), init.sets);
    m.echo = keep;
    m.said.reset();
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
    if (m.prefs.panel_px > 0) c.set(kPanelPx, std::to_string(m.prefs.panel_px));
    else c.erase(kPanelPx);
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
        for (std::size_t i = 0; i < themes::count(); ++i)
            if (auto hits = orderless(themes::name(i), mb.input))
                out.push_back({beginner(m) ? eemacs::core::friendly_theme(themes::name(i)) : std::string(themes::name(i)),
                               themes::dark(i) ? "dark" : "light",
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
