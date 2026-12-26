#pragma once
// Frame › WindowTree
//
// Emacs's window tree: leaves are Windows, internal nodes are Splits.
//
//     WindowNode ::= Window | Split
//     Split      ::= { axis, [WindowNode], weights }
//
// `row` splits lay children side by side with a draggable Divider between
// them; `column` splits stack them (the mode lines separate). Weights are
// flex ratios (flex-basis 0), so dragging changes proportions, and a
// terminal resize keeps them.
//
// The tree is a value: `WindowNode` holds a `std::variant`, `Split` holds a
// `std::vector<WindowNode>` (complete-type rules allow the recursion). The
// algebra the program needs to drive it — find, map, resize — is here too.

#include <functional>
#include <optional>
#include <variant>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/widgets/frame/window_tree/divider/divider.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/window.hpp>

namespace eemacs::tui {

struct WindowNode;

struct Split {
    SplitId                 id{};
    Axis                    axis = Axis::row;
    std::vector<WindowNode> children;
    std::vector<float>      weights;   // one per child; missing ⇒ 1
};

struct WindowNode {
    std::variant<Window, Split> node;
};

struct WindowTree : widget {
    WindowNode  root{};
    Interaction ix{};

    [[nodiscard]] Element view() const;
};

// ── tree algebra ─────────────────────────────────────────────────────────

/// Pre-order walk over every window.
void for_each_window(const WindowNode& n, const std::function<void(const Window&)>& f);
void for_each_window(WindowNode& n, const std::function<void(Window&)>& f);

[[nodiscard]] Window*       find_window(WindowNode& n, WindowId id) noexcept;
[[nodiscard]] const Window* find_window(const WindowNode& n, WindowId id) noexcept;
[[nodiscard]] Split*        find_split(WindowNode& n, SplitId id) noexcept;

/// The split (and child index) that a window's mode line separates from
/// the next stacked sibling — what dragging that mode line resizes.
struct Seam { SplitId split; int index; };
[[nodiscard]] std::optional<Seam> seam_below(const WindowNode& n, WindowId id) noexcept;

/// Move the seam between child `i` and `i+1` of `split` by `cells`, given
/// the split's extent along its axis. Weights stay positive and each side
/// keeps at least `min_cells`.
void nudge(Split& split, int i, int cells, int extent, int min_cells = 6) noexcept;

/// Replace window `id` by a split of itself and `fresh` (C-x 2 / C-x 3).
bool split_window(WindowNode& root, WindowId id, Axis axis, Window fresh, SplitId sid);
/// Remove window `id`; a split left with one child collapses into it.
bool delete_window(WindowNode& root, WindowId id);

} // namespace eemacs::tui
