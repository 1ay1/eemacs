;;; eemacs-frame-menus.el --- menus from keymaps, drawn natively  -*- lexical-binding: t -*-

;;; Menus from keymaps.  A menu is a keymap, as Emacs builds them
;;; (`context-menu-map', `easy-menu-define', [menu-bar]); the frontends draw
;;; its items natively and send back the index chosen.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--menu nil
  "The open menu: (KEYMAP EVENT ITEMS), ITEMS a vector of (BINDING . DEF).")
(defvar eemacs--popup nil "While `x-popup-menu' waits: (ANSWER . KEYS of the submenus gone into, last first).")

(defun eemacs--menu-items (map)
  "MAP's visible items in order: a list of (KIND LABEL KEYS ENABLED CHECK DEF KEY),
KIND `item', `submenu' or `separator'; CHECK nil, `on', `off', `radio-on',
`radio-off'; KEY its event, as a command chosen from a menu finds it in
`last-command-event'."
  (let (out)
    (map-keymap
     (lambda (k b)
       (let (label def props)
         (cond ((and (consp b) (eq (car b) 'menu-item))
                (setq label (nth 1 b) def (nth 2 b) props (nthcdr 3 b))
                (when (and props (not (keywordp (car props)))) (setq props (cdr props))))   ; (menu-item NAME DEF CACHE . PROPS)
               ((and (consp b) (stringp (car b)))
                (setq label (car b) def (cdr b))
                (when (and (consp def) (stringp (car def))) (setq def (cdr def)))))   ; ("NAME" "HELP" . DEF)
         (when (stringp label)
           (let ((visible (if (plist-member props :visible) (ignore-errors (eval (plist-get props :visible) t)) t)))
             (when (and visible
                        ;; eemacs is one frame: it can't open another
                        (not (memq def '(make-frame-command make-frame-on-display make-frame-on-monitor)))
                        ;; packages are Emacs Mode's, as in Settings
                        (not (and (bound-and-true-p eemacs-beginner) (eq def 'package-list-packages))))
               (if (string-prefix-p "--" label)
                   (push (list 'separator "" "" nil nil nil) out)
                 (let* ((enabled (if (plist-member props :enable) (ignore-errors (eval (plist-get props :enable) t)) t))
                        (button (plist-get props :button))
                        (on (and button (ignore-errors (eval (cdr button) t))))
                        (check (pcase (car-safe button)
                                 (:toggle (if on 'on 'off)) (:radio (if on 'radio-on 'radio-off))))
                        (sub (or (keymapp def) (and (symbolp def) (boundp def) (keymapp (symbol-value def)))))
                        (keys (or (let ((k (plist-get props :keys))) (and (stringp k) k))
                                  (and (symbolp def) (not sub) (commandp def)
                                       (let ((k (if (fboundp 'eemacs-complete--key-for)
                                                    (eemacs-complete--key-for def)
                                                  (where-is-internal def nil t))))
                                         (and k (if (fboundp 'eemacs-complete--key-text) (eemacs-complete--key-text k) (key-description k)))))
                                  "")))
                   (push (list (if sub 'submenu 'item) (substring-no-properties label) keys (and enabled t) check
                               (if (and sub (symbolp def) (not (keymapp def))) (symbol-value def) def) k)
                         out))))))))
     map)
    (nreverse out)))

(defun eemacs--menu-of (items)
  "Open a menu of ITEMS at the pointer: (LABEL FUNCTION [KEYS [CHECKED]]) each, nil a
line between groups (never two in a row, nor at an end)."
  (let ((m (make-sparse-keymap)) (n 0) (sep nil))
    (dolist (it items)
      (if (null it) (setq sep (> n 0))
        (when sep (define-key-after m (vector (intern (format "s%d" n))) '(menu-item "--")) (setq sep nil))
        (define-key-after m (vector (intern (format "i%d" (setq n (1+ n)))))
          (append (list 'menu-item (car it) (let ((f (nth 1 it))) (lambda () (interactive) (funcall f))))
                  (and (nth 2 it) (list :keys (nth 2 it)))
                  (and (nth 3 it) (list :button '(:toggle . t)))))))
    (setq eemacs--menu (list m nil (vconcat (eemacs--menu-items m))))))

(defun eemacs--app-menu ()
  "The menu for a right click in a buffer that isn't text to edit, by what it is."
  (let ((dir (and (derived-mode-p 'dired-mode) (fboundp 'dired-get-filename) (ignore-errors (dired-get-filename nil t))))
        (call (lambda (f) (lambda () (call-interactively f)))))
    (append
     (cond
      ((and (derived-mode-p 'eww-mode) (fboundp 'eemacs--web-menu)) (eemacs--web-menu))
      ((bound-and-true-p eemacs--viewer-menu) (funcall eemacs--viewer-menu))
      (dir
       (let ((folder (if (file-directory-p dir) dir (file-name-directory dir))))
         `(("Open" ,(lambda () (find-file dir)) "RET")
           nil
           ("Find in Folder…" ,(lambda () (eemacs-find-in-folder folder)))
           ("Open Terminal Here" ,(lambda () (eemacs-terminal-here folder)))
           nil
           ("Copy Path" ,(lambda () (kill-new dir) (message "Copied %s" (abbreviate-file-name dir))))
           ("Show in File Manager" ,(lambda () (eemacs-panel-reveal-file dir)))
           nil
           ("Rename…" ,(lambda () (eemacs-panel-rename-file dir) (revert-buffer)))
           ("Delete" ,(lambda () (eemacs-panel-delete-file dir) (revert-buffer)))
           nil))))
     ;; (a shell, a mail being written: typed into like any text)
     (unless buffer-read-only
       `(,@(and (use-region-p) `(("Cut" ,(funcall call #'eemacs-cut) "C-x")))
         ("Paste" ,(funcall call #'eemacs-paste) "C-v")))
     (and (use-region-p)
          `(("Copy" ,(funcall call #'eemacs-copy) "C-c")
            ("Find in Project" ,(let ((s (buffer-substring-no-properties (region-beginning) (region-end))))
                                  (lambda () (eemacs-find-page-for s))))))
     `(("Select All" ,(funcall call #'eemacs-select-all) "C-a")
       ("Find…" ,(funcall call #'eemacs-find) "C-f")))))

(defun eemacs-context-menu (id line col)
  "Right-click in window ID at LINE, COL: with `context-menu-mode', open the
menu `context-menu-map' builds for that position (`context-menu-functions'),
for the frontend to draw.  Point moves there first, as mouse-3 does: unless
the click is on what is selected, which stays selected (the menu's Cut and
Copy are for it)."
  (unless (let ((w (eemacs--window id)))
            (and w (not (window-minibuffer-p w))
                 (with-selected-window w
                   (and (region-active-p)
                        (let ((pos (save-excursion (eemacs--goto-line line) (eemacs--goto-col col) (point))))
                          (<= (region-beginning) pos (region-end)))))))
    (eemacs-click id line col))
  (let ((w (eemacs--window id)))
    (when (and w (bound-and-true-p eemacs-beginner) (not (bound-and-true-p context-menu-mode))
               (with-current-buffer (window-buffer w) (eemacs--app-p)))
      (with-selected-window w (eemacs--menu-of (eemacs--app-menu))))
    (when (and w (bound-and-true-p context-menu-mode))
      (let* ((pos (with-current-buffer (window-buffer w)
                    (save-excursion (eemacs--goto-line line) (eemacs--goto-col col) (point))))
             (ev (list 'mouse-3 (eemacs--posn w pos line col)))
             (map (with-selected-window w (context-menu-map ev))))
        (when (keymapp map)
          (setq eemacs--menu (list map ev (vconcat (eemacs--menu-items map)))))))))

(defun eemacs-menu-here ()
  "The menu a right click at the cursor opens: for the Menu key, and Shift+F10."
  (interactive)
  (let ((w (selected-window)))
    (cond
     ((eemacs--app-p) (eemacs--menu-of (eemacs--app-menu)))
     ;; (what the frame's own has for the mouse: `context_spec')
     ((not (bound-and-true-p context-menu-mode))
      (let ((on (lambda (title cmd &optional keys) (list title (lambda () (call-interactively cmd)) keys))) (some (use-region-p)))
        (eemacs--menu-of
         `(,(funcall on "Go to Definition" #'eemacs-go-to-definition "<f12>") ,(funcall on "Find All References" #'eemacs-find-references "S-<f12>") nil
           ,(funcall on "Rename Symbol…" #'eemacs-rename "<f2>") ,(funcall on "Format Document" #'eemacs-format "C-S-i") ,(funcall on "Quick Fix…" #'eemacs-quick-fix "C-.") nil
           ,@(and some (list (funcall on "Cut" #'eemacs-cut "C-x") (funcall on "Copy" #'eemacs-copy "C-c")))
           ,(funcall on "Paste" #'eemacs-paste "C-v") ,(funcall on "Select All" #'eemacs-select-all "C-a") nil
           ,(funcall on "Copy Path" #'eemacs-copy-path) ,(funcall on "Show in File Manager" #'eemacs-reveal-file) nil
           ,(funcall on "Split Right" #'eemacs-split-right "C-\\") ,(funcall on "Split Down" #'eemacs-split-down)))))
     (t (let* ((ev (list 'mouse-3 (eemacs--posn w (point) (1- (line-number-at-pos)) (current-column)))) (map (context-menu-map ev)))
        (when (keymapp map) (setq eemacs--menu (list map ev (vconcat (eemacs--menu-items map))))))))))

(defun eemacs--menu-state ()
  "(CONTEXT-MENU-MODE ITEMS EXTRAS): ITEMS of the open menu (KIND LABEL KEYS
ENABLED CHECK), or nil; EXTRAS the menu-bar menus Lisp adds beyond Emacs's
stock ones, as (KEY LABEL)."
  (list (and (bound-and-true-p context-menu-mode) t)
        (and eemacs--menu
             (mapcar (lambda (it) (seq-take it 5)) (nth 2 eemacs--menu)))
        (eemacs--menu-bar-extras)))

(defconst eemacs--stock-menu-bar '(file edit options buffer tools help-menu mouse-1)
  "Menu-bar keys the frontends draw themselves (Emacs's stock menus).")
(defvar eemacs--menu-bar-cache nil)

(defconst eemacs--beginner-menu-labels
  '(("Isearch") ("Signals") ("Terminal") ("VC-Dir") ("Flymake") ("Eglot" . "Code") ("Yasnippet" . "Snippets") ("YASnippet" . "Snippets")
    ("Abbrev") ("Outline") ("Hide/Show") ("Hs") ("Text")
    ;; a folder's listing: the project panel's right-click menu has the plain ones
    ("Operate") ("Mark") ("Regexp") ("Immediate") ("Subdir"))
  "Beginner mode's names for menus that name Emacs's machinery: nil hides
the menu (flymake's problems are in Go and View already).")

;; GNU's C starts every window's new-pixel at 0; elispp leaves the
;; minibuffer's nil, and `balance-windows' failed adding it up
(unless (window-new-pixel (minibuffer-window)) (set-window-new-pixel (minibuffer-window) 0))

(defun eemacs--menu-bar-extras ()
  "Menu-bar menus beyond the stock ones (a major mode's, a minor mode's,
`easy-menu-define' in init.el), as (KEY LABEL), in menu-bar order, for
the ordinary selected window (the minibuffer's own menus never show).
Cached on the active keymaps: `menu-bar-keymap' is too dear per keystroke."
  (let* ((w (if (minibufferp (window-buffer (selected-window)))
                (or (minibuffer-selected-window) (frame-first-window))
              (selected-window)))
         ;; (in the window's own buffer: a file opened from a timer or a server's
         ;; answer left another one current, and its mode's menu, "C/C++", stood
         ;; in the bar over a Go file)
         (all (with-current-buffer (window-buffer w)
                (if (eq w (selected-window)) (eemacs--menu-bar-extras-1)
                  (with-selected-window w (eemacs--menu-bar-extras-1))))))
    (if (not (bound-and-true-p eemacs-beginner)) all
      (delq nil (mapcar (lambda (it)
                          (let ((rename (assoc (cadr it) eemacs--beginner-menu-labels))
                                ;; what the file's own mode adds (its map and its parents')
                                (local (let ((m (with-current-buffer (window-buffer w)
                                                  (and (current-local-map) (lookup-key (current-local-map) [menu-bar])))))
                                         (and (keymapp m) m))))
                            ;; a mode's own menu is Emacs's machinery ("Eval defun",
                            ;; "Skeletons"): Tools and Go have the plain ones
                            (cond ((and local (lookup-key local (vector (car it)))) nil)
                                  ((string-match-p "[- ][Mm]ode\\'" (cadr it)) nil)   ; "Help-Mode": named for the machinery
                                  ((not rename) it)
                                  ((cdr rename) (list (car it) (cdr rename))))))
                        all)))))

(defun eemacs--menu-bar-extras-1 ()
  (let* ((g (lookup-key global-map [menu-bar]))
         (l (and (current-local-map) (lookup-key (current-local-map) [menu-bar])))
         (key (list (current-local-map) (current-minor-mode-maps)
                    (and (keymapp g) (length g)) (and (keymapp l) (length l)))))
    (if (and eemacs--menu-bar-cache (equal (car eemacs--menu-bar-cache) key))
        (cdr eemacs--menu-bar-cache)
      (let (out)
        (map-keymap (lambda (k b)
                      (unless (memq k eemacs--stock-menu-bar)
                        (let ((label (cond ((and (consp b) (eq (car b) 'menu-item)) (nth 1 b))
                                           ((and (consp b) (stringp (car b))) (car b)))))
                          (when (and (stringp label) (not (string-prefix-p "--" label)))
                            (push (list k (substring-no-properties label)) out)))))
                    (menu-bar-keymap))
        (setq out (nreverse out))
        (setq eemacs--menu-bar-cache (cons key out))
        out))))

(defconst eemacs--plain-menus
  '((plain-file ("New File" . eemacs-new-file) ("Quick Open…" . eemacs-quick-open) ("Open File…" . eemacs-open-file)
                ("Reopen Closed File" . eemacs-reopen-closed) nil
                ("Open Folder…" . eemacs-open-folder) ("Open Recent Project…" . eemacs-open-project)
                ("Connect to a Server…" . eemacs-remote-open) nil
                ("Save" . eemacs-save) ("Save As…" . eemacs-save-as) ("Save All" . eemacs-save-all) nil
                ("Close File" . eemacs-close) ("Close Other Files" . eemacs-close-others) nil
                ("Quit eemacs" . save-buffers-kill-terminal))
    (plain-edit ("Undo" . undo) ("Redo" . undo-redo) nil
                ("Cut" . eemacs-cut) ("Copy" . eemacs-copy) ("Paste" . yank) ("Select All" . mark-whole-buffer) nil
                ("Find…" . eemacs-find) ("Replace…" . eemacs-replace) ("Find in Project…" . eemacs-search-project)
                ("Replace in Project…" . eemacs-replace-in-project) nil
                ("Toggle Comment" . eemacs-comment) ("Duplicate Line" . eemacs-duplicate-line-down))
    (plain-view ("Project Panel" . eemacs-toggle-panel) ("Terminal" . eemacs-terminal) ("New Terminal" . eemacs-terminal-new) nil
                ("Line Numbers" . display-line-numbers-mode) ("Choose Theme…" . eemacs-choose-theme) nil
                ("Preview" . eemacs-preview) ("Preview Beside" . eemacs-preview-beside) nil
                ("Fold All" . eemacs-fold-all) ("Unfold All" . eemacs-unfold-all) nil
                ("Split Right" . eemacs-split-right) ("Split Down" . eemacs-split-down)
                ("Split Left" . eemacs-split-left) ("Split Up" . eemacs-split-up)
                ("Next Pane" . other-window) ("Close Pane" . eemacs-close-pane) ("Zoom Pane" . eemacs-zoom-pane) nil
                ("Extensions…" . eemacs-extensions) ("Settings…" . eemacs--settings))
    (plain-go ("Go Back" . eemacs-go-back) ("Go Forward" . eemacs-go-forward) nil
              ("Go to Line…" . goto-line) ("Go to Symbol…" . eemacs-go-to-symbol)
              ("Go to Definition" . eemacs-go-to-definition) ("Find References" . eemacs-find-references) nil
              ("Next Problem" . eemacs-next-problem) ("Previous Problem" . eemacs-previous-problem)
              ("Next Change" . eemacs-next-change) ("Previous Change" . eemacs-previous-change)
              ("Next Merge Conflict" . eemacs-next-conflict))
    (plain-tools ("All Commands…" . execute-extended-command) nil
                 ("Git…" . eemacs-git) ("Show All Changes" . eemacs-all-changes) ("File History…" . eemacs-file-history)
                 ("Set Changes Aside…" . eemacs-git-set-aside) ("Bring Changes Back…" . eemacs-git-bring-back) ("Undo Last Commit" . eemacs-git-undo-commit) nil
                 ("Run Test at Cursor" . eemacs-run-test) ("Run Task…" . eemacs-run-task) ("Run Last Task Again" . eemacs-run-again) nil
                 ("Rename Symbol…" . eemacs-rename) ("Format Document" . eemacs-format))
    (help-menu ("Welcome Page" . eemacs-welcome) ("All Commands…" . execute-extended-command) nil
               ("Emacs Mode" . eemacs-toggle-emacs-mode) nil
               ("About eemacs" . eemacs-about)))
  "A beginner's menus in a terminal: (KEY (LABEL . COMMAND)...), nil a line.
The window draws its own; GNU Emacs's have its newsreader and its psychotherapist.")

(defun eemacs-about ()
  "What this program is."
  (interactive)
  (message "eemacs %s \u2014 Emacs with a modern face" (if (boundp 'eemacs-version) eemacs-version "0.1")))

(defun eemacs--plain-menu (items)
  (let ((m (make-sparse-keymap)) (n 0))
    (dolist (i items m)
      (setq n (1+ n))
      (when (and (or (null i) (commandp (cdr i)))
                 ;; a terminal has no project panel to show or hide
                 (not (and i (eq (cdr i) 'eemacs-toggle-panel) (not (bound-and-true-p eemacs-has-panels)))))
        (define-key-after m (vector (intern (format "i%d" n)))
          (if i (list 'menu-item (car i) (cdr i)) '(menu-item "--")))))))

(defun eemacs-menu-bar-open (key)
  "Open the menu-bar menu KEY (from `menu-bar-keymap') for the frontend."
  (run-hooks 'menu-bar-update-hook)   ; the Buffers menu lists the buffers there are now
  (let ((map (if-let* ((plain (and (bound-and-true-p eemacs-beginner) (assq key eemacs--plain-menus))))
                 (eemacs--plain-menu (cdr plain))
               (lookup-key (menu-bar-keymap) (vector key)))))
    (when (and (symbolp map) (boundp map) (keymapp (symbol-value map))) (setq map (symbol-value map)))
    (setq eemacs--menu (and (keymapp map) (list map nil (vconcat (eemacs--menu-items map)))))))

(defun eemacs-menu-close ()
  (setq eemacs--menu nil)
  (when eemacs--popup (throw 'exit nil)))

;; A command from a menu, the palette's box or a button runs between commands,
;; where the command loop ends no change and remembers no last command: three
;; Duplicate Lines were one Ctrl+Z, and Undo took two changes back.
(defun eemacs--run-command (c &optional keys)
  "Run command C as its key would."
  (undo-boundary)
  (setq this-command c)
  (unwind-protect (call-interactively c nil keys)
    (setq last-command this-command real-last-command this-command)
    (undo-boundary)))

(defun eemacs-menu-choose (n)
  "Choose item N of the open menu: a submenu opens in its place; a command
runs with the event that opened the menu (`xref-find-definitions-at-mouse'
reads it)."
  (let* ((items (nth 2 eemacs--menu)) (ev (nth 1 eemacs--menu))
         (it (and items (< -1 n (length items)) (aref items n))))
    (cond ((null it) (eemacs-menu-close))
          ((not (nth 3 it)) nil)                          ; disabled: stays open
          ((eq (car it) 'submenu)
           (when eemacs--popup (push (nth 6 it) (cdr eemacs--popup)))
           (setq eemacs--menu (list (nth 5 it) ev (vconcat (eemacs--menu-items (nth 5 it))))))
          (eemacs--popup                                  ; (who asked runs it)
           (setcar eemacs--popup (reverse (cons (nth 6 it) (cdr eemacs--popup))))
           (eemacs-menu-close))
          (t
           (setq eemacs--menu nil)
           (let ((def (nth 5 it)) (in (or ev (nth 6 it))))
             (when (commandp def)
               (let ((last-input-event in) (last-command-event in))
                 (eemacs--run-command def (and ev (vector ev))))))))))

;; GNU's own way to ask with a menu (`popup-menu', imenu by the mouse, the
;; buttons of packages): it waits for the answer, the menu is the frontend's.
(defun eemacs--popup-panes (panes)
  "PANES, ((TITLE (LABEL . VALUE)...)...), as a keymap; several are submenus.  Each item's event is (VALUE)."
  (let ((maps (mapcar (lambda (pane)
                        (let ((m (make-sparse-keymap)))
                          (dolist (it (cdr pane) m)
                            (when it
                              (nconc m (list (if (stringp it) (list (gensym) 'menu-item it #'ignore :enable nil)
                                               (list (list (cdr it)) 'menu-item (car it) #'ignore))))))))
                      panes)))
    (if (not (cdr maps)) (car maps)
      (nconc (make-sparse-keymap) (cl-mapcar (lambda (pane m) (list (gensym) 'menu-item (car pane) m)) panes maps)))))
(unless (fboundp 'x-popup-menu)
  (defun x-popup-menu (position menu)
    "Ask with MENU, at the pointer: a keymap, a list of them, or (TITLE PANE...), PANE (TITLE (LABEL . VALUE)...).
Returns the events that lead to what was chosen in a keymap, the VALUE in a pane; nil for none.
POSITION nil shows nothing."
    (let* ((keys (or (keymapp menu) (keymapp (car-safe menu))))
           (map (cond ((keymapp menu) menu) (keys (make-composed-keymap menu)) (t (eemacs--popup-panes (cdr menu)))))
           (items (and position (not noninteractive) (vconcat (eemacs--menu-items map)))))
      (when (and items (> (length items) 0))
        (when inhibit-interaction (signal 'inhibited-interaction nil))
        (let* ((eemacs--popup (list nil))
               (waited eemacs--popup)
               ;; (a command run meanwhile, by whatever way, is no answer)
               (pre-command-hook (cons (lambda () (when (eq eemacs--popup waited) (eemacs-menu-close))) (default-value 'pre-command-hook))))
          (setq eemacs--menu (list map nil items))
          (unwind-protect (recursive-edit) (setq eemacs--menu nil))
          (if keys (car waited) (caar (last (car waited)))))))))

(provide 'eemacs-frame-menus)
;;; eemacs-frame-menus.el ends here
