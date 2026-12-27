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

;;; The Problems list, as a newcomer reads it: one line a problem, what is
;;; wrong first, then where it came from (flymake's own table of Line / Col /
;;; Type / Origin / Code stays as it is in Emacs Mode).

(defun eemacs--problems-place (id d)
  "Where diagnostic D is, as the status bar counts it: \"5:10\" (and the
file's name before it in a project's list)."
  (let ((line (plist-get id :line)) (buf (flymake-diagnostic-buffer d)) (beg (flymake-diagnostic-beg d)) col)
    (when (and (bufferp buf) (buffer-live-p buf) (integer-or-marker-p beg))
      (with-current-buffer buf (save-excursion (goto-char beg) (setq col (1+ (current-column))))))
    (concat (and (derived-mode-p 'flymake-project-diagnostics-mode)
                 (let ((f (if (bufferp buf) (buffer-file-name buf) buf)))
                   (and (stringp f) (concat (file-name-nondirectory f) ":"))))
            (if col (format "%s:%d" line col) (format "%s" line)))))

(defun eemacs--problems-row (id cols)
  "Print the Problems list's row for the diagnostic ID holds."
  (let* ((d (plist-get id :diagnostic))
         (sev (eemacs--diagnostic-severity (flymake-diagnostic-type d)))
         (from (delq nil (list (and (fboundp 'flymake-diagnostic-origin) (flymake-diagnostic-origin d))
                               (and (fboundp 'flymake-diagnostic-code) (flymake-diagnostic-code d)))))
         (beg (point)) dot place said)
    (insert " ")
    (setq dot (point))
    (insert "\u25CF  ")
    (setq place (point))
    (insert (format (if (derived-mode-p 'flymake-project-diagnostics-mode) "%-24s" "%-8s") (eemacs--problems-place id d)) " ")
    (setq said (point))
    (insert (eemacs--diagnostic-sentence (flymake-diagnostic-text d)))
    (let ((end (point)))
      (when from (insert "   " (mapconcat (lambda (x) (format "%s" x)) from " \u00B7 ")))
      ;; the whole row is the link (a click or Enter goes there); then its colours
      (make-text-button beg (point) 'face nil 'mouse-face 'highlight 'follow-link t
                        'help-echo "Go to this problem" 'action #'flymake-goto-diagnostic)
      (put-text-property dot (1+ dot) 'face (pcase sev ('error 'error) ('warning 'warning) (_ 'shadow)))
      (put-text-property place said 'face 'shadow)
      (put-text-property end (point) 'face 'shadow))
    (insert "\n")
    (add-text-properties beg (point) (list 'tabulated-list-id id 'tabulated-list-entry cols))))

(defvar-local eemacs--problems-plain nil "Non-nil in a Problems list printed by `eemacs--problems-row'.")

(defun eemacs--problems-no-header (&rest _)
  "No row of column names over a Problems list that has no columns.
flymake sets the header again each time it lists the problems."
  (when eemacs--problems-plain (setq header-line-format nil)))
(advice-add 'tabulated-list-init-header :after #'eemacs--problems-no-header)

(defun eemacs--problems-plainly ()
  (when (bound-and-true-p eemacs-beginner)
    (setq-local tabulated-list-printer #'eemacs--problems-row)
    (setq-local tabulated-list-padding 0)
    (setq eemacs--problems-plain t)
    (setq header-line-format nil)))
(add-hook 'flymake-diagnostics-buffer-mode-hook #'eemacs--problems-plainly)
(add-hook 'flymake-project-diagnostics-mode-hook #'eemacs--problems-plainly)

(provide 'eemacs-diagnostics)
;;; eemacs-diagnostics.el ends here
