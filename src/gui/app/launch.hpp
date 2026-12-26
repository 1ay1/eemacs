#pragma once
// eemacs::app::launch — `eemacs` is one command, as `zed` is: a window on a
// desktop, this terminal with -nw or without a display (SSH, a console). It
// stays in the foreground until the window closes (`git commit` with
// EDITOR=eemacs waits for it); --background gives the prompt back.

#include <optional>

namespace eemacs::app::launch {

/// First thing in main, before Lisp starts: `--help` prints the usage;
/// `-nw` / `--terminal`, or no display, runs eemacs-tui (beside this binary,
/// else on PATH) in this terminal. An exit code to return, or nullopt to
/// open the window.
[[nodiscard]] std::optional<int> dispatch(int argc, char** argv);

/// With --background: fork and return in the child, which opens the window;
/// the parent relays what startup says on stderr (a missing Emacs lisp/ tree)
/// and exits with the prompt once the window is up or startup failed. Either
/// way, a terminal sees startup's output only: after that the app's goes to
/// $XDG_CACHE_HOME/eemacs/eemacs.log (not with --foreground). nullopt in the
/// process that goes on.
[[nodiscard]] std::optional<int> detach(int argc, char** argv);

/// Startup is over and the window opens: messages go to the log, and a shell
/// that --background left waiting gets its prompt back.
void started() noexcept;

/// The editor has quit (Lisp saved what there was to save) and the process is
/// about to end with CODE: the window is taken off the screen and a shell
/// waiting in the foreground gets its prompt, both now rather than when the
/// kernel is done releasing the GPU. (In the foreground the shell waits on a
/// small parent process and the editor is its child; EEMACS_NO_WAITER=1 runs
/// the editor as the one process, for a debugger.)
void leaving(int code) noexcept;

} // namespace eemacs::app::launch
