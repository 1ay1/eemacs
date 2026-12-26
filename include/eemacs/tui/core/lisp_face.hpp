#pragma once
// eemacs::tui — Lisp's faces in a terminal.
//
// The engine realizes faces (core::FaceSet); a terminal draws them as
// truecolor styles. FormatRow is one of Lisp's own format lines (mode line,
// header line, tab line, a vertico row): its text with its face runs.

#include <cstdint>
#include <memory>

#include <maya/style/style.hpp>

#include <eemacs/core/engine_view.hpp>

#include <eemacs/tui/face/face.hpp>
#include <eemacs/tui/core/widget.hpp>

namespace eemacs::tui {

/// A realized face as a terminal style (only what it specifies).
[[nodiscard]] maya::Style lisp_style(const eemacs::core::FaceStyle& f) noexcept;
/// FaceSet::styles[id], or null for 0 / out of range / no set.
[[nodiscard]] const eemacs::core::FaceStyle* lisp_face(const eemacs::core::FaceSet* set, std::uint16_t id) noexcept;

struct FormatRow : widget {
    eemacs::core::FormatLine                     line;
    std::shared_ptr<const eemacs::core::FaceSet> faces;
    Face                                         base = Face::mode_line;
    int                                          cursor = -1;   // code point the cursor is on (-1: none)

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
