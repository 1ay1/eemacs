#include <eemacs/gui/frame/frame.hpp>

namespace eemacs::gui {

namespace {
template <class... F> struct overloaded : F... { using F::operator()...; };
}

Layer layer_of(const Popup& p) noexcept {
    return std::visit(overloaded{
        [](const Menu& m) { return m.id == kContextMenu || m.id == kTreeMenu || m.id == kChangeMenu ? Layer::context_menu : Layer::menu; },
        [](const CompletionPopup&) { return Layer::completion; },
        [](const WhichKey&) { return Layer::which_key; },
        [](const Transient&) { return Layer::transient; },
        [](const Tooltip&) { return Layer::tooltip; },
        [](const Palette&) { return Layer::palette; },
        [](const Chooser&) { return Layer::dialog; },
        [](const FindBar&) { return Layer::completion_doc; },
    }, p);
}

Node Frame::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    Look l = Look::of(c, *theme, prefs);
    l.plain = plain;

    std::vector<Node> rows;
    if (menu_bar) { MenuBar m = *menu_bar; m.look = l; rows.push_back(m.view(c)); }
    if (tab_bar)  { TabBar t = *tab_bar;   t.look = l; rows.push_back(t.view(c)); }
    {
        WindowTree wt = windows;
        wt.look = l;
        // project panel | windows. Below ~960px the panel would squeeze the
        // code, so it steps aside (the toggle brings it back on a wider window).
        std::vector<Node> body;
        if (sidebar && c.size.x >= 960) {
            Sidebar s = *sidebar;
            s.look = l;
            body.push_back(s.view(c));
        }
        body.push_back((h(node(wt.view(c))) | grow() | min_size(0, 0)).build());
        rows.push_back((h_list(std::move(body)) | grow() | width(pct(100)) | min_size(0, 0) |
                        border(1, face::line_border)).build());
    }
    {
        EchoArea ea = echo;
        ea.look = l;
        if (auto* p = std::get_if<echo::Prompt>(&ea.state)) {
            p->minibuffer.look = l;
            if (p->completions) p->completions->look = l;
        }
        rows.push_back(ea.view(c));
    }

    // Child frames: over the windows' area at Lisp's cell position, below
    // the frame's own popups. A child frame takes no input focus here: its
    // contents are drawn; clicks in it go to its window, as in Emacs.
    int z_ = 10;
    for (const auto& cf : child_frames) {
        Window w = cf.window;
        const float cw = l.cell_w, lh = l.line_h;
        const float bw = static_cast<float>(std::max(0, cf.border));
        Node body = (h(node(w.view(c, l))) | size(static_cast<float>(cf.width) * cw + TextArea::kTextX * 2 + Gutter{.look = l, .numbers = LineNumbers::off}.px_width(),
                                                     static_cast<float>(cf.height) * lh + 4) |
                     clip | bg(face::bg_popup) | border(bw, face::line_strong) | radius(l.radius) |
                     shadow(18, mayag::rgba<0x00000055>))
                        .build();
        mayag::Overlay o{};
        o.id = encode(target::Popup{Layer::tooltip}) ^ (0xC417D000ULL + static_cast<std::uint64_t>(z_));
        o.layer = z_++;
        o.anchor_id = cf.over ? encode(target::TextArea{*cf.over}) : encode(target::FrameRoot{});
        o.placement = mayag::Placement::over_start;
        o.offset = 0;
        o.shift = cf.over ? cf.at : mayag::Vec2{static_cast<float>(cf.left) * cw, static_cast<float>(cf.top) * lh};
        o.dismiss = mayag::Dismiss::never;
        o.passthrough = false;   // clicks inside reach its window (Lisp decides what they do)
        o.content = (h(node(std::move(body))) | bind(*theme) | fg(face::fg_default)).build();
        c.overlay(std::move(o));
    }

    // Floats: posted to mayag's overlay layer, each with the faces bound
    // (overlays are laid out apart from the tree, so they don't inherit vars).
    for (const auto& f : floats) {
        Popup p = f.popup;
        std::visit([&](auto& w) { w.look = l; }, p);
        const Layer layer = layer_of(p);
        mayag::Overlay o{};
        o.id = encode(target::Popup{layer});
        o.layer = z_++;
        std::visit(overloaded{
            [&](const anchor::Below& a) {
                o.anchor_id = encode(a.target);
                o.placement = mayag::Placement::below_start;
                o.offset = 4;
            },
            [&](const anchor::At& a) {
                o.placement = mayag::Placement::cursor;
                o.at = a.point;
            },
            [&](const anchor::AtPoint& a) {
                o.anchor_id = encode(target::Cursor{a.window});
                o.placement = mayag::Placement::below_start;
                o.offset = 3;
            },
            [&](const anchor::AbovePoint& a) {
                o.anchor_id = encode(target::Cursor{a.window});
                o.placement = mayag::Placement::above_start;
                o.offset = 3;
                o.passthrough = true;   // a hint: typing and clicks go on under it
            },
            [&](const anchor::OverWindow& a) {
                o.anchor_id = encode(target::TextArea{a.window});
                o.placement = mayag::Placement::over_end;
                o.offset = 10;
                o.dismiss = mayag::Dismiss::never;   // clicks pass through; Escape (Lisp's) closes it
                o.passthrough = true;
            },
            [&](const anchor::Docked&) {
                o.anchor_id = encode(target::EchoArea{});
                o.placement = mayag::Placement::above_start;
                o.offset = 0;
                std::visit([&](auto& w) {
                    if constexpr (requires { w.dock_w; }) w.dock_w = c.size.x;
                }, p);
            },
        }, f.anchor);
        if (layer == Layer::tooltip) {
            o.dismiss = mayag::Dismiss::never;
            o.passthrough = true;
        }
        if (layer == Layer::palette || layer == Layer::dialog) {
            // a window-sized strip: centred == the whole viewport; it draws its own dimming
            o.anchor_id = 0;
            o.placement = mayag::Placement::centered;
            o.offset = 0;
            if (layer == Layer::dialog) o.dismiss = mayag::Dismiss::modal;   // a choice must be made
        }
        std::visit([&](auto& w) {
            if constexpr (requires { w.window_w; }) w.window_w = c.size.x;
        }, p);
        Node content = std::visit([&](const auto& w) { return w.view(c); }, p);
        o.content = (h(node(std::move(content))) | bind(*theme) | fg(face::fg_default)).build();
        c.overlay(std::move(o));
    }

    return (v_list(std::move(rows)) | width(pct(100)) | height(pct(100)) | bind(*theme) |
            bg(face::bg_frame) | fg(face::fg_default) | font(l.ui) |
            role(mayag::a11y::Role::group) | label("eemacs"))
        .build();
}

} // namespace eemacs::gui
