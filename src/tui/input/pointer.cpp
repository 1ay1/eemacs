// eemacs::tui — Pointer gesture machine (see pointer.hpp).

#include <eemacs/tui/input/pointer.hpp>

#include <cstdlib>

#include <maya/core/hit.hpp>

namespace eemacs::tui {

namespace {

[[nodiscard]] constexpr Mods mods_of(const maya::Modifiers& m) noexcept {
    return {.shift = m.shift, .ctrl = m.ctrl, .alt = m.alt};
}

[[nodiscard]] constexpr std::optional<Button> button_of(maya::MouseButton b) noexcept {
    switch (b) {
        case maya::MouseButton::Left:   return Button::left;
        case maya::MouseButton::Middle: return Button::middle;
        case maya::MouseButton::Right:  return Button::right;
        default:                        return std::nullopt;
    }
}

[[nodiscard]] bool same_target(const std::optional<Hit>& a, const std::optional<Hit>& b) noexcept {
    if (a.has_value() != b.has_value()) return false;
    return !a || same(a->target, b->target);
}

} // namespace

std::optional<Hit> resolve_painted(Cell c) {
    const auto& regions = maya::detail::hit_regions();
    for (auto it = regions.rbegin(); it != regions.rend(); ++it) {
        if (!it->contains(c.x, c.y)) continue;
        if (auto t = decode(it->id))
            return Hit{*t, {c.x - it->x, c.y - it->y}, {it->w, it->h}};
    }
    return std::nullopt;
}

Gestures Pointer::feed(const maya::MouseEvent& ev, Clock::time_point now, Resolver resolve) {
    Gestures out;
    const Cell cell{ev.x.value - 1, ev.y.value - 1};   // SGR is 1-based
    pos_ = cell;
    const Mods mods = mods_of(ev.mods);

    // ── wheel ────────────────────────────────────────────────────────────
    switch (ev.button) {
        case maya::MouseButton::ScrollUp:
            out.push_back(gesture::Wheel{resolve(cell), 0, -1, mods}); return out;
        case maya::MouseButton::ScrollDown:
            out.push_back(gesture::Wheel{resolve(cell), 0, +1, mods}); return out;
        case maya::MouseButton::ScrollLeft:
            out.push_back(gesture::Wheel{resolve(cell), -1, 0, mods}); return out;
        case maya::MouseButton::ScrollRight:
            out.push_back(gesture::Wheel{resolve(cell), +1, 0, mods}); return out;
        default: break;
    }

    const auto under = resolve(cell);

    switch (ev.kind) {
    case maya::MouseEventKind::Press: {
        const auto btn = button_of(ev.button);
        if (!btn || !under) { press_.reset(); return out; }
        int count = 1;
        if (last_ && last_->button == *btn && last_->cell == cell &&
            now - last_->when <= kMultiClick)
            count = last_->count % 3 + 1;
        last_ = LastPress{cell, *btn, now, count};
        press_ = Held{*under, cell, *btn, mods, count};
        out.push_back(gesture::Press{*under, *btn, mods, count});
        return out;
    }

    case maya::MouseEventKind::Move: {
        if (press_) {
            // Motion while held is a captured drag: addressed to the origin.
            const auto phase = press_->moved ? gesture::Phase::move : gesture::Phase::begin;
            if (cell == press_->from && !press_->moved) return out;   // jitter on the press cell
            press_->moved = true;
            out.push_back(gesture::Drag{press_->at, press_->from, cell, under,
                                        press_->button, press_->mods, phase, press_->count});
            return out;
        }
        if (!same_target(hover_, under)) {
            hover_ = under;
            out.push_back(gesture::Hover{under});
        } else {
            hover_ = under;   // same target, fresh local coordinates
        }
        return out;
    }

    case maya::MouseEventKind::Release: {
        if (!press_) return out;
        const Held held = *press_;
        press_.reset();
        if (held.moved) {
            out.push_back(gesture::Drag{held.at, held.from, cell, under, held.button,
                                        held.mods, gesture::Phase::end, held.count});
        } else if (under && same(under->target, held.at.target)) {
            out.push_back(gesture::Click{*under, held.button, held.mods, held.count});
        }
        if (!same_target(hover_, under)) {
            hover_ = under;
            out.push_back(gesture::Hover{under});
        }
        return out;
    }
    }
    return out;
}

Shape Pointer::shape() const noexcept {
    if (press_) {   // captured: the origin decides, wherever the pointer is
        const Shape s = shape_for(press_->at.target);
        return s == Shape::grab && press_->moved ? Shape::grabbing : s;
    }
    return hover_ ? shape_for(hover_->target) : Shape::default_;
}

std::string_view css_name(Shape s) noexcept {
    switch (s) {
        case Shape::default_:   return "default";
        case Shape::pointer:    return "pointer";
        case Shape::text:       return "text";
        case Shape::col_resize: return "col-resize";
        case Shape::row_resize: return "row-resize";
        case Shape::grab:       return "grab";
        case Shape::grabbing:   return "grabbing";
    }
    return "default";
}

namespace {
struct ShapeOf {
    Shape operator()(const target::TextArea&)   const { return Shape::text; }
    Shape operator()(const target::Minibuffer&) const { return Shape::text; }
    Shape operator()(const target::Divider& d)  const {
        return d.axis == Axis::row ? Shape::col_resize : Shape::row_resize;
    }
    Shape operator()(const target::ModeLine&)   const { return Shape::row_resize; }
    Shape operator()(const target::ScrollBar&)  const { return Shape::grab; }
    Shape operator()(const target::EchoArea&)   const { return Shape::default_; }
    Shape operator()(const target::HostChip&)   const { return Shape::pointer; }
    Shape operator()(const target::Gutter&)     const { return Shape::default_; }
    Shape operator()(const target::Split&)      const { return Shape::default_; }
    Shape operator()(const target::Tooltip&)    const { return Shape::default_; }
    Shape operator()(const auto&)               const { return Shape::pointer; }
};
} // namespace

Shape shape_for(const Target& t) noexcept { return std::visit(ShapeOf{}, t); }

} // namespace eemacs::tui
