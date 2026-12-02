#pragma once
// eemacs::gui — a mode line or header line as Lisp formats it
// (format-mode-line), drawn with the faces Lisp put on it. Shown in place
// of the native status bar / breadcrumbs when the format is customized
// (doom-modeline, a mode-line-format in init.el, a mode's header line).

#include <memory>

#include <eemacs/core/engine_view.hpp>

#include "../../../../core/look.hpp"
#include "../../../../core/widget.hpp"

namespace eemacs::gui {

struct FormatLineBar {
    WindowId                                     window{};
    Look                                         look{};
    eemacs::core::FormatLine                     line;
    std::shared_ptr<const eemacs::core::FaceSet> faces;
    bool                                         active = true;
    enum class Area : std::uint8_t { mode_line, header_line, tab_line };
    Area                                         area = Area::mode_line;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
