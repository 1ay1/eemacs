;;; eemacs-frame-state.el --- the frame's state as one value: what the frontends draw  -*- lexical-binding: t -*-

;;; The minibuffer as another completion UI draws it (vertico, icomplete,
;;; fido...): the buffer text with its overlay strings composed in, split
;;; into lines, faces kept.  Sent only while such a UI is showing.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defun eemacs--minibuffer-shown-in (mini)
  "Where the minibuffer MINI's content shows instead of its own window: the
id of a visible child frame's window displaying its buffer (vertico-posframe,
ivy-posframe), `hidden' when its window scrolls it out of sight (`window-vscroll',
the same packages' trick), else nil."
  (let ((b (window-buffer mini)))
    (or (cl-some (lambda (f)
                   (and (frame-parent f) (frame-visible-p f)
                        (let ((w (frame-root-window f)))
                          (and (eq (window-buffer w) b) (eemacs--window-id w)))))
                 (frame-list))
        (and (> (window-vscroll mini) 0) 'hidden))))

(defun eemacs--minibuffer-lines ()
  "nil, or (LINES CURSOR-LINE CURSOR-COL) for the active minibuffer when
overlay strings (a completion UI's candidates) are in it: LINES are
propertized strings, as the window would show them."
  (let ((mini (active-minibuffer-window)))
    (when mini
      (with-current-buffer (window-buffer mini)
        (unless (bound-and-true-p eemacs-complete--active)
          (let ((ins nil))
            (dolist (o (overlays-in (point-min) (1+ (point-max))))
              (let ((a (overlay-get o 'after-string)) (b (overlay-get o 'before-string)))
                (when (and (stringp a) (> (length a) 0)) (push (list (min (overlay-end o) (point-max)) 1 a) ins))
                (when (and (stringp b) (> (length b) 0)) (push (list (max (overlay-start o) (point-min)) 0 b) ins))))
            ;; (... or the candidates are its own text, under what is typed: ivy)
            (when (or ins (save-excursion (goto-char (point-min)) (search-forward "\n" nil t)))
              (setq ins (sort ins (lambda (x y) (if (= (car x) (car y)) (< (cadr x) (cadr y)) (< (car x) (car y))))))
              (let ((parts nil) (p (point-min)) (cursor nil) (len 0))
                (dolist (i ins)
                  (let ((chunk (buffer-substring p (car i))))
                    (push chunk parts) (setq len (+ len (length chunk)))
                    (when (and (not cursor) (<= (point) (car i))) (setq cursor (- len (- (car i) (point)))))
                    (push (nth 2 i) parts) (setq len (+ len (length (nth 2 i))))
                    (setq p (car i))))
                (let ((tail (buffer-substring p (point-max))))
                  (unless cursor (setq cursor (+ len (- (point) p))))
                  (push tail parts))
                (let* ((all (apply #'concat (nreverse parts)))
                       (before (substring all 0 (min cursor (length all))))
                       (cl (cl-count ?\n before))
                       (cc (- (length before) (1+ (or (cl-position ?\n before :from-end t) -1))))
                       (lines (split-string all "\n"))
                       (width (window-body-width mini)))
                  (list (mapcar (lambda (l) (eemacs--render-line l width)) (seq-take lines 30)) cl cc))))))))))

(defun eemacs--app-p ()
  "Is this buffer an app drawn in text, rather than text to edit?"
  (and (or (eq (get major-mode 'mode-class) 'special)
           (derived-mode-p 'special-mode 'term-mode 'vterm-mode 'eat-mode 'eshell-mode 'comint-mode)
           ;; a game, a report: *so named*, no file, and in no mode for writing
           (and (bound-and-true-p eemacs-beginner) (not buffer-file-name) (string-prefix-p "*" (buffer-name))
                (not (equal (buffer-name) "*scratch*")) (not (derived-mode-p 'prog-mode 'text-mode))))
       t))

(defvar eemacs--plain-cache nil
  "((KEY CHARS ERASE)...): what `eemacs--plain-keys' worked out, and what for,
the latest first (the popup's keys come and go with every word typed).")
(defconst eemacs--plain-erasers
  '(delete-backward-char backward-delete-char backward-delete-char-untabify c-electric-backspace
    python-indent-dedent-line-backspace)
  "Commands that, on Backspace after a letter, take that letter out and nothing else.")
(defvar electric-pair-pairs)
(defvar electric-pair-text-pairs)
(defvar electric-layout-rules)

(defun eemacs--plain-chars ()
  "The characters that, typed in this buffer, go into its text and nothing more:
no pair closes, no line is indented again, no abbreviation is spelled out."
  (let ((out nil)
        (words-only (bound-and-true-p abbrev-mode))
        (electric (append (and (bound-and-true-p electric-indent-mode) electric-indent-chars)
                          (and (bound-and-true-p electric-layout-mode) (mapcar #'car-safe electric-layout-rules))
                          (and (bound-and-true-p electric-quote-mode) '(?' ?`))
                          (and (bound-and-true-p electric-pair-mode)
                               (apply #'append (mapcar (lambda (p) (list (car p) (cdr p)))
                                                       (append electric-pair-pairs electric-pair-text-pairs))))
                          (and auto-fill-function '(?\s)))))
    (cl-loop for c from ?\s to ?~ do
             (let ((word (memq (char-syntax c) '(?w ?_))))
               (when (and (or word (and (not words-only) (memq (char-syntax c) '(?. ?\s ?' ?\\ ?/))))
                          (not (memq c electric))
                          (eq (key-binding (string c) t) 'self-insert-command))
                 (push c out))))
    (concat (nreverse out))))

(defun eemacs--plain-keys (sel mini)
  "What a key typed now does that the frame may draw before Lisp has run it:
nil, or (CHARS . ERASE).  CHARS, a string: the characters that go into SEL's
text where its cursor is and nothing else happens (`eemacs--plain-chars');
ERASE: Backspace after one of them takes it out.  The frame draws such a key
in the frame it arrives in; Lisp's own frame, a moment later, is the same
text with what the language's mode and its server know of it."
  (unless (or mini (not (eq sel (selected-window))) prefix-arg executing-kbd-macro
              overriding-terminal-local-map overriding-local-map
              (> (length (this-single-command-keys)) 0))   ; a chord waits for its second key
    (with-current-buffer (window-buffer sel)
      (unless (or buffer-read-only (region-active-p) overwrite-mode current-input-method
                  (bound-and-true-p eemacs-mc--cursors) (bound-and-true-p eemacs-snippet--stops)
                  (/= (point) (window-point sel))
                  (get-char-property (point) 'read-only) (get-char-property (point) 'invisible)
                  (and (> (point) (point-min)) (get-char-property (1- (point)) 'read-only)))
        (let* ((key (nconc (list major-mode (syntax-table) electric-indent-chars auto-fill-function
                                 (bound-and-true-p abbrev-mode) (bound-and-true-p electric-pair-mode)
                                 (bound-and-true-p electric-indent-mode) (bound-and-true-p electric-layout-mode)
                                 (bound-and-true-p electric-quote-mode))
                           (current-active-maps t)))
               (n (length key))
               (hit (cl-find-if (lambda (e) (and (= n (length (car e))) (cl-every #'eq key (car e))))
                                eemacs--plain-cache)))
          (unless hit
            (setq hit (list key (eemacs--plain-chars)
                            ;; (without the pairs' own Backspace: it reads the text here, which has the whole
                            ;; file parsed, and says nothing of the next place this is asked for)
                            (and (memq (let ((electric-pair-mode nil)) (key-binding (kbd "DEL") t)) eemacs--plain-erasers)
                                 (not (bound-and-true-p c-hungry-delete-key))
                                 t)))
            (setq eemacs--plain-cache (cons hit (seq-take eemacs--plain-cache 7))))
          (cons (nth 1 hit) (nth 2 hit)))))))

(defun eemacs--frame-state ()
  "(SELECTED LAYOUT WINDOWS BUFFERS MINIBUFFER TABS CLIPBOARD RECENT WORKSPACES ALL-BUFFERS).
SELECTED: the id of the selected ordinary window (the one the minibuffer
was entered from, while it's active).
WINDOWS: (ID BUFFER POINT START MARK-OR-NIL OVERLAYS DISPLAY FORMAT-LINES
HOVER MARGINS SCROLLED BRACKET-DEPTH MORE-CURSORS) per window, in window order.
BUFFERS: (BUFFER NAME FILE MODIFIED READ-ONLY MODE DIAGNOSTICS LSP FONT-LOCK NUMBERS SPECIAL NO-TRAILING CURSOR) per displayed buffer.
MINIBUFFER: nil, or (PROMPT CONTENTS CURSOR COMPLETIONS) while it's active,
COMPLETIONS being `eemacs-complete--state'.
TABS: (NAME MODIFIED) per file buffer, in the order they were opened.
CLIPBOARD: (SEQ . TEXT), the latest kill for the OS clipboard.
RECENT: recent files, newest first (for the start page).
WORKSPACES: (NAME CURRENT) per tab-bar tab.
ALL-BUFFERS: (NAME MODIFIED FILE) per user buffer, most recent first.
POPUP: `eemacs-popup--state' in the selected window.
FIND: `eemacs--find-state' in the selected window."
  (when (> (hash-table-count eemacs--window-ids) 64) (eemacs--forget-dead-windows))
  (let* ((inhibit-quit t)   ; (a C-g pressed meanwhile stops the command, not the picture of it)
         (mini (active-minibuffer-window))
         (sel (if (window-minibuffer-p (selected-window))
                  (or (minibuffer-selected-window) (frame-first-window))
                (selected-window)))
         (ws (window-list nil 'no-minibuf (frame-first-window)))
         (children (eemacs--child-frames))
         (bufs nil)
         (wins (mapcar
                (lambda (w)
                  (let ((b (window-buffer w)))
                    (eemacs--follow-point w)
                    (eemacs--fontify-window w)
                    (unless (memq b bufs) (push b bufs))
                    (list (eemacs--window-id w) b (window-point w) (window-start w)
                          ;; (the selection is the selected pane's: another pane on the same
                          ;; file drew one too, from its own cursor to this one's mark)
                          (and (or (eq w sel) (bound-and-true-p highlight-nonselected-windows))
                               (with-current-buffer b
                                 (and (region-active-p) (mark t))))
                          (eemacs--part overlays (eemacs--window-overlays w))
                          (eemacs--part display (eemacs--window-display w))
                          (eemacs--part format-lines (eemacs--format-lines w))
                          (eemacs--part hover (eemacs--window-hover w))
                          (window-margins w)
                          (or (window-parameter w 'eemacs--scrolled) 0)
                          (eemacs--part brackets (eemacs--bracket-depth w))
                          (with-current-buffer b (length (bound-and-true-p eemacs-mc--cursors))))))
                ;; child frames' windows are drawn like any window, over the frame
                (append ws (mapcar (lambda (c) (nth 5 c)) children)))))
    (list (eemacs--window-id sel)
          (eemacs--layout (car (window-tree)))
          wins
          (mapcar (lambda (b)
                    (with-current-buffer b
                      (list b (buffer-name) (or buffer-file-name "")
                            ;; "unsaved" is about something that can be saved: a file,
                            ;; or a buffer that says how (not a terminal or a log)
                            (and (buffer-modified-p) (or buffer-file-name write-contents-functions) t)
                            (and buffer-read-only t)
                            (eemacs--mode-name)
                            (and (fboundp 'eemacs--buffer-diagnostics)
                                 (eemacs--part diagnostics (eemacs--buffer-diagnostics)))
                            (and (fboundp 'eglot-managed-p) (eglot-managed-p) t)
                            ;; (a file Emacs has no mode for is coloured by the frontend's
                            ;; own simpler rules: `fundamental-mode' has none to give, nor
                            ;; have the small modes of eemacs-languages.el.  What gives such a
                            ;; buffer faces all the same, with no keywords of its own (a server's
                            ;; semantic tokens, whose mode sets the defaults to (nil t)), is
                            ;; drawn over those colours)
                            (cond ((and (null (car-safe font-lock-defaults))
                                        (or (and buffer-file-name (eq major-mode 'fundamental-mode))
                                            (derived-mode-p 'eemacs-code-mode)))
                                   'lexer)
                                  ;; (Lisp's come when its parser has read the file: till then, the frontend's own)
                                  ((and font-lock-mode (not eemacs--parsed-once) (assq b eemacs--parses)) 'parsing)
                                  (font-lock-mode t))
                            ;; the buffer's own line numbers, when its Lisp chose
                            (and (local-variable-p 'display-line-numbers)
                                 (pcase display-line-numbers
                                   ('nil 'off) ((or 'relative 'visual) 'relative) (_ 'absolute)))
                            ;; an app in a buffer (dashboard, magit, help, Dired, Customize,
                            ;; a terminal), not text to edit: no line numbers or editing guides
                            (eemacs--app-p)
                            ;; its Lisp turned trailing-whitespace marks off for it, or it
                            ;; is an app's: its padding is nobody's mistake
                            (if (local-variable-p 'show-trailing-whitespace)
                                (not show-trailing-whitespace)
                              (eemacs--app-p))
                            ;; its own cursor (evil's per-state shapes, which-key's none)
                            (and (local-variable-p 'cursor-type)
                                 (let ((ct (if (consp cursor-type) (car cursor-type) cursor-type)))
                                   (pcase ct
                                     ('nil 'none) ((or 'bar) 'bar) ((or 'hbar) 'underline)
                                     (_ 'block))))
                            (and (fboundp 'eemacs--wrap-p) (eemacs--wrap-p) t)
                            (cond ((bound-and-true-p eemacs--shown-as))
                                  ((bound-and-true-p eemacs--web-tab) nil)
                                  ((bound-and-true-p eemacs--document-of) 'document)
                                  ;; (Emacs Mode has image-mode's own view of it, and keys; not in a terminal)
                                  ((and (or eemacs-beginner (bound-and-true-p eemacs--tui-pictures)) buffer-file-name (derived-mode-p 'image-mode)) 'picture))
                            ;; the language a small mode is for, as the lexer calls it:
                            ;; the file's name may not say (Change Language)
                            (bound-and-true-p eemacs--code-language)
                            ;; it can be shown as something else: the button that does
                            (and eemacs-beginner (fboundp 'eemacs--preview-offer) (eemacs--preview-offer))
                            (and (fboundp 'eemacs--coding-name) (eemacs--coding-name)))))
                  (nreverse bufs))
          (and mini
               (with-current-buffer (window-buffer mini)
                 (list (eemacs--plain-prompt (or (minibuffer-prompt) ""))
                       (minibuffer-contents-no-properties)
                       (max 0 (- (point) (minibuffer-prompt-end)))
                       (and (fboundp 'eemacs-complete--state) (eemacs--part completions (eemacs-complete--state)))
                       (eemacs--part minibuffer-lines (eemacs--minibuffer-lines))
                       (eemacs--part minibuffer-shown (eemacs--minibuffer-shown-in mini))
                       ;; the other end of a selection in what's typed
                       (and (region-active-p) (/= (mark) (point))
                            (max 0 (- (mark) (minibuffer-prompt-end)))))))
          (progn (eemacs--part tabs (eemacs--tabs-sync (eemacs--panes-of ws) sel))
                 (mapcar #'eemacs--tab-row (eemacs--tab-buffers)))
          (cons eemacs--clipboard-seq eemacs--clipboard-out)
          (eemacs--part recent (eemacs--recent))
          ;; workspace tabs (tab-bar): names and which is current
          (eemacs--part workspaces
            (let (out)   ; (the current one's entry is the one that starts with `current-tab')
              (dolist (tb (funcall tab-bar-tabs-function))
                (push (list (alist-get 'name tb) (eq (car-safe tb) 'current-tab)) out))
              (nreverse out)))
          ;; every buffer a user would switch to (no hidden " *" ones)
          (let (out)
            (dolist (b (buffer-list))
              (let ((n (buffer-name b)))
                (unless (or (string-prefix-p " " n) (minibufferp b))
                  (push (list n (and (buffer-file-name b) (buffer-modified-p b) t) (or (buffer-file-name b) "")) out))))
            (nreverse out))
          ;; the completion popup, in the selected window's buffer
          (and (fboundp 'eemacs-popup--state)
               (eemacs--part popup (with-current-buffer (window-buffer sel) (eemacs-popup--state))))
          (eemacs--part find (eemacs--find-state sel))
          ;; child frames: (ID LEFT TOP WIDTH HEIGHT BORDER ANCHOR)
          (mapcar (lambda (c) (list (nth 0 c) (nth 1 c) (nth 2 c) (nth 3 c) (nth 4 c) (nth 6 c) (nth 7 c))) children)
          (eemacs--part menus (eemacs--menu-state))
          (or (eemacs--part settings-page (eemacs--custom-state)) (list eemacs--custom-tick nil))
          ;; chrome the frame owns, asked for by a key: (PANEL-TOGGLES FILES-CHANGED REQUESTS COMMAND SHELL-REQUESTS HOST-STATE)
          (list eemacs--panel-toggles eemacs--files-changed
                (car eemacs--frontend-request) (or (cdr eemacs--frontend-request) "")
                (bound-and-true-p eemacs--shell-requests)
                (and (fboundp 'eemacs-remote--shown-state) (eemacs-remote--shown-state)))
          ;; the hover card's documentation: (ID LINE COL TEXT MARKDOWN-P) or nil
          eemacs--hover-doc
          ;; inline blame of the cursor line: (ID LINE TEXT) or nil
          (and (bound-and-true-p eemacs--blame)
               ;; only while the cursor is still on that line
               (eq (car eemacs--blame) (eemacs--window-id sel))
               (eq (window-buffer sel) (nth 1 eemacs--blame-key))
               (with-current-buffer (window-buffer sel)
                 (eq (cadr eemacs--blame) (line-number-at-pos (window-point sel))))
               eemacs--blame)
          ;; signature help: (ID TEXT ACTIVE-BEG ACTIVE-END) or nil
          (and (boundp 'eemacs--signature) eemacs--signature
               (append (seq-take eemacs--signature 4)
                       (let ((m (nth 4 eemacs--signature))) (list (and (markerp m) (marker-position m))))))
          ;; the Beginner profile is on (Zed's keys, plain names)
          (bound-and-true-p eemacs-zed-mode)
          ;; (lisp/editor/) (PANEL BACK FORWARD FIND-OPTIONS FOLDS), FOLDS (ID (LINE . FOLDED)...) a window
          (and (fboundp 'eemacs--panel-state)
               (list (eemacs--part panel (eemacs--panel-state sel))
                     (eemacs--nav-any eemacs--back) (eemacs--nav-any eemacs--forward)
                     (and (bound-and-true-p isearch-mode) (eemacs--find-options))
                     (eemacs--part folds (delq nil (mapcar (lambda (w) (let ((f (eemacs--fold-marks w))) (and f (cons (eemacs--window-id w) f))))
                                                           ws)))
                     ;; (eemacs-debug.el) (ID (LINE . KIND)...) a window
                     (eemacs--part debug (delq nil (mapcar (lambda (w) (let ((m (eemacs-debug--marks w))) (and m (cons (eemacs--window-id w) m))))
                                                           ws)))
                     (and (bound-and-true-p eemacs-debug--status) t)
                     ;; each pane's tabs, when there are several: (ID ROW...)
                     (and eemacs-beginner
                          (let ((panes (and (cdr ws) (eemacs--panes-of ws)))
                                (term (and (cdr ws) (eemacs--terminal-window))))
                            (and (or (cdr panes) term)
                                 (append (mapcar (lambda (w) (cons (eemacs--window-id w) (mapcar #'eemacs--tab-row (eemacs--pane-tabs w)))) panes)
                                         ;; the terminal panel's own: a tab a shell (t: it is a panel)
                                         (and term (list (cons (eemacs--window-id term)
                                                               (cons t (mapcar (lambda (b) (list (buffer-name b) nil nil nil))
                                                                               (eemacs--panel-terminals))))))))))
                     ;; (eemacs-extensions.el) (TICK PAGE), PAGE only when it changed
                     (and (fboundp 'eemacs-ext--state) (eemacs--part extensions (eemacs-ext--state)))
                     ;; (eemacs-find-page.el) (TICK PAGE) likewise
                     (and (fboundp 'eemacs-find-page--state) (eemacs--part find-page (eemacs-find-page--state)))
                     ;; (eemacs-web.el) (ID URL TITLE BACK FORWARD LOADING) a window that shows a web page
                     (and (fboundp 'eemacs--web-state) (eemacs--part web (eemacs--web-state ws)))
                     ;; (eemacs-app-bar.el) (ID (LABEL ICON ENABLED PRIMARY KEYS)...) a window over an app
                     (and (fboundp 'eemacs--app-state) (eemacs--part app-bar (eemacs--app-state ws)))))
          ;; the keys the frame may draw before Lisp has run them: (CHARS . ERASE) or nil
          (eemacs--plain-keys sel mini))))

(provide 'eemacs-frame-state)
;;; eemacs-frame-state.el ends here
