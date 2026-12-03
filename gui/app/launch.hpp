#pragma once
// eemacs::app::launch — `eemacs` is one command, as `zed` is: a window on a
// desktop, this terminal with -nw or without a display (SSH, a console), and
// from a shell it gives the prompt back once the window is up.

#include <optional>

namespace eemacs::app::launch {

/// First thing in main, before Lisp starts: `--help` prints the usage;
/// `-nw` / `--terminal`, or no display, runs eemacs-tui (beside this binary,
/// else on PATH) in this terminal. An exit code to return, or nullopt to
/// open the window.
[[nodiscard]] std::optional<int> dispatch(int argc, char** argv);

/// From a terminal (not --foreground): fork and return in the child, which
/// opens the window; the parent relays what startup says on stderr (a
/// missing Emacs lisp/ tree) and exits with the prompt once the window is up
/// or startup failed. After that the app's output goes to
/// $XDG_CACHE_HOME/eemacs/eemacs.log. nullopt in the process that goes on.
[[nodiscard]] std::optional<int> detach(int argc, char** argv);

/// Startup is over and the window opens: release the launching shell.
void started() noexcept;

} // namespace eemacs::app::launch
