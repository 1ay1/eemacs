#pragma once
// demo — commands, and the menus / key tables / popups that name them.

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "demo/model.hpp"

namespace demo {

enum class Command : std::uint8_t {
    find_file, save_buffer, kill_buffer, switch_buffer, quit,
    undo, redo, cut, copy, paste, mark_whole_buffer,
    split_below, split_right, delete_window, delete_other_windows, other_window, balance_windows,
    load_theme, next_theme, toggle_line_numbers, toggle_hl_line, toggle_scroll_bar,
    toggle_tab_line, toggle_header_line, toggle_indent_guides, toggle_sideline,
    magit_status, complete_at_point, eldoc, record_macro, execute_command, new_tab, close_tab,
    describe_mouse, about, toggle_profile, welcome, settings, open_config, choose_setup,
};

/// Where a command lives for someone who doesn't know Emacs: the palette
/// groups by it, in this order.
enum class Category : std::uint8_t { file, edit, view, window, tabs, code, git, appearance, help };
[[nodiscard]] std::string_view category_name(Category c) noexcept;

/// Every command has TWO names. Beginners see `title` / `summary` and the
/// platform's shortcut; Emacs users see the Lisp symbol, its docstring and
/// Emacs key notation. Search always matches both, so either crowd finds it.
struct CommandInfo {
    Command          id;
    std::string_view name;      // Lisp symbol:   "split-window-right"
    std::string_view keys;      // Emacs binding: "C-x 3"
    std::string_view doc;       // Emacs docstring
    std::string_view title;     // "Split Right"
    std::string_view summary;   // "Show a second view beside this one"
    Category         category;
    std::string_view cua;       // platform accelerator after ⌘/Ctrl: "s", "S-p" (shift), "" (none)
};

[[nodiscard]] std::span<const CommandInfo> commands() noexcept;
[[nodiscard]] const CommandInfo& info(Command c) noexcept;

// ── how things are named for the current profile ───────────────────────

enum class KeyStyle : std::uint8_t { emacs, mac, pc };
[[nodiscard]] KeyStyle key_style(const Model& m) noexcept;
[[nodiscard]] inline bool beginner(const Model& m) noexcept { return m.profile == Profile::beginner; }

/// Emacs notation in a style: "C-x C-f" → "⌃X ⌃F" (mac) / "Ctrl+X Ctrl+F" (pc).
[[nodiscard]] std::string pretty_keys(std::string_view emacs, KeyStyle s);
/// A command's shortcut as the profile shows it (the platform one when it has one).
[[nodiscard]] std::string keys_for(const Model& m, Command c);
/// A command's name as the profile shows it.
[[nodiscard]] std::string_view label_for(const Model& m, Command c) noexcept;
/// The command a platform accelerator (⌘S, Ctrl+S) runs, if any.
[[nodiscard]] std::optional<Command> accelerator(const Model& m, const mayag::KeyEvent& k);
/// "ELisp/l" → "Emacs Lisp": a major mode as a beginner would say it.
[[nodiscard]] std::string friendly_mode(std::string_view major);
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
/// PageSetting{index, option} clicked: flip the switch / pick the option.
void apply_setting(Model& m, int index, int option);

/// The first-run chooser: "I'm new to Emacs" (0) / "I know Emacs" (1).
[[nodiscard]] Chooser setup_chooser(const Model& m, int selected);
/// Pick a setup: set the profile, close the chooser, say what changed.
void choose_setup(Model& m, int option);

/// Set by the window app (not tests / snapshots): show the chooser at launch.
inline bool g_first_run = false;
/// Set by `eemacs-gui --emacs`: start in Emacs Mode.
inline bool g_start_emacs = false;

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

struct KeyBinding {
    std::string_view       key;
    std::string_view       description;   // Lisp symbol (Emacs mode)
    std::string_view       title;         // what beginners read
    bool                   prefix = false;
    std::optional<Command> command;
};
[[nodiscard]] std::span<const KeyBinding> c_x_map() noexcept;

struct MagitSuffix {
    std::string_view   key, description, flag;
    std::optional<int> argument;   // index into Model::magit_args
};
struct MagitGroup { std::string_view heading; std::vector<MagitSuffix> suffixes; };
[[nodiscard]] const std::vector<MagitGroup>& magit_groups();

[[nodiscard]] const std::vector<CompletionItem>& corfu_items();

/// Orderless: every space-separated token must occur (case-insensitively).
[[nodiscard]] std::optional<std::vector<int>> orderless(std::string_view text, std::string_view input);

/// The minibuffer's current candidates.
[[nodiscard]] std::vector<Candidate> candidates(const Model& m);

} // namespace demo
