# eemacs — the vision

One program, two promises, and neither is a compromise of the other.

1. **To someone who has never used Emacs, eemacs is the best editor they have
   used**: better out of the box than Zed. It's fast, beautiful, and obvious,
   with good defaults and no Lisp anywhere in sight.
2. **To someone who knows Emacs, eemacs *is* Emacs**: their `init.el`, their
   keys, their packages (magit, org, vertico, eglot…), `M-x`, `C-h k`,
   `*scratch*`, all working as they always have, in a modern face.

Every feature is judged against both promises. A feature that delights one
audience and breaks the other is not done.

## Promise 1: better than Zed, out of the box

What a newcomer gets with zero configuration:

- **Opens their work**: `eemacs .` or a folder from the start page shows the
  project tree from disk, quick open (fuzzy, instant on 100k files), project
  search with live results, and tabs for open files.
- **Understands their code**: tree-sitter highlighting, language servers started
  on their own (diagnostics, hover, go-to-definition, references, rename,
  completion, format on save), and a problems list.
- **Knows their history**: git status in the tree, change bars in the gutter,
  inline blame, and staging hunks without leaving the editor.
- **Speaks their keyboard**: `Ctrl/⌘+S`, `+P`, `+Shift+P`, `+F`, `+Z`,
  `+C/X/V` work as on every other app. Menus and a command palette find every
  command by its plain name. Every action is also clickable.
- **Never shows Lisp in Beginner mode**: settings are a Settings page with
  switches and previews, errors read as sentences, and no screen requires
  knowing what a buffer, a mode or `C-x` is.
- **Feels instant**:

  | Measure | Target |
  |---------|--------|
  | Keystroke to pixels | under one frame (8 ms at 120 Hz), on a 100k-line file |
  | Launch to first frame | under 150 ms, with `init.el` run |
  | Scrolling and resizing | never drop a frame |

  The benchmarks (`*-bench`) and work budgets in the tests hold these.
- **Looks finished**: real typography, themes checked for contrast, smooth
  motion, and layouts audited for overflow at every size, in GUI and terminal.

## Promise 2: it is Emacs

- **init.el runs unmodified.** Errors are reported like Emacs reports them, and
  the forms before an error keep their effect.
- **Every Emacs key and command works**, including keyboard macros,
  `universal-argument`, the minibuffer, recursive edits, `C-g`, and
  `C-h k/f/v`.
- **Packages install and run**: `package.el` (ELPA/MELPA), `use-package`, and
  the big ones (magit, org, vertico/consult/orderless, corfu, eglot,
  which-key, evil). Their buffers, faces, overlays, keymaps and hooks show
  and behave as in Emacs.
- **Everything observable in Emacs is observable in Lisp here.** That includes
  buffers, point, mark, windows, frames, keymaps, hooks, faces, timers,
  processes and variables. If eemacs adds a feature (the file tree, quick open,
  the palette), it is also a Lisp command with Lisp-visible state and
  customisation variables.
- **Emacs Mode** (Help › Emacs Mode) shows the Emacs vocabulary: symbols,
  `C-x` notation, `*scratch*`, `init.el`. Beginner mode is the same program,
  named differently.

## The architecture that keeps both promises

**elispp is the backend of everything.** All editor state lives in the Lisp
engine. The C++ frontends are what a display and a keyboard are to GNU Emacs:
redisplay and input. Nothing more.

```
            UI thread (per frontend)                    Lisp thread (one)
 ┌─────────────────────────────────────┐      ┌──────────────────────────────────┐
 │ mayag (GPU) / maya (terminal)       │ keys │ elispp                            │
 │  input → Emacs events ──────────────┼─────►│  command loop, keymaps, commands  │
 │                                     │      │  buffers, point/mark, undo        │
 │  widgets draw immutable snapshots ◄─┼──────┤  windows, frames, minibuffer      │
 │  (core::Document versions, O(1)     │ snap │  modes, hooks, faces, timers      │
 │   copies, line stamps)              │      │  processes, files, packages       │
 └─────────────────────────────────────┘      └──────────────────────────────────┘
```

- **One owner of mutable state.** Only the Lisp thread changes editor state.
  The UI never holds a live buffer. It draws a published snapshot, so drawing
  never races editing and never blocks on Lisp.
- **Deltas, not diffs.** elispp reports every change to a displayed buffer
  (`BufferObserver`: start, old end, new end). The bridge applies it to that
  buffer's `core::Document` mirror as one `TextEdit`, so line stamps, the
  incremental lexer and the renderer's row cache work exactly as they do now.
  Nothing re-reads or re-diffs a whole buffer after the first load.
- **Snapshots at Emacs's redisplay points.** A snapshot is published when the
  command loop waits for input or Lisp calls `redisplay`/`sit-for`. That is
  where Emacs redisplays, so what the user sees always matches a consistent
  state.
- **Keys go to Lisp.** The frontend turns key presses into Emacs events and
  queues them. Everything else is Lisp: key lookup, prefix keys, `C-g`,
  macros. Beginner keys are a Lisp keymap (a minor mode on top of
  `global-map`), so a newcomer's `Ctrl+S` and an Emacs user's `C-x C-s` both
  call `save-buffer`. An Emacs user's `global-set-key` just works.
- **C++ widgets are the face of Lisp features.** The palette, the completions
  list and the find-file dialog are frontends for `completing-read` and the
  minibuffer. The mode line, tab bar and Settings page draw Lisp state. The
  file tree, quick open and project search are fast C++ behind Lisp commands
  and variables.
- **Speed lives in C++, behaviour in Lisp.** Whatever has to be fast (layout,
  shaping, lexing, fuzzy matching, file scanning, search) is C++. Whatever a
  user would customise (bindings, commands, modes, hooks, settings) is Lisp.
  Lisp calls into the C++ parts through `DEFUN` primitives.
- **The UI is GNU Emacs's Lisp too.** Every part of the screen is drawn from
  Emacs's own display model (faces, text and display properties, overlays,
  format variables, windows, child frames, images, keymaps as menus,
  Customize); C++ only renders it, as a window system does. eemacs's
  polished UI ships as ordinary Emacs packages that also run in GNU Emacs.
  See [docs/ui-in-lisp.md](docs/ui-in-lisp.md).
- **core stays engine-free.** `eemacs::core` (names, settings, the document,
  edit math) and the widget libraries never link elispp, so their tests are
  hermetic and fast. Only `eemacs::elisp` and the apps link the engine.

## Where it stands, and the road

The frontends today are **test benches**: sample buffers and C++ reducers that
fake editing, so every widget could be built and verified. The road replaces
the fakes with the engine, one milestone at a time. Each milestone has an exit
test.

| # | Milestone | Done when |
|---|-----------|-----------|
| M0 | init.el runs in elispp; settings it sets are locked on the Settings page | ✅ `eemacs-elisp-tests` |
| M1 | **The engine**: a persistent Lisp thread; keys in, snapshots out; buffers mirrored by deltas; real files open, edit and save through Emacs commands | ✅ headless test: `C-x C-f file RET`, type, `C-x C-s` → file on disk; the mirror equals `buffer-string` after random edits; `kill-emacs` ends the engine, not the process |
| M2 | **Frontends on the engine**: text areas show Lisp buffers; windows are Lisp windows; the mode line and minibuffer draw Lisp state; sample buffers are gone | GUI ✅ (`eemacs-gui [FOLDER\|FILE…]`; `--bench` is the widget bench): Lisp keys and clicks, vertico-style completion (`eemacs-complete-mode`; the beginner's palette), ⌘ keys as `s-` bindings, menus and the search box run Lisp commands, the OS clipboard. TUI next |
| M3 | **Projects**: open a folder; tree from disk; quick open; project search; tabs | GUI mostly ✅: panel from disk with git status, refreshed on focus; quick open (`project-find-file`); Find in Project (⌘⇧F, live ripgrep); change bars against HEAD; auto-revert; workspace tabs are `tab-bar`. Left: panel file operations, the 100k-file timing exit test |
| M4 | **Code intelligence**: tree-sitter fontification; LSP (eglot-compatible) diagnostics, hover, xref, completion | GUI mostly ✅: eglot starts by itself when a server is installed; flymake problems drawn (underline, gutter, inline, counts); completion popup; F12 / ⌘-click / Shift+F12 / F2 / format / quick fix. Left: hover cards from eldoc, tree-sitter faces, signature help |
| M5 | **Packages**: package.el installs from ELPA/MELPA; magit, org, vertico, consult, corfu, which-key run and render | a stock Doom/Spacemacs-free `init.el` with those packages loads and works |
| M6 | **Zed parity and beyond**: the out-of-the-box checklist above, measured | the newcomer checklist passes, and the latency targets hold in CI |
