#pragma once
// Frame › EchoArea › Completions
//
// Vertico + marginalia + orderless as one widget: a vertical candidate list
// under the prompt, group titles where the group changes, matched
// characters in the accent, annotations aligned in a marginalia column, the
// selected row lit with an accent edge, a slim scroll thumb when there are
// more candidates than rows. `target::Candidate{i}`: hover lights, click
// selects, double-click accepts, wheel moves the selection.

#include <optional>
#include <string>
#include <vector>

#include "../../../core/look.hpp"
#include "../../../core/widget.hpp"

namespace eemacs::gui {

struct Candidate {
    std::string                text;
    std::string                annotation;   // marginalia
    std::optional<std::string> keys;         // a binding, shown as a key cap
    std::optional<std::string> group;
    std::vector<int>           matches;      // matched code-point indices
};

struct Completions {
    Look                   look{};
    std::vector<Candidate> candidates;
    int                    selected = 0;
    int                    offset = 0;
    int                    rows = 10;        // vertico-count
    float                  fixed_w = 0;      // >0: lay out at exactly this width (inside a floating panel)
    /// >0: there are `total` candidates and `candidates` holds only those
    /// from `offset` on (a window onto a long list the engine keeps).
    int                    total = 0;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
