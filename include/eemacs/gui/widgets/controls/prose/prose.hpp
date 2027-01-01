#pragma once
// controls › Prose
//
// Markdown drawn: headings, paragraphs, lists, quotes, tables, code coloured
// by its language, formulas, diagrams and pictures, each where a DocPage put
// it. A document's page (Window › Markdown) and a hover card's body are both
// this, so documentation reads the same wherever it is shown.
//
// `compact` is a card's: the interface's own text size, headings a step above
// it, spacing tightened. A card gives `source`; a document its `page`, of
// which only what is between `top` and `bottom` is built.

#include <cstdint>
#include <optional>
#include <string_view>

#include <eemacs/gui/core/doc_page.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Prose {
    Look             look{};
    std::string_view source;
    float            column = 480;   // how wide the text is set
    bool             compact = false;
    /// A document in a pane: its links can be followed, tasks ticked, folds
    /// opened, code copied.
    std::optional<WindowId> document{};
    const DocPage*          page = nullptr;
    const DocPictures*      pictures = nullptr;
    float                   top = 0, bottom = 1e9f;
    std::uint32_t           from = 0, to = 0;   // what is selected of it
    std::string_view        find{};             // what Find looks for: marked, the one at `find_line` of the text more
    int                     find_line = -1;

    [[nodiscard]] Node view(const Ctx& c) const;
    /// How wide `source` asks to be, compact: its longest line, `most` at most.
    [[nodiscard]] static float natural_width(const Ctx& c, const Look& l, std::string_view source, float most);
};

} // namespace eemacs::gui
