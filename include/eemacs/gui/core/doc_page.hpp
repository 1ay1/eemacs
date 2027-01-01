#pragma once
// core › DocPage
//
// A Markdown document set for a width: where each run of words, each box and
// each picture of it stands. What draws a page (Prose), finds what is under
// the pointer, selects, follows the text and copies all read this one value,
// and it is made again only when the text, the width or a picture changes.

#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <mayag/mayag.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/core/markdown.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

/// A document's picture, formula or diagram, by what the document calls it
/// (a formula: DocPage::math_name).
struct DocPicture {
    std::string   file;                  // absolute
    std::uint32_t handle = 0;            // its texture, 0 until it is decoded
    float         w = 0, h = 0;          // as it is shown when there is room
    bool          failed = false;
    float         baseline = -1;         // a formula's; -1: it stands on the line
    std::shared_ptr<const std::string> svg;   // drawn here, not read from a file
    std::string   error;                 // what could not be read in it
};
using DocPictures = std::map<std::string, DocPicture>;

struct DocPage {
    using Ink = mayag::Color<mayag::Srgb>;
    struct Run {
        float         x = 0, y = 0, w = 0, h = 0;   // its box: h is a line of its own size
        std::uint32_t at = 0, len = 0;              // which of `words`
        float         px = 14;
        Ink           ink{};
        std::int32_t  link = -1;
        bool          mono = false, semi = false, bold = false, italic = false, strike = false, under = false;
    };
    struct Box  { mayag::Rect r{}; Ink fill{0, 0, 0, 0}, line{0, 0, 0, 0}; float radius = 0, border = 0; };
    struct Pic  {
        mayag::Rect   r{};
        std::string   name, tip;
        std::uint32_t at = 0, len = 0;
        std::int32_t  link = -1;
        bool          whole = false;   // a formula or a diagram: as it is, no corners cut
    };
    struct Sign { float x = 0, y = 0, size = 0; mayag::dsl::Icon icon{}; Ink ink{}; };
    /// One block: the line of the text it is from, and which of the above are its.
    struct Part {
        int   line = 0;
        float top = 0, bottom = 0;
        std::uint32_t run = 0, box = 0, pic = 0, sign = 0;   // the first of each; the next part's end them
        mayag::Rect check{};           // its task's box, empty for none
        bool        done = false;
        mayag::Rect copy{};            // where a block of code's Copy goes
        int         fold = -1;         // the fold it is the summary of
        mayag::Rect fold_at{};
        std::string code;
    };

    std::vector<Run>  runs;
    std::vector<Box>  boxes;
    std::vector<Pic>  pics;
    std::vector<Sign> signs;
    std::vector<Part> parts;           // from top to bottom, one more at the end
    std::string       words;           // all that can be selected, as it is copied
    std::vector<std::string>   links;
    std::map<std::string, float, std::less<>> anchors;   // a heading's name: how far down it is
    float width = 0, height = 0;

    struct Options {
        Look  look{};
        float column = 480;
        bool  compact = false;         // a hover card's: the interface's own size, less air
        bool  document = false;        // in a pane: tasks can be ticked, code copied
        const DocPictures*   pictures = nullptr;
        const std::set<int>* folds = nullptr;   // the folds that are not as they were written
    };
    [[nodiscard]] static DocPage of(const Ctx& c, const std::vector<eemacs::core::markdown::Block>& doc, const Options& o);

    /// What a formula or a diagram is called among the pictures.
    [[nodiscard]] static std::string math_name(std::string_view tex, bool display);
    [[nodiscard]] static std::string diagram_name(std::string_view source);

    /// The letter under a place (or the nearest one), as an offset into `words`.
    [[nodiscard]] std::uint32_t letter(const Ctx& c, mayag::Vec2 at) const;
    /// What of the page is between two offsets: the ground behind it.
    [[nodiscard]] std::vector<mayag::Rect> behind(const Ctx& c, std::uint32_t from, std::uint32_t to, float top, float bottom) const;
    /// The part at a height, -1 for none.
    [[nodiscard]] int part_at(float y) const;
    /// How far down a line of the text is (its fraction: on the way to the next), and back.
    [[nodiscard]] float y_of(double line) const;
    [[nodiscard]] double line_of(float y) const;
    /// The word, or the block, an offset is in.
    [[nodiscard]] std::pair<std::uint32_t, std::uint32_t> word(std::uint32_t at) const;
    [[nodiscard]] std::pair<std::uint32_t, std::uint32_t> block(std::uint32_t at) const;
    [[nodiscard]] static mayag::TextStyle style(const Run& r);
};

} // namespace eemacs::gui
