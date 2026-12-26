#pragma once
// eemacs::core — a window layout, frontend-neutral: the split tree each
// workspace tab shows, with which file every window shows and which window
// is selected. Frontends convert their own window trees to and from it;
// custom.el remembers one per tab, as Lisp:
//
//   (row (2 1) (window "text_area.cpp" t :point (27 18) :top 21) (column (1 1) (window "README.md") (window "*scratch*")))
//
// row = side by side, column = stacked; the list after it is the children's
// weights. `t` marks the selected window; :point and :top (where the cursor
// is and the first line shown) are written when not at the start, :tabs (the
// pane's tab line: a list of file names, or nil for none) when known; all
// optional when read.

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/config.hpp>
#include <eemacs/core/settings.hpp>

namespace eemacs::core {

struct LayoutNode {
    enum class Kind : unsigned char { window, row, column };
    Kind                    kind = Kind::window;
    std::string             buffer;            // windows: the buffer shown
    bool                    selected = false;  // windows: the selected one
    std::vector<float>      weights;           // splits: one per child (missing = 1)
    std::vector<LayoutNode> children;          // splits
    int                     line = 0, col = 0; // windows: point (0-based line, code-point column)
    int                     top = 0;           // windows: the first line shown
    /// windows: the pane's own tab line (its open files, in order); empty = no tab
    /// line; nullopt = not recorded (an older file: the frontend's default)
    std::optional<std::vector<std::string>> tabs;

    [[nodiscard]] static LayoutNode window(std::string buffer, bool selected = false) {
        return {Kind::window, std::move(buffer), selected, {}, {}, 0, 0, 0, std::nullopt};
    }
    [[nodiscard]] int windows() const noexcept;
    friend bool operator==(const LayoutNode&, const LayoutNode&) = default;
};

[[nodiscard]] std::string layout_to_lisp(const LayoutNode& n);
/// nullopt for anything that isn't a well-formed layout (an empty split, an
/// unknown head, a window without a buffer name).
[[nodiscard]] std::optional<LayoutNode> layout_from_lisp(std::string_view lisp);

/// Each tab's layout in custom.el (eemacs-gui-tab-layouts / eemacs-tui-tab-layouts),
/// parallel to the saved tab names; nullopt entries (a tab never shown) are nil.
[[nodiscard]] std::string_view layouts_symbol(Frontend f) noexcept;
void save_layouts(Config& c, std::span<const std::optional<LayoutNode>> layouts, Frontend f);
[[nodiscard]] std::vector<std::optional<LayoutNode>> restore_layouts(const Config& c, Frontend f);

} // namespace eemacs::core
