#pragma once
// eemacs::elisp — Emacs Lisp for eemacs, on elispp.
//
// The apps link this; core and the widget libraries never do (they stay
// engine-free, and their tests hermetic). Today it does one thing: run the
// user's init.el at startup and report what it set.

namespace eemacs::elisp {

/// Make core::read_init RUN init.el in elispp instead of scanning it. Call
/// once, before the settings load. If no Emacs Lisp tree is installed
/// (elispp needs Emacs's lisp/ for subr.el and friends) the scan is used.
void install() noexcept;

} // namespace eemacs::elisp
