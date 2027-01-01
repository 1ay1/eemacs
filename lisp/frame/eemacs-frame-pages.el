;;; eemacs-frame-pages.el --- buffers the frontend draws as a page (Welcome, Settings)  -*- lexical-binding: t -*-

;;; Pages: buffers the frontend draws as a rendered page (the start page,
;;; Settings).  They are ordinary buffers, so C-x b, C-x k and windows
;;; treat them like any other; the text in them is what a terminal or an
;;; Emacs user's `describe-buffer' sees.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defconst eemacs--page-text
  '(("Welcome" . "Welcome to eemacs.\n\nOpen a file: C-x C-f    Find in project: C-x p f    Run a command: M-x\n")
    ("Settings" . "eemacs settings.\n\nEvery setting is a Customize variable: M-x customize-group RET eemacs.\n")))

(defvar eemacs-beginner)
(defvar eemacs-page-mode-map
  (let ((m (make-sparse-keymap)))
    ;; a beginner's page has no letters of its own: g, h, q and the digits are Emacs's for
    ;; a read-only buffer ("Buffer does not seem to be associated with any file")
    (dotimes (i 94)
      (define-key m (string (+ 33 i)) `(menu-item "" ignore :filter ,(lambda (c) (and (bound-and-true-p eemacs-beginner) c)))))
    m)
  "The keys of a page drawn by the frontend (Welcome, Settings).")
(define-derived-mode eemacs-page-mode special-mode "Page"
  "A page the frontend draws: its text is what a terminal and Emacs Mode read.")

(defun eemacs-show-page (name)
  "Show the page buffer NAME (\"Welcome\", \"Settings\") in the selected window."
  (interactive (list "Welcome"))
  (eemacs--leave-prompt
    (let ((b (get-buffer name)))
      (unless b
        (setq b (get-buffer-create name))
        (with-current-buffer b
          (insert (or (cdr (assoc name eemacs--page-text)) ""))
          (eemacs-page-mode)
          (set-buffer-modified-p nil)   ; a page, not unsaved work
          (setq buffer-undo-list t)))
      ;; a page is one place: where it is on screen already, go there
      (let ((shown (and eemacs-beginner (get-buffer-window b))))
        (if shown (select-window shown) (switch-to-buffer b))))))

(defvar eemacs--filler)
(defun eemacs-welcome (&optional asked)
  "The start page.  ASKED for, its tab stays; shown because nothing else is
open, it goes when something is."
  (interactive (list t))
  (let* ((b (get-buffer "Welcome"))
         (kept (and b (not (buffer-local-value 'eemacs--filler b))
                    (seq-some (lambda (w) (memq b (window-parameter w 'eemacs-tabs))) (window-list nil 'no-minibuf)))))
    (eemacs-show-page "Welcome")
    (when-let* ((b (get-buffer "Welcome"))) (with-current-buffer b (setq eemacs--filler (not (or asked kept)))))))

;;; ── Keyboard Shortcuts ──────────────────────────────────────────────────

(defvar eemacs-command-groups nil "((GROUP COMMAND...) ...), set by the frontend from its command table.")
(defvar eemacs-command-titles) (defvar eemacs--tabbed) (defvar eemacs--document-of)
(declare-function eemacs-complete--key-for "eemacs-complete") (declare-function eemacs--key-name "eemacs-zed-keys")
(declare-function eemacs--document-refresh "eemacs-preview") (declare-function eemacs--shortcuts-acts "eemacs-shortcuts")
(defvar eemacs--preview-acts)
(defconst eemacs--more-shortcuts
  '(("EDIT" ("Move Line Up" . eemacs-move-line-up) ("Move Line Down" . eemacs-move-line-down)
     ("New Line Below" . eemacs-newline-below) ("New Line Above" . eemacs-newline-above)
     ("Select Next Match" . eemacs-mc-next) ("Select Every Match" . eemacs-mc-all)
     ("Add Cursor Above" . eemacs-mc-add-above) ("Add Cursor Below" . eemacs-mc-add-below)
     ("Find Next" . eemacs-find-next) ("Find Previous" . eemacs-find-previous))
    ("VIEW" ("Next Tab" . eemacs-next-tab) ("Previous Tab" . eemacs-previous-tab) ("Recent Tabs" . eemacs-switch-recent)))
  "Commands with a key that no menu names, for the Keyboard Shortcuts page.")

(defun eemacs--shortcuts-text ()
  "The Keyboard Shortcuts page, in Markdown: every command that has a key, with the key it has now."
  (with-current-buffer (or (seq-find (lambda (b) (buffer-local-value 'buffer-file-name b)) (buffer-list)) (current-buffer))
    (concat
     "# Keyboard Shortcuts\n\nClick a command to give it other keys. [Any other command…](eemacs:change)"
     (if (bound-and-true-p eemacs-shortcuts) " · [Reset them all…](eemacs:reset)\n" "\n")
     (mapconcat
      (lambda (g)
        (let (rows)
          (pcase-dolist (`(,title . ,sym)
                         (append (delq nil (mapcar (lambda (s) (when-let* ((e (assq s eemacs-command-titles))) (cons (cadr e) s))) (cdr g)))
                                 (cdr (assoc (car g) eemacs--more-shortcuts))))
            (when-let* (((commandp sym)) (key (eemacs-complete--key-for sym)))
              (push (format "| [%s](eemacs:%s) | `` %s `` |\n" title sym (string-replace "|" "\\|" (eemacs--key-name key))) rows)))
          (if (null rows) ""
            (concat "\n## " (capitalize (car g)) "\n\n| Command | Keys |\n|---|---|\n" (apply #'concat (nreverse rows))))))
      eemacs-command-groups ""))))

(defun eemacs-keyboard-shortcuts ()
  "Every shortcut, by what it is for."
  (interactive)
  (if (not eemacs-beginner) (call-interactively #'describe-bindings)
    (eemacs--leave-prompt
      (let* ((text (eemacs--shortcuts-text)) (from (get-buffer-create " *shortcuts*")) (b (get-buffer-create "Keyboard Shortcuts"))
             (commands (append (mapcar #'car eemacs-command-titles) (mapcan (lambda (g) (mapcar #'cdr (cdr g))) eemacs--more-shortcuts))))
        (with-current-buffer from (erase-buffer) (insert text))
        (with-current-buffer b
          (eemacs-page-mode)
          (setq eemacs--document-of from eemacs--tabbed t buffer-undo-list t
                eemacs--preview-acts (eemacs--shortcuts-acts commands #'eemacs-keyboard-shortcuts)))
        (eemacs--document-refresh from b)
        (switch-to-buffer b)))))

(provide 'eemacs-frame-pages)
;;; eemacs-frame-pages.el ends here
