#pragma once
// eemacs::elisp — core::remote's primitives for Lisp (remote_lisp.cpp).

#include <functional>
#include <string>

namespace eemacs::elisp {

/// `post` runs a form on the Lisp thread, from any other.
void install_remote_primitives(std::function<void(std::string)> post);

} // namespace eemacs::elisp
