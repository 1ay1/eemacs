#pragma once
// Frame › WindowTree › Window › PagesPanel
//
// Beside a PDF's pages: its outline, small pictures of its pages, what is
// marked in it, what was found, or what is known of it. Only the rows in sight are built.
//
// Targets: `PagesRow{window, row}`, `PagesFold{window, heading}`, `PagesGround{window}`, `PaneAct`.

#include <memory>
#include <utility>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/pages/pages.hpp>

namespace eemacs::gui {

struct PagesPanel {
    static constexpr float kLeast = 150, kMost = 520, kThumb = 132;   // kThumb: the longer side of a page's picture

    WindowId                    window{};
    Look                        look{};
    std::shared_ptr<PagesState> state;
    int                         at = 0;   // the page being read

    [[nodiscard]] Node view(const Ctx& c) const;

    /// The page being read: the one a little under the pane's top.
    [[nodiscard]] static int page(const PagesState& s, const mayag::ScrollState& scroll) noexcept;
    [[nodiscard]] static float row_height(PagesState::Panel p) noexcept;
    /// The headings not folded away.
    [[nodiscard]] static std::vector<int> headings(const PagesState& s);
    /// The heading page `at` is under; -1: before the first.
    [[nodiscard]] static int section(const PagesState& s, int at) noexcept;
    /// The chapter `at` is in: a heading of the first level that has several; -1: before the first.
    [[nodiscard]] static int chapter(const PagesState& s, PagesState::Place at) noexcept;
    /// The chapter after it (by 1), or its own beginning, or from there the one before; -1: none.
    [[nodiscard]] static int chapter_by(const PagesState& s, PagesState::Place at, int by) noexcept;
    /// Every mark: its page, and which of the page's.
    [[nodiscard]] static std::vector<std::pair<int, int>> marks(const PagesState& s);
    [[nodiscard]] static int rows(const PagesState& s);
    /// The first and the last row in sight.
    [[nodiscard]] static std::pair<int, int> seen(const PagesState& s, float tall);
    /// Bring the row that stands for page `at` into sight, once each time it changes.
    static void follow(PagesState& s, int at);
    [[nodiscard]] static mayag::Vec2 thumb(const PagesState& s, int page) noexcept;
};

} // namespace eemacs::gui
