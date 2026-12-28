# eemacs — the vision

1. **For people who don't use Emacs: a better UI and UX than Zed.**
2. **For people who use Emacs: the state-of-the-art Emacs.**

That's it. Every feature is judged against both. A feature that helps one
audience and hurts the other isn't done.

## Goal 1: a better UI and UX than Zed, for non-Emacs users

What a newcomer gets with zero configuration:

- **Opens their work**: `eemacs .` or a folder from the start page shows the
  project tree from disk, quick open (fuzzy, instant on 100k files), project
  search with live results, and tabs for open files.
- **Understands their code**: tree-sitter highlighting, language servers started
  on their own (diagnostics, hover, go-to-definition, references, rename,
  completion, format on save), and a problems list.
- **Knows their history**: git status in the tree, change bars in the gutter,
  inline blame, and staging hunks without leaving the editor.
- **Works on other computers as on this one**: a folder on a server, over SSH, is
  a project like any other, with its own terminals and language servers. Nothing
  waits for the network but what is on the other end of it, and a connection
  that drops loses nothing.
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
  | A file on a server | one round trip to open, one to save (after the first), none to look at again |
  | Scrolling and resizing | never drop a frame |

  The benchmarks (`*-bench`) and work budgets in the tests hold these.
- **Looks finished**: real typography, themes checked for contrast, smooth
  motion, and layouts audited for overflow at every size, in GUI and terminal.

## No AI of its own

"Like Zed" means the UI and the UX. eemacs has no agent panel, no edit
predictions, no model picker and no account, and won't grow them. An agent is a
program in a terminal: people install the one they like and run it there. Emacs
packages (gptel, agent-shell and others) are there for who wants AI in a buffer.

So the terminal is held to a higher bar than "has a terminal":

- **It runs an agent as well as a terminal app does**: true colour, the kitty
  keyboard, Shift+Enter for a new line, pasted pictures, dropped files, links.
- **It says which one needs you**: a tab is named for its program, marked while
  that works and when it wants an answer; the desktop hears of it when you are
  in another window.
- **It is told what you mean**: Ctrl+> names the file, or the lines selected, in
  the terminal.
- **What it changes shows**: files changed on disk are read again, and the git
  panel and change bars are where its work is reviewed.

## Goal 2: the state-of-the-art Emacs, for Emacs users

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

The frontends began as **test benches** on sample buffers; since M2 both run on
the engine. Each milestone has an exit test.

| # | Milestone | Done when |
|---|-----------|-----------|
| M0 | init.el runs in elispp; settings it sets are locked on the Settings page | ✅ `eemacs-elisp-tests` |
| M1 | **The engine**: a persistent Lisp thread; keys in, snapshots out; buffers mirrored by deltas; real files open, edit and save through Emacs commands | ✅ headless test: `C-x C-f file RET`, type, `C-x C-s` → file on disk; the mirror equals `buffer-string` after random edits; `kill-emacs` ends the engine, not the process |
| M2 | **Frontends on the engine**: text areas show Lisp buffers; windows are Lisp windows; the mode line and minibuffer draw Lisp state; sample buffers are gone | ✅ GUI (`eemacs [FOLDER\|FILE…]`, one command; `-nw` or no display runs the terminal frontend; `--bench` is the widget bench) and TUI share startup, frame plan, keys, faces and change bars (core): Lisp keys and clicks, vertico-style completion (`eemacs-complete-mode`; the beginner's palette), ⌘ keys as `s-` bindings, menus and the search box run Lisp commands, the OS clipboard |
| M3 | **Projects**: open a folder; tree from disk; quick open; project search; tabs | GUI mostly ✅: panel from disk with git status, refreshed on focus (Ctrl+B); quick open (`project-find-file`); Find in Project (⌘⇧F, live ripgrep); change bars against HEAD, inline blame, stage / undo a change from the gutter; auto-revert; workspace tabs are `tab-bar`; a terminal panel (Ctrl+`); panel file operations. Left: the 100k-file timing exit test |
| M4 | **Code intelligence**: tree-sitter fontification; LSP (eglot-compatible) diagnostics, hover, xref, completion | GUI mostly ✅: eglot starts when a file opens if a server is installed; tree-sitter modes by default, grammars built on first use; flymake problems drawn (underline, gutter, inline as sentences, counts); hover cards from eldoc (the server's hover, docstrings); completion popup; format on save; F12 / ⌘-click / Shift+F12 / F2 / format / quick fix; signature help; a language picker in the status bar |
| M5 | **Packages**: package.el installs from ELPA/MELPA; magit, org, vertico, consult, corfu, which-key run and render | a stock Doom/Spacemacs-free `init.el` with those packages loads and works |
| M6 | **Zed parity and beyond**: the out-of-the-box checklist above, measured | the newcomer checklist passes, and the latency targets hold in CI |
