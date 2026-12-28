// demo — command table, menus, key maps, popup contents.

#include "demo/commands.hpp"

#include <algorithm>
#include <array>
#include <cctype>

#include <eemacs/core/problems.hpp>

namespace demo {

namespace {

struct Builder {
    const Model& m;
    MenuSpec s;
    /// An item named by the command table, in the profile's words and keys.
    Builder& add(Command c, menu::Check ck = menu::Check::none, bool en = true) {
        return add(c, beginner(m) ? info(c).title : std::string_view{}, ck, en);
    }
    Builder& add(Command c, std::string_view label, menu::Check ck = menu::Check::none, bool en = true) {
        if (label.empty()) label = info(c).title;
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

[[nodiscard]] const Window* sel(const Model& m) { return find_window(m.tree.root, m.selected); }

} // namespace

MenuSpec menu_spec(const Model& m, MenuId id) {
    const Window* w = sel(m);
    const bool easy = beginner(m);
    Builder b{m};
    switch (std::to_underlying(id)) {
    case 0:   // File
        if (easy) {
            b.add(Command::new_file).add(Command::quick_open).add(Command::find_file).add(Command::switch_buffer)
             .add(Command::reopen_closed).sep()
             .add(Command::open_folder).add(Command::open_project).add(Command::connect_server).add(Command::new_window).sep()
             .add(Command::save_buffer).add(Command::save_as).add(Command::kill_buffer).sep()
             .add(Command::new_tab).add(Command::close_tab).sep()
             .add(Command::quit);
        } else {
            b.add(Command::find_file, "Visit New File...").add(Command::save_buffer, "Save")
             .add(Command::kill_buffer, "Close").sep()
             .add(Command::new_tab, "New Tab").add(Command::close_tab, "Close Tab").sep()
             .add(Command::split_below, "Split Window Below").add(Command::split_right, "Split Window Right")
             .add(Command::delete_window, "Remove Window").sep()
             .add(Command::quit, "Quit");
        }
        break;
    case 1:   // Edit
        b.add(Command::undo).add(Command::redo).sep()
         .add(Command::cut, menu::Check::none, w && w->vp.mark.has_value())
         .add(Command::copy, menu::Check::none, w && w->vp.mark.has_value())
         .add(Command::paste).sep()
         .add(Command::mark_whole_buffer).sep()
         .add(Command::find_text).add(Command::replace_text).add(Command::search_project).add(Command::replace_project).sep()
         .add(Command::toggle_comment).add(Command::duplicate_line);
        break;
    case 2:   // Options / View
        if (easy) b.add(Command::toggle_sidebar, on(m.sidebar)).add(Command::toggle_terminal).add(Command::new_terminal).sep();
        b.header("Display")
         .add(Command::toggle_line_numbers, "Line Numbers", on(w && w->display.numbers != LineNumbers::off))
         .add(Command::toggle_hl_line, "Highlight Current Line", on(w && w->display.hl_line))
         .add(Command::toggle_scroll_bar, "Scroll Bar", on(w && w->display.scroll_bar))
         .add(Command::toggle_tab_line, easy ? "File Tabs" : "Tab Line", on(w && w->tabs.has_value()))
         .add(Command::toggle_header_line, "Breadcrumbs", on(w && w->header_line))
         .sep().header("Appearance")
         .add(Command::load_theme, easy ? "Choose Theme..." : "Customize Theme...").add(Command::next_theme, "Next Theme");
        if (easy) b.sep().add(Command::split_right).add(Command::split_below).add(Command::delete_window);
        b.sep().add(Command::extensions).add(Command::settings, easy ? "Settings..." : "Customize...");
        break;
    case 3: { // Buffers / Go
        b.header(easy ? "Open Files" : "Buffers");
        for (const auto& buf : m.buffers) {
            if (hidden_for(m, buf) || is_page(buf.info.name)) continue;
            const bool cur = w && w->buffer.name == buf.info.name;
            b.s.entries.emplace_back(menu::Item{buf.info.name, buf.info.modified ? "\u25CF" : "", true,
                                                cur ? menu::Check::radio_on : menu::Check::radio_off});
            b.s.actions.emplace_back(Command::switch_buffer);
        }
        b.sep().add(Command::switch_buffer, easy ? "Switch Open File..." : "Switch to Buffer...");
        if (easy) b.add(Command::quick_open).sep().add(Command::go_to_line).add(Command::go_to_symbol).add(Command::go_to_definition);
        break;
    }
    case 4:   // Tools
        if (easy) {
            b.add(Command::execute_command).sep()
             .add(Command::magit_status).add(Command::complete_at_point).add(Command::show_problems)
             .add(Command::next_problem).add(Command::prev_problem).sep()
             .add(Command::vc_diff).add(Command::next_change).add(Command::prev_change).sep()
             .add(Command::record_macro, on(m.macro));
        } else {
            b.add(Command::magit_status, "Version Control").add(Command::complete_at_point, "Complete at Point")
             .add(Command::show_problems, "List Errors (Flymake)")
             .add(Command::next_problem, "Next Error").add(Command::prev_problem, "Previous Error")
             .add(Command::vc_diff, "Show Changes (vc-diff)").add(Command::next_change, "Next Hunk").add(Command::prev_change, "Previous Hunk")
             .add(Command::record_macro, "Record Keyboard Macro", on(m.macro)).sep()
             .add(Command::execute_command, "Execute Command...");
        }
        break;
    default:  // Help
        b.add(Command::keyboard_shortcuts).add(Command::describe_mouse).sep()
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
    if (beginner(m)) {
        const bool page = w && (w->buffer.name == "Settings" || w->buffer.name == "Welcome" || w->buffer.name == "Extensions");
        if (!page) {
            b.add(Command::go_to_definition).add(Command::find_references).sep()
             .add(Command::rename_symbol).add(Command::format_buffer).add(Command::code_actions).sep()
             .add(Command::cut, menu::Check::none, region)
             .add(Command::copy, menu::Check::none, region)
             .add(Command::paste).add(Command::mark_whole_buffer).sep()
             .add(Command::copy_path).sep();
        }
        b.add(Command::split_right, "Split Right").add(Command::split_below, "Split Down");
        return std::move(b.s);
    }
    b.add(Command::undo).sep()
     .add(Command::cut, menu::Check::none, region)
     .add(Command::copy, menu::Check::none, region)
     .add(Command::paste).add(Command::mark_whole_buffer).sep()
     .add(Command::complete_at_point, "Complete Here")
     .add(Command::split_right, "Split Right").add(Command::split_below, "Split Down");
    return std::move(b.s);
}

std::span<const std::string_view> menu_titles(const Model& m) noexcept {
    return beginner(m) ? std::span<const std::string_view>(kBeginnerMenuTitles)
                       : std::span<const std::string_view>(kMenuTitles);
}

bool hidden_for(const Model& m, const Buffer& b) noexcept {
    // Internal *buffers* and Lisp files are Emacs plumbing (Help › Emacs Mode brings them back).
    return beginner(m) && (b.info.name.starts_with('*') || b.info.name.ends_with(".el"));
}

const std::vector<MagitGroup>& magit_groups() {
    static const std::vector<MagitGroup> g{
        {"Arguments", {{"-a", "--all", 0}, {"-e", "--allow-empty", 1}, {"-v", "--verbose", 2}}},
        {"Create", {{"c", "Commit", {}}, {"e", "Extend", {}}, {"w", "Reword", {}}}},
        {"Edit HEAD", {{"a", "Amend", {}}, {"f", "Fixup", {}}, {"s", "Squash", {}}}},
        {"Transfer", {{"F", "Pull", {}}, {"P", "Push", {}}, {"f", "Fetch", {}}}},
    };
    return g;
}

const std::vector<CompletionItem>& corfu_items() {
    static const std::vector<CompletionItem> items{
        {"render", CompletionKind::function, "(int w, int rows) const", {0, 1, 2}},
        {"rows", CompletionKind::variable, "std::vector<Element>", {0, 1}},
        {"region", CompletionKind::function, "(const Target&) -> RHit", {0, 1}},
        {"Runs", CompletionKind::type, "class eemacs::tui::Runs", {0}},
        {"reserve", CompletionKind::function, "(size_type)", {0, 1}},
        {"return", CompletionKind::keyword, "keyword", {0, 1}},
        {"ranges", CompletionKind::module, "namespace std::ranges", {0}},
        {"range", CompletionKind::field, "Decoration::range", {0}},
        {"rfor", CompletionKind::snippet, "range-for loop", {0}},
        {"rvalue", CompletionKind::text, "dabbrev", {0}},
    };
    return items;
}

std::vector<eemacs::core::SampleProblem> problems_now(const Model& m) {
    const Buffer* b = buffer_named(m, "text_area.cpp");
    if (!b) {
        const auto all = eemacs::core::sample_problems(eemacs::core::Frontend::tui);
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
        // core's search: titles grouped by category for beginners (still found by
        // Lisp name and summary), symbols for Emacs users. The terminal list has
        // no key-cap column, so the binding leads the annotation.
        for (auto& r : eemacs::core::search_commands(naming(m), mb.input)) {
            std::string ann = r.keys.value_or("");
            ann.resize(std::max<std::size_t>(ann.size() + 2, easy ? 14 : 10), ' ');
            out.push_back({std::move(r.text), ann + r.annotation,
                           easy ? std::move(r.group) : std::nullopt, std::move(r.matches)});
        }
        break;
    case Reading::buffer:
        for (const auto& b : m.buffers)
            if (auto hits = orderless(b.info.name, mb.input); hits && !hidden_for(m, b))
                out.push_back({b.info.name,
                               (easy ? friendly_mode(b.info.major_mode) : b.info.major_mode) + "  " +
                                   std::to_string(b.text->line_count()) + " lines",
                               std::string(easy ? "Open files" : "Buffers"), std::move(*hits)});
        for (std::string_view f : {"CMakeLists.txt", "tui/include/eemacs/tui/tui.hpp", "tui/src/frame/frame.cpp"})
            if (auto hits = orderless(f, mb.input))
                out.push_back({std::string(f), "~/Projects/eemacs", std::string("Recent files"), std::move(*hits)});
        break;
    case Reading::theme:
        for (const auto& t : themes::all())
            if (auto hits = orderless(t.name, mb.input))
                out.push_back({std::string(t.name), "", std::nullopt, std::move(*hits)});
        break;
    case Reading::problem: {
        // the Problems list: core's search over the buffer's problems, worst first;
        // beginners see them grouped, Emacs Mode reads flymake's columns
        const auto live = problems_now(m);
        for (auto& h : eemacs::core::search_problems(live, mb.input)) {
            const auto& p = *h.problem;
            std::string where = eemacs::core::problem_location("text_area.cpp", p.line);
            if (!easy) where += "  " + std::string(eemacs::core::problem_label(p.severity, false));
            out.push_back({std::string(p.message), std::move(where),
                           easy ? std::optional<std::string>(eemacs::core::problem_group(p.severity)) : std::nullopt,
                           std::move(h.matches)});
        }
        break;
    }
    case Reading::file: {
        // Quick Open: core's fuzzy finder over the project ("tac" → text_area.cpp),
        // best first, the folder as the annotation. Same ranking as the GUI.
        const auto open = [](std::string_view name, const void* ctx) {
            return buffer_named(*static_cast<const Model*>(ctx), name) != nullptr;
        };
        for (auto& h : eemacs::core::search_files(eemacs::core::sample_project(), mb.input, open, &m))
            out.push_back({h.file.name, h.file.dir.empty() ? std::string(easy ? "project root" : "./") : h.file.dir,
                           std::nullopt, std::move(h.matches)});
        break;
    }
    }
    return out;
}

} // namespace demo
