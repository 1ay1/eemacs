;;; eemacs-diagnostics.el --- problems, for the frontends  -*- lexical-binding: t -*-

;;; Diagnostics for the frontends

(require 'cl-lib)

(defun eemacs--diagnostic-severity (type)
  (let ((name (symbol-name (or type 'note))))
    (cond ((string-match-p "error" name) 'error)
          ((string-match-p "warn" name) 'warning)
          (t 'note))))

(defun eemacs--diagnostic-sentence (text)
  "TEXT's first line as a newcomer reads it: without eglot's \"clang
[code]: \" (the Problems list keeps the source and code), capitalized."
  (let ((s (car (split-string (or text "") "\n"))))
    (when (string-match "\\`[[:alnum:]_.-]+\\(?: \\[[^]\n]*\\]\\)?: " s)
      (setq s (substring s (match-end 0))))
    (if (string-empty-p s) s (concat (upcase (substring s 0 1)) (substring s 1)))))

(defun eemacs--diagnostic-line (d)
  "What diagnostic D says, on one line."
  (if (bound-and-true-p eemacs-beginner) (eemacs--diagnostic-sentence (flymake-diagnostic-text d))
    (car (split-string (or (flymake-diagnostic-text d) "") "\n"))))

(defvar eemacs--typing)
(defun eemacs--buffer-diagnostics ()
  "(BEG END SEVERITY TEXT) for every flymake diagnostic in the buffer; while
it is typed in, for the ones there were (eemacs-calm.el)."
  (when (and (bound-and-true-p flymake-mode) (fboundp 'flymake-diagnostics))
    (if (bound-and-true-p eemacs--typing)
        (mapcar (lambda (h) (list (overlay-start (car h)) (overlay-end (car h)) (nth 1 h) (nth 2 h))) (eemacs--held-problems))
      (let (out)
        (dolist (d (flymake-diagnostics))
          (let ((at (eemacs--diagnostic-place d)))
            (push (list (car at) (cdr at) (eemacs--diagnostic-severity (flymake-diagnostic-type d)) (eemacs--diagnostic-line d)) out)))
        out))))

(provide 'eemacs-diagnostics)
;;; eemacs-diagnostics.el ends here
