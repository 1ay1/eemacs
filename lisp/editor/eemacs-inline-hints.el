;;; eemacs-inline-hints.el --- a language server's hints between the words  -*- lexical-binding: t -*-

;;; ── A language server's hints between the words ─────────────────────────

(require 'cl-lib)
(require 'seq)

(defcustom eemacs-inline-hints nil
  "Show the parameter names and types a language server knows, between the
words of the code.  Off, as in Zed; Emacs Mode has eglot's own default."
  :type 'boolean :group 'eemacs)
(defun eemacs--inline-hints ()
  (when (and eemacs-beginner (fboundp 'eglot-inlay-hints-mode) (bound-and-true-p eglot--managed-mode))
    (eglot-inlay-hints-mode (if eemacs-inline-hints 1 -1))))
(add-hook 'eglot-managed-mode-hook #'eemacs--inline-hints 90)
(defun eemacs-toggle-hints ()
  "Show names and types between the words of the code, or stop."
  (interactive)
  (setq eemacs-inline-hints (not eemacs-inline-hints))
  (dolist (b (buffer-list)) (with-current-buffer b (eemacs--inline-hints)))
  (message (if eemacs-inline-hints "Inline hints are on" "Inline hints are off")))

(provide 'eemacs-inline-hints)
;;; eemacs-inline-hints.el ends here
