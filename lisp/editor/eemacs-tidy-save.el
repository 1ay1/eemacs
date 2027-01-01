;;; eemacs-tidy-save.el --- saving leaves a file tidy  -*- lexical-binding: t -*-

;;; ── Saving leaves a file tidy ────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defcustom eemacs-tidy-on-save t
  "Saving removes the spaces left at the ends of lines and ends the file with
one newline, as Zed does.  (Not in Markdown, where two spaces end a line;
Save Without Formatting leaves everything as it is.)"
  :type 'boolean :group 'eemacs)
(defconst eemacs--spaces-count "\\.\\(?:csv\\|tsv\\|tab\\|psv\\|snap\\|ambr\\|rej\\)\\'"
  "Files where a space or tab at a line's end is part of what they say (a table's last column, empty).")
(defun eemacs--tidy-before-save ()
  (when (and eemacs-beginner eemacs-tidy-on-save buffer-file-name (not buffer-read-only)
             (not (let ((case-fold-search t)) (string-match-p eemacs--spaces-count buffer-file-name)))
             (not (derived-mode-p 'eemacs-plain-mode 'diff-mode)) (< (buffer-size) 5000000)
             (not (and (bound-and-true-p editorconfig-mode) (locate-dominating-file buffer-file-name ".editorconfig"))))
    (save-excursion
      (save-restriction
        (widen)
        (unless (derived-mode-p 'markdown-mode 'markdown-ts-mode 'eemacs-markdown-mode)
          ;; (spaces and tabs, found as those characters.  `delete-trailing-whitespace'
          ;; asks each character's syntax, which has the mode work out the syntax of
          ;; the whole file first: 50 ms of every save of a 3 MB C file.)
          ;; (As two plain strings: those are found by skipping, a regexp is
          ;; tried at every space of the file.)
          (dolist (tail '(" \n" "\t\n"))
            (goto-char (point-min))
            (while (search-forward tail nil t)
              (backward-char 1)
              (let ((end (point)))
                (skip-chars-backward " \t")
                (delete-region (point) end))))
          (goto-char (point-max))   ; (a last line with no newline after it)
          (let ((end (point)))
            (skip-chars-backward " \t")
            (delete-region (point) end)))
        ;; one newline at the end, whatever was there
        (goto-char (point-max))
        (skip-chars-backward "\n")
        (unless (bobp)
          (if (eobp) (insert "\n") (delete-region (1+ (point)) (point-max))))))))
(add-hook 'before-save-hook #'eemacs--tidy-before-save)

(provide 'eemacs-tidy-save)
;;; eemacs-tidy-save.el ends here
