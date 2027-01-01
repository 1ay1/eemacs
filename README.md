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

## Markdown

Ctrl+Shift+V shows a Markdown file as a page, Ctrl+K V beside its text: it
follows what you type and where you scroll. It reads all of CommonMark, what
GitHub adds (tables, tasks, alerts, footnotes, `:emoji:`, maths, Mermaid
diagrams) and the HTML of a README. Formulas and diagrams are drawn by eemacs
itself: no browser, nothing to install, and nothing is asked of the network
(pictures on the web are links until you ask for them). Select and copy, tick a
task, fold a `<details>`, double-click to go to the text; a right click opens
the page in the browser, or writes it as one HTML file. In a terminal the same
page is drawn in cells: formulas in letters, and flowcharts, sequence, state,
class and entity diagrams, pies, Gantt charts and mindmaps in lines and boxes.

Writing it: Enter goes on with a list, Tab nests it and numbers follow; Tab
walks a table and lines it up; `*`, `_` and `` ` `` go around what is selected;
an address pasted over words makes a link, a picture pasted is kept beside the
file; `](` offers files and headings; links that lead nowhere are underlined.
F2 on a heading renames it and the links to it, in every file of the project;
Shift+F12 lists where it is linked from.

## Languages

Nearly every language GitHub knows is recognised, coloured, commented and
indented, with nothing to install. For more than eighty a language server
comes by itself the first time you open a file (Settings turns that off).
Pages, components and templates are laid out by their tags and blocks, tags
close themselves, and Ctrl+/ knows the script from the markup.
Format Document and saving use your project's prettier, biome, ruff or black,
and eslint, ruff and shellcheck say what they find as you type.

## Previews

**Preview**, at the end of a file's tabs (Ctrl+K V, or Ctrl+Shift+V in its
place), shows the file as what it is, and follows what you type; clicked again
it closes, and where it took the text's place it reads **Text**, the way back:

- **CSV and TSV** are a table: a click on a name sorts, Enter edits a cell in
  the file itself, what is selected is added up under it. A million rows are
  read and sorted off to the side; only those in sight are ever drawn.
- **HTML** is the page, drawn by the browser built in, before it is saved.
- **Jupyter notebooks** open as notebooks: words, code, and what it printed and
  plotted. Nothing in them is run.
- **PDFs** open as pages, with their table of contents beside them (F9; `G`
  goes to a chapter, `[` and `]` to the one before or after): Find, select
  and copy, links, zoom, thumbnails. Selected text can be highlighted,
  underlined, struck out or given a note, and forms filled in (Tab goes to the
  next field), saved in the file itself. A page, or a part of one (`X`), can be
  copied as a picture; files attached to it can be saved. Written again (LaTeX
  ran), the page is drawn anew where you were. They are read by a process of
  their own, with [Poppler](https://poppler.freedesktop.org)'s library or
  programs, which the system has to have.
- **Films and songs** play in their window, whatever mpv can play. The time line
  shows the frame under the pointer and the chapters; a panel (V) has the rest:
  subtitles in one language or two, their timing, size, height and colours, a
  file of them dropped on the film, a line of them looked for and gone to
  (`ffmpeg`); the sound's tracks, timing, tone and an even loudness; the
  picture's shape and colours; speed, a part over and over, a time to stop. H
  says the last line again, W fills the pane, F the screen, and each opens where
  you left off. A song's time line is its loudness, and the next one in its
  folder follows. `?` lists the keys. They are played by a process of their
  own, with [mpv](https://mpv.io)'s library, which the system has to have.
- **Mermaid** files (`.mmd`) are the diagram, **fonts** a sheet of their
  letters.
- **Pictures** open as pictures: PNG, JPEG, GIF, SVG, BMP, ICO, XPM, XBM and PNM
  by eemacs's own code; WebP, AVIF, HEIC, JPEG XL and TIFF where the system has
  their libraries. Those that move play (Space pauses).
- **Word documents** (`.docx`, `.odt`, `.rtf`, and `.doc` back to Word 6),
  **slides** (`.pptx`, `.odp`, `.ppt`) and **books** (`.epub`, `.fb2`) are read by
  eemacs itself, with their tables, pictures and notes; a `.docx`'s formulas, comments and unaccepted
  changes too. **Workbooks** (`.xlsx`, `.ods`, and `.xls` back to Excel 4) open as
  tables with their sheets' names over them. All of them are only shown, never
  changed.
- **Archives** (zip, jar, tar and its kinds, 7z, rar, iso, deb, rpm, cpio) open
  as a list of folders and files: a click opens a file to read, Extract Here
  takes all of it out, to a new folder. ZIP is read by eemacs itself, the
  others by [libarchive](https://libarchive.org) where the system has it, discs
  written as UDF by 7-Zip.
- **Databases** (SQLite, whatever the file is called) open as the list of their
  tables; a click shows a table's rows, ten thousand at a time, and Find looks
  through all of them. Read by the system's SQLite library, never written.
- **Programs and other files that aren't text** open as their bytes: where,
  the numbers, the letters, and a line that says what the file is. Any size, a
  piece at a time; Find takes text or bytes, and Open as Text is a click away.
- **Letters** (.eml, .mht) are pages, and a box of them (.mbox) is a list to
  click on. Attached files open from the page. Nothing is loaded from the web.
- **Calendars** (.ics), **address cards** (.vcf), **certificates** and
  **torrents** are pages that say what is in them.
- **Org** and **reStructuredText** are read by eemacs itself. LaTeX, Typst,
  Textile and MediaWiki files are pages where `pandoc` is installed.

A terminal shows the tables and the documents too, plays the films and songs,
and shows a PDF's text; pictures and films are drawn in full where the terminal
can (kitty, Ghostty), in blocks of colour elsewhere. Over ssh a picture that
moves stands still there: every frame would go down the wire.

What a file is shown as is a table in Lisp, and your own go in it:

```elisp
(eemacs-add-preview "\\.adoc\\'" :program '("downdoc" "-"))   ; a program that writes Markdown
(eemacs-add-preview "\\.log\\'" :text #'my-log-as-markdown)   ; or a function
```

## Terminal

Ctrl+\` opens the terminal panel. In the GUI's Beginner setup each tab is a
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

eemacs has no AI of its own, by design (VISION.md): run the agent you like in a
terminal. Its tab takes the program's name, with a dot while it works and a
bright one when it wants you (a bell, or a notification: OSC 9, 777, 99), which
also goes to the desktop when another application has the keyboard
(`eemacs-terminal-notify`). Ctrl+> in a file types `src/main.py:12-20 `, the
lines selected, into the terminal; files dropped on it, from the project panel
or a file manager, become their paths. Shift+Enter is a new line there.

## Servers, over SSH

File › Connect to a Server (or `eemacs ssh://me@box/src/app`) opens a folder of
another computer as the project. Its files, git, search, Quick Open, terminals,
tasks, debugger and language servers are the server's; the window, the typing
and the theme are here. Names are TRAMP's (`/ssh:me@box:/src/a.c`), so every
Emacs package that works on remote files works on these.

- **ssh makes the connection**, with all that `~/.ssh/config` says: keys, an
  agent, jump hosts. A password, a passphrase or a new computer's key is asked
  about in the window. One login carries everything.
- **Nothing to install there.** A helper (`src/core/remote_helper.py`, Python
  3.6 or later) is sent over the connection and run from memory. It answers
  questions and says what changed in the folders it was asked about, so what is
  known here stays true and is looked up as fast as a local file. Opening a
  file, or saving one, costs one round trip (its first save a few more: a
  backup, and whether git has it).
- **A connection that drops is made again**, and what was open still is. A save
  made meanwhile is kept, and done when the server is back, unless the file
  changed there in between.
- **A terminal there outlives the connection, and the window.** What runs in it
  (a build, an agent) goes on while a laptop sleeps; back, the terminal goes on
  where it was, and what was typed meanwhile arrives. Quit with something still
  running, and it is in the panel the next time the folder is opened, from this
  computer or another; a shell with nothing in it ends. (`src/core/remote_hub.py`
  holds the shells, in `/tmp/eemacs-UID`, and ends a minute after the last. A
  server that won't forward sockets gets plain ssh terminals.)
- **`eemacs FILE`** in such a terminal (`FILE:12:5`, a folder) opens it in this
  window. `eemacs --wait` is the `$EDITOR` there unless something else is, so
  `git commit` asks for its message in a tab.
- **Files go both ways.** Drop files or folders on the project panel to upload
  them; Download is in its menu. Dropped on a terminal, or a picture pasted into
  one, they are copied to the server (`~/.cache/eemacs/dropped`, for a week) and
  the program there gets their names.
- **Ports**: Forward a Port lists what of yours listens there and opens it here;
  a Ctrl+click on `http://localhost:3000` in a server's terminal does it too.
- A language server the computer doesn't have is fetched there, into
  `~/.local/share/eemacs/servers`; `eemacs-auto-install-servers` turns that off.

The server's name is at the left of the bottom bar: green while it is there. A
click has its distance, its folders, ports and Disconnect. Where there is no
Python, TRAMP carries the files over the same connection: slower, and what
changes there isn't noticed by itself. `/ssh:a|ssh:b:` is TRAMP's as well
(a `ProxyJump` in `~/.ssh/config` isn't: that is ssh's own, and fast).

## Tests and tasks

A test has a ▷ beside its line: a click runs that one, in the terminal, as Run
Test at Cursor does (pytest, unittest, cargo, go, vitest, jest, mocha,
playwright, node, rspec, minitest, mix, phpunit, Gradle, Maven, GoogleTest,
Catch2, zig, swift, dart). Run Task lists what the project offers: its
`.zed/tasks.json` or `.vscode/tasks.json`, `package.json`, Cargo, Go, Make,
just, and the file that is open. A task never goes to a terminal where a program
(an agent, say) is running: it gets one of its own.

In Find in Project, Alt+Enter puts every match in one page, with the lines
around it, to edit together: what is typed there is typed in the files, and
Ctrl+S saves them all.

## Vim keys

Settings › Editor › Vim keys turns on Vim's modes and motions: evil, fetched the
first time. While it commands, Ctrl+D, U, F, B, R, O, V and W are Vim's; Ctrl+P,
Ctrl+S and the palette stay the editor's, and pages, panels and terminals keep
keys of their own.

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
