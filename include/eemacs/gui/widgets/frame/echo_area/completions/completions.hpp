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

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/echo_area/completions/candidate/candidate.hpp>

namespace eemacs::gui {

struct Completions {
    Look                   look{};
    std::vector<Candidate> candidates;
    int                    selected = 0;
    int                    offset = 0;
    int                    rows = 10;        // vertico-count
    float                  fixed_w = 0;      // >0: lay out at exactly this width (inside a floating panel), as its rows
    float                  max_h = 0;        // the panel's: no taller than this, scrolled to keep the selected row in sight
    bool                   steady = false;   // ... and always as tall as a full one
    /// >0: there are `total` candidates and `candidates` holds only those
    /// from `offset` on (a window onto a long list the engine keeps).
    int                    total = 0;
    std::string            empty;            // said when nothing is listed ("" = "No match")

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
