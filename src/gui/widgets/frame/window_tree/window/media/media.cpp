#include <eemacs/gui/widgets/frame/window_tree/window/media/media.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/media/media_panel/media_panel.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/media/time_line/time_line.hpp>

namespace eemacs::gui {

namespace {

using mayag::Rect;
using mayag::Vec2;
using Is = eemacs::media::Now::Is;
using Kind = eemacs::media::Track::Kind;

[[nodiscard]] std::string times(double speed) {
    char b[16];
    std::snprintf(b, sizeof b, "%.2f", speed);
    std::string s(b);
    while (s.ends_with('0')) s.pop_back();
    if (s.ends_with('.')) s.pop_back();
    return s + "\u00d7";
}
/// "A — B — C", of those there are.
[[nodiscard]] std::string joined(std::initializer_list<std::string> of, std::string_view between) {
    std::string out;
    for (const auto& s : of) if (!s.empty()) out += (out.empty() ? "" : std::string(between)) + s;
    return out;
}

} // namespace

double Media::clock() noexcept { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

float Media::larger(bool whole, Vec2 pane) noexcept { return whole ? std::clamp(pane.y / 1000, 1.0f, 2.0f) : 1.0f; }
Rect Media::bar(Vec2 pane, bool whole) noexcept {
    const float k = larger(whole, pane), h = std::round(kBarH * k), m = std::round(kMargin * k);
    const float w = std::round(std::min(pane.x - 2 * m, std::max(920.0f * k, pane.x * 0.5f)));
    return {std::round((pane.x - w) / 2), std::round(pane.y - h - m), w, h};
}
Rect Media::line(Vec2 pane, bool whole) noexcept {
    const Rect b = bar(pane, whole);
    const float k = larger(whole, pane);
    return {b.origin.x + kPad * k, b.origin.y, std::max(1.0f, b.size.x - 2 * kPad * k), kLineH * k};
}
Vec2 Media::fit(const eemacs::media::Now& n, Vec2 pane, bool fill) noexcept {
    if (n.w <= 0 || n.h <= 0 || pane.x <= 0 || pane.y <= 0) return {};
    const auto w = static_cast<float>(n.w), h = static_cast<float>(n.h);
    if (n.film()) {
        const float k = fill ? std::max(pane.x / w, pane.y / h) : std::min(pane.x / w, pane.y / h);
        return {std::max(1.0f, std::round(w * k)), std::max(1.0f, std::round(h * k))};
    }
    // a song's cover: over its words and the bar
    const float side = std::clamp(std::min(pane.x - 48, pane.y - kBarH - 190), 0.0f, 340.0f), k = side / std::max(w, h);
    return side < 48 ? Vec2{} : Vec2{std::round(w * k), std::round(h * k)};
}
std::optional<double> Media::moment(const MediaState& s, Vec2 pane) noexcept {
    if (s.now->length <= 0) return std::nullopt;
    if (s.hold == MediaState::Hold::line) return s.held;
    if (!s.over || s.hold != MediaState::Hold::none) return std::nullopt;
    // (its ends are as easy to hit as the rest: the bar's own edge counts as them)
    const Rect l = line(pane, s.whole), b = bar(pane, s.whole);
    if (s.over->x < b.origin.x || s.over->x > b.right() || s.over->y < l.origin.y || s.over->y > l.bottom()) return std::nullopt;
    return std::clamp((s.over->x - l.origin.x) / l.size.x, 0.0f, 1.0f) * s.now->length;
}
bool Media::bar_shown(const MediaState& s, Vec2 pane, double time) noexcept {
    return !s.now->film() || !s.now->playing() || s.hold != MediaState::Hold::none || s.panel != MediaState::Panel::none || time - s.moved < kRest || (s.over && bar(pane, s.whole).contains(*s.over));
}

Node Media::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::Align;
    using mayag::Justify;
    const Look& l = look;
    const auto& s = *state;
    const auto& n = *s.now;
    const Vec2 pane = s.whole ? c.size : scroll->viewport;
    const bool film = n.film(), open = n.is == Is::open;
    // a film is in the dark, whatever the theme
    const mayag::Color<mayag::Srgb> ground = film ? mayag::rgb8(0, 0, 0) : mayag::Color<mayag::Srgb>(active ? face::bg_window : face::bg_window_dim);
    std::vector<Node> layers;

    // ── the picture, or the song's page ──
    const Vec2 fits = fit(n, pane, s.fill);
    const auto line_of = [&](std::string words, float size, auto ink, mayag::FontWeight heavy) {
        return (text_owned(std::move(words)) | font(size) | weight(heavy) | fg(ink) | ellipsis | shrink() | min_size(0, 0)).build();
    };
    std::vector<Node> page;
    if (n.is == Is::missing || n.is == Is::failed) {
        page.push_back(line_of(n.is == Is::missing ? "This needs mpv, which isn\u2019t installed" : "This can\u2019t be played", l.ui + 2, face::fg_default, mayag::FontWeight::semi_bold));
        page.push_back(line_of(n.is == Is::missing ? "Install mpv, then open the file again" : n.why, l.ui, face::fg_dim, mayag::FontWeight::regular));
        page.push_back(Chip{.look = l, .target = Target{target::PaneAct{window, Do::media_outside}}, .height = 30, .pad_x = 12, .label = "Open in the System\u2019s Player"}
                           .view(c, (text<"Open in the System\u2019s Player"> | font(l.ui) | fg(face::fg_accent)).build()));
    } else if (n.is == Is::opening) {
        page.push_back((text_owned("Opening " + s.name + "\u2026") | font(l.ui) | fg(face::fg_dim) | ellipsis | shrink() | min_size(0, 0) | starting(opacity(0.0f)) | transition()).build());
    } else if (film) {
        // (in its own place, not the page's: one that fills the pane reaches past its edges)
        if (s.picture != 0 && fits.x > 0) layers.push_back((image(s.picture) | size(fits.x, fits.y) | absolute(std::round((pane.x - fits.x) / 2), std::round((pane.y - fits.y) / 2))).build());
    } else if (open) {
        if (s.picture != 0 && fits.x > 0) page.push_back((image(s.picture) | size(fits.x, fits.y) | radius(corner(8))).build());
        else if (pane.y > 330) page.push_back((h(mayag::dsl::icon(c, Icon::volume, 56, mayag::Color<mayag::Srgb>(face::fg_faint))) | center | size(150, 150) | radius(corner(16)) |
                                               bg(face::fade(face::fg_default, 0.05f))).build());
        page.push_back((box() | size(1, 8)).build());
        page.push_back(line_of(n.title.empty() ? s.name : n.title, l.ui + 7, face::fg_default, mayag::FontWeight::semi_bold));
        if (const auto whose = joined({n.artist, n.album, n.date.substr(0, 4)}, " \u2014 "); !whose.empty()) page.push_back(line_of(whose, l.ui + 1, face::fg_dim, mayag::FontWeight::regular));
        if (!n.words.empty()) page.push_back(line_of(n.words, l.ui + 3, face::fg_accent, mayag::FontWeight::regular));
    }
    const double time = clock();
    const bool shown = open && pane.x >= 200 && pane.y >= 120 && bar_shown(s, pane, time);
    const float below = film || !open ? 0.0f : kBarH + kMargin;
    auto stage = v(node((v_list(std::move(page), 8) | align(Align::center) | justify(Justify::center) | size(mayag::pct(100), mayag::px(std::max(1.0f, pane.y - below)))).build())) |
                 size(mayag::pct(100), mayag::pct(100)) | clip | on(Target{target::TextArea{window}}) | cursor(film && open && !shown ? mayag::CursorShape::none : mayag::CursorShape::arrow);
    if (scroll != nullptr) layers.push_back((std::move(stage) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical)).build());   // (it measures the pane)
    else layers.push_back(std::move(stage).build());

    // ── waiting for more of it ──
    if (open && n.waiting) layers.push_back((h(node((text<"Loading\u2026"> | font(l.ui) | fg(face::fg_default)).build())) | pad(8, 14) | radius(corner(10)) | sheet::popup |
                                             absolute(std::round(pane.x / 2 - 44), std::round(pane.y / 2 - 16))).build());

    // ── what a key did, for a moment ──
    if (!s.said.empty() && time - s.said_at < kSaid)
        layers.push_back((h(node((text_owned(s.said) | font((l.ui + 3) * larger(s.whole, pane)) | weight(mayag::FontWeight::semi_bold) | fg(face::fg_default)).build())) | pad(8, 14) | radius(corner(10)) |
                          sheet::popup | absolute(24, s.whole && shown ? 20 + 50 * larger(true, pane) : 20.0f)).build());

    if (!open || pane.x < 200 || pane.y < 120) {
        return (z(std::move(layers)) | grow() | min_size(0, 0) | clip | bg(ground) | role(mayag::a11y::Role::group) | label("player")).build();
    }

    // ── the bar ──
    const Rect b = bar(pane, s.whole), tl = line(pane, s.whole);
    const float k = larger(s.whole, pane), side = std::round(30 * k);
    const auto under = moment(s, pane);
    const auto button = [&](Icon i, Do what, std::string_view tip, std::string_view keys, bool can = true, float glyph = 15) {
        return IconButton{.icon = i, .glyph = glyph * k, .box = {side, side}, .ink = face::fg_default, .target = Target{target::PaneAct{window, what}}, .tip = std::string(tip), .keys = std::string(keys), .enabled = can}.view(c);
    };
    const auto word = [&](std::string says, Do what, std::string_view tip, std::string_view keys) {
        return Chip{.look = l, .target = Target{target::PaneAct{window, what}}, .tip = std::string(tip), .keys = std::string(keys), .height = 28 * k, .pad_x = 6 * k, .label = std::string(tip)}
            .view(c, (text_owned(std::move(says)) | font((l.ui_small + 0.5f) * k) | fg(face::fg_default)).build());
    };
    if (shown) {
        const bool wide = b.size.x >= 560 * k, some = b.size.x >= 360 * k, beside = !s.before.empty() || !s.after.empty();
        std::vector<Node> cells;
        if (beside && some) cells.push_back(button(Icon::previous, Do::media_before, s.before.empty() ? "This is the first in its folder" : "The One Before", "P", !s.before.empty()));
        cells.push_back(button(n.playing() ? Icon::pause : Icon::play, Do::media_play, n.playing() ? "Pause" : n.ended ? "Play Again" : "Play", "Space", true, 18));
        if (beside && some) cells.push_back(button(Icon::next, Do::media_after, s.after.empty() ? "This is the last in its folder" : "The Next One", "N", !s.after.empty()));
        if (n.chosen(Kind::sound) != nullptr) {
            cells.push_back(button(n.muted || n.volume <= 0 ? Icon::volume_off : Icon::volume, Do::media_mute, n.muted ? "Sound On" : "Sound Off", "M"));
            if (wide) {
                const float w = kLoudW * k, tall = 3 * k, dot = 9 * k, loud = n.muted ? 0.0f : static_cast<float>(std::clamp(n.volume / 100, 0.0, 1.0)) * w;
                std::vector<Node> dial;
                dial.push_back((box() | size(w, tall) | radius(tall / 2) | bg(face::fade(face::fg_default, 0.22f)) | absolute(0, (side - tall) / 2)).build());
                dial.push_back((box() | size(loud, tall) | radius(tall / 2) | bg(face::fg_default) | absolute(0, (side - tall) / 2)).build());
                dial.push_back((box() | size(dot, dot) | radius(dot / 2) | bg(face::fg_default) | absolute(std::clamp(loud - dot / 2, 0.0f, w - dot), (side - dot) / 2)).build());
                cells.push_back((z(std::move(dial)) | size(w, side) | pointer_cursor | on(Target{target::MediaPart{window, 1}}) | role(mayag::a11y::Role::slider) |
                                 label("Volume: " + std::to_string(static_cast<int>(std::lround(n.volume))) + "%")).build());
                cells.push_back((box() | size(6 * k, 1)).build());
            }
        }
        const double at = s.hold == MediaState::Hold::line ? s.held : n.at;
        if (some) cells.push_back(word(eemacs::media::clock(at, n.length) + " / " + (s.left ? "\u2212" + eemacs::media::clock(n.length - at, n.length) : eemacs::media::clock(n.length)), Do::media_left,
                                       s.left ? "Show the Whole Length" : "Show What Is Left", "T"));
        cells.push_back((box() | grow(1)).build());
        if (wide && !n.chapters.empty()) {   // the chapter it is in
            const auto it = std::ranges::find_if(n.chapters.rbegin(), n.chapters.rend(), [&](const auto& ch) { return ch.at <= at + 0.01; });
            if (it != n.chapters.rend() && !it->title.empty()) cells.push_back((h(node(word(it->title, Do::media_chapters, "Chapters", "PgUp PgDn"))) | shrink() | min_size(0, 0) | clip).build());
        }
        if (std::ranges::any_of(n.tracks, [](const auto& t) { return t.kind == Kind::words; }) || film)
            cells.push_back(IconButton{.icon = Icon::captions, .glyph = 16 * k, .box = {side, side}, .ink = n.chosen(Kind::words) != nullptr ? face::fg_accent : face::fg_default,
                                       .target = Target{target::PaneAct{window, Do::media_words}}, .tip = "Subtitles", .keys = "V"}.view(c));
        if (some) cells.push_back(word(times(n.speed), Do::media_speed, "Speed", "[ ]"));
        cells.push_back(button(Icon::more, Do::media_more, "More", ""));
        cells.push_back(button(s.whole ? Icon::minimize : Icon::maximize, Do::media_whole, s.whole ? "Leave the Whole Screen" : "The Whole Screen", "F"));
        std::vector<Node> parts;
        parts.push_back((h(node(TimeLine{.window = window, .look = l, .state = &s, .size = tl.size, .under = under}.view(c))) | absolute(kPad * k, 0)).build());
        parts.push_back((h_list(std::move(cells), 2) | align(Align::center) | size(b.size.x - 16 * k, 32 * k) | absolute(8 * k, 39 * k)).build());
        layers.push_back((z(std::move(parts)) | size(b.size.x, b.size.y) | radius(corner(14 * k)) | sheet::popup | absolute(b.origin.x, b.origin.y) | on(Target{target::MediaPart{window, 2}}) | role(mayag::a11y::Role::group) |
                          label("Playing") | starting(opacity(0.0f)) | transition()).build());
        // with nothing else on the screen: what it is that plays
        if (s.whole)
            layers.push_back((h(node(line_of(n.title.empty() ? s.name : n.title, (l.ui + 3) * k, face::fg_default, mayag::FontWeight::semi_bold))) | pad(8 * k, 14 * k) | radius(corner(12 * k)) | sheet::popup |
                              max_size(std::max(200.0f, pane.x - 48), 60 * k) | absolute(24, 20) | starting(opacity(0.0f)) | transition()).build());
        // the moment under the pointer: its time, its chapter, and how it looks
        if (under && n.seekable && (s.panel == MediaState::Panel::none || s.hold == MediaState::Hold::line)) {
            std::string says = eemacs::media::clock(*under, n.length);
            for (const auto& ch : n.chapters) if (ch.at <= *under && !ch.title.empty()) says = eemacs::media::clock(*under, n.length) + "  " + ch.title;
            const bool look_there = film && s.peek_size.x > 0;
            const float w = look_there ? s.peek_size.x + 8 : 120.0f * k, h_ = (look_there ? s.peek_size.y + 6 : 0.0f) + 26 * k;
            const float at_x = tl.origin.x + static_cast<float>(*under / std::max(n.length, 0.001)) * tl.size.x, x = std::clamp(at_x - w / 2, 6.0f, std::max(6.0f, pane.x - w - 6));
            std::vector<Node> rows;
            // (its room is there before its frame is: nothing jumps, and never the frame of another moment)
            if (look_there) rows.push_back(s.peek != 0 && s.peek_ready ? (image(s.peek) | size(s.peek_size.x, s.peek_size.y) | radius(corner(6))).build()
                                                                       : (box() | size(s.peek_size.x, s.peek_size.y) | radius(corner(6)) | bg(face::fade(face::fg_default, 0.08f))).build());
            rows.push_back((text_owned(std::move(says)) | font((l.ui_small + 0.5f) * k) | fg(face::fg_default) | ellipsis | shrink() | min_size(0, 0)).build());
            layers.push_back((v_list(std::move(rows), 4) | align(Align::center) | justify(Justify::center) | size(w, h_) | pad(4) | radius(corner(8)) | sheet::popup |
                              absolute(std::round(x), std::round(b.origin.y - h_ - 8))).build());
        }
        if (s.panel != MediaState::Panel::none) {
            const Rect box = MediaPanel::place(s, pane);
            layers.push_back((h(node(MediaPanel{.window = window, .look = l, .state = &s, .larger = k, .extent = box.size}.view(c))) | absolute(box.origin.x, box.origin.y) | starting(opacity(0.0f)) | transition()).build());
        }
    }
    // nothing hides the film but a large button while it waits for its first press
    if (film && n.paused && !n.ended && n.at < 0.05 && s.hold == MediaState::Hold::none)
        layers.push_back((h(mayag::dsl::icon(c, Icon::play, 30, mayag::Color<mayag::Srgb>(face::fg_default))) | center | size(76, 76) | radius(38) | sheet::popup | pointer_cursor |
                          on(Target{target::PaneAct{window, Do::media_play}}) | absolute(std::round(pane.x / 2 - 38), std::round(pane.y / 2 - 38)) | role(mayag::a11y::Role::button) | label("Play")).build());
    return (z(std::move(layers)) | grow() | min_size(0, 0) | clip | bg(ground) | role(mayag::a11y::Role::group) |
            label("player")).build();
}

} // namespace eemacs::gui
