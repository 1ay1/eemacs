#pragma once
// eemacs::core — what each frontend draws for Lisp's frame, decided once.
//
// The engine's Snapshot says what Lisp has (windows, buffers, the minibuffer).
// Turning that into "what this window should look like" involves choices that
// have nothing to do with pixels or terminal cells: the start page is a page,
// which-key's window is a bare utility window, dashboard is an app buffer
// without editing chrome, a buffer's own display-line-numbers and cursor-type
// win, Lisp's split proportions win until a divider is dragged, the
// minibuffer may show in a child frame instead of the echo area. Both the GPU
// frontend (mayag) and the terminal frontend (maya) take them from here, so
// they can't disagree.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/engine_view.hpp>

namespace eemacs::core {

/// eemacs's own pages, drawn by the frontend (Welcome, Settings).
[[nodiscard]] bool is_page(std::string_view buffer) noexcept;

/// How one Lisp window is drawn, frontend-neutral.
struct WindowPlan {
    bool page = false;      // an eemacs page: drawn as a page, no gutter or guides
    bool utility = false;   // an internal " *buffer*" with no mode line (which-key, transient): bare
    bool app = false;       // special-mode (dashboard, magit, help): no editing chrome
    bool trailing = true;   // show trailing whitespace (its Lisp may turn it off)
    /// The buffer's own `display-line-numbers' (nullopt: the frontend's setting).
    std::optional<BufferView::Numbers> numbers;
    /// The buffer's own `cursor-type' (frontend: the Settings cursor style).
    BufferView::Cursor cursor = BufferView::Cursor::frontend;
    /// The breadcrumb's folders: from the project root down, or the parent folder outside it.
    std::vector<std::string> dirs;
    bool in_project = false;   // the file is inside the project (VCS branch applies)
};

/// The plan for window `v` showing buffer `b` (b may be null: nothing known).
[[nodiscard]] WindowPlan plan_window(const WindowView& v, const BufferView* b,
                                     const std::filesystem::path& project_root);

/// The proportions a split's children get from Lisp's sizes (columns side by
/// side, lines stacked; stacked windows count `chrome_rows` more for the
/// frontend's own tab line and breadcrumbs that Lisp doesn't know about).
/// Empty when Lisp didn't say.
[[nodiscard]] std::vector<float> lisp_split_weights(const Layout& split, float chrome_rows);

/// Which proportions a split keeps: Lisp's when they changed since it last
/// sent them (or the split is new), else the split's own (a dragged divider).
/// The same shares of another total are no change (the frame was resized, or
/// a pane's minimap came and took columns: each window got its part of the
/// new room, and a divider that had been dragged went back to the middle).
/// Lisp's new sizes being the ones it was `asked` for after a drag change
/// nothing either: the divider stays where it was let go, not a cell off.
[[nodiscard]] std::vector<float> choose_split_weights(const std::vector<float>& lisp,
                                                      const std::vector<float>* prev_lisp,
                                                      const std::vector<float>* prev_weights,
                                                      const std::vector<float>* asked = nullptr);
/// B is A's shares of another total, to the whole cell (or A itself).
[[nodiscard]] bool same_split_shares(const std::vector<float>& a, const std::vector<float>& b) noexcept;

/// A divider was dragged: the whole cells each of Lisp's windows gets so
/// they stand as the panes do (`lisp`: lisp_split_weights as last sent,
/// `weights`: the split's own now). Empty when there is nothing to say, or a
/// window would be left with no cell.
[[nodiscard]] std::vector<int> lisp_pane_cells(const std::vector<float>& lisp, const std::vector<float>& weights,
                                               float chrome_rows);

/// Where the minibuffer's content shows.
enum class MinibufferPlace : std::uint8_t { none, echo_lines, echo_native, child_frame, hidden };
[[nodiscard]] MinibufferPlace minibuffer_place(const Snapshot& s) noexcept;

} // namespace eemacs::core
