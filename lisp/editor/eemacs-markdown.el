;;; eemacs-markdown.el --- Markdown: its text, and a file as a document  -*- lexical-binding: t -*-

;;; ── Markdown's text ─────────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(define-derived-mode eemacs-markdown-mode text-mode "Markdown"
  "Markdown with its headings, emphasis, code and links coloured."
  (setq-local font-lock-defaults
              '((("^#\\{1,6\\} .*$" 0 'font-lock-keyword-face t)
                 ("^\\(?:```\\|~~~\\).*$" 0 'font-lock-comment-face t)
                 ("^ *\\([-*+]\\|[0-9]+[.)]\\) " 1 'font-lock-builtin-face)
                 ("^ *>.*$" 0 'font-lock-comment-face)
                 ("`[^`\n]+`" 0 'font-lock-string-face)
                 ("\\*\\*[^*\n]+\\*\\*\\|__[^_\n]+__" 0 'bold)
                 ("\\(?:^\\|[^*\\w]\\)\\(\\*[^* \n][^*\n]*\\*\\)" 1 'italic)
                 ("!?\\[\\([^]\n]*\\)\\](\\([^)\n]*\\))" (1 'font-lock-function-name-face) (2 'font-lock-constant-face)))
                t)
              imenu-generic-expression '((nil "^#\\{1,6\\} +\\(.*?\\)#* *$" 1))
              comment-start "<!-- " comment-end " -->"))
;; Emacs has a Markdown mode only with a grammar or a package installed
(unless (seq-some (lambda (e) (and (stringp (car e)) (string-match-p (car e) "x.md") (commandp (cdr e)) (not (eq (cdr e) 'markdown-ts-mode-maybe))))
                  auto-mode-alist)
  (add-to-list 'auto-mode-alist '("\\.\\(?:md\\|markdown\\|mdx\\)\\'" . eemacs-markdown-mode)))

;;; ── A Markdown file as a document ───────────────────────────────────────

(defvar-local eemacs--document-of nil "The buffer whose Markdown this one shows as a document.")
(put 'eemacs--document-of 'permanent-local t)

(defun eemacs--document-refresh (from b)
  (when (and (buffer-live-p from) (buffer-live-p b))
    (let ((tick (buffer-chars-modified-tick from)))
      (unless (eql tick (buffer-local-value 'eemacs--document-tick b))
        (with-current-buffer b
          (let ((inhibit-read-only t) (text (with-current-buffer from (save-restriction (widen) (buffer-substring-no-properties (point-min) (point-max))))))
            (erase-buffer) (insert text) (goto-char (point-min)) (set-buffer-modified-p nil)
            (setq eemacs--document-tick tick)))))))
(defvar-local eemacs--document-tick nil)
(put 'eemacs--document-tick 'permanent-local t)
(run-with-idle-timer 0.15 t
                     (lambda () (dolist (w (window-list))
                                  (when-let* ((b (window-buffer w)) (from (buffer-local-value 'eemacs--document-of b)))
                                    (eemacs--document-refresh from b)))))

(defun eemacs-markdown-preview (&optional beside)
  "Show this Markdown file as a document; again there, go back to its text."
  (interactive)
  (cond (eemacs--document-of
         (let ((from eemacs--document-of) (b (current-buffer)))
           (if (get-buffer-window from) (progn (select-window (get-buffer-window from)) (dolist (w (get-buffer-window-list b)) (unless (one-window-p t) (delete-window w))))
             (switch-to-buffer from))
           (kill-buffer b)))
        ((not eemacs-has-panels) (message "The preview needs the window, not a terminal"))
        ((not (and buffer-file-name (string-match-p "\\.\\(md\\|markdown\\|mdx\\)\\'" buffer-file-name)))
         (message "This isn't a Markdown file"))
        (t (let* ((from (current-buffer)) (b (get-buffer-create (format "Preview: %s" (buffer-name)))))
             (with-current-buffer b
               (special-mode)
               (setq mode-name "Markdown Preview")
               (setq eemacs--document-of from eemacs--tabbed t buffer-undo-list t default-directory (buffer-local-value 'default-directory from)))
             (eemacs--document-refresh from b)
             (if (not beside) (switch-to-buffer b)
               (select-window (split-window-right)) (switch-to-buffer b) (other-window -1))))))
(defun eemacs-markdown-beside () "Show this Markdown file as a document beside its text." (interactive) (eemacs-markdown-preview t))

(defun eemacs-follow-link (to)
  "A click on a link to TO in a preview."
  (eemacs--leave-prompt
    (cond ((string-match-p "\\`\\(https?\\|mailto\\):" to)
           (if eemacs-program (progn (eemacs--start (if (eq system-type 'darwin) "open" "xdg-open") to) (message "Opened %s" to))
             (kill-new to) (message "Copied %s" to)))
          ((string-prefix-p "#" to)
           (message "That heading is further on in this page"))
          (t (let ((file (expand-file-name (replace-regexp-in-string "#.*\\'" "" (url-unhex-string to)))))
               (if (file-exists-p file) (eemacs--visit-preview file) (message "%s isn't there" (abbreviate-file-name file))))))))

(provide 'eemacs-markdown)
;;; eemacs-markdown.el ends here
