#pragma once
// Frame › WindowTree › Window › WebView
//
// A web page, drawn from what its tab's process says is on it (a WebScene:
// lisp/web/web-paint.el): boxes, text and pictures in the page's own
// coordinates, with what scrolls, sticks and is fixed said rather than worked
// out. So the page scrolls here, at once, without asking the tab.

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <mayag/core/cursor.hpp>
#include <mayag/core/font_family.hpp>
#include <mayag/core/scroll_state.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

/// One thing to draw; `n` are its numbers by their place in the operation
/// (web-paint.el lists them; a string's place holds 0).
struct WebOp {
    enum class Kind : std::uint8_t {
        canvas, rect, border, text, image, gradient, shadow, clip, scroll, fixed, sticky, shift, opacity, pop, svg, caret, line, mask
    };
    Kind                                          kind{};
    std::array<double, 17>                        n{};
    std::string                                   text, family;
    std::vector<std::pair<std::uint32_t, float>>  stops;     // a gradient's
    std::uint64_t                                 picture = 0;   // what an image or svg shows, by the app's own name for it
    float                                         under = 1;     // how light what is under a picture is, 0 to 1
};

struct WebScene {
    float              width = 0, height = 0;   // all there is to scroll over
    std::vector<WebOp> ops;
};

/// Where the page and the boxes in it are scrolled to, by scroll id (0: the page).
using WebScrolls = std::map<int, mayag::Vec2>;

/// Browsers mix a see-through colour with what is under it as the numbers are
/// written (sRGB); the window mixes light. The alpha with which `over`, `a` of
/// it, comes out over `under` as the browsers' would (both 0 to 1).
[[nodiscard]] float seen_alpha(float a, float over, float under);

/// A scroll bar's thumb in `pane` for `all` scrolled to `at`: (where, how long); nothing when all fits.
[[nodiscard]] mayag::Vec2 web_thumb(float pane, float all, float at);

/// The deepest thing at `at` (in the pane) that can still scroll by `delta`.
struct WebScroller { int id = 0; mayag::Vec2 most{}; };
[[nodiscard]] WebScroller web_scroller_at(const WebScene& s, const WebScrolls& scrolls, mayag::Vec2 pane, mayag::Vec2 at, mayag::Vec2 delta);

struct WebView {
    WindowId                        window{};
    Look                            look{};
    bool                            selected = false;
    std::shared_ptr<const WebScene> scene;
    WebScrolls                      scrolls;
    mayag::Vec2                     pane{};      // its size, as last laid out, in the page's own pixels
    float                           zoom = 1.0f; // how many of the window's a page's pixel is
    mayag::CursorShape              shape = mayag::CursorShape::arrow;
    float                           glow = 1.0f; // how lit the caret of the field typed in is (view() says, as it blinks)
    std::string                     status;      // said in its bottom left corner: where the link under the pointer leads
    /// A picture's texture (0: not here yet), and the face for a CSS font-family.
    std::function<std::uint32_t(const WebOp&)>              texture;
    std::function<mayag::FontFamily(std::string_view)>      face;
    /// Where the baseline of a line of text is under its top: (face, size, line height).
    std::function<float(mayag::FontFamily, float, float)>   baseline;
    std::shared_ptr<mayag::ScrollState>                     scroll;   // the window's: layout measures the pane into it

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
