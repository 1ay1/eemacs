#include <eemacs/gui/widgets/frame/window_tree/window/text_area/gutter/lisp_mark/lisp_mark.hpp>

#include <string>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node LispMark::view(const Ctx&) const {
    using namespace mayag::dsl;
    if (!mark) return (box() | size(0, 0)).build();
    const auto& mk = *mark;
    const Look& l = look;
    const float w = width, ht = height;
    // (placed in its parent: each way out of here is the mark, put at `at`)
    const auto placed = [&](Node n) { return (h(node(std::move(n))) | absolute(at.x, at.y)).build(); };
    const eemacs::core::FaceStyle* fs = faces && mk.face < faces->styles.size() && mk.face ? &faces->styles[mk.face] : nullptr;
    const auto colour = [&](auto node_) {
        if (fs && fs->has_fg)
            return std::move(node_) | fg(mayag::rgb8(static_cast<std::uint8_t>(fs->fg >> 16), static_cast<std::uint8_t>(fs->fg >> 8),
                                                      static_cast<std::uint8_t>(fs->fg)));
        return std::move(node_) | fg(face::fg_dim);
    };
    const auto tint = [&]() -> mayag::Color<mayag::Srgb> {
        if (fs && fs->has_fg)
            return mayag::rgb8(static_cast<std::uint8_t>(fs->fg >> 16), static_cast<std::uint8_t>(fs->fg >> 8), static_cast<std::uint8_t>(fs->fg));
        if (fs && fs->has_bg)
            return mayag::rgb8(static_cast<std::uint8_t>(fs->bg >> 16), static_cast<std::uint8_t>(fs->bg >> 8), static_cast<std::uint8_t>(fs->bg));
        return mayag::rgb<0x888888>;
    };
    std::string glyph = mk.text;
    if (mk.fringe) {
        const std::string& b = mk.text;
        const auto has = [&](std::string_view x) { return b.find(x) != std::string::npos; };
        if (has("bar") || has("rectangle") || has("line")) {
            const float bw = has("filled-rectangle") ? 5.0f : 3.0f;
            return placed((h(box() | size(bw, ht) | radius(1.5f) | bg(tint())) | size(w, ht) | justify(mayag::Justify::center)).build());
        }
        glyph = has("double-exclamation") ? "\u203c" : has("exclamation") ? "!" : has("question") ? "?"
              : has("arrow") || has("triangle") ? "\u203a" : "";
        if (glyph.empty())
            return placed((h(box() | size(5, 5) | radius(1) | bg(tint())) | size(w, ht) | align(mayag::Align::center) |
                    justify(mayag::Justify::center)).build());
    }
    auto t = colour(text_owned(std::move(glyph)) | font(l.code * 0.9f) | monospace | no_ligatures | semibold | clip_text);
    return placed((h(std::move(t).build()) | size(w, ht) | align(mayag::Align::center) | justify(mayag::Justify::center)).build());
}

} // namespace eemacs::gui
