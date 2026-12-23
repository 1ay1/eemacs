# eemacs

A modern face for Emacs, in type-driven C++26. Two frontends draw the same
widget tree; a shared core says what everything is called.

```
core/   eemacs::core — commands (two names each), key notation, search. No UI deps.
elisp/  eemacs::elisp — runs init.el in elispp (the apps link it; tests don't)
tui/    the terminal frontend, on maya        → tui/README.md
gui/    the GPU frontend, on mayag            → gui/README.md
```

## Two ways in

Every command has two names. **Beginner** (the default) shows plain titles
("Split Right"), the keyboard's own shortcuts (⌘S on a Mac, `Ctrl+X, 3` in a
terminal) and no Lisp. **Emacs Mode** (Help › Emacs Mode) shows the symbols
(`split-window-right`), `C-x` notation, `*scratch*` and `init.el`. Search
matches both names, so either crowd finds anything, and every Emacs key works
in both modes.

The GUI adds a start page, a centred command palette, a Settings page (switches
and theme previews; in Emacs Mode each shows the Lisp it stands for) and a
first-run "I'm new / I know Emacs" chooser.

## Settings and init.el

The Settings page is a friendly face on Emacs's Customize, so the two kinds of
configuration never fight:

```
~/.config/eemacs/custom.el   written by the Settings page, as (custom-set-variables …)
~/.config/eemacs/init.el     your own Lisp — eemacs never writes it
```

Load order is defaults → custom.el → init.el, so code you wrote always wins.

Already use Emacs? In Emacs Mode with no `~/.config/eemacs/init.el`, eemacs
loads your GNU Emacs config the way GNU does: `~/.emacs`, `~/.emacs.el`,
`~/.emacs.d/init.el` or `~/.config/emacs/init.el`, with its `early-init.el`
first and the packages in its `elpa/` activated. Create an eemacs init.el to
keep the two apart; `--no-config` loads neither.
custom.el also remembers your open workspace tabs and each one's panes
(`eemacs-gui-tabs`, `eemacs-gui-tab-layouts`, and the `eemacs-tui-` pair), so
they come back next launch.
Every setting is a real Emacs variable (`display-line-numbers-type`,
`global-hl-line-mode`, `eemacs-profile`, …). If init.el sets one, the Settings
page shows it as "Set in init.el, line N" and locks it, instead of saving a
value init.el would override.

init.el is **run** at startup, in [elispp](third_party/elispp) on Emacs's own
Lisp (it needs an installed Emacs's `lisp/` tree), so a setting made inside a
`defun`, a `use-package` block or a file init.el loads is found too, credited
to the line of the top-level form that made it. As in Emacs, the first error
stops the file (the forms before it keep their effect) and the echo area says
where. Startup can't stall: a question (`y-or-n-p`, `read-string`) is an
error, `package-install` is skipped, and `load-theme` picks an eemacs theme
rather than loading Emacs's. Without an Emacs install, or with
`-DEEMACS_ELISP=OFF`, init.el is scanned for the plain forms instead.
`EEMACS_CONFIG_DIR` points eemacs at another folder; `--no-config` reads and
writes nothing.

## Build

One CMake project; one compiler (upstream clang, for mayag's shared PCH).
Init submodules first.

```sh
git submodule update --init --recursive
cmake -S . -B build -G Ninja && ninja -C build && ctest --test-dir build
```

`ninja -C build check` builds everything and runs every test. The acceptance
harness alone is `ninja -C build accept`: both frontends, as a beginner and as
an Emacs user, driven by clicks on what is painted and by keys, down to every
clickable thing on every screen; after each step no Lisp error may have
happened and the frame must match Lisp's. A new screen or gesture gets its
check in `elisp/include/eemacs/elisp/acceptance.hpp`, once for both frontends.
`EEMACS_ACCEPT_TRACE=1` prints a Lisp backtrace with each error.

On macOS AppleClang can't do C++26: pass
`-DCMAKE_CXX_COMPILER=/opt/homebrew/opt/llvm/bin/clang++`.
