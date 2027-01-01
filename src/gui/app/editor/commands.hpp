#pragma once
// eemacs::app — commands, and the menus / key tables / popups that name them.

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/project.hpp>

#include "editor/model.hpp"

namespace eemacs::app {

// The command layer lives in eemacs::core (shared with the TUI); this
// The app adds the Model-aware conveniences on top.
using eemacs::core::Category;
using eemacs::core::Command;
using eemacs::core::CommandInfo;
using eemacs::core::KeyBinding;
using eemacs::core::KeyStyle;
using eemacs::core::Profile;
using eemacs::core::c_x_map;
using eemacs::core::category_name;
using eemacs::core::commands;
using eemacs::core::friendly_mode;
using eemacs::core::info;
using eemacs::core::orderless;
using eemacs::core::pretty_keys;

[[nodiscard]] inline bool beginner(const Model& m) noexcept { return m.profile == Profile::beginner; }
/// The naming the model is in: Mac glyphs and ⌘ keys on a Mac keyboard.
[[nodiscard]] eemacs::core::Naming naming(const Model& m) noexcept;
[[nodiscard]] inline KeyStyle key_style(const Model& m) noexcept { return naming(m).style; }
[[nodiscard]] inline std::string keys_for(const Model& m, Command c) { return eemacs::core::keys_for(naming(m), c); }
[[nodiscard]] inline std::string_view label_for(const Model& m, Command c) noexcept {
    return eemacs::core::label_for(naming(m), c);
}
/// The command a ⌘ accelerator runs, if any (beginners on a Mac keyboard).
[[nodiscard]] std::optional<Command> accelerator(const Model& m, const mayag::KeyEvent& k);
/// The Welcome buffer, written from the command table in the profile's keys.
[[nodiscard]] std::string welcome_text(const Model& m);
/// Emacs plumbing a beginner never needs to see (*scratch*, init.el).
[[nodiscard]] bool hidden_for(const Model& m, const Buffer& b) noexcept;
/// Switch profile: re-name everything, re-write Welcome, re-filter tab lines.
void set_profile(Model& m, Profile p);

/// The start page's commands: its cards, then the footer link last.
[[nodiscard]] std::vector<Command> welcome_commands(const Model& m);
/// The commands a page's PageAction{i} runs (Welcome's cards, Settings' footer).
[[nodiscard]] std::vector<Command> page_commands(const Model& m, std::string_view page);
/// Buffers drawn as rendered pages rather than text.
[[nodiscard]] bool is_page(std::string_view buffer) noexcept;
/// Files the start page lists under RECENT.
[[nodiscard]] std::vector<const Buffer*> welcome_recent(const Model& m);
/// The start page widget for a window showing the Welcome buffer.
[[nodiscard]] Page welcome_page(const Model& m);

/// Settings: a typed table read from and written to the model. The page
/// shows them as switches / segmented choices / theme previews; Emacs Mode
/// adds the Lisp each one stands for.
[[nodiscard]] Page settings_page(const Model& m);
/// The Extensions page: Lisp's list of packages (Snapshot::extensions), with a search box.
[[nodiscard]] Page extensions_page(const Model& m);
/// PageSetting{index, option} clicked: flip the switch / pick the option.
void apply_setting(Model& m, int index, int option);
/// The theme called `pick`: its name, or what a beginner sees it called.
[[nodiscard]] std::optional<std::size_t> theme_pick(std::string_view pick);
/// Settings' theme dropdown is open and has the keys: a key / typed text it took.
[[nodiscard]] bool theme_search_key(Model& m, const mayag::KeyEvent& k);
[[nodiscard]] bool theme_search_text(Model& m, std::string_view text);
/// The dropdown as it is now, and the button it hangs under (nothing: it is closed).
[[nodiscard]] std::optional<std::pair<ThemeMenu, Target>> theme_menu(const Model& m);
/// The wheel over it moves its list `rows` on; false: it isn't over it.
[[nodiscard]] bool theme_menu_wheel(Model& m, const std::optional<Target>& under, int rows);
/// The pointer came onto `under`: a theme's tile is tried on the whole
/// window, and anything off the grid puts the one in use back.
void try_theme_under(Model& m, const std::optional<Target>& under);
/// Close the theme dropdown: the keys are the page's again, nothing is tried on.
void stop_theme_browse(Model& m);
/// Set one setting to `value` (its option index), as the Settings page does.
/// Set by the real program. Tests compare pictures, and a caret that comes and
/// goes with the clock would make two of the same differ.
inline bool g_caret_blinks = false;

void set_setting(Model& m, eemacs::core::Setting s, int value);
/// The dock shows "files", "git" or "outline"; the one it shows already: it closes.
void show_panel(Model& m, std::string_view which);
/// The Settings page's tab `tab` (its tab strip, Ctrl+Tab on the page).
void show_settings_tab(Model& m, int tab);
/// The Settings tabs: core's, plus Packages (Lisp's Customize options) on the engine.
[[nodiscard]] int settings_tab_count(const Model& m);
/// Rows of the Packages tab: PageSetting::index kCustomFirst + i (the group chooser is kCustomFirst - 1).
inline constexpr int kCustomFirst = 200;
/// A Customize option the page changed: kept in custom.el (Customize's format).
void save_custom_option(Model& m, const std::string& symbol, const std::string& lisp);
/// Where setting `s` sits in PageSetting::index order (-1: not offered).
[[nodiscard]] int setting_index(eemacs::core::Setting s);
/// Set `s` as the page would (the tab it lives in doesn't matter).
void change_setting(Model& m, eemacs::core::Setting s, int value);
/// Its value now (its option's index).
[[nodiscard]] int current_setting(const Model& m, eemacs::core::Setting s);

// What the frame-wide settings mean in numbers (core's option index → value).
[[nodiscard]] int   fill_column_of(const Model& m);   // 72 / 80 / 100 / 120
[[nodiscard]] float sidebar_width_of(const Model& m);
/// A choice about the look (Setting::density ... term_text_size), as its option index.
[[nodiscard]] int look_opt(const Model& m, eemacs::core::Setting s);
[[nodiscard]] bool  show_tab_bar(const Model& m);
/// One status bar for the frame (else a mode line under each pane).
[[nodiscard]] bool  frame_status_bar(const Model& m);
/// The Look the Appearance settings ask for (sizes, spacing, corners, caret).
[[nodiscard]] Look::Prefs look_prefs(const Model& m);
/// The hover delay, or nothing when hover cards are off.
[[nodiscard]] std::optional<std::chrono::milliseconds> hover_delay(const Model& m);

/// The first-run chooser: "I'm new to Emacs" (0) / "I know Emacs" (1).
[[nodiscard]] Chooser setup_chooser(const Model& m, int selected);
/// The edited files not saved yet (from the undo history; empty: quit right away).
[[nodiscard]] std::vector<std::string> unsaved_files(const Model& m);
/// The "quit with unsaved changes?" dialog, `selected` card lit.
[[nodiscard]] Chooser quit_chooser(const Model& m, int selected);
/// Pick a setup: set the profile, close the chooser, say what changed.
void choose_setup(Model& m, int option);

// ── the project panel (the tree itself lives in eemacs::core) ─────────────────────

using eemacs::core::ProjectFile;
using eemacs::core::TreeNode;
/// The project on disk (the folder eemacs-gui opened),
/// or null for the bench's sample tree. Set once, before the model is made.
inline std::shared_ptr<const eemacs::core::Project> g_project;   // replaced on rescan (UI thread only)
[[nodiscard]] inline std::span<const TreeNode> project_tree() noexcept {
    return g_project ? g_project->tree() : eemacs::core::sample_project();
}
[[nodiscard]] inline std::vector<ProjectFile> project_files() { return eemacs::core::files_of(project_tree()); }
/// project_tree() indices of the rows on screen (closed directories hide their children).
[[nodiscard]] inline std::vector<int> visible_tree(const Model& m) {
    // filtering: the matching files and the folders above them; otherwise what's open
    if (m.tree_filter && !m.tree_filter->query.empty()) return eemacs::core::filter_tree(project_tree(), m.tree_filter->query).rows;
    return eemacs::core::visible_rows(project_tree(), m.tree_open);
}
/// The panel's filter: start it (shows the panel), a key while typing (false:
/// not the filter's key), and stop.
void start_tree_filter(Model& m);
[[nodiscard]] bool tree_filter_key(Model& m, const mayag::KeyEvent& k);
[[nodiscard]] bool tree_filter_text(Model& m, std::string_view text);
void stop_tree_filter(Model& m);
/// The panel widget for the frame.
/// The sample buffer's problems that are still there (a reverted or edited line's
/// problem is gone). Keep the result in a variable: problem searches point into it.
[[nodiscard]] std::vector<eemacs::core::SampleProblem> problems_now(const Model& m);
[[nodiscard]] Sidebar sidebar_of(const Model& m);
/// The folder of the project panel under a point of the window (a file's: the one it is in); nullopt beside the panel.
[[nodiscard]] std::optional<std::string> folder_at(const Model& m, mayag::Vec2 at);
/// SidebarRow{i} clicked: a directory opens / closes, a file opens in the selected pane.
void activate_tree(Model& m, int row);
/// The project panel has the keys (a row of it was clicked, and nothing it asked is up).
[[nodiscard]] bool tree_has_keys(const Model& m) noexcept;
/// Ctrl+Shift+E: the project panel is shown and has the keys (on the open file's row); again, the file has them back.
void focus_files_panel(Model& m);
/// The project panel scrolls to `file`, if its folders are open.
void show_in_tree(Model& m, const std::string& file);
/// The project panel has the keys and `k` is one of its own (arrows, Enter, Tab, F2, Delete, a letter).
[[nodiscard]] bool tree_owns_key(const Model& m, const mayag::KeyEvent& k) noexcept;
/// The right-click menu for project panel row `row` (empty if out of range).
[[nodiscard]] std::vector<menu::Entry> tree_menu_entries(const Model& m, int row);

/// Set by the window app (not tests / snapshots): show the chooser at launch.
inline bool g_first_run = false;
/// Set by `eemacs-gui --emacs`: start in Emacs Mode.
inline bool g_start_emacs = false;
/// Set by `--beginner`: start in the beginner setup whatever the file says.
inline bool g_start_beginner = false;
/// The config folder (custom.el, init.el); empty = don't read or write (tests, snapshots).
inline std::string g_config_path;
/// init.el's run, when startup already ran it (before the command line's
/// files, as Emacs does); load_settings takes it instead of running it again.
inline std::optional<eemacs::core::InitResult> g_init_result;

/// The settings this model is in, as file keys.
[[nodiscard]] eemacs::core::Config settings_snapshot(const Model& m);
/// Apply a saved config; false if it holds no saved setup (a first run).
bool restore_settings(Model& m, const eemacs::core::Config& c);
/// The open tabs saved in custom.el (if any) become this launch's tabs.
void restore_tabs(Model& m, const eemacs::core::Config& c);
/// Read custom.el then scan init.el in g_config_path; true if a setup was saved.
bool load_settings(Model& m);
/// Write custom.el if anything changed since the last write.
void persist_settings(const Model& m);

/// A menu as the widget sees it, plus what each entry does.
struct MenuSpec {
    std::vector<menu::Entry>            entries;
    std::vector<std::optional<Command>> actions;   // parallel to entries
};

inline constexpr std::array<std::string_view, 6> kMenuTitles{"File", "Edit", "Options", "Buffers", "Tools", "Help"};
inline constexpr std::array<std::string_view, 6> kBeginnerMenuTitles{"File", "Edit", "View", "Go", "Tools", "Help"};
[[nodiscard]] std::span<const std::string_view> menu_titles(const Model& m) noexcept;

[[nodiscard]] MenuSpec menu_spec(const Model& m, MenuId id);
[[nodiscard]] MenuSpec context_spec(const Model& m);
/// The entries of the menu Lisp has open.
[[nodiscard]] std::vector<menu::Entry> lisp_menu_entries(const Model& m);


struct MagitSuffix {
    std::string_view   key, description, flag;
    std::optional<int> argument;   // index into Model::magit_args
};
struct MagitGroup { std::string_view heading; std::vector<MagitSuffix> suffixes; };
[[nodiscard]] const std::vector<MagitGroup>& magit_groups();

[[nodiscard]] const std::vector<CompletionItem>& corfu_items();


/// The minibuffer's current candidates.
[[nodiscard]] std::vector<Candidate> candidates(const Model& m);

} // namespace eemacs::app
