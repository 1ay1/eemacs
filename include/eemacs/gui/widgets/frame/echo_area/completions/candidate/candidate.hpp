#pragma once
// Frame › EchoArea › Completions › CandidateRow
//
// One candidate of a prompt's list: the letters typed lit in its name, a
// quiet note beside it (what a command does, where a file is), its shortcut
// as a key cap. The chosen one carries an accent bar. `Candidate{index}`.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Candidate {
    std::string                text;
    std::string                annotation;   // marginalia
    std::optional<std::string> keys;         // a binding, shown as a key cap
    std::optional<std::string> group;
    std::vector<int>           matches;      // matched code-point indices
    std::string                file;         // set: a file (or a folder, ending in /): its icon leads the row
    std::string                kind;         // set: a definition of this kind ("class", "def"): its tile leads the row
    int                        depth = 0;    // ... nested this deep in the file
};

struct CandidateRow {
    Look      look{};
    int       index = 0;
    Candidate candidate{};
    bool      selected = false;
    float     text_w = 200;   ///< the name's column: the notes line up after it

    [[nodiscard]] Node view(const Ctx& c) const;
};

/// The heading over a group of candidates ("Recent", "Commands"), a rule after it.
struct CandidateGroup {
    Look        look{};
    std::string title;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
