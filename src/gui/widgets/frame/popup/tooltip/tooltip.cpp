#include <eemacs/gui/widgets/frame/popup/tooltip/tooltip.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/widgets/controls/matched_text/matched_text.hpp>
#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/prose/prose.hpp>

namespace eemacs::gui {

Node Tooltip::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    if (signature) {   // signature help: the call's parameters, the one being typed lit
        std::vector<int> lit;
        for (int i = std::max(0, active_beg); i < active_end; ++i) lit.push_back(i);
        return (h(node(MatchedText{.text = *signature, .matches = &lit, .size = l.code - 0.5f, .base = face::fg_dim, .hit = face::fg_accent, .mono = true}.view(c))) |
                pad(5, 10) | max_size(max_width, 60) | clip | radius(l.radius) | sheet::popup |
                role(mayag::a11y::Role::dialog) | label(*signature))
            .build();
    }
    std::vector<Node> rows;

    if (kind != Kind::doc) {
        // a problem: badge (icon + severity), then the message as the title
        const auto tok = kind == Kind::error ? face::fg_error : kind == Kind::warning ? face::fg_warning : face::fg_info;
        const auto ic = kind == Kind::error ? Icon::circle_x : kind == Kind::warning ? Icon::triangle_alert : Icon::info;
        const char* word = kind == Kind::error ? "Error" : kind == Kind::warning ? "Warning" : "Note";
        rows.push_back((h(node(icon(c, ic, 13, Rgb_(tok))),
                          text_owned(word) | font(l.ui_small) | semibold | tracking(0.3f) | fg(tok))
                        | gap(6) | align(mayag::Align::center))
                           .build());
        if (title)
            rows.push_back((text_owned(*title) | font(l.ui) | fg(face::fg_default) | wrap_text | line_height(1.4f))
                               .build());
    } else if (!markdown.empty()) {
        const float w = std::max(160.0f, Prose::natural_width(c, l, markdown, max_width - 24));
        rows.push_back(mayag::memo(mayag::MemoKey{}.add(markdown).add(w).add(l.ui).add(l.code).add(std::uint64_t{0x70c5'd0c1}), [&] {
            return Prose{.look = l, .source = markdown, .column = w, .compact = true}.view(c);
        }));
    } else if (title && !code_title) {
        rows.push_back((text_owned(*title) | font(l.ui) | semibold | fg(face::fg_default) | wrap_text | line_height(1.35f)).build());
    } else if (title) {
        rows.push_back((text_owned(*title) | font(l.code - 1) | monospace | semibold | fg(face::fl_function) |
                        wrap_text).build());
    }
    if (markdown.empty() && title && !body.empty())
        rows.push_back(Hairline{.ink = face::fade(face::fg_default, 0.09f)}.view(c));
    for (const auto& b : body)
        rows.push_back((text_owned(b) | font(l.ui) | fg(face::fg_dim) | wrap_text | line_height(1.4f)).build());
    if (!footer.empty())
        rows.push_back((text_owned(footer) | font(l.ui_small) | fg(face::hush) | wrap_text).build());

    // more than a card holds: it fades out at the bottom, rather than cut a line in two
    constexpr float kTallest = 400;
    Node said = (v_list(std::move(rows), 6) | pad(9, 12)).build();
    const bool more = mayag::layout::measure(said, mayag::layout::Constraints{max_width, 4000.0f}, c.measurer()).y > kTallest;
    std::vector<Node> layers;
    layers.push_back(std::move(said));
    if (more)   // (not quite clear at the top: a colour at no opacity at all is black, and would show halfway)
        layers.push_back((box() | mayag::dsl::width(mayag::pct(100)) | height(44) | absolute(0, kTallest - 44) |
                          linear_gradient(Rgb_(face::fade(face::bg_popup, 0.01f)), Rgb_(face::bg_popup))).build());
    auto card = h_list(std::move(layers)) | max_size(max_width, kTallest) | clip | radius(l.radius) | sheet::popup |
                role(mayag::a11y::Role::dialog) | label(title.value_or("tooltip"));
    if (kind == Kind::error) return (std::move(card) | border(1, face::fade(face::fg_error, 0.45f))).build();
    if (kind == Kind::warning) return (std::move(card) | border(1, face::fade(face::fg_warning, 0.45f))).build();
    return std::move(card).build();
}

} // namespace eemacs::gui
