# The UI is Lisp, and it is GNU Emacs's Lisp

Every part of the eemacs UI can be programmed in Emacs Lisp, using the same
display model GNU Emacs has: frames, windows, buffers, faces, text and
display properties, overlays, format variables, keymaps and images.
eemacs adds no UI language of its own. eemacs's polished look is written as
ordinary Emacs packages on top of that model, so:

- **Anything a user or package does to the UI in GNU Emacs works in eemacs.**
  doom-modeline, corfu, posframe, vertico-posframe, which-key, dashboard,
  treemacs and themes all draw the way they do in Emacs.
- **eemacs's own UI packages run in GNU Emacs too.** The start page, find
  bar, palette and mode line are `.el` files that load in `emacs` 31,
  possibly looking plainer there.

**C++ renders. Lisp decides.** The GUI is a window system for Emacs, the
way NS, PGTK and w32 are. It draws what Emacs's display model says, and
decides nothing itself.

## The model, and what eemacs renders from it

| GNU Emacs mechanism | Used for in eemacs |
|---------------------|--------------------|
| **faces** (`defface`, `set-face-attribute`, `deftheme`, `face-remap`) | every colour, font, weight, box, underline; themes |
| **text properties and overlays** (`face`, `display`, `invisible`, `before-string`/`after-string`, `line-prefix`, `wrap-prefix`, `mouse-face`, `help-echo`, `keymap`, `cursor`) | syntax highlighting (font-lock, treesit), inline diagnostics, inlay hints, folded regions, buttons, links |
| **display specs** (`(space …)`, `(image …)`, `(raise …)`, `(height …)`, `(margin …)`, strings) | icons, alignment, big headings, gutter content |
| **fringes and margins** (`fringe-bitmap`, `define-fringe-bitmap`, `left-margin-width`) | change bars, problem dots, breakpoints |
| **format variables** (`mode-line-format`, `header-line-format`, `tab-line-format`, `tab-bar-format`, `frame-title-format`) | status bar, breadcrumbs, file tabs, workspace tabs, title |
| **windows** (`display-buffer-alist`, side windows, `window-parameters`) | the project panel, problems list, terminal, every split |
| **frames and child frames** (`make-frame` with `parent-frame`, frame parameters) | every floating surface: completion popup, palette, find bar, hover cards, which-key |
| **images** (`create-image`, `svg.el`) | icons, the logo, diagrams, previews |
| **keymaps as menus** (`[menu-bar]`, `easy-menu-define`, `context-menu-functions`, `tool-bar-map`, `x-popup-menu`) | the menu bar, context menus, toolbar |
| **minibuffer** (`completing-read`, annotations, `completion-in-region-function`) | pickers and completion |
| **Customize** (`defcustom`, `defgroup`, `:type`) | the Settings page, generated from the groups |
| **symbol properties** | plain command names and summaries for beginners |

A rich surface is a **buffer**, built with `insert` and `propertize`,
styled by faces, with SVG icons and buttons. It is shown in a side window
or a child frame. This is how dashboard, treemacs and corfu already work.
A button is a text property or `button.el`, and clicking it runs a command
through the command loop like any key.

## Going beyond GNU Emacs, compatibly

Where eemacs can look better than GNU Emacs, the extra is a
**frame parameter, text property, display spec key or option that GNU
Emacs ignores**. It is never a new face attribute: GNU signals an error on
an unknown one.

- **Child frame parameters**: `(eemacs-radius . 12)`, `(eemacs-shadow . t)`,
  `(eemacs-blur . t)`, `(eemacs-anchor . (window top-right))`. GNU Emacs
  keeps unknown frame parameters and ignores them.
- **Text properties**: `eemacs-radius` on a span with a `:box` face draws a
  pill, and `eemacs-icon` names a built-in icon (an SVG fallback rides
  along in `display`).
- **Options**: `eemacs-look-motion`, `eemacs-look-density`, and similar.

In GNU Emacs the same code shows a square popup without a shadow. It still
works.

## What C++ keeps

- **Redisplay**: drawing frames, windows and buffers from the model above.
  This is the main engineering work: text properties and overlays, display
  specs, fringes and margins, and format-mode-line output, all drawn with
  mayag (GPU) or maya (terminal).
- **A window-system terminal** in elispp: `make-frame` and child frames
  with their parameters, `display-graphic-p`, `window-system`, font
  metrics, `posn-at-point`, `window-text-pixel-size`, images.
- **Input**: events in Emacs's format, including mouse events with
  positions, so `mouse-1` bindings, `mouse-face` and drag work.
- **Hot algorithms as `DEFUN` primitives**: fuzzy matching, project scan,
  line diff, git status, and the fast lexer as a font-lock backend.

## Performance: faster than GNU Emacs, by construction

GNU Emacs is slow for specific reasons: redisplay runs Lisp for every
window on every cycle, finds line N by counting newlines, re-scans overlays
per glyph, diffs glyph matrices, and blocks the screen while a command
runs. eemacs keeps the same Lisp model and avoids each of these:

1. **Lisp never runs per frame.** Animation, scrolling, resizing, hover,
   cursor blink and smooth motion are pure C++ at the display's refresh
   rate. Lisp runs only at redisplay points: after a command, or when a
   timer or process changed something.
2. **The UI never waits for Lisp.** The window always draws the last
   snapshot; input is queued. A slow command delays its own result, never
   the frame, the scroll or the next keystroke's echo.
3. **Deltas, never re-reads.** Buffer text and its properties reach the
   frontend as changes (BufferObserver), applied to the mirror. Properties
   and overlays are kept as per-line runs under the same line stamps, so a
   face change redraws only its lines.
4. **Only what's visible.** Fontification (jit-lock, treesit) covers the
   visible lines plus a margin. Overlays are queried per visible line from
   an index (`core::Overlays`, O(log n + k)), not by scanning the buffer.
   Format lines are evaluated only for windows on screen.
5. **Only what changed.** Each piece of chrome (each window's mode line,
   header line, tab line, each child frame) carries the ticks it depends on
   (buffer modiff, point line, window configuration, face generation) and
   is re-evaluated only when one of them moved. Snapshots share structure,
   rows are cached by stamp, and mayag re-shades only the tiles that
   changed.
6. **Fast Lisp, C++ where it's hot.** elispp's compiler beats GNU Emacs's
   native compiler on its benchmarks. Anything that measures hot (fuzzy
   matching, the lexer, diffs, scans) is a C++ primitive that Lisp calls.
7. **Fast start.** elispp restores a heap snapshot (about 65 ms), and
   init.el runs before the first frame.

**Budgets, enforced by tests** (a regression fails the build, not a review):

| Measure | Budget | Today |
|---------|--------|-------|
| Keystroke to new snapshot, 100k-line file | < 1 ms | 66 µs |
| Per-keystroke frame description in Lisp | < 100 µs | 28 µs |
| Frame render work per input (tiles re-shaded, rows rebuilt) | `eemacs-gui-tests` work budgets | holding |
| Launch to first frame, with init.el | < 150 ms | ~70 ms engine start |
| Chrome re-evaluation per redisplay (D3 onwards) | < 1 ms | — |

Every milestone below adds its own measurement to this table and must keep
the existing rows within budget.

## Both audiences

A newcomer sees none of this: the shipped packages give them the polished
UI, and Settings and the theme gallery are all they need. An Emacs user
programs every part of it with what they already know.

## Milestones

| # | Moves to the display model | Done when |
|---|----------------------------|-----------|
| D1 | **Faces and themes**: the GUI draws Lisp's face table; eemacs themes become `deftheme`s; `face_changed` repaints | `(set-face-attribute 'default nil :background "#000")` repaints; `modus-vivendi` looks right |
| D2 | **Properties and overlays in buffers**: face runs (font-lock / treesit), `display` (space, image, string, height), `invisible`, before/after-string, prefixes, `mouse-face`, `help-echo` | a buffer built by dashboard renders as in Emacs; treesit colours show |
| D3 | **Format lines**: mode line, header line, tab line, tab bar drawn from `format-mode-line` output | doom-modeline or a `setq-default mode-line-format` in init.el changes the GUI |
| D4 | **Frames**: elispp gets a window-system terminal; child frames with parameters; mouse events with positions | posframe and corfu show their child frames; eemacs's popups are child frames |
| D5 | **Fringes, margins, images, SVG** | change bars and icons come from Lisp; `svg.el` drawings display |
| D6 | **Menus and toolbar from keymaps**; `context-menu-mode` | `easy-menu-define` in init.el adds a menu |
| D7 | **Settings from Customize** | a package's `defcustom`s appear on the Settings page |
| D8 | **eemacs's UI as packages**: `eemacs-dashboard`, `eemacs-find`, `eemacs-palette`, `eemacs-modeline`, `eemacs-panel` replace the C++ widgets | each loads and works in GNU Emacs 31; `gui/app/editor` keeps only the renderer and input |

The find bar committed in `aaf74e3` is drawn in C++, so it is a stopgap.
D4 and D8 replace it with `eemacs-find`: a child frame showing a buffer.
