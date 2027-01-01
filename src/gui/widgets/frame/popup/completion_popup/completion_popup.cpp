#include <eemacs/gui/widgets/frame/popup/completion_popup/completion_popup.hpp>

#include <algorithm>

#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/backdrop/backdrop.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>

namespace eemacs::gui {

CompletionPopup::Columns CompletionPopup::fit(Columns before) const noexcept {
    for (const auto& it : items) {
        const int n = col_count(it.label);
        before.names = std::max(before.names, n <= 20 ? 20 : n <= 28 ? 28 : kNames);
        before.notes = before.notes || !it.annotation.empty();
    }
    return before;
}

Node CompletionPopup::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const int n = static_cast<int>(items.size());

    // two columns: the names, then what each is
    const float label_w = static_cast<float>(columns.names) * l.cell_w, note_w = columns.notes ? kNotes : 0;

    std::vector<Node> list;
    for (int r = 0; r < rows && offset + r < n; ++r) {
        const int i = offset + r;
        list.push_back(PopupItem{.look = l, .index = i, .item = items[static_cast<std::size_t>(i)], .selected = i == selected,
                                 .label_w = label_w, .note_w = note_w}.view(c));
    }
    const float track = static_cast<float>(std::min(rows, n)) * PopupItem::kHeight;
    std::vector<Node> body;
    body.push_back((h(v_list(std::move(list)),
                      node(Thumb{.track = track, .shown = rows, .total = total > 0 ? total : n,
                                 .offset = total > 0 ? first : offset, .width = 3}.view(c)))
                    | gap(3)).build());
    Node panel = Surface{.look = l, .pad = 4, .label = "completions at point", .role = mayag::a11y::Role::list}.view(c, std::move(body));

    // corfu-popupinfo: the selected candidate's documentation, beside the list
    if (selected >= 0 && selected < n && items[static_cast<std::size_t>(selected)].doc && doc_room >= kDocMin) {
        const auto& it = items[static_cast<std::size_t>(selected)];
        std::vector<Node> said;
        said.push_back((text_owned(it.label + " " + it.annotation) | font(l.code - 1) | monospace | fg(face::fl_function) | ellipsis).build());
        said.push_back(Hairline{.ink = face::fade(face::fg_default, 0.09f)}.view(c));
        // as many whole lines as the card holds, the last ending in an ellipsis
        // (cut by the card's edge it ended mid-letter)
        const float line = l.ui * 1.45f;
        const int fit = std::max(2, static_cast<int>((height(10) - 22.0f - (l.code - 1) * 1.4f - 17.0f) / line));
        said.push_back((text_owned(*it.doc) | font(l.ui) | fg(face::fg_dim) | wrap_text | line_height(1.45f) | clamp_lines(fit)).build());
        Node doc = (h(node(Surface{.look = l, .pad = 11, .gap = 8, .width = std::min(320.0f, doc_room), .label = "documentation",
                                   .role = mayag::a11y::Role::dialog}.view(c, std::move(said)))) | max_size(320, height(10)) | clip).build();
        return (h(node(std::move(panel)), node(std::move(doc))) | gap(6) | align(above ? mayag::Align::end : mayag::Align::start)).build();
    }
    return panel;
}

} // namespace eemacs::gui
