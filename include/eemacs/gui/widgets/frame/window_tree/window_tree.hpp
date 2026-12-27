#pragma once
// Frame › WindowTree
//
// Emacs's window tree: leaves are Windows, internal nodes are Splits.
//
//     WindowNode ::= Window | Split
//     Split      ::= { axis, [WindowNode], weights, extent }
//
// `row` splits lay children side by side with a draggable Divider between
// them; `column` splits stack them (mode lines separate). Weights are flex
// ratios on a zero basis, so drags change proportions and resizes keep them.
// `extent` is a measurement cell: layout records the split's rect there, so
// update() can turn a drag's pixel travel into a weight change exactly.

#include <functional>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/divider/divider.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/window.hpp>

namespace eemacs::gui {

struct WindowNode;

struct Split {
    SplitId                        id{};
    Axis                           axis = Axis::row;
    std::vector<WindowNode>        children;
    std::vector<float>             weights;   // one per child; missing ⇒ 1
    std::vector<float>             lisp_weights;   // the sizes Lisp last gave its children (empty: none)
    std::vector<float>             asked;          // the sizes Lisp was asked for after a drag, until it answers
    std::shared_ptr<mayag::Tracked> extent = std::make_shared<mayag::Tracked>();
};

struct WindowNode {
    std::variant<Window, Split> node;
};

struct WindowTree {
    WindowNode root{};
    Look       look{};

    [[nodiscard]] Node view(const Ctx& c) const;
};

// ── tree algebra ─────────────────────────────────────────────────────────
void for_each_window(const WindowNode& n, const std::function<void(const Window&)>& f);
void for_each_window(WindowNode& n, const std::function<void(Window&)>& f);
[[nodiscard]] Window*       find_window(WindowNode& n, WindowId id) noexcept;
[[nodiscard]] const Window* find_window(const WindowNode& n, WindowId id) noexcept;
[[nodiscard]] Split*        find_split(WindowNode& n, SplitId id) noexcept;

/// The split (and child index) whose seam lies under a window's mode line.
struct Seam { SplitId split; int index; };
[[nodiscard]] std::optional<Seam> seam_below(const WindowNode& n, WindowId id) noexcept;

/// Move the seam between child i and i+1 by `px`, given the split's extent
/// along its axis. Each side keeps at least `min_px`.
void nudge(Split& split, int i, float px, float extent, float min_px = 120.0f) noexcept;
/// Equalize a split's children (double-click a divider: balance-windows).
void balance(Split& split) noexcept;

bool split_window(WindowNode& root, WindowId id, Axis axis, Window fresh, SplitId sid);
bool delete_window(WindowNode& root, WindowId id);

} // namespace eemacs::gui
