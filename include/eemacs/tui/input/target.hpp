#pragma once
// eemacs::tui — mouse targets.
//
// Every clickable thing on screen is one alternative of the sum type
// `Target`. A widget tags the box it paints with `| region(target::X{..})`;
// maya records the box's ABSOLUTE painted rect in its per-frame hit registry
// during paint, so resolving a mouse event is correct by construction — the
// rect came from the same layout pass that put the pixels there.
//
// maya's registry speaks `HitId` (a uint64). `encode`/`decode` are a
// generic, compile-time-checked isomorphism between `Target` and HitId:
//
//     HitId = (alternative index + 1) << 56  |  packed payload fields
//
// The payload is packed field by field with C++26 structured-binding packs,
// so adding an alternative is one struct and one line in the variant —
// no hand-written bit twiddling, and `static_assert`s below prove the
// round trip for every alternative at compile time. The "+1" keeps 0 free:
// maya reserves HitId 0 for "not a hit target".

#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

#include <maya/core/hit.hpp>
#include <maya/dsl.hpp>

#include <eemacs/tui/core/geometry.hpp>

namespace eemacs::tui {

enum class MenuId : std::uint8_t {};
inline constexpr MenuId kContextMenu{0xFF};
inline constexpr MenuId kLispMenu{0xFC};      // a menu Lisp built (menu bar / context-menu-mode)
inline constexpr MenuId kTreeMenu{0xFE};      // right-click on a project-panel row
inline constexpr MenuId kChangeMenu{0xFD};    // right-click on a gutter change mark

/// Mode-line segments that react to the mouse.
enum class ModeSeg : std::uint8_t {
    badge, modified, buffer, position, vc, major_mode, minor_modes, encoding, eol, diagnostics,
};

namespace target {
// ── frame chrome ──────────────────────────────────────────────────────────
struct MenuTitle       { MenuId menu; };
struct MenuItem        { MenuId menu; std::uint8_t item; };
struct Tab             { std::uint8_t index; };
struct TabClose        { std::uint8_t index; };
struct TabNew          {};
struct SidebarRow      { std::uint16_t index; };   // a row in the project panel
struct SidebarFilter   {};                         // the panel's header / filter line
// ── windows ───────────────────────────────────────────────────────────────
struct BufferTab       { WindowId window; std::uint8_t index; };
struct BufferTabClose  { WindowId window; std::uint8_t index; };
struct PreviewButton   { WindowId window; };      // Preview, or Text in one
struct HeaderCrumb     { WindowId window; std::uint8_t index; };
struct PageAction      { WindowId window; std::uint8_t index; };   // a command row on a start page
struct PageRecent      { WindowId window; std::uint8_t index; };   // a recent-file row
struct PageSetting     { WindowId window; std::uint8_t index; std::uint16_t option; };   // a settings control (a theme is one of hundreds)
struct PageTab         { WindowId window; std::uint8_t index; };   // a tab on the Settings page
struct ChooserOption   { std::uint8_t index; };   // a card in a centred chooser
struct TextArea        { WindowId window; };
struct Gutter          { WindowId window; };
struct ScrollBar       { WindowId window; };
struct ModeLine        { WindowId window; };      // the bar itself: drag = resize
struct ModeLineSeg     { WindowId window; ModeSeg seg; };
struct Divider         { SplitId split; std::uint8_t index; Axis axis; }; // between child index and index+1
struct Split           { SplitId split; };  // the split's box; resolves only between children
// ── echo area ─────────────────────────────────────────────────────────────
struct EchoArea        {};
struct HostChip        {};      // the server the project is on
struct Minibuffer      {};
struct Candidate       { std::uint16_t index; };
// ── popups ────────────────────────────────────────────────────────────────
struct PopupItem       { std::uint16_t index; };
struct WhichKeyEntry   { std::uint16_t index; };
struct TransientSuffix { std::uint16_t index; };
struct Tooltip         {};
struct Palette         {};   // the command palette's panel (a press outside it closes it)
struct FormatLinePart  { WindowId window; std::uint8_t line; };   // Lisp's line: 0 mode, 1 header, 2 tab
} // namespace target

using Target = std::variant<
    target::MenuTitle, target::MenuItem, target::Tab, target::TabClose, target::TabNew,
    target::BufferTab, target::BufferTabClose, target::HeaderCrumb, target::TextArea,
    target::Gutter, target::ScrollBar, target::ModeLine, target::ModeLineSeg,
    target::Divider, target::Split, target::EchoArea, target::HostChip, target::Minibuffer, target::Candidate,
    target::PopupItem, target::WhichKeyEntry, target::TransientSuffix, target::Tooltip,
    target::SidebarRow, target::PageAction, target::PageRecent, target::PageSetting, target::ChooserOption,
    target::Palette, target::SidebarFilter, target::PageTab, target::FormatLinePart, target::PreviewButton>;

// ── the isomorphism ───────────────────────────────────────────────────────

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
    if constexpr (std::is_enum_v<T>)
        return static_cast<T>(static_cast<std::underlying_type_t<T>>(b));
    else return static_cast<T>(b);
}

inline constexpr int kTagShift = 56;
inline constexpr std::uint64_t kPayloadMask = (std::uint64_t{1} << kTagShift) - 1;

/// A payload is an aggregate of integral/enum fields that fits in 56 bits.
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
template <class... Ts> struct all_payloads<std::variant<Ts...>>
    : std::bool_constant<(Payload<Ts> && ...)> {};
static_assert(all_payloads<Target>::value,
              "every Target alternative must be a small aggregate of integral/enum fields");
static_assert(std::variant_size_v<Target> < 255, "tag must fit in 8 bits");

template <std::size_t... I>
[[nodiscard]] constexpr std::optional<Target> decode_at(std::size_t tag, std::uint64_t bits,
                                                        std::index_sequence<I...>) noexcept {
    std::optional<Target> out;
    (void)((tag == I ? (out.emplace(std::in_place_index<I>,
                                    unpack<std::variant_alternative_t<I, Target>>(bits)), true)
                     : false) || ...);
    return out;
}

} // namespace target_detail

[[nodiscard]] constexpr maya::HitId encode(const Target& t) noexcept {
    const auto tag = static_cast<std::uint64_t>(t.index() + 1);
    const auto payload = std::visit([](const auto& p) { return target_detail::pack(p); }, t);
    return (tag << target_detail::kTagShift) | (payload & target_detail::kPayloadMask);
}

[[nodiscard]] constexpr std::optional<Target> decode(maya::HitId id) noexcept {
    const auto tag = static_cast<std::size_t>(id >> target_detail::kTagShift);
    if (tag == 0 || tag > std::variant_size_v<Target>) return std::nullopt;
    return target_detail::decode_at(tag - 1, id & target_detail::kPayloadMask,
                                    std::make_index_sequence<std::variant_size_v<Target>>{});
}

/// Structural equality on targets (variant== needs operator== per alternative;
/// this compares through the encoding instead, which is total and exact).
[[nodiscard]] constexpr bool same(const Target& a, const Target& b) noexcept {
    return encode(a) == encode(b);
}

/// `box | region(target::Tab{3})` — tag a box as a hit target.
[[nodiscard]] inline maya::dsl::RHit region(const Target& t) { return maya::dsl::hit(encode(t)); }

/// Projection: the payload if `t` is alternative `T`.
template <class T>
[[nodiscard]] constexpr std::optional<T> as(const std::optional<Target>& t) noexcept {
    if (t) if (const auto* p = std::get_if<T>(&*t)) return *p;
    return std::nullopt;
}

// Proof of the round trip, for every alternative, at compile time.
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
static_assert(!decode(0).has_value(), "HitId 0 must stay 'no target'");
} // namespace target_detail

} // namespace eemacs::tui
