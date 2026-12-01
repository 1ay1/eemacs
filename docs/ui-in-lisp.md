# The UI is Lisp

eemacs keeps Emacs's split between C and Lisp, and extends it to everything
on screen. **C++ renders. Lisp decides.** Nothing on screen is decided by
C++ alone: every element has a Lisp value that produced it, and changing
that value changes the screen.

**The test:** for any pixel, a user can find out which Lisp produced it
(`describe-face`, `describe-variable`, `describe-function`) and change it
from init.el, live, without rebuilding anything.

## What C++ keeps

- **Rendering**: a closed vocabulary of primitives, plus layout, text
  shaping, GPU and terminal output, and animation.
- **Buffer redisplay**: text areas drawn from the mirrored `core::Document`s.
  Buffer text never travels as widgets.
- **Input**: key presses and clicks become Emacs events.
- **Hot algorithms, exposed as Lisp primitives (`DEFUN`)**: fuzzy matching,
  project scanning, line diff, the lexer, git status. Lisp calls them, and
  the policy (when, what, how it's shown) stays in Lisp.

Everything else moves to Lisp. That includes eemacs's own look: it ships as
Lisp files that use the same APIs a user has. If the shipped UI needs
something a user can't do, that is a bug in the API.

## Each piece, and the Lisp that owns it

Where Emacs already has a mechanism, eemacs uses it, so existing packages
and existing knowledge keep working.

| On screen | Owned by | Emacs mechanism |
|-----------|----------|-----------------|
| Colours, fonts, every style | faces | `defface`, `set-face-attribute`; themes are `deftheme` |
| Mode line, header line, tab line, tab bar, frame title | format variables | `mode-line-format`, `header-line-format`, `tab-line-format`, `tab-bar-format`, `frame-title-format` |
| Menu bar, context menus, toolbar | keymaps | `[menu-bar]` maps / `easy-menu-define`, `context-menu-functions`, `tool-bar-map` |
| Command palette, quick open, pickers | the minibuffer | `completing-read` + annotations (done) |
| Completion popup, hover, signature help | hooks | `completion-in-region-function` (done), `eldoc-display-functions` |
| Keys | keymaps | done, except the window-owned keys still in C++ |
| Plain command names, summaries, categories | symbol properties | `(put 'save-buffer 'eemacs-title "Save")` |
| Settings page | Customize | generated from `defcustom` groups and their `:type`s |
| Side panels (project tree, problems, outline, git) | buffers in side windows | `display-buffer-alist` with `:side`, so treemacs or dired-sidebar can replace them |
| Cards, pages, bars, dialogs (start page, find bar, onboarding, quit prompt) | eemacs surfaces | the widget language below |
| Motion, corners, shadows, density | options | `defcustom`s (`eemacs-look-*`) |

## The widget language

For rich surfaces that buffers and format strings can't express, a widget
tree is **plain Lisp data**, hiccup-shaped:

```elisp
(define-eemacs-surface find-bar
  :slot '(over-window . top-right)
  :when (and isearch-mode eemacs-beginner)
  (column :gap 6 :pad (8 10) :face eemacs-popup
    (row :gap 8 :align center
      (icon search :face shadow)
      (input :value isearch-string :caret t
             :face (if isearch-success 'default 'error))
      (text (format "%d of %d" isearch-lazy-count-current isearch-lazy-count-total)
            :face shadow))))
```

- **Vocabulary**, small and closed, and renderable by both the GUI (mayag)
  and the terminal (maya): `row column stack text icon keycap badge button
  input list` (virtualized) `scroll image separator spacer buffer` (an
  embedded buffer view).
- **Props**: `:face :gap :pad :align :width :grow :radius :key :help
  :on-click :a11y`. `:on-click` names a command or a closure, and runs as
  input: queued in order with the keys, through `call-interactively`.
- **Slots** say where a surface goes: `left right bottom over-window center
  docked at-point`. Positioning stays the frontend's job, so surfaces
  can't overflow or overlap by accident.
- **No widget state.** State lives in Lisp variables and a surface is a
  function of them (Elm's model, which the frontends already use). That
  makes surfaces testable as data and diffable by `:key`.
- **Typing into an `input`** is ordinary Lisp key handling: the input
  shows a minibuffer, isearch string or buffer. There is no second input
  system.

## Performance contract

- Buffer text stays on the mirror path; it never becomes widgets.
- A surface is recomputed only at a redisplay point, and only when
  invalidated (variable watchers, or `eemacs-ui-invalidate`). It is sent
  only when it differs from last time, as a diff keyed by `:key`.
- Budgets, enforced by tests: chrome evaluation ≤ 1 ms per redisplay;
  keystroke-to-snapshot on a 100k-line file stays where it is today.
- Anything slow in Lisp becomes a C++ primitive. The policy that calls it
  stays in Lisp.

## Both audiences

- **A newcomer** never sees any of this. The Settings page (generated from
  Customize) and the theme gallery are all they touch.
- **An Emacs user** changes anything from init.el with the tools they
  already know: `setq mode-line-format`, `load-theme`, `easy-menu-define`,
  `display-buffer-alist`, `describe-face`.

## Milestones

| # | Moves to Lisp | Done when |
|---|---------------|-----------|
| U1 | **Faces and themes**: each eemacs theme is a `deftheme`; the snapshot carries the face table, sent again on `face_changed` | `(set-face-attribute 'default nil :background "#000")` repaints the GUI; a third-party theme (modus-vivendi) looks right |
| U2 | **Mode line, header line, tab line** from their format variables; eemacs's segments are `:eval` forms | `(setq-default mode-line-format …)` in init.el changes the GUI's mode line |
| U3 | **Menus and command names** from keymaps and symbol properties; core's command table moves to Lisp | `easy-menu-define` in init.el adds a menu; `(put 'cmd 'eemacs-title …)` renames it in the palette |
| U4 | **The widget language and slots**; the find bar, start page, onboarding chooser and quit prompt rewritten in it | a surface defined in init.el appears; those four are no longer C++ |
| U5 | **Settings** generated from `defcustom` groups | a package's options appear on the Settings page |
| U6 | **Side panels as buffers**: project tree, problems list | replacing the project panel with treemacs in init.el works |
| U7 | **No UI decisions left in C++**; the terminal UI renders the same surfaces | `gui/app/editor` holds only the renderer, input mapping and snapshot plumbing |
