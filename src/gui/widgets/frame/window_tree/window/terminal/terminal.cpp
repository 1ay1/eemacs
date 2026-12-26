#include <eemacs/gui/widgets/frame/window_tree/window/terminal/terminal.hpp>

#include <algorithm>
#include <string>

#include <mayag/widget/terminal_view.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace {
constexpr float kPadX = 10.0f, kPadY = 6.0f, kBar = 10.0f;

[[nodiscard]] std::string id_of_window(WindowId w) { return "eemacs-terminal-" + std::to_string(std::to_underlying(w)); }
} // namespace

std::uint64_t Terminal::node(WindowId w) noexcept { return mayag::dsl::node_id(id_of_window(w)); }

Node Terminal::view(const Ctx& c) const {
    using namespace mayag::dsl;
    if (!grid) return (box() | grow(1) | min_size(0, 0)).build();

    TermViewOptions o;
    o.font_size = std::max(8.0f, look.code + text_delta);
    // a terminal's rows sit closer than a file's lines: a program's boxes and bars join up
    o.line_height = std::clamp(look.line_h / std::max(look.code, 1.0f), 1.2f, 1.4f);
    o.font_key = font_key * 31 + static_cast<std::uint64_t>(o.font_size * 4);
    o.padding = kPadY;
    o.origin_x = kPadX;
    o.origin_y = kPadY;
    o.focused = selected;
    o.marks = false;
    // Blinks as the editor's caret does (Settings › Cursor blink): steady while
    // it moves, on and off each half second, steady again after ten.
    if (selected && look.blink && clock && grid->cursor_visible) {
        auto& k = *clock;
        if (k.line != grid->cursor_row || k.col != grid->cursor_col || c.time < k.since) k = {grid->cursor_row, grid->cursor_col, c.time};
        if (const double age = c.time - k.since; age < 10.0) {
            const long phase = static_cast<long>(age / 0.5);
            o.cursor_on = phase % 2 == 0;
            mayag::request_frame_at(k.since + static_cast<double>(phase + 1) * 0.5);
        }
    }

    TermTheme th;
    th.fg = fg;
    th.bg = bg;
    th.cursor = cursor;
    th.cursor_text = bg;
    th.selection_bg = selection;
    th.match_bg = match;
    th.match_current_bg = match_current;
    th.match_current_fg = bg;
    th.distinguish = 3.0f;   // a scheme's dark blue on its dark ground stays readable

    TermMetrics tm;
    const std::string id = id_of_window(window);
    std::vector<Node> layers;
    layers.push_back(terminal_view(c, id, *grid, th, o, &tm));
    if (cells) *cells = {tm.cell_w, tm.cell_h, tm.origin_x, tm.origin_y};

    // the pane, as layout measured it last frame (a scroll viewport is measured into its state)
    const mayag::Vec2 size = scroll && scroll->viewport.x > 0 && scroll->viewport.y > 0 ? scroll->viewport : mayag::Vec2{};

    if (size.x > 0 && size.y > 0) {
        const int cols = std::max(2, static_cast<int>((size.x - 2.0f * kPadX - kBar) / tm.cell_w));
        const int rows = std::max(1, static_cast<int>((size.y - 2.0f * kPadY) / tm.cell_h));
        if (fitted && (cols != grid->cols || rows != grid->rows)) fitted(window, cols, rows);
        // what scrolled away: a thumb, where the view is in it
        if (history > 0) {
            const float all = static_cast<float>(history + grid->rows);
            const float h = std::max(28.0f, size.y * static_cast<float>(grid->rows) / all);
            const float y = (size.y - h) * static_cast<float>(history - offset) / static_cast<float>(history);
            layers.push_back((box() | mayag::dsl::size(5, h) | radius(2.5f) |
                              mayag::dsl::bg(face::fade(face::fg_default, offset > 0 ? 0.34f : 0.16f)) | absolute(size.x - 8, y))
                                 .build());
        }
    }
    // A scroll viewport, so the wheel finds it and layout measures it (its
    // content is exactly the viewport: what scrolls is the program's history,
    // which the app moves).
    auto body = z(h_list(std::move(layers)) | mayag::dsl::size(size.x > 0 ? size.x : 800.0f, size.y > 0 ? size.y : 300.0f)) |
                grow() | min_size(0, 0) | clip | on(target::TextArea{window});
    if (scroll) return (std::move(body) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical)).build();
    return std::move(body).build();
}

} // namespace eemacs::gui
