# eemacs

A modern face for Emacs, in type-driven C++26. Two frontends draw the same
widget tree; a shared core says what everything is called.

```
core/   eemacs::core — commands (two names each), key notation, search. No UI deps.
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

## Build (macOS)

AppleClang can't do C++26. Init submodules first.

```sh
git submodule update --init --recursive
cmake -S tui -B tui/build -G Ninja -DCMAKE_CXX_COMPILER=/opt/homebrew/opt/gcc/bin/g++-16 && ninja -C tui/build
cmake -S gui -B gui/build -G Ninja -DCMAKE_CXX_COMPILER=/opt/homebrew/opt/llvm/bin/clang++ && ninja -C gui/build
tui/build/bin/eemacs-core-tests && tui/build/bin/eemacs-tui-tests && gui/build/bin/eemacs-gui-tests
```

The TUI needs g++ (Homebrew libc++ lacks `<inplace_vector>`); the GUI needs
upstream clang (mayag's shared PCH).
