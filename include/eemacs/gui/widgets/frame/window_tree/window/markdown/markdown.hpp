#pragma once
// Window › Markdown
//
// A Markdown file as a document (Zed's preview): its headings, lists, tables
// and code, in the interface's font. It scrolls in pixels, as a page does.
// A link is `Act{link, i}`, i counting the document's links.

#include <memory>
#include <string>

#include <mayag/mayag.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Markdown {
    WindowId                            window{};
    Look                                look{};
    std::shared_ptr<const Text>         text;
    std::shared_ptr<mayag::ScrollState> scroll;
    bool                                active = true;

    [[nodiscard]] Node view(const Ctx& c) const;
    /// Where link `i` of `text` leads, "" when there is none.
    [[nodiscard]] static std::string link(const Text& text, int i);
};

} // namespace eemacs::gui
