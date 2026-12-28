# eemacs's Lisp

Everything the editor does is ordinary Emacs Lisp, run by the engine
(`src/elisp/`) on Emacs's own `lisp/` tree. It is embedded in the programs and
loaded at startup in the order `modules.cmake` gives; a module may use at load
time only what an earlier one defines.

One module, one topic. A file's name is its feature (`(provide 'eemacs-folding)`),
its first line says what it is, and what it needs from Emacs is declared at
its top (`(defvar isearch-string)`, `(declare-function ...)`).

```
startup/     starting up
  eemacs-init         run init.el as Emacs would; install what it asks for
  eemacs-startup      init files, the first buffer, what was open

frame/       what the frontends draw, asked of Lisp, and what a click means
  eemacs-frame-errors     errors a frame must survive; what waits for a prompt
  eemacs-frame-windows    windows by number, the layout, overlays, following point
  eemacs-frame-fontify    colouring what is on screen without holding up a key
  eemacs-frame-display    overlays, margins, images: what a window shows beside text
  eemacs-frame-lines      mode / header / tab lines as Lisp formats them; child frames
  eemacs-frame-menus      menus from keymaps
  eemacs-frame-customize  Customize groups as a Settings tab
  eemacs-frame-state      the frame's state as one value  (`eemacs--frame-state`)
  eemacs-frame-hover      documentation for what the pointer rests on
  eemacs-frame-requests   what Lisp asks of the frame: its commands, themes, the panel
  eemacs-frame-files      the project panel's file operations
  eemacs-frame-find       the find bar's state
  eemacs-frame-mouse      clicks in the text
  eemacs-frame-chrome     clicks on tabs, the mode line, breadcrumbs
  eemacs-frame-pages      Welcome, Settings: buffers drawn as pages
  eemacs-frame-tabs       panes and their tabs
  eemacs-frame-clipboard  the system clipboard
  eemacs-frame-loop       the command loop the engine runs
  eemacs-frame-faces      faces as a graphical Emacs resolves them

minibuffer/  prompts
  eemacs-complete         the list of candidates, vertico-style
  eemacs-project-search   every matching line in the project, live
  eemacs-quick-open       the project's files, ranked as you type

code/        code intelligence, out of the box
  eemacs-eglot  eemacs-treesit  eemacs-indent  eemacs-diagnostics
  eemacs-calm (nothing moves under the typing)
  eemacs-popup (completion)  eemacs-snippet (the places a completion leaves
  to fill in)  eemacs-signature  eemacs-navigate
  eemacs-blame  eemacs-hunks (git, at a line)

keys/        Beginner mode: the keys and behaviour of Zed
  eemacs-keys-commands    what a newcomer's keys run
  eemacs-keys-plain       the commands behind the menus, in plain words
  eemacs-keys-maps        the keymaps
  eemacs-keys-undo        typing over a selection is one change
  eemacs-cursors          multiple cursors
  eemacs-keys-typing      pairing and indenting at typing speed
  eemacs-zed-mode         the mode itself, and the profile
  eemacs-zed-keys         keys Emacs gave another meaning; Ctrl+K's
  eemacs-vim              the Vim keys switch: evil, fitted to the editor
  eemacs-key-hints        a chord's hints in plain words; a click ends a chord

editor/      what is around the text
  eemacs-workbench  eemacs-folding  eemacs-history  eemacs-tabs  eemacs-wrap
  eemacs-markdown  eemacs-web (eww pages)  eemacs-apps (games, built-in apps)
  eemacs-app-bar (buttons over them)  eemacs-mail (setting up mail and news)
  eemacs-text-xref (definitions with no language server)  eemacs-replace-project  eemacs-tasks  eemacs-find-options
  eemacs-inline-hints  eemacs-selecting  eemacs-tidy-save
  eemacs-comment-newline  eemacs-session  eemacs-panes  eemacs-files
  eemacs-splits (where things open; splitting; moving between panes)

remote/      files and projects on other computers, over ssh (eemacs-remote-copy: upload, download)
panels/      the panels and pages
  eemacs-git-panel  eemacs-outline-panel  eemacs-dock
  eemacs-debug      the debugger
  eemacs-terminal   the terminal panel
  eemacs-setting    how the Settings page tells Lisp a choice
  eemacs-extensions the Extensions page, over package.el
  eemacs-find-page  Find in Project: its tab, searching and replacing
  eemacs-settings   the Settings page in a terminal
```

To add a module: write it in the folder it belongs to, and list it in
`modules.cmake` after what it needs (the build fails on a file that is not
listed, or a listed one that is missing). `ninja accept` checks that every
function is defined once across all of them.
