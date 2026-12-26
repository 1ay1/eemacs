#include "drivers.hpp"

namespace eemacs::elisp {

#if defined(__clang__)
#pragma clang diagnostic ignored "-Wc23-extensions"
#endif

// written by CMake from lisp/modules.cmake: an #embed-ded array a module, then
// k_drivers[] naming them in load order
#include "eemacs_drivers.inc"

const std::size_t k_driver_count = sizeof(k_drivers) / sizeof(k_drivers[0]);
const std::size_t k_web_module_count = sizeof(k_web_modules) / sizeof(k_web_modules[0]);

} // namespace eemacs::elisp
