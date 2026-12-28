#pragma once
// controls › Prose
//
// Markdown as a column of nodes: headings, paragraphs that wrap between
// words, lists, quotes, tables, rules and code blocks coloured by their
// language. A document's page (Window › Markdown) and a hover card's body are
// both this, so documentation reads the same wherever it is shown.
//
// `compact` is a card's: the interface's own text size, headings a step
// above it, spacing tightened. `links` makes each link `Act{link, i}`, i
// counting the document's links (a card's links are only coloured).

#include <string_view>

#include <map>
#include <optional>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct DocPicture;

struct Prose {
    Look             look{};
    std::string_view source;
    float            column = 480;   // how wide the text is set
    bool             compact = false;
    bool             links = false;
    /// A document in a pane: its blocks know their lines (target::DocLine),
    /// tasks can be ticked, code copied; and its pictures, by name.
    std::optional<WindowId>                  document{};
    const std::map<std::string, DocPicture>* pictures = nullptr;

    [[nodiscard]] Node view(const Ctx& c) const;
    /// How wide `source` asks to be, compact: its longest line of code or
    /// prose, up to `most`. A card is as wide as what it says.
    [[nodiscard]] static float natural_width(const Ctx& c, const Look& l, std::string_view source, float most);
};

} // namespace eemacs::gui
