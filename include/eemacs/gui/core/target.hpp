#pragma once
// eemacs::gui — mouse targets.
//
// Every interactive node's mayag id IS a typed Target: `| on(target::Tab{3})`
// sets the node id to encode(Target). mayag turns the pointer into gestures
// against the laid-out tree (Clicked{node, count, button, mods}, Pressed,
// Dragged{travel}, Scrolled{delta}, Left{overlay}) and the program decodes
// `g.node` back into a Target and visits it exhaustively. No string ids,
// no hand-kept id tables, no stray hash collisions between widgets.
//
//     node id = (alternative index + 1) << 56 | packed payload fields
//
// Payloads are packed field by field with C++26 structured-binding packs;
// the round trip is proven for every alternative by static_asserts below.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

#include <mayag/mayag.hpp>

#include <eemacs/gui/core/geometry.hpp>

namespace eemacs::gui {

/// Mode-line segments that react to the mouse.
enum class ModeSeg : std::uint8_t {
    badge, state, buffer, position, diagnostics, vc, major_mode, minor_modes, encoding,
};

/// Floating layers, by kind: their overlay ids (a click outside → Left).
enum class Layer : std::uint8_t {
    menu, context_menu, completion, completion_doc, which_key, transient, tooltip, palette, dialog, dropdown,
    drop_zone, drag_ghost,   // a drag in flight: where it would land, and what is dragged (clicks pass through both)
};

/// What the chrome's buttons do (`target::Act`); `arg` is a row or a button.
enum class Do : std::uint8_t {
    files_panel, git_panel, outline_panel, terminal, search, back, forward, new_file, split,
    panel_row, panel_check, panel_button, debug_panel, open_folder, new_terminal,
    ext_select, ext_act, ext_extra,   // the Extensions page: a row, its Install / Remove, its theme or switch
    find_row, find_field, find_toggle, find_replace,   // Find in Project: a row, a field, an option, Replace (a file's row, 0xFFFF: all)
    host,        // the server's name at the left of the bottom bar: what can be done about it
    branch,      // the branch's name over the project panel: switch, or start one
    more_tabs,   // the "+N" beside a pane's tabs (a PaneAct): the open files, to pick from
    pic_out, pic_in, pic_full, pic_fit, pic_text, pic_play,   // the bar over a picture (a PaneAct): smaller, larger, its own size, whole; a drawing's text; a film paused or played
    pic_before, pic_after, pic_left, pic_right, pic_info, pic_save, pic_more, pic_whole, pic_grid, pic_slides,   // ... the pictures beside it; turned; what its file says; kept as it is turned; the rest, as a menu; the whole screen; its folder at a glance; a slideshow paused
    media_play, media_before, media_after, media_mute, media_left, media_chapters, media_words, media_speed, media_more, media_whole, media_outside,   // a player's bar (a PaneAct)
    page_go, preview,   // a PDF's page number: to another (PaneActs); the file beside what it is
    pages_panel, pages_outline, pages_thumbs, pages_marks, pages_finds, pages_about, pages_back, pages_chapter, pages_view,   // a PDF's side panel, what it shows; back from a link; to another chapter; how pages are shown (PaneActs)
    web_back, web_forward, web_reload, web_address, web_reader, web_outside, web_more,   // the browser's bar (a PaneAct)
};

namespace target {
// frame chrome
struct Act             { Do what; std::uint16_t arg; };
struct AppAct          { WindowId window; std::uint8_t index; };   // a button of the bar over an app (0xFF: the rest, as a menu)
struct PaneAct         { WindowId window; Do what; };              // a pane's own button beside its tabs: back, forward, new, split
struct FoldMark        { WindowId window; std::uint32_t line; };   // the arrow beside a line's number
struct BreakAt         { WindowId window; std::uint32_t line; };   // where a line's breakpoint goes
struct ChangeAt        { WindowId window; std::uint32_t line; };   // a line's change bar: a click opens what a right click on the line does
struct DocBody         { WindowId window; };                       // a rendered document's page (doc_page.hpp)
struct DocLink         { WindowId window; std::uint32_t index; };  // a link in it: one of the page's `links`
struct DocFold         { WindowId window; std::uint32_t index; };  // the summary of a <details>
struct DocCheck        { WindowId window; std::uint32_t line; };   // its task's box
struct DocCopy         { WindowId window; std::uint32_t part; };   // a block of code's Copy: which of the page's `parts`
struct MediaPart       { WindowId window; std::uint8_t part; };    // what is held in a player's bar: 0 the time line, 1 how loud, 2 the bar between them, 3 the panel between its rows
struct PagesRow        { WindowId window; std::uint32_t index; };  // a row of a PDF's side panel: a heading, a page, a mark, a find
struct PagesFold       { WindowId window; std::uint32_t index; };  // the arrow before a heading
struct PagesGround     { WindowId window; };                       // the panel around its rows
struct PagesEdge       { WindowId window; };                       // its edge: drag to size it
struct PagesMark       { WindowId window; std::uint32_t index; };  // something marked on a PDF's page
struct PagesField      { WindowId window; std::uint32_t index; };  // a place on it to fill in
struct PagesInk        { WindowId window; std::uint8_t what; };    // the popup at a selection: a way to mark it
struct MediaSet        { WindowId window; std::uint16_t row; std::uint8_t op; };   // a row of a player's panel: 0 itself, 1 less, 2 more, 3 as it was, 8 and up a colour
struct PictureAt       { WindowId window; std::uint32_t index; };  // a small picture of a folder's: which of its files
struct QuickFix        { WindowId window; };                 // the gutter's bulb: fixes offered at the cursor
struct StickyLine      { WindowId window; std::uint32_t line; };   // a scope line pinned at the top of the text
struct Minimap         { WindowId window; };                 // the file from far away: press or drag to go there
struct MenuTitle       { MenuId menu; };
struct MenuItem        { MenuId menu; std::uint8_t item; };
struct CommandSearch   {};                                   // the M-x pill in the menu bar
struct Tab             { std::uint8_t index; };
struct TabClose        { std::uint8_t index; };
struct TabNew          {};
struct SidebarRow      { std::uint16_t index; };             // a row in the project panel
struct SidebarGround   {};                                   // the panel beside its rows: the project's folder
struct SidebarFilter   { std::uint8_t line = 0; };           // the panel's search button (0: opens and closes it) / its filter line (1)
// windows
struct BufferTab       { WindowId window; std::uint8_t index; };
struct BufferTabClose  { WindowId window; std::uint8_t index; };
struct HeaderCrumb     { WindowId window; std::uint8_t index; };
struct TextArea        { WindowId window; };
struct Pane            { WindowId window; };                 // a whole window, tabs to mode line: measured, never hit
struct Cursor          { WindowId window; };                 // anchor for popups at point
struct Gutter          { WindowId window; };
struct ScrollBar       { WindowId window; };
struct SideBar         { WindowId window; };                 // the sideways scroll bar
struct ModeLine        { WindowId window; };                 // drag = resize the stack
struct ModeLineSeg     { WindowId window; ModeSeg seg; };
struct FrameRoot       {};                                   // the windows' area: child frames are placed relative to it
struct FormatLinePart  { WindowId window; std::uint8_t header; std::uint16_t charpos; };   // a clickable part of Lisp's mode/header line
struct PageAction      { WindowId window; std::uint8_t index; };   // a card on a start page
struct PageRecent      { WindowId window; std::uint8_t index; };   // a recent-file row
struct PageSetting     { WindowId window; std::uint8_t index; std::uint16_t option; };   // a settings control (a theme is one of hundreds)
struct PageTab         { WindowId window; std::uint8_t index; };   // a tab on the Settings page
struct Divider         { SplitId split; std::uint8_t index; };
struct PanelEdge       {};                                   // the project panel's inner edge: drag to size it
struct Split           { SplitId split; };                   // measured, never hit
// echo area
struct EchoArea        {};
struct Minibuffer      {};
struct Candidate       { std::uint16_t index; };
struct FindStep        { std::uint8_t step; };               // the find bar: 0 previous, 1 next, 2 close, 3 replace, 4 skip, 5 replace all, 6-9 case / word / regex / select all, 10-11 the find / replace field, 12 show the replace row
// popups
struct Popup           { Layer layer; };                     // the overlay itself
struct Backdrop        {};                                   // beside a centred panel: click = close
struct ChooserOption   { std::uint8_t index; };              // a card in a centred chooser
struct PopupItem       { std::uint16_t index; };
struct WhichKeyEntry   { std::uint16_t index; };
struct TransientSuffix { std::uint16_t index; };
} // namespace target

using Target = std::variant<
    target::MenuTitle, target::MenuItem, target::CommandSearch, target::Tab, target::TabClose,
    target::TabNew, target::BufferTab, target::BufferTabClose, target::HeaderCrumb,
    target::TextArea, target::Cursor, target::Gutter, target::ScrollBar, target::ModeLine,
    target::ModeLineSeg, target::Divider, target::Split, target::EchoArea, target::Minibuffer,
    target::Candidate, target::Popup, target::PopupItem, target::WhichKeyEntry,
    target::TransientSuffix, target::PageAction, target::PageRecent, target::Backdrop,
    target::PageSetting, target::ChooserOption, target::SidebarRow, target::SidebarFilter, target::SidebarGround, target::PageTab,
    target::FormatLinePart, target::FrameRoot, target::FindStep, target::SideBar, target::Act, target::FoldMark, target::BreakAt,
    target::PaneAct, target::AppAct, target::PanelEdge, target::QuickFix, target::StickyLine, target::Minimap, target::Pane, target::ChangeAt,
    target::DocBody, target::DocLink, target::DocFold, target::DocCheck, target::DocCopy,
    target::PagesRow, target::PagesFold, target::PagesGround, target::PagesEdge, target::PagesMark, target::PagesField, target::PagesInk,
    target::MediaPart, target::MediaSet, target::PictureAt>;

namespace target_detail {

template <class T>
concept Field = std::is_integral_v<T> || std::is_enum_v<T>;

template <class T>
[[nodiscard]] constexpr std::uint64_t bits_of(T v) noexcept {
    if constexpr (std::is_enum_v<T>) return static_cast<std::uint64_t>(std::to_underlying(v));
    else return static_cast<std::uint64_t>(static_cast<std::make_unsigned_t<T>>(v));
}
template <class T>
[[nodiscard]] constexpr T from_bits(std::uint64_t b) noexcept {
    if constexpr (std::is_enum_v<T>) return static_cast<T>(static_cast<std::underlying_type_t<T>>(b));
    else return static_cast<T>(b);
}

inline constexpr int kTagShift = 56;
inline constexpr std::uint64_t kPayloadMask = (std::uint64_t{1} << kTagShift) - 1;

template <class T>
concept Payload = std::is_aggregate_v<T> && std::is_default_constructible_v<T> && [] {
    auto [... f] = T{};
    return ((Field<decltype(f)>) && ... && true) && (0 + ... + sizeof(f)) * 8 <= kTagShift;
}();

template <Payload T>
[[nodiscard]] constexpr std::uint64_t pack(const T& t) noexcept {
    auto [... f] = t;
    std::uint64_t out = 0;
    [[maybe_unused]] int shift = 0;
    ((out |= bits_of(f) << shift, shift += 8 * int(sizeof(f))), ...);
    return out;
}
template <Payload T>
[[nodiscard]] constexpr T unpack(std::uint64_t bits) noexcept {
    T t{};
    auto& [... f] = t;
    [[maybe_unused]] int shift = 0;
    ((f = from_bits<std::remove_cvref_t<decltype(f)>>(
          (bits >> shift) & ((std::uint64_t{1} << (8 * sizeof(f))) - 1)),
      shift += 8 * int(sizeof(f))), ...);
    return t;
}

template <class V> struct all_payloads;
template <class... Ts> struct all_payloads<std::variant<Ts...>> : std::bool_constant<(Payload<Ts> && ...)> {};
static_assert(all_payloads<Target>::value, "every Target alternative must be a small integral aggregate");

template <std::size_t... I>
[[nodiscard]] constexpr std::optional<Target> decode_at(std::size_t tag, std::uint64_t bits,
                                                        std::index_sequence<I...>) noexcept {
    std::optional<Target> out;
    (void)((tag == I ? (out.emplace(std::in_place_index<I>, unpack<std::variant_alternative_t<I, Target>>(bits)), true)
               : false) || ...);
    return out;
}

} // namespace target_detail

[[nodiscard]] constexpr std::uint64_t encode(const Target& t) noexcept {
    const auto tag = static_cast<std::uint64_t>(t.index() + 1);
    const auto payload = std::visit([](const auto& p) { return target_detail::pack(p); }, t);
    return (tag << target_detail::kTagShift) | (payload & target_detail::kPayloadMask);
}

[[nodiscard]] constexpr std::optional<Target> decode(std::uint64_t id) noexcept {
    const auto tag = static_cast<std::size_t>(id >> target_detail::kTagShift);
    if (tag == 0 || tag > std::variant_size_v<Target>) return std::nullopt;
    return target_detail::decode_at(tag - 1, id & target_detail::kPayloadMask,
                                    std::make_index_sequence<std::variant_size_v<Target>>{});
}

[[nodiscard]] constexpr bool same(const Target& a, const Target& b) noexcept { return encode(a) == encode(b); }

/// `node | on(target::Tab{3})` — name a node by its typed target.
[[nodiscard]] constexpr mayag::dsl::Id on(const Target& t) { return mayag::dsl::id_of_raw(encode(t)); }

/// Projection: the payload if `t` is alternative `T`.
template <class T>
[[nodiscard]] constexpr std::optional<T> as(const std::optional<Target>& t) noexcept {
    if (t) if (const auto* p = std::get_if<T>(&*t)) return *p;
    return std::nullopt;
}

namespace target_detail {
template <std::size_t... I>
constexpr bool roundtrips(std::index_sequence<I...>) {
    return ((decode(encode(Target{std::in_place_index<I>})).has_value() &&
             decode(encode(Target{std::in_place_index<I>}))->index() == I) && ...);
}
static_assert(roundtrips(std::make_index_sequence<std::variant_size_v<Target>>{}));
static_assert([] {
    constexpr Target t = target::BufferTab{WindowId{513}, 7};
    const auto back = as<target::BufferTab>(decode(encode(t)));
    return back && back->window == WindowId{513} && back->index == 7;
}());
static_assert(!decode(0).has_value(), "id 0 must stay 'unnamed'");
} // namespace target_detail

} // namespace eemacs::gui
