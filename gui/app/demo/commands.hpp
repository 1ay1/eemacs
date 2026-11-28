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
    describe_mouse, about,
};

struct CommandInfo {
    Command          id;
    std::string_view name;
    std::string_view keys;
    std::string_view doc;
};

[[nodiscard]] std::span<const CommandInfo> commands() noexcept;
[[nodiscard]] const CommandInfo& info(Command c) noexcept;

/// A menu as the widget sees it, plus what each entry does.
struct MenuSpec {
    std::vector<menu::Entry>            entries;
    std::vector<std::optional<Command>> actions;   // parallel to entries
};

inline constexpr std::array<std::string_view, 6> kMenuTitles{"File", "Edit", "Options", "Buffers", "Tools", "Help"};

[[nodiscard]] MenuSpec menu_spec(const Model& m, MenuId id);
[[nodiscard]] MenuSpec context_spec(const Model& m);

struct KeyBinding {
    std::string_view       key;
    std::string_view       description;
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
