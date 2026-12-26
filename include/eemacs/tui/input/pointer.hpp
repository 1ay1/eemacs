#pragma once
// eemacs::tui — Pointer: raw mouse reports in, typed gestures out.
//
// The terminal reports press / release / motion / wheel at cell
// coordinates. An editor wants GESTURES: "double-click on the text area at
// (12, 4)", "drag the divider of split 3 from x=40 to x=52", "wheel over
// window 2". Pointer is the pure, value-typed state machine that does the
// translation. It lives in the program's model; widgets never see raw
// MouseEvents.
//
//   * Resolution  — every gesture carries the Target under the pointer
//                   AND the pointer's position LOCAL to that target's
//                   painted rect, read from maya's hit registry.
//   * Capture     — a press captures its target: every motion until the
//                   release is a Drag addressed to the ORIGIN target, even
//                   when the pointer leaves it (dragging a divider or
//                   extending a selection past the window edge just works).
//   * Multi-click — press count 1/2/3 within kMultiClick on the same cell
//                   (word / line selection, open-on-double-click).
//   * Hover       — with hover reporting enabled, a Hover gesture fires
//                   only when the target under the pointer CHANGES.
//   * Shape       — shape_for(target) names the OSC 22 pointer shape
//                   (text I-beam over text, col-resize over a divider…),
//                   which modern terminals (kitty, foot, WezTerm, Ghostty)
//                   render as the real OS cursor.
//
// Time and hit resolution are parameters, not globals, so the machine is
// testable without a terminal.

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <variant>

#include <maya/terminal/input.hpp>

#include <eemacs/core/vocabulary.hpp>

#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

using Clock = std::chrono::steady_clock;

enum class Button : std::uint8_t { left, middle, right };

struct Mods {
    bool shift = false, ctrl = false, alt = false;
    constexpr bool operator==(const Mods&) const = default;
};

/// 0-based absolute cell.
struct Cell {
    int x = 0, y = 0;
    constexpr bool operator==(const Cell&) const = default;
};

/// A target under the pointer, with the pointer's position inside the
/// target's painted rect and that rect's size.
struct Hit {
    Target target;
    Cell   local;   // relative to the target's top-left
    Extent size;    // the target's painted size
};

namespace gesture {
enum class Phase : std::uint8_t { begin, move, end };

struct Press {                 // button went down (down-mouse-N)
    Hit    at;
    Button button;
    Mods   mods;
    int    count;              // 1 = single, 2 = double, 3 = triple
};
struct Click {                 // released on the press target without dragging (mouse-N)
    Hit    at;
    Button button;
    Mods   mods;
    int    count;
};
struct Drag {                  // captured motion (drag-mouse-N)
    Hit                origin; // target + local cell of the press
    Cell               from;   // absolute cell of the press
    Cell               to;     // absolute cell now
    std::optional<Hit> over;   // what is under the pointer now
    Button             button;
    Mods               mods;
    Phase              phase;
    int                count;  // the press count that started it (drag-select by word)
    [[nodiscard]] constexpr int dx() const noexcept { return to.x - from.x; }
    [[nodiscard]] constexpr int dy() const noexcept { return to.y - from.y; }
    /// Pointer position in the ORIGIN target's coordinate space (may be
    /// outside its rect — that is what capture is for).
    [[nodiscard]] constexpr Cell origin_local() const noexcept {
        return {origin.local.x + dx(), origin.local.y + dy()};
    }
};
struct Wheel {                 // wheel-up/down/left/right
    std::optional<Hit> over;
    int  dx = 0, dy = 0;       // +dy = towards the end of the buffer
    Mods mods;
};
struct Hover {                 // the target under the pointer changed
    std::optional<Hit> over;
};
} // namespace gesture

using Gesture = std::variant<gesture::Press, gesture::Click, gesture::Drag,
                             gesture::Wheel, gesture::Hover>;

/// At most two gestures come out of one report (e.g. a release that ends
/// a drag also re-resolves hover).
using Gestures = eemacs::core::inplace_vector<Gesture, 2>;

/// Resolve an absolute cell to the topmost target painted there.
using Resolver = eemacs::core::function_ref<std::optional<Hit>(Cell) const>;

/// The resolver that reads maya's per-frame hit registry (the last frame
/// painted). This is what a running program uses.
[[nodiscard]] std::optional<Hit> resolve_painted(Cell c);

/// OSC 22 pointer-shape names (CSS cursor names; kitty/foot/WezTerm/Ghostty).
enum class Shape : std::uint8_t { default_, pointer, text, col_resize, row_resize, grab, grabbing };
[[nodiscard]] std::string_view css_name(Shape s) noexcept;
[[nodiscard]] Shape shape_for(const Target& t) noexcept;

class Pointer {
public:
    static constexpr auto kMultiClick = std::chrono::milliseconds{420};

    [[nodiscard]] Gestures feed(const maya::MouseEvent& ev, Clock::time_point now,
                                Resolver resolve = Resolver{resolve_painted});

    /// Target currently under the pointer (for hover highlights).
    [[nodiscard]] const std::optional<Hit>& hovered() const noexcept { return hover_; }
    /// The pointer shape the terminal should show right now.
    [[nodiscard]] Shape shape() const noexcept;
    /// Is a captured drag in progress?
    [[nodiscard]] bool dragging() const noexcept { return press_ && press_->moved; }
    [[nodiscard]] std::optional<Target> captured() const noexcept {
        if (press_) return press_->at.target;
        return std::nullopt;
    }
    [[nodiscard]] Cell position() const noexcept { return pos_; }

    /// Projection helper: `p.hovering<target::Tab>()`.
    template <class T>
    [[nodiscard]] std::optional<T> hovering() const noexcept {
        if (hover_) if (const auto* t = std::get_if<T>(&hover_->target)) return *t;
        return std::nullopt;
    }

private:
    struct Held {
        Hit    at;
        Cell   from;
        Button button;
        Mods   mods;
        int    count;
        bool   moved = false;
    };
    struct LastPress {
        Cell               cell;
        Button             button;
        Clock::time_point  when;
        int                count;
    };

    std::optional<Held>      press_;
    std::optional<LastPress> last_;
    std::optional<Hit>       hover_;
    Cell                     pos_{};
};

} // namespace eemacs::tui
