#pragma once
// Frame › WindowTree › Window › FindPage
//
// Find in Project, a tab: what is looked for with its options, what replaces
// it, which files and where; under them how much was found, and the matches a
// group a file, as they are found. Everything on it is Lisp's to say
// (eemacs-find-page.el); this draws the state and names what is clicked:
// `Act{find_row, i}`, `Act{find_field, i}`, `Act{find_toggle, i}`,
// `Act{find_replace, i}`.
//
// There can be thousands of rows: only those in sight are made.

#include <memory>

#include <eemacs/core/engine_view.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct FindPage {
    WindowId                                            window{};
    Look                                                look{};
    std::shared_ptr<const eemacs::core::Snapshot::FindPage> state;
    std::shared_ptr<mayag::ScrollState>                 scroll;
    bool                                                active = true;

    static constexpr float kRow = 26;   ///< every row, so a row's place is its number

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
