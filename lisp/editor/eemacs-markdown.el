;;; eemacs-markdown.el --- Markdown: its text, and a file as a document  -*- lexical-binding: t -*-

;;; ── Markdown's text ─────────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(declare-function eemacs--lex "engine.cpp")

(defconst eemacs--lex-faces
  [nil font-lock-keyword-face font-lock-type-face font-lock-function-name-face font-lock-number-face
       font-lock-string-face font-lock-comment-face font-lock-constant-face font-lock-operator-face
       font-lock-punctuation-face font-lock-preprocessor-face font-lock-property-use-face font-lock-builtin-face
       font-lock-keyword-face]
  "The face of each kind of run `eemacs--lex' tells of.")

(defconst eemacs--md-fence "^ \\{0,3\\}\\(?:```+\\|~~~+\\)[ \t]*\\([^ \t\n`{]*\\)"
  "A line that opens or closes a block of code; group 1 is the language an opening one names.")

(defun eemacs--md-fences (limit)
  "Colour the code in every fence between point and LIMIT as its language.
The code is not Markdown: a `# comment' in it is no heading, nor `*args' the
start of emphasis.  Font-lock's matcher: it paints, and matches nothing."
  (let ((from (point)) open lang)
    ;; the fence point is in, if it is in one: the lines above say
    (save-excursion
      (goto-char (point-min))
      (while (re-search-forward eemacs--md-fence from t)
        (if open (setq open nil)
          (setq lang (match-string-no-properties 1) open (min (point-max) (1+ (line-end-position)))))))
    (save-excursion
      (while (or open
                 (and (< (point) limit) (re-search-forward eemacs--md-fence limit t)
                      (setq lang (match-string-no-properties 1) open (min (point-max) (1+ (line-end-position))))))
        (goto-char open)
        (let* ((end (if (re-search-forward eemacs--md-fence nil t) (line-beginning-position) (point-max)))
               (lo (max open from)) (hi (min end limit)))
          (when (< lo hi)
            (put-text-property lo hi 'face nil)
            ;; (what is above in the block says what this is; a block of thousands of lines is
            ;; somebody's data, left as it is)
            (when (and (fboundp 'eemacs--lex) (not (string-empty-p lang)) (< (- hi open) 60000))
              (pcase-dolist (`(,b ,e . ,kind) (eemacs--lex lang (buffer-substring-no-properties open hi)))
                (let ((b (+ open b)) (e (+ open e)) (face (aref eemacs--lex-faces kind)))
                  (when (and face (< b hi) (> e lo))
                    (put-text-property (max b lo) (min e hi) 'face face))))))
          (goto-char (if (< end (point-max)) (min (point-max) (1+ (save-excursion (goto-char end) (line-end-position)))) end))
          (setq open nil)))))
  nil)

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
                 ("!?\\[\\([^]\n]*\\)\\](\\([^)\n]*\\))" (1 'font-lock-function-name-face) (2 'font-lock-constant-face))
                 (eemacs--md-fences))
                t)
              imenu-generic-expression '((nil "^#\\{1,6\\} +\\(.*?\\)#* *$" 1))
              comment-start "<!-- " comment-end " -->")
  ;; a fence typed or taken away changes what everything under it is
  (setq-local jit-lock-contextually t))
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
  "Show this Markdown file as a document, or an SVG as a picture; again there, go back to its text."
  (interactive)
  (cond (eemacs--document-of
         (let ((from eemacs--document-of) (b (current-buffer)))
           (if (get-buffer-window from) (progn (select-window (get-buffer-window from)) (dolist (w (get-buffer-window-list b)) (unless (one-window-p t) (delete-window w))))
             (switch-to-buffer from))
           (kill-buffer b)))
        ;; an SVG's text and its picture
        ((or (derived-mode-p 'image-mode) (bound-and-true-p image-minor-mode)) (image-toggle-display))
        ((not eemacs-has-panels) (message "The preview needs the window, not a terminal"))
        ((not (and buffer-file-name (string-match-p "\\.\\(md\\|markdown\\|mdx\\)\\'" buffer-file-name)))
         (message "Only Markdown and SVG files have a preview"))
        (t (let* ((from (current-buffer)) (b (get-buffer-create (format "Preview: %s" (buffer-name)))))
             (with-current-buffer b
               (special-mode)
               (setq mode-name "Markdown Preview")
               (setq eemacs--document-of from eemacs--tabbed t buffer-undo-list t default-directory (buffer-local-value 'default-directory from)))
             (eemacs--document-refresh from b)
             (if (not beside) (switch-to-buffer b)
               (select-window (split-window-right)) (switch-to-buffer b) (other-window -1))))))
(defun eemacs-markdown-beside () "Show this Markdown file as a document beside its text." (interactive) (eemacs-markdown-preview t))

(defun eemacs--preview-text (id)
  "The buffer whose text window ID shows as a document."
  (when-let* ((w (eemacs--window id)) (b (buffer-local-value 'eemacs--document-of (window-buffer w))) ((buffer-live-p b))) b))
(defun eemacs-preview-to-text (id line)
  "Twice on a block of the document in window ID: to LINE of its text."
  (when-let* ((b (eemacs--preview-text id)) (w (eemacs--window id)) ((buffer-file-name b)))   ; (Keyboard Shortcuts is no file's)
    (if (get-buffer-window b) (select-window (get-buffer-window b)) (select-window w) (switch-to-buffer b))
    (goto-char (point-min)) (forward-line (1- line)) (back-to-indentation)))
(defun eemacs-preview-tick (id line)
  "A click on a task's box in window ID: [ ] on LINE of the text becomes [x], and back."
  (when-let* ((b (eemacs--preview-text id)))
    (with-current-buffer b
      (barf-if-buffer-read-only)
      (save-excursion
        (goto-char (point-min)) (forward-line (1- line))
        (when (re-search-forward "\\[\\([ xX]\\)\\]" (line-end-position) t)
          (undo-boundary)
          (replace-match (if (equal (match-string 1) " ") "x" " ") t t nil 1)
          (undo-boundary))))
    (eemacs--document-refresh b (window-buffer (eemacs--window id)))))

(defun eemacs-follow-link (to &optional id)
  "A click on a link to TO in the preview in window ID."
  (when-let* ((w (and id (eemacs--window id)))) (select-window w))   ; (a link is from where the document is)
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
