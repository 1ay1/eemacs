#pragma once
// Frame › WindowTree › Window › Document
//
// A Markdown file as a document, instead of its text: a centred column of at
// most `kColumn` cells and a ScrollBar. The blocks are core's (the window's
// preview reads the same ones), their rows document/layout's.
//
// It is one `target::TextArea{window}`; what a cell of it does is asked of
// its state (`act_under`), so a link that wraps is still one link.

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/document.hpp>
#include <eemacs/core/markdown.hpp>

#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/input/pointer.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/document/layout.hpp>

namespace eemacs::tui {

/// Where a reader is in a document, and its rows as last laid out: the text is
/// read again only when it changed, its rows made again when the width did
/// too. Shared by copies of the window; drawing it fills in `height`.
class DocState {
public:
    /// The rows of `text` in a pane of `width` by `height` cells, scrolled to where the view was on its way.
    void show(const Text& text, int width, int height);
    /// The file whose text it is: its pictures are named from there.
    void of_file(std::string file) { file_ = std::move(file); }
    /// Picture `i` of the layout, null until it is ready.
    [[nodiscard]] Pictures::Ready picture(int i);

    [[nodiscard]] const document::Layout& layout() const noexcept { return layout_; }
    [[nodiscard]] int top() const noexcept { return top_; }
    [[nodiscard]] int left() const noexcept { return left_; }       // the column's margin
    [[nodiscard]] int height() const noexcept { return height_; }
    [[nodiscard]] int focus() const noexcept { return focus_; }     // the act Tab is on, -1 for none

    void scroll_to(int row) noexcept;
    void scroll_by(int rows) noexcept { scroll_to(top_ + rows); }
    /// `line` of the text goes to the top (its fraction: how far on to the next block).
    void go_to_line(double line) noexcept { want_ = line; }
    void go_to_end() noexcept { to_end_ = true; }
    /// `line` of the text is somewhere in view (a search went there).
    void reveal(int line) noexcept;
    /// Follow the text's own pane: its first line and rows shown, of `lines`.
    void follow(int top, int rows, int lines) noexcept;
    /// To the heading or footnote called `name`, the folds around it opened; false: there is none.
    bool go_to_anchor(std::string_view name);

    /// Tab and Shift+Tab: the next (+1) or previous (-1) link, box or fold, brought into view.
    void step(int by) noexcept;
    void unfocus() noexcept { focus_ = -1; }
    void turn_fold(const std::string& key);

    /// The act under a cell of the pane, null for none.
    [[nodiscard]] const document::Act* act_under(Cell local) const noexcept;
    [[nodiscard]] const document::Act* focused() const noexcept;
    /// The line of the text under a cell of the pane.
    [[nodiscard]] int line_under(Cell local) const noexcept;

private:
    void lay();
    [[nodiscard]] std::optional<document::Place> place(const eemacs::core::markdown::Span& s, int most) const;

    /// What the pictures' places depend on, beside the text and the width.
    struct Around {
        int                        rows = 0;      // the tallest one may be
        unsigned                   changes = 0;
        bool                       dark = false;
        maya::graphics::CellPixels cell{};
        maya::graphics::Support    how{};
        friend bool operator==(const Around&, const Around&) = default;
    };
    [[nodiscard]] int last_top() const noexcept;

    std::optional<eemacs::core::Document>     of_;       // the text `blocks_` are of
    std::string                               source_;
    std::vector<eemacs::core::markdown::Block> blocks_;
    document::Folds                           turned_;
    document::Layout                          layout_;
    int                                       column_ = 0, left_ = 0, height_ = 20, top_ = 0;
    int                                       focus_ = -1;
    int                                       followed_ = -1;   // the first line of the text's pane, as last followed
    double                                    want_ = -1;
    bool                                      to_end_ = false;
    std::string                               anchor_;          // on the way to this name
    std::string                               file_;
    Around                                    around_{};
    bool                                      pictured_ = false;   // the text names pictures
    // the pictures drawn, the last seen at the end: the terminal keeps what is held here
    struct Held { std::string file; PictureBox box; Pictures::Ready ready; };
    std::vector<Held>                         held_;
};

struct Document : widget {
    static constexpr int kColumn = 96;   ///< a line longer than this is hard to read back from

    WindowId                    window{};
    std::shared_ptr<const Text> text;
    std::shared_ptr<DocState>   state;
    bool                        selected = true;
    Interaction                 ix{};

    [[nodiscard]] Element view() const;

private:
    [[nodiscard]] Element render(int w, int h) const;
};

} // namespace eemacs::tui
