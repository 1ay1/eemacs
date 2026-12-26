#pragma once
// Frame › WindowTree › Window › TextArea › StickyLines
//
// Sticky scroll: the lines that open the function and the blocks the top of
// the view is inside stay pinned there while the code under them scrolls, so
// "where am I?" is always on screen. Which lines they are is core's to say
// (core/scopes.hpp: read from the indentation alone); the engine colours
// them, though they are never on screen.
//
// A click on a pinned line goes to it (`target::StickyLine`).

#include <vector>

#include <eemacs/core/display.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct StickyLines {
    WindowId                        window{};
    Look                            look{};
    const Text*                     text = nullptr;
    const eemacs::core::DisplayMap* display = nullptr;
    std::vector<int>                lines;       // outermost first
    float                           width = 0;   // the text column's
    float                           text_x = 0;  // where column 0 is in it
    mayag::var::Token               ground = face::bg_window;

    /// The lines that open the blocks `line` is nested in, outermost first.
    [[nodiscard]] static std::vector<int> scopes(const Text& t, int line, int tab);
    /// The lines pinned over a view whose first row shows line `first`, at
    /// most `most`: each has scrolled under the rows pinned before it.
    [[nodiscard]] static std::vector<int> of(const Text& t, int first, int tab, int most);

    /// The edge under `rows` pinned rows, `w` wide: a hairline and the shade it casts.
    static void edge(std::vector<Node>& layers, float w, float y);

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
