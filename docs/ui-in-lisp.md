# The UI: GNU Emacs's display model for content, native chrome fed by Lisp

Every part of the eemacs UI can be programmed in Emacs Lisp, with the
mechanisms GNU Emacs already has. eemacs adds no UI language of its own.
The UI has two layers:

- **Content is GNU Emacs's display model, rendered.** Buffers, windows,
  faces, text and display properties, overlays, fringes, format lines and
  child frames are drawn exactly as Lisp describes them. This is what
  packages use (magit, org, dired, compilation, flymake, doom-modeline,
  corfu, posframe, which-key, dashboard), so it must be faithful.
- **eemacs's chrome is native C++, and everything it shows comes from
  Lisp.** The palette, find bar, completion popup, sidebar, tabs, start
  page and Settings are mayag widgets: they animate, lay out and hit-test
  at the display's refresh rate and never wait for Lisp or the collector.
  Their *content and behaviour* come from GNU mechanisms:

  | Native widget | Driven by |
  |---------------|-----------|
  | palette, pickers | `completing-read`, completion tables, `annotation-function`, `affixation-function` |
  | completion popup | `completion-at-point-functions` |
  | colours, fonts of all chrome | faces (`load-theme`, `set-face-attribute`, `custom-set-faces`) |
  | key hints, menus, context menus | keymaps, `easy-menu-define`, `context-menu-functions` |
  | Settings | `defcustom` / `defgroup` |
  | status bar, tabs | `mode-line-format`, `tab-line-format`, `tab-bar-format` |
  | find bar | isearch state (`isearch-string`, `isearch-forward`, lazy-highlight counts) |

  **Yielding:** when a user enables a package that draws its own version
  (vertico, corfu, posframe, doom-modeline, a custom `mode-line-format`),
  the native widget steps aside and the package's buffer or child frame is
  rendered instead. A user's init.el always wins.

So anything a user or package does to the UI in GNU Emacs works in eemacs,
and an init.el written for eemacs is still a GNU Emacs init.el.

**C++ renders. Lisp decides.** For content the GUI is a window system for
Emacs, the way NS, PGTK and w32 are. For chrome it is a native skin over
Emacs's own data.

## The model, and what eemacs renders from it

| GNU Emacs mechanism | Used for in eemacs |
|---------------------|--------------------|
| **faces** (`defface`, `set-face-attribute`, `deftheme`, `face-remap`) | every colour, font, weight, box, underline; themes |
| **text properties and overlays** (`face`, `display`, `invisible`, `before-string`/`after-string`, `line-prefix`, `wrap-prefix`, `mouse-face`, `help-echo`, `keymap`, `cursor`) | syntax highlighting (font-lock, treesit), inline diagnostics, inlay hints, folded regions, buttons, links |
| **display specs** (`(space …)`, `(image …)`, `(raise …)`, `(height …)`, `(margin …)`, strings) | icons, alignment, big headings, gutter content |
| **fringes and margins** (`fringe-bitmap`, `define-fringe-bitmap`, `left-margin-width`) | change bars, problem dots, breakpoints |
| **format variables** (`mode-line-format`, `header-line-format`, `tab-line-format`, `tab-bar-format`, `frame-title-format`) | status bar, breadcrumbs, file tabs, workspace tabs, title |
| **windows** (`display-buffer-alist`, side windows, `window-parameters`) | the project panel, problems list, terminal, every split |
| **frames and child frames** (`make-frame` with `parent-frame`, frame parameters) | floating surfaces packages create: posframe, corfu, which-key, hover cards |
| **images** (`create-image`, `svg.el`) | icons, the logo, diagrams, previews |
| **keymaps as menus** (`[menu-bar]`, `easy-menu-define`, `context-menu-functions`, `tool-bar-map`, `x-popup-menu`) | the menu bar, context menus, toolbar |
| **minibuffer** (`completing-read`, annotations, `completion-in-region-function`) | pickers and completion |
| **Customize** (`defcustom`, `defgroup`, `:type`) | the Settings page, generated from the groups |
| **symbol properties** | plain command names and summaries for beginners |

A package's rich surface is a **buffer**, built with `insert` and
`propertize`, styled by faces, with SVG icons and buttons, shown in a side
window or a child frame. Clicking a button runs a command through the
command loop like any key.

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
- **The chrome**: palette, find bar, popup, sidebar, tabs, start page,
  Settings, as native widgets reading the Lisp data listed above, each
  yielding to a package that replaces it.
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
7. **Fast start.** elispp restores a heap snapshot (about 26 ms: what
   opening code needs is in it, `eemacs-at-hand.el`), and
   init.el runs before the first frame.

### The collector never runs while you type

elispp's collector is a non-moving mark/sweep. With eglot and flymake
loaded the live heap is about 8 MB and a full collection takes about 7 ms,
almost all of it marking. Two rules keep that off the keystroke path:

- **Idle collection.** While a command runs, allocation never triggers a
  collection unless the heap grows past a hard ceiling
  (`gc-cons-threshold` scaled to the live heap, never below 64 MB). The
  engine collects when Lisp goes idle, after the snapshot for the last
  command has been published, so the frame shows before the pause. Input
  that arrives during an idle collection waits at most one collection.
- **Parallel marking** (next): mark on worker threads to bring the idle
  collection itself under 2 ms.

**Budgets, enforced by tests** (a regression fails the build, not a review):

| Measure | Budget | Today |
|---------|--------|-------|
| Keystroke to new snapshot, 100k-line file | < 1 ms | 66 µs |
| Per-keystroke frame description in Lisp | < 100 µs | 28 µs |
| Frame render work per input (tiles re-shaded, rows rebuilt) | `eemacs-gui-tests` work budgets | holding |
| Launch to first frame, with init.el | < 150 ms | ~70 ms engine start |
| Collections during a command (96 MB in one command; 200-key typing burst) | 0 | 0, enforced by `eemacs-elisp-tests` |
| Face table read (only after a face changes; never per keystroke) | < 2 ms | ~110 µs |
| Keystroke in a font-locked 20k-line C file (cc-mode hooks + jit-lock + snapshot) | < 8 ms (one 120 Hz frame); GNU Emacs 31 itself ~2.5 ms | ~4 ms |
| Chrome re-evaluation per redisplay (D3 onwards) | < 1 ms | frame-state with a custom mode line + header line: ~55 µs (budget 100 µs, enforced) |

Every milestone below adds its own measurement to this table and must keep
the existing rows within budget.

## The two goals

This design exists for the two goals in VISION.md and nothing else:

- **Better UI and UX than Zed for non-Emacs users:** native chrome, Zed's
  keys, instant response; they never see Lisp, buffers or modes.
- **State-of-the-art Emacs for Emacs users:** their init.el, packages and
  display customizations work as in GNU Emacs, and they can reprogram the
  chrome with mechanisms they already know.

## Milestones

| # | Milestone | Done when |
|---|-----------|-----------|
| D1 | **Faces and themes**: the GUI draws Lisp's face table; eemacs themes become `deftheme`s; `face_changed` repaints | `(set-face-attribute 'default nil :background "#000")` repaints; `modus-vivendi` looks right — **done** (`eemacs-gui-theme`); syntax runs still classified by core's lexer until D2 |
| D2 | **Properties and overlays in buffers**: face runs (font-lock / treesit), `display` (space, image, string, height), `invisible`, before/after-string, prefixes, `mouse-face`, `help-echo` | a buffer built by dashboard renders as in Emacs; treesit colours show — *started*: syntax colours are font-lock's `face` runs, fontified on demand like redisplay (core's lexer only for buffers without font-lock) |
| D3 | **Format lines**: mode line, header line, tab line, tab bar from `format-mode-line`; the native status bar yields to a customized `mode-line-format` | doom-modeline or a `setq-default mode-line-format` in init.el changes the GUI — *mode line and header line done* (`eemacs-gui-faces`); tab line / tab bar next |
| D4 | **Frames**: elispp gets a window-system terminal; child frames with parameters; mouse events with positions | posframe and corfu show their child frames — *child frames drawn* (`eemacs-gui-childframe`); real corfu places its popup under point (`eemacs-gui-packages`; `posn-at-point` answers on text frames); real posframe sizes itself with `fit-frame-to-buffer` and floats under point; input focus in a child frame not yet |
| D5 | **Fringes, margins, images, SVG** | change bars and icons come from Lisp; `svg.el` drawings display — *done*: margins and fringes (`eemacs-gui-margins`); images (`eemacs-gui-images`): `insert-image`, `put-image`, svg.el, PNG and SVG decoded by mayag itself on a worker, sized as Emacs sizes them (`:width`/`:height`/`:max-*`/`:scale`), `image-size` and `display-images-p` answer, lines with tall images grow. Not yet: JPEG/GIF/WebP, `:ascent`, slices, animation |
| D6 | **Menus and toolbar from keymaps**; `context-menu-mode` | `easy-menu-define` in init.el adds a menu |
| D7 | **Settings from Customize** | a package's `defcustom`s appear on the Settings page — *done* (`eemacs-gui-custom`: Packages tab; booleans and choices native, others open Customize) |
| D8 | **Yielding**: each native widget detects its package replacement (vertico, corfu, posframe, doom-modeline, which-key) and steps aside | enabling vertico in init.el shows vertico's minibuffer, not the native palette — *completion done* (`eemacs-gui-yield` with fido-vertical-mode; real vertico + marginalia in `eemacs-gui-packages`); mode line yields since D3 (real doom-modeline draws as itself, the frame status bar steps aside); dashboard starts through GNU's startup hooks; which-key's popup comes up after a prefix key (idle timers run while Emacs waits for input), as a bare side window at Lisp's height; evil's per-state cursor (`cursor-type`) and mode-line tag draw; vertico-posframe shows the minibuffer in a centred child frame (consult-line with orderless works there) |

The find bar committed in `aaf74e3` is native chrome over isearch state,
which is the intended shape.
