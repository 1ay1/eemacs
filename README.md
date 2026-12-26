# eemacs

A modern face for Emacs, in type-driven C++26. Two frontends draw the same
widget tree; a shared core says what everything is called.

```
include/eemacs/   every public header: core/ elisp/ gui/ tui/
src/core/         eemacs::core — commands (two names each), key notation, search. No UI deps.
src/elisp/        eemacs::elisp — runs init.el in elispp (the apps link it; tests don't)
src/tui/          the terminal frontend, on maya (widgets/ is the widget tree; app/ the program)  → docs/tui.md
src/gui/          the GPU frontend, on mayag (widgets/ is the widget tree; app/ the program)  → docs/gui.md
lisp/             the Emacs Lisp the engine runs, a module a topic (lisp/README.md), embedded in the programs
tests/            core/ elisp/ gui/ tui/
third_party/      jaal, maya, mayag, elispp, toe (submodules)
```

Each part includes only what it may (`cmake/layers.cmake`, run as a test): core
knows no other part, the widget libraries know core, a frontend never names
the other.

## Two ways in

Every command has two names. **Beginner** (the default) shows plain titles
("Split Right"), the keyboard's own shortcuts (⌘S on a Mac, `Ctrl+X, 3` in a
terminal) and no Lisp. **Emacs Mode** (Help › Emacs Mode) shows the symbols
(`split-window-right`), `C-x` notation, `*scratch*` and `init.el`. Search
matches both names, so either crowd finds anything, and every Emacs key works
in both modes.

The GUI adds a start page, a centred command palette, a Settings page (switches
and theme previews; in Emacs Mode each shows the Lisp it stands for) and a
first-run "I'm new / I know Emacs" chooser. In a terminal, Settings is a page
of the same switches and choices (arrows move, Left/Right change, Tab changes
tab).

## Themes

Both frontends draw one catalogue of themes by the same names. 64 are drawn
by hand (`src/core/themes.cpp`: Catppuccin, One, Tokyo Night, Dracula, Nord,
Gruvbox, Rosé Pine, Kanagawa, Everforest, GitHub, Ayu, Solarized, Monokai,
Night Owl, Material, VS Code, Modus and more, dark and light); the rest are
every terminal colour scheme maya knows (`src/core/scheme_themes.cpp`: the 615
of iTerm2-Color-Schemes, less the ones drawn by hand), each made an editor's
theme by the same rule and nudged only where its text couldn't be read. The
GUI adds mayag's thirteen looks, which have a shape as well as colours
(Midnight, Ember, Glass, Refined, Terminal, Brutal...): 639 in all. Each is
also written as a `NAME-theme.el`, so `(load-theme 'dracula t)` in init.el
means the same thing.

Settings › Appearance has a dropdown for them (the theme in use, with a search box and All / Dark / Light inside) and ten favourites as tiles under it:
typing narrows the list, the pointer on a theme (or the arrow keys while
the list is open) tries it on the whole window, and a click (or Enter) keeps
it. Ctrl+K Ctrl+T picks one from a list and tries each on as the selection
moves; that list also has every theme Emacs itself can load. In
the GUI, Settings › Appearance › Accent recolours the cursor, the selection
and whatever is chosen (eight hues, each at the lightness that reads on the
theme), and Code font lists the coding fonts installed.

## Terminal

Ctrl+` opens the terminal panel. In the GUI's Beginner setup each tab is a
program on a pty, read on a thread of its own into a grid by
[toe](third_party/toe) (the terminal library: true colour, the kitty
keyboard, mouse reporting, bracketed paste, scrollback) and drawn by mayag's
terminal view, a row at a time, only where it changed. Keys go straight to the
program, not through Lisp, which only owns the panel's window and tabs. Its
colours are the theme's. Ctrl+Shift+C / V copy and paste (Ctrl+C copies when
text is selected, else interrupts), Ctrl+Shift+F finds in what was printed,
Shift+PageUp scrolls back, and a Ctrl+click on `src/main.py:12` opens the file
at that line; a right click lists the rest. Emacs Mode and the terminal
frontend keep term.el, where a terminal is a buffer with a buffer's keys.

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

**Extensions** (Ctrl+Shift+X, or View › Extensions) is Emacs's package
manager with a face: every package of GNU ELPA, NonGNU ELPA and MELPA, found
as you type. Install and Remove are one click (the download runs in a child
process, so the editor never waits), a theme has *Use Theme*, a package with
a mode has an On/Off switch, and both are remembered in custom.el
(`eemacs-extensions-theme`, `eemacs-extensions-on`). Packages live where
package.el keeps them (`~/.emacs.d/elpa`) and are made loadable at startup.

Packages are GNU Emacs's own and run unchanged; what they expect of the Emacs
around them is there:

- **What an Emacs built for a window system preloads**: `scroll-bar-mode`,
  `fringe-mode`, `mouse-wheel-up-event`, `image-property`, `set-fontset-font`
  and their kin, so an init.el's `(scroll-bar-mode -1)` and a package's
  `(set-fringe-mode 8)` are calls, not errors.
- **`eemacs --batch`** (and `--script`) is a headless GNU Emacs: `-Q -l FILE
  --eval FORM -f FUNCTION -L DIR`, standard input, exit status. Packages start
  the Emacs they run in to work in the background (async.el, flycheck's Emacs
  Lisp checker, a package's own build step); they find eemacs and it answers.
- **A minibuffer a package draws** (ivy, vertico, their kin: candidates as the
  minibuffer's own lines) is drawn as that package lays it out; eemacs's own
  list steps aside.
- **C-g stops Lisp that runs away**: a loop in a package doesn't take the
  window with it. A question asked where nobody can answer (the installer's
  process) is an error there, not a wait for ever.

How it is checked: the 1500 most downloaded packages of MELPA (96% of all its
downloads) are installed with eemacs's own installer, every file of each is
loaded and its mode turned on, under eemacs and under GNU Emacs 31, and the two
are compared; then each is turned on in the real window (sandboxed) while the
frame is drawn. As of this writing: of 1419
packages (those 1500 that MELPA still has, and what they need), 1408 behave in
eemacs exactly as in GNU Emacs, 10 need a native module, and one waits for a
key in both; in the window 1333 turn on clean and not one makes the frame's
own Lisp fail (the rest decline for their own reasons: the wrong kind of
buffer, a program that isn't installed, a question about a download).
Not supported: packages that load a native module (`module-load`: vterm, jinx);
`module-file-suffix` is nil, which is how they ask.

## Build

One CMake project; one compiler (upstream clang, for mayag's shared PCH).
Init submodules first.

```sh
git submodule update --init --recursive
cmake -S . -B build -G Ninja && ninja -C build && ctest --test-dir build
```

While changing eemacs, build `cmake --preset dev` (-O1, in `build-dev/`) and only
what you run: `ninja -C build-dev eemacs-gui`. ccache and mold (or lld) are used
when installed.

`ninja -C build check` builds everything and runs every test. The acceptance
harness alone is `ninja -C build accept`: both frontends, as a beginner and as
an Emacs user, driven by clicks on what is painted and by keys, down to every
clickable thing on every screen; after each step no Lisp error may have
happened, the frame must match Lisp's, and in the GUI a beginner must read no
word of Emacs's. A new screen or gesture gets its
check in `include/eemacs/elisp/acceptance.hpp`, once for both frontends.
`EEMACS_ACCEPT_TRACE=1` prints a Lisp backtrace with each error.

On macOS AppleClang can't do C++26: pass
`-DCMAKE_CXX_COMPILER=/opt/homebrew/opt/llvm/bin/clang++`.
