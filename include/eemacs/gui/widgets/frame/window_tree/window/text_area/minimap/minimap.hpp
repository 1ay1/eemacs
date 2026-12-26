#pragma once
// Frame › WindowTree › Window › TextArea › Minimap
//
// The file from far away, beside the text: every line a row of small bars in
// its syntax colours, problems, changes, what is selected and every match of
// a search marked on their lines, and a slider over the part the window shows. A press or a drag puts the middle of the view there.
//
// It is ONE canvas node that owns its bars (never a node a word): a file of
// any length costs the rows that fit, and the node is built again only when
// one of those lines changed.

#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>

namespace eemacs::gui {

struct Minimap {
    WindowId                       window{};
    Look                           look{};
    const Text*                    text = nullptr;
    double                         top = 0;     // the view's first line (and how far into it)
    double                         rows = 0;    // lines the view shows
    float                          height_px = 0;
    int                            tab = 4;
    int                            point_line = -1;   // the cursor's line, marked (-1: none)
    const std::vector<Diagnostic>* diagnostics = nullptr;
    const std::vector<FringeAt>*   changes = nullptr;
    const eemacs::core::Overlays*  decorations = nullptr;   // a search's matches, marked where they are
    int                            sel_first = -1, sel_last = -1;   // the lines of what is selected (-1: nothing)

    static constexpr float kWidth = 96.0f;   // of the whole strip
    static constexpr float kRow = 3.0f;      // a line: a 2 px bar and the gap under it
    static constexpr float kCell = 1.2f;     // a column

    [[nodiscard]] Node view(const Ctx& c) const;

    /// The first line the map draws (fractional): a file longer than the map
    /// moves through it as the view moves through the file.
    [[nodiscard]] static double first_line(int lines, double top, double rows, float height) noexcept;
    /// The view's first line that puts its middle at map-local `y`.
    [[nodiscard]] static double top_for(float y, int lines, double rows, float height) noexcept;
};

} // namespace eemacs::gui
