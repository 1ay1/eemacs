#pragma once
// demo — commands, and the menus / key tables / popups that name them.

#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/project.hpp>
#include <eemacs/core/settings.hpp>

#include "demo/model.hpp"

namespace demo {

// The command layer lives in eemacs::core (shared with the GUI): two names
// per command, key notation, search. The terminal has no ⌘, so beginners
// see the Emacs binding in their keyboard's own notation (Ctrl+X, Ctrl+S).
using eemacs::core::Category;
using eemacs::core::Command;
using eemacs::core::CommandInfo;
using eemacs::core::KeyBinding;
using eemacs::core::KeyStyle;
using eemacs::core::c_x_map;
using eemacs::core::commands;
using eemacs::core::friendly_mode;
using eemacs::core::info;
using eemacs::core::orderless;
using eemacs::core::pretty_keys;

[[nodiscard]] inline bool beginner(const Model& m) noexcept { return m.profile == Profile::beginner; }
[[nodiscard]] inline eemacs::core::Naming naming(const Model& m) noexcept {
    return eemacs::core::naming(m.profile, false, false);   // a terminal: PC notation, no ⌘
}
[[nodiscard]] inline KeyStyle key_style(const Model& m) noexcept { return naming(m).style; }
[[nodiscard]] inline std::string keys_for(const Model& m, Command c) { return eemacs::core::keys_for(naming(m), c); }
[[nodiscard]] inline std::string_view label_for(const Model& m, Command c) noexcept {
    return eemacs::core::label_for(naming(m), c);
}
/// Emacs plumbing a beginner never needs to see (*scratch*, init.el).
[[nodiscard]] bool hidden_for(const Model& m, const Buffer& b) noexcept;
/// Switch profile: re-name everything, re-filter tab lines, swap Lisp panes.
void set_profile(Model& m, Profile p);

inline constexpr std::array<std::string_view, 6> kBeginnerMenuTitles{"File", "Edit", "View", "Go", "Tools", "Help"};
[[nodiscard]] std::span<const std::string_view> menu_titles(const Model& m) noexcept;

// ── the project panel (the tree lives in eemacs::core) ────────────────────────────
[[nodiscard]] inline std::vector<int> visible_tree(const Model& m) {
    // filtering: the matching files and the folders above them; otherwise what's open
    if (m.tree_filter && !m.tree_filter->query.empty())
        return eemacs::core::filter_tree(eemacs::core::sample_project(), m.tree_filter->query).rows;
    return eemacs::core::visible_rows(eemacs::core::sample_project(), m.tree_open);
}
/// The sample buffer's problems that are still there (a reverted or edited line's
/// problem is gone). Keep the result in a variable: problem searches point into it.
[[nodiscard]] std::vector<eemacs::core::SampleProblem> problems_now(const Model& m);
[[nodiscard]] Sidebar sidebar_of(const Model& m);
/// SidebarRow{i} clicked: a folder opens / closes, a file opens in the selected window.
void activate_tree(Model& m, int row);
/// The panel's filter: start it (shows the panel), a key while typing (false:
/// not the filter's key), and stop.
void start_tree_filter(Model& m);
[[nodiscard]] bool tree_filter_key(Model& m, const maya::KeyEvent& k);
void stop_tree_filter(Model& m);
/// Right-click on SidebarRow{row}: core's menu for that folder or file.
[[nodiscard]] std::vector<menu::Entry> tree_menu_entries(const Model& m, int row);
/// Entry `item` of that menu picked: closes it and does what it says.
[[nodiscard]] Cmd activate_tree_menu(Model& m, int row, int item);

// ── the start page ─────────────────────────────────────────────────────────────────
/// The commands a start page row runs, its footer link last.
[[nodiscard]] std::vector<Command> welcome_commands();
/// Files the start page lists under RECENT.
[[nodiscard]] std::vector<const Buffer*> welcome_recent(const Model& m);
/// The start page for a window showing the Welcome buffer.
[[nodiscard]] Page welcome_page(const Model& m);

// ── settings ────────────────────────────────────────────────────────────────────
/// Buffers drawn as rendered pages (Welcome, Settings), never as text.
[[nodiscard]] bool is_page(std::string_view buffer) noexcept;
/// The settings the terminal offers, in page order (PageSetting::index).
[[nodiscard]] std::vector<eemacs::core::Setting> offered_settings();
[[nodiscard]] Page settings_page(const Model& m);
/// PageSetting{index, option} clicked: flip the switch / pick the option.
void apply_setting(Model& m, int index, int option);
/// Set by the live program: how a setting that is Lisp's alone reaches it.
inline void (*g_tell_lisp)(const std::string&) = nullptr;
/// The Settings page's tab `tab` (its tab strip, Tab on the page).
void show_settings_tab(Model& m, int tab);
/// Where setting `s` sits in PageSetting::index order (-1: not offered).
[[nodiscard]] int setting_index(eemacs::core::Setting s);
/// Set `s` as the page would (the tab it lives in doesn't matter).
void change_setting(Model& m, eemacs::core::Setting s, int value);

// What the frame-wide settings mean in numbers (core's option index → value).
[[nodiscard]] int  fill_column_of(const Model& m);   // 72 / 80 / 100 / 120
[[nodiscard]] int  sidebar_width_of(const Model& m); // cells
[[nodiscard]] bool show_tab_bar(const Model& m);
/// One status bar for the frame (else a mode line under each window).
[[nodiscard]] bool frame_status_bar(const Model& m);
/// The hover delay, or nothing when hover cards are off.
[[nodiscard]] std::optional<std::chrono::milliseconds> hover_delay(const Model& m);

// ── first run ───────────────────────────────────────────────────────────────────
/// The "how do you want to use eemacs?" dialog, `selected` card lit.
[[nodiscard]] Chooser setup_chooser(int selected);
/// Pick a setup (0 beginner, 1 Emacs): set the profile, close the dialog, say so.
void choose_setup(Model& m, int option);

// ── quitting with unsaved edits ───────────────────────────────────────────────────────
/// The edited files not saved yet (from the undo history; empty: quit right away).
[[nodiscard]] std::vector<std::string> unsaved_files(const Model& m);
/// The "quit with unsaved changes?" dialog, `selected` card lit.
[[nodiscard]] Chooser quit_chooser(const Model& m, int selected);

// ── the settings file ──────────────────────────────────────────────────────────────────
[[nodiscard]] eemacs::core::Config settings_snapshot(const Model& m);
/// Apply a saved config; false if it holds no saved setup (a first run).
bool restore_settings(Model& m, const eemacs::core::Config& c);
/// The open tabs saved in custom.el (if any) become this launch's tabs.
void restore_tabs(Model& m, const eemacs::core::Config& c);
/// Read `path` and restore it (empty path: nothing); true if a setup was saved.
bool load_settings(Model& m, const std::string& path);
/// Write `path` if anything changed since the last write (empty path: nothing).
void persist_settings(const Model& m, const std::string& path);

/// A menu as the widget sees it, plus what each entry does.
struct MenuSpec {
    std::vector<menu::Entry>            entries;
    std::vector<std::optional<Command>> actions;   // parallel to entries
};

inline constexpr std::array<std::string_view, 6> kMenuTitles{"File", "Edit", "Options", "Buffers", "Tools", "Help"};

[[nodiscard]] MenuSpec menu_spec(const Model& m, MenuId id);
[[nodiscard]] MenuSpec context_spec(const Model& m);

struct MagitSuffix {
    std::string_view       key, description;
    std::optional<int>     argument;   // index into Model::magit_args
};
struct MagitGroup { std::string_view heading; std::vector<MagitSuffix> suffixes; };
[[nodiscard]] const std::vector<MagitGroup>& magit_groups();

[[nodiscard]] const std::vector<CompletionItem>& corfu_items();

/// The minibuffer's current candidates.
[[nodiscard]] std::vector<Candidate> candidates(const Model& m);

} // namespace demo
