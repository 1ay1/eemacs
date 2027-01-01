#pragma once
// Frame › WindowTree › Window › Pages
//
// A PDF as its pages, one under another. Pages are drawn for the size they are
// shown at by a process of the program's (app/editor/pdf.hpp); until one comes
// it is a white sheet, or what was drawn for another size. Their words can be
// selected, found and followed. Beside them, when it is open: PagesPanel.
//
// Targets: `TextArea{window}`, `DocLink`, `PagesMark` and `PagesField` `{window, link(page, index)}`, `PagesInk{window, what}`, `PagesEdge{window}`, `PaneAct`.

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <mayag/core/text_edit.hpp>
#include <mayag/mayag.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct PageLink { mayag::Rect at{}; int page = -1; float y = 0; std::string to{}; };   // to a page (0-based) of the document, or an address
/// A page's letters and where they stand, in points from its top left.
struct PageWords {
    std::string              text;
    std::vector<std::size_t> starts;   // of each character in `text`
    std::vector<mayag::Rect> boxes;    // and its box
    std::vector<PageLink>    links;
};
struct PageHeading { int depth = 0, page = -1; float y = 0; bool open = false; std::string title{}; };   // of the outline, in order: what is under one comes after it, deeper
struct PageMark { int index = 0, kind = 0; mayag::Rect at{}; std::uint32_t ink = 0; std::string note{}, by{}; };
/// A place to fill in. kind: 1 a box to tick, 2 one of several, 3 text, 4 a choice.
struct PageField { int id = 0, kind = 0; mayag::Rect at{}; bool on = false, fixed = false, lines = false, secret = false; std::string says{}; std::vector<std::string> choices{}; bool fresh = false; };   // fresh: what it says isn't on the page's picture yet
struct PageFind { int page = 0, nth = 0; std::string says{}; };   // a find: which of its page's, and the words around it

struct PagesState {
    enum class Panel : std::uint8_t { none, outline, thumbs, marks, finds, about };
    enum class Side : std::uint8_t { one, two, cover };   // pages beside each other; cover: the first alone
    std::string              file, why;     // why: it can't be shown
    std::vector<mayag::Vec2> sizes;         // of each page, in points
    std::vector<double>      above;         // the points of the rows above each row
    struct Shot { std::uint32_t handle = 0; int w = 0, h = 0, look = 0; };
    std::map<int, Shot>      shots, thumbs;
    std::map<int, std::shared_ptr<const PageWords>> words;
    float                    zoom = 0;      // pixels in a point; 0: as wide as the pane, or `whole`
    bool                     whole = false; // a page fits the pane
    Side                     side = Side::one;
    bool                     single = false;   // a row at a time, the one with page `at`
    int                      at = 0;
    int                      turns = 0;     // quarters to the right
    bool                     dark = false;
    /// A letter of the document: its page, and which of the page's.
    using Spot = std::pair<int, int>;
    std::optional<Spot>      from, to;      // what is selected
    std::string              find;          // what is searched for, in small letters
    std::optional<Spot>      found;         // the one gone to: its page, and which of the finds there
    /// A page, and how far down it in points; top: that is the pane's top, exactly.
    struct Place { int page = 0; float y = 0; bool top = false; };
    std::optional<Place>     go;            // to be shown
    std::vector<Place>       back, ahead;   // where links and headings were followed from

    Panel                    panel = Panel::none, last = Panel::none;   // last: the one shown when it was closed
    std::optional<bool>      chosen;        // the reader opened the panel, or closed it; nullopt: neither, for this file
    float                    panel_w = 232;
    std::optional<float>     edge;          // its width when a drag of its edge began
    std::shared_ptr<mayag::ScrollState> panel_scroll = std::make_shared<mayag::ScrollState>();
    int                      panel_at = -1; // the row last brought into sight
    std::vector<PageHeading> outline;
    std::vector<std::string> labels;        // the pages' own numbers (i, ii, 1); empty: 1, 2, 3
    std::map<int, std::vector<PageMark>> marks;   // of the pages looked at so far
    std::map<int, std::vector<PageField>> fields;
    /// Where the link rested on leads: that part of its page, shown beside the link.
    struct Peek { std::uint32_t link = 0; int page = 0; float y = 0; Shot shot{}; };
    std::optional<Peek>      peek;
    bool                     inks = false;  // the popup at the selection shows: ways to mark it
    std::optional<std::pair<int, mayag::Vec2>> pressed;   // where on a page the menu was opened: a note goes there
    bool                     boxing = false;   // the next drag picks `box`
    std::optional<std::pair<int, mayag::Rect>> box;   // a part of a page to copy as a picture, in its points
    mayag::Vec2              box_from{};    // where its drag began
    /// The field the keys go to, which of its page's, and what is typed so far; seen: its window had the keys.
    struct Filling { int page = 0, index = 0; mayag::TextEditState text{}; bool seen = false; std::string was{}; };   // was: what it said when the keys came
    std::optional<Filling>   filling;
    std::vector<std::pair<std::string, std::string>> about;   // what is known of the document, a name and a value; no name: a file attached to it
    std::vector<PageFind>    finds;
    std::string              finds_for;

    void resize(std::vector<mayag::Vec2> s);
    void relay();                           // the rows, after `side` or `turns` changed
    [[nodiscard]] int look() const noexcept { return turns * 2 + (dark ? 1 : 0); }
    [[nodiscard]] mayag::Vec2 shown(int page) const noexcept { const auto& z = sizes[static_cast<std::size_t>(page)]; return turns % 2 != 0 ? mayag::Vec2{z.y, z.x} : z; }
    [[nodiscard]] int row(int page) const noexcept { return side == Side::one ? page : side == Side::two ? page / 2 : (page + 1) / 2; }
    [[nodiscard]] int first(int row) const noexcept { return side == Side::one ? row : side == Side::two ? row * 2 : row == 0 ? 0 : row * 2 - 1; }
    [[nodiscard]] int last_of(int row) const noexcept { const int n = static_cast<int>(sizes.size()), next = first(row + 1); return (next < n ? next : n) - 1; }
    [[nodiscard]] std::string label(int page) const;
};

struct Pages {
    static constexpr float kGap = 12, kPad = 16, kBarH = 36, kLeast = 0.1f, kMost = 12.0f;
    static constexpr mayag::Vec2 kPeek{420, 220};   // what a link leads to, beside it
    static constexpr std::array<std::uint32_t, 5> kInks{0xFFD400, 0x7BD94A, 0x5AB8FF, 0xFF7AB6, 0xFF9A3C};   // to mark with
    enum Mark : std::uint8_t { underline = kInks.size(), strike, note, copy };   // PagesInk's `what`, after the colours

    WindowId                            window{};
    Look                                look{};
    std::shared_ptr<mayag::ScrollState> scroll;
    std::shared_ptr<PagesState>         state;
    bool                                active = true;

    [[nodiscard]] Node view(const Ctx& c) const;

    /// Pixels in a point.
    [[nodiscard]] static float scale(const PagesState& s, mayag::Vec2 pane) noexcept;
    [[nodiscard]] static mayag::Rect place(const PagesState& s, mayag::Vec2 pane, int page) noexcept;
    [[nodiscard]] static int row_at(const PagesState& s, mayag::Vec2 pane, float y) noexcept;
    /// How tall it all is; scroll there, and no further than that.
    [[nodiscard]] static float tall(const PagesState& s, mayag::Vec2 pane) noexcept;
    static void put(const PagesState& s, mayag::ScrollState& scroll, mayag::Vec2 to) noexcept;
    /// The first and the last page any of which is in sight.
    [[nodiscard]] static std::pair<int, int> seen(const PagesState& s, mayag::Vec2 pane, float top) noexcept;
    /// The page at, or nearest to, `at` (from the content's top left).
    [[nodiscard]] static int page_at(const PagesState& s, mayag::Vec2 pane, mayag::Vec2 at) noexcept;
    /// A page's own rectangle where it is on the page as turned, and a point back.
    [[nodiscard]] static mayag::Rect turned(const mayag::Rect& r, mayag::Vec2 size, int turns) noexcept;
    [[nodiscard]] static mayag::Vec2 unturned(mayag::Vec2 p, mayag::Vec2 size, int turns) noexcept;
    /// `s.go`, done; where the pane is; go somewhere, to come back from.
    static void arrive(PagesState& s, mayag::ScrollState& scroll) noexcept;
    [[nodiscard]] static PagesState::Place here(const PagesState& s, const mayag::ScrollState& scroll) noexcept;
    /// The line being read: a little under the pane's top.
    [[nodiscard]] static PagesState::Place line(const PagesState& s, const mayag::ScrollState& scroll) noexcept;
    static void jump(PagesState& s, const mayag::ScrollState& scroll, PagesState::Place to);
    static void travel(PagesState& s, const mayag::ScrollState& scroll, bool back);
    /// The scale by `change`d state, with what is at `under` (from the pane's corner) left where it is.
    template <class F> static void rescale(PagesState& s, mayag::ScrollState& scroll, mayag::Vec2 under, F change) {
        const mayag::Vec2 pane = scroll.viewport, at{scroll.offset.x + under.x, scroll.offset.y + under.y};
        const int page = page_at(s, pane, at);
        const mayag::Rect was = place(s, pane, page);
        const mayag::Vec2 part{(at.x - was.origin.x) / (was.size.x > 1 ? was.size.x : 1), (at.y - was.origin.y) / (was.size.y > 1 ? was.size.y : 1)};
        change();
        s.at = page;
        const mayag::Rect is = place(s, pane, page);
        put(s, scroll, {is.origin.x + part.x * is.size.x - under.x, is.origin.y + part.y * is.size.y - under.y});
    }
    /// The letter nearest to `at` (from the content's top left); nullopt where there is none.
    [[nodiscard]] static std::optional<PagesState::Spot> letter(const PagesState& s, mayag::Vec2 pane, mayag::Vec2 at);
    [[nodiscard]] static std::string selected(const PagesState& s);
    /// Select the word at `at`.
    static void pick_word(PagesState& s, PagesState::Spot at);
    static void pick_line(PagesState& s, PagesState::Spot at);
    /// The boxes of a page's letters [a, b), one for each line of them.
    [[nodiscard]] static std::vector<mayag::Rect> lines(const PageWords& w, int a, int b);
    /// Where in the text being typed `at` (from the field's corner) is.
    [[nodiscard]] static std::size_t typed_at(const Ctx& c, const Look& l, const PageField& f, const mayag::TextEditState& t, float k, mayag::Vec2 at);
    [[nodiscard]] static std::uint32_t link(int page, int index) noexcept { return static_cast<std::uint32_t>(page) << 12 | static_cast<std::uint32_t>(index); }
};

} // namespace eemacs::gui
