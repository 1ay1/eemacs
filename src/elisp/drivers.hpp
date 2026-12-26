#pragma once
// eemacs's own Lisp (lisp/, in the order lisp/modules.cmake lists it),
// embedded. In a file of its own so an edit to the Lisp recompiles this and
// nothing else.

#include <cstddef>

namespace eemacs::elisp {

struct Driver {
    const char* name;     ///< its path under lisp/: "frame/eemacs-frame-state.el"
    const char* source;
};

extern const Driver      k_drivers[];
extern const std::size_t k_driver_count;
/// The browser's engine (lisp/web), loaded only by a process that shows a page.
extern const Driver      k_web_modules[];
extern const std::size_t k_web_module_count;

} // namespace eemacs::elisp
