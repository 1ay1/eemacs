#pragma once
// Window › Markdown
//
// A Markdown file as a document (Zed's preview): its headings, lists, tables
// and code, in the interface's font. It scrolls in pixels, as a page does.
// A link is `Act{link, i}`, i counting the document's links.

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <mayag/mayag.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>

namespace eemacs::gui {

struct Markdown {
    WindowId                            window{};
    Look                                look{};
    std::shared_ptr<const Text>         text;
    std::shared_ptr<mayag::ScrollState> scroll;
    std::shared_ptr<DocState>           doc;      // its pictures, and where it is scrolling to
    bool                                active = true;

    [[nodiscard]] Node view(const Ctx& c) const;
    /// Where link `i` of `text` leads, "" when there is none.
    [[nodiscard]] static std::string link(const Text& text, int i);
    /// The line of the heading (or footnote) a link to `#name` means.
    [[nodiscard]] static std::optional<int> anchor(const Text& text, std::string_view name);
    /// What the document's pictures are called, in it.
    [[nodiscard]] static std::vector<std::string> pictures(const Text& text);
    /// The block of code that starts on `line`.
    [[nodiscard]] static std::string code(const Text& text, int line);
};

} // namespace eemacs::gui
