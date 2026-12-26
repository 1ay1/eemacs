;;; eemacs-comment-newline.el --- Enter in a comment goes on with the comment  -*- lexical-binding: t -*-

;;; ── Enter in a comment goes on with the comment ─────────────────────────

(require 'cl-lib)
(require 'seq)

(defun eemacs--line-comment-starter ()
  "What starts a comment that runs to the end of the line here, or nil."
  (let ((s (and comment-start (string-trim comment-start))))
    (cond ((and s (not (string-empty-p s)) (string-empty-p (string-trim (or comment-end "")))) s)
          ((and s (string-prefix-p "/*" s)) "//"))))
(defun eemacs--continue-comment ()
  "After Enter on a line that is a comment, start the new line as one too."
  (when (and eemacs-beginner (eq last-command-event ?\n) (not (minibufferp))
             (memq this-command '(newline eemacs-newline-below)))
    (when-let* ((s (eemacs--line-comment-starter)))
      (let ((re (concat "^\\([ \t]*\\)\\(" (regexp-quote s) "\\(?:" (regexp-quote (substring s -1)) "\\)*\\)\\( ?\\)\\(.*\\)$"))
            (parse-sexp-lookup-properties nil) pre)
        (save-excursion
          (when (and (zerop (forward-line -1)) (looking-at re) (not (string-empty-p (string-trim (match-string 4))))
                     (not (looking-at "#!")))
            (setq pre (concat (match-string 1) (match-string 2) (match-string 3)))))
        (when (and pre (not (looking-at-p (concat "[ \t]*" (regexp-quote s)))))   ; what moved down isn't one already
          (delete-horizontal-space)
          (delete-region (line-beginning-position) (point))
          (insert pre))))))
(add-hook 'post-self-insert-hook #'eemacs--continue-comment 90)

(provide 'eemacs-comment-newline)
;;; eemacs-comment-newline.el ends here
