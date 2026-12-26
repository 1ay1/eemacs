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

(provide 'eemacs-frame-pages)
;;; eemacs-frame-pages.el ends here
