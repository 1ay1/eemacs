#include <eemacs/gui/frame/popup/completion_popup/completion_popup.hpp>

#include <algorithm>

#include <eemacs/gui/core/matched.hpp>
#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {

struct KindLook { std::string_view letter; mayag::var::Token tok; };

[[nodiscard]] KindLook look_of(CompletionKind k) noexcept {
    switch (k) {
        case CompletionKind::function: return {"f", face::fl_function};
        case CompletionKind::variable: return {"v", face::fl_property};
        case CompletionKind::type:     return {"T", face::fl_type};
        case CompletionKind::keyword:  return {"k", face::fl_keyword};
        case CompletionKind::snippet:  return {"s", face::fl_string};
        case CompletionKind::field:    return {"\u00B7", face::fl_constant};
        case CompletionKind::module:   return {"m", face::fl_preprocessor};
        case CompletionKind::text:     return {"t", face::fl_comment};
    }
    return {"?", face::fg_dim};
}

} // namespace

Node CompletionPopup::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    const int n = static_cast<int>(items.size());

    float label_w = 80, ann_w = 0;
    for (const auto& it : items) {
        label_w = std::max(label_w, l.advance(c, it.label, l.code - 0.5f, true));
        ann_w = std::max(ann_w, l.advance(c, it.annotation, l.ui_small));
    }
    label_w = std::min(label_w + 6, 260.0f);
    ann_w = std::min(ann_w + 4, 220.0f);

    std::vector<Node> list;
    for (int r = 0; r < rows && offset + r < n; ++r) {
        const int i = offset + r;
        const auto& it = items[static_cast<std::size_t>(i)];
        const KindLook k = look_of(it.kind);
        const bool sel = i == selected;
        Node badge = (h(text_owned(std::string(k.letter)) | font(l.ui_small) | bold | monospace | fg(k.tok)) |
                      size(18, 18) | center | radius(5) | bg(face::fade(k.tok, 0.16f)))
                         .build();
        auto row = h(node(std::move(badge)),
                     h(node(matched_text(it.label, it.matches, l.code - 0.5f, face::fg_default, face::fg_accent, true)))
                         | width(label_w) | min_size(0, 0) | clip,
                     text_owned(it.annotation) | font(l.ui_small) | fg(face::fg_faint) | ellipsis | width(ann_w) |
                         text_align(mayag::TextAlign::right))
                   | gap(8) | height(26) | pad(0, 8, 0, 5) | align(mayag::Align::center) | sheet::row |
                   on(target::PopupItem{static_cast<std::uint16_t>(i)}) |
                   role(mayag::a11y::Role::list_item) | label(it.label);
        list.push_back(sel ? (std::move(row) | bg(face::bg_selected)).build() : std::move(row).build());
    }

    std::vector<Node> bar;
    const float track = static_cast<float>(std::min(rows, n)) * 26.0f;
    if (n > rows) {
        const float th = std::max(16.0f, track * static_cast<float>(rows) / static_cast<float>(n));
        const float ty = (track - th) * static_cast<float>(offset) / static_cast<float>(std::max(1, n - rows));
        bar.push_back((box() | size(3, th) | radius(1.5f) | bg(face::fade(face::fg_default, 0.25f)) | absolute(0, ty)).build());
    }
    Node panel = (h(v_list(std::move(list)),
                    z(box() | size(3, track), h_list(std::move(bar))) | width(3))
                  | gap(3) | pad(4) | radius(l.radius_lg) | sheet::popup |
                  role(mayag::a11y::Role::list) | label("completions at point"))
                     .build();

    // corfu-popupinfo: the selected candidate's documentation
    if (selected >= 0 && selected < n && items[static_cast<std::size_t>(selected)].doc) {
        const auto& it = items[static_cast<std::size_t>(selected)];
        Node doc = (v(text_owned(it.label + " " + it.annotation) | font(l.code - 1) | monospace |
                          fg(face::fl_function) | ellipsis,
                      box() | height(1) | width(pct(100)) | bg(face::line_border),
                      text_owned(*it.doc) | font(l.ui) | fg(face::fg_dim) | wrap_text | line_height(1.45f))
                    | gap(8) | pad(10, 12) | width(320) | radius(l.radius_lg) | sheet::popup |
                    role(mayag::a11y::Role::dialog) | label("documentation"))
                       .build();
        return (h(node(std::move(panel)), node(std::move(doc))) | gap(6) | align(mayag::Align::start)).build();
    }
    return panel;
}

} // namespace eemacs::gui
