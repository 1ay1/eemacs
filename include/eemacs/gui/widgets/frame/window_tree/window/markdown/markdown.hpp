#pragma once
// Window › Markdown
//
// A Markdown file as a document: its headings, lists, tables, code, formulas
// and diagrams, in the interface's font. It scrolls in pixels, as a page does;
// its words can be selected and copied. What is where on it is its DocPage
// (core/doc_page.hpp), kept in `doc` and made again when something changed.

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
    /// On the way to what `#name` means in it (a heading, a footnote), folds
    /// around it opened; false when there is no such place.
    static bool go_to(DocState& doc, std::string_view name);
    /// What is selected, as text.
    [[nodiscard]] static std::string selected(const DocState& doc);
    /// The line of the text that is at a place on the page.
    [[nodiscard]] static int line_at(const DocState& doc, mayag::Vec2 at);
    static constexpr float kAbove = 28, kBelow = 60;   // the page's margins
};

} // namespace eemacs::gui
