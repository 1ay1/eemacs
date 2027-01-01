#include <eemacs/gui/core/command_icon.hpp>

namespace eemacs::gui {

mayag::dsl::Icon command_icon(core::Command c) noexcept {
    using C = core::Command;
    using I = mayag::dsl::Icon;
    switch (c) {
        case C::find_file: case C::open_folder: case C::open_project: case C::reveal_file: return I::folder_open;
        case C::connect_server: case C::forward_port: return I::server;
        case C::new_file: return I::plus;
        case C::save_buffer: case C::save_all: case C::save_as: return I::arrow_down;
        case C::switch_buffer: case C::quick_open: case C::open_changed_files: return I::files;
        case C::reopen_closed: return I::clock;
        case C::kill_buffer: case C::close_tab: case C::close_others: case C::close_all: case C::close_other_tabs:
        case C::delete_window: return I::close;
        case C::quit: return I::power;
        case C::copy_path: case C::copy: case C::duplicate_line: return I::copy;
        case C::pin_tab: return I::pin;
        case C::compare_files: case C::vc_diff: case C::all_changes: return I::git_diff;
        case C::new_window: return I::external;

        case C::find_text: case C::search_project: case C::find_in_folder: return I::search;
        case C::filter_tree: return I::filter;
        case C::replace_text: case C::replace_project: return I::replace;
        case C::undo: case C::undo_project_replace: return I::undo;
        case C::redo: return I::refresh;
        case C::delete_line: return I::trash;
        case C::toggle_fold: return I::chevron_right;
        case C::fold_all: return I::minus_square;
        case C::unfold_all: return I::plus_square;

        case C::split_right: case C::split_left: return I::split_h;
        case C::split_below: case C::split_up: return I::split_v;
        case C::zoom_pane: case C::delete_other_windows: return I::maximize;

        case C::toggle_terminal: case C::new_terminal: case C::terminal_here: case C::send_to_terminal: return I::terminal;
        case C::run_test: case C::run_task: case C::run_again: return I::chevron_right;
        case C::toggle_sidebar: return I::panel_left;
        case C::outline_panel: case C::go_to_symbol: case C::project_symbols: return I::list_tree;
        case C::zoom_in: return I::plus;
        case C::zoom_out: return I::minus;
        case C::web_browser: return I::globe;
        case C::mail: return I::bell;

        case C::go_to_definition: case C::find_references: case C::find_callers: return I::link;
        case C::go_back: case C::previous_edit: case C::prev_tab: return I::chevron_left;
        case C::go_forward: case C::next_edit: case C::next_tab: return I::chevron_right;
        case C::rename_symbol: return I::pencil;
        case C::code_actions: case C::toggle_hints: return I::lightbulb;
        case C::format_buffer: case C::complete_at_point: return I::sparkles;
        case C::show_problems: case C::next_problem: case C::prev_problem: return I::circle_alert;
        case C::debug_start: case C::debug_breakpoint: case C::debug_panel: case C::debug_stop: case C::debug_evaluate:
        case C::debug_clear: case C::debug_condition: return I::bug;

        case C::switch_branch: return I::git_branch;
        case C::vc_next_action: return I::git_commit;
        case C::next_conflict: case C::previous_conflict: case C::keep_yours: case C::keep_theirs: case C::keep_both: return I::git_diff;
        case C::file_history: case C::git_amend: return I::git_commit;
        case C::git_set_aside: return I::arrow_down;
        case C::git_bring_back: return I::arrow_up;
        case C::git_undo_commit: return I::undo;

        case C::load_theme: case C::next_theme: return I::palette;
        case C::extensions: return I::plug;
        case C::keyboard_shortcuts: return I::key;
        case C::welcome: return I::home;
        default: break;
    }
    switch (core::info(c).category) {
        case core::Category::file: return I::file;
        case core::Category::edit: return I::pencil;
        case core::Category::view: return I::eye;
        case core::Category::window: return I::layout;
        case core::Category::tabs: return I::files;
        case core::Category::code: return I::file_code;
        case core::Category::git: return I::git_branch;
        case core::Category::appearance: return I::settings;
        case core::Category::help: return I::info;
    }
    return I::command;
}

} // namespace eemacs::gui
