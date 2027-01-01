;;; eemacs-comment-newline.el --- what a comment is here, and Enter in one goes on with it  -*- lexical-binding: t -*-

;;; ── What a comment is here ──────────────────────────────────────────────

;;; A file has one `comment-start', and some files several languages: Ctrl+/ on
;;; a line of a Vue component's script wrote <!-- let a = 1 -->.  In a page's
;;; script it is that script's comment, in its style sheet that one's, among the
;;; tags of a React component {/* */}, in Markdown's code the code's.

(require 'cl-lib)
(require 'seq)

(declare-function eemacs--language-facts "engine.cpp") (declare-function eemacs--md-block-at "eemacs-markdown") (declare-function eemacs--page-language "eemacs-pages")

(defun eemacs--page-part (pos)
  "The language of the script or style sheet at POS of a page of HTML; nil: it is in neither."
  (save-excursion
    (goto-char pos)
    (let ((case-fold-search t))
      (when (and (re-search-backward "<\\(/\\)?\\(script\\|style\\|template\\)\\_>\\([^>]*\\)>" nil t) (not (match-beginning 1)) (<= (match-end 0) pos))
        (let* ((tag (downcase (match-string 2))) (says (match-string-no-properties 3))
               (lang (and (string-match "\\_<\\(?:lang\\|type\\)=[\"']?\\(?:text/\\|application/\\)?\\([^\"' >]+\\)" says) (downcase (match-string 1 says)))))
          (pcase tag
            ("template" lang)   ; <template lang="pug">
            ("style" (if (member lang '(nil "postcss" "css")) "css" lang))
            (_ (cond ((null lang) "javascript") ((string-match-p "json\\|importmap\\|speculationrules" lang) "json")
                     ((string-match-p "html\\|template" lang) nil) ((member lang '("ts" "tsx" "typescript")) "typescript") (t "javascript")))))))))
(defun eemacs--jsx-children-p (pos)
  "Is POS among the children of a tag, in a file of JavaScript with tags in it?"
  (save-excursion
    (goto-char pos)
    (and (not (looking-at-p "[ \t]*[])}]"))
         (let ((is 'unknown) (stop (max (point-min) (- pos 20000))))
           (while (and (eq is 'unknown) (> (point) stop))
             (skip-chars-backward " \t\n")
             (setq is (pcase (char-before)
                        (?> (not (or (memq (char-before (1- (point))) '(?= ?\s ?-)) (looking-at-p "[ \t]*[^ \t\n<{][^\n]*;"))))
                        ;; {an expression} among the children, or a block: what is before it says
                        (?} (if (ignore-errors (backward-list) t) 'unknown nil))
                        ((or ?{ ?\( ?\[ ?\; ?, ?= ?< ?& ?| ?? ?: ?\) 'nil) nil)
                        (_ (skip-chars-backward "^<>{};()=,") 'unknown))))
           (eq is t)))))
(defconst eemacs--page-comments
  '(("ftl" "<#--" "-->") ("ftlh" "<#--" "-->") ("latte" "{*" "*}") ("smarty" "{*" "*}") ("twig" "{#" "#}") ("njk" "{#" "#}") ("vto" "{{#" "#}}") ("hbs" "{{!--" "--}}") ("handlebars" "{{!--" "--}}") ("mustache" "{{!" "}}")
    ("blade.php" "{{--" "--}}") ("cshtml" "@*" "*@") ("razor" "@*" "*@") ("jsp" "<%--" "--%>") ("aspx" "<%--" "--%>") ("ascx" "<%--" "--%>") ("heex" "<%!--" "--%>") ("eex" "<%!--" "--%>") ("gohtml" "{{/*" "*/}}") ("gotmpl" "{{/*" "*/}}"))
  "(ENDING OPEN CLOSE): the comments of the template languages, which don't reach the page as HTML's do.")
(defun eemacs--page-comment ()
  "(\"\" OPEN CLOSE) of a comment in this page, outside of its scripts."
  (cons "" (or (and buffer-file-name
                    (or (cdr (cl-find-if (lambda (c) (string-suffix-p (concat "." (car c)) buffer-file-name t)) eemacs--page-comments))
                        ;; .tpl is Go's and Helm's, or Smarty's
                        (and (string-suffix-p ".tpl" buffer-file-name t) (if (save-excursion (goto-char (point-min)) (search-forward "{{" nil t)) '("{{/*" "*/}}") '("{*" "*}")))))
               '("<!--" "-->"))))
(defun eemacs--comment-at (pos)
  "(LINE OPEN CLOSE) of a comment at POS, where that isn't what the file's mode says; else nil.
LINE is \"\" where a comment has two ends."
  (let* ((js '(js-mode js-ts-mode tsx-ts-mode eemacs-typescriptreact-mode))
         (lang (cond ((derived-mode-p 'html-mode 'mhtml-mode) (or (eemacs--page-language pos) 'page))
                     ;; a page with PHP in it, outside of <?php ?>
                     ((and (derived-mode-p 'eemacs-php-mode 'php-mode 'php-ts-mode)
                           (save-excursion (goto-char pos)
                                           (if (re-search-backward "<\\?\\(?:php\\_>\\|=\\)\\|\\?>" nil t) (looking-at-p "\\?>")
                                             (re-search-forward "<\\?\\(?:php\\_>\\|=\\)" nil t))))
                      (or (eemacs--page-part pos) 'page))
                     ((derived-mode-p 'eemacs-markdown-mode)
                      (pcase (eemacs--md-block-at pos)
                        (`(,_ ,_ ,(or 'code 'front) ,lang ,from ,to . ,_) (and (<= from pos) (< pos to) lang))))
                     ;; the whole line, where the language has that too
                     ((derived-mode-p 'c-mode 'c-ts-mode) "c")
                     ((and (derived-mode-p js) (eemacs--jsx-children-p pos)) 'tags))))
    (cond ((eq lang 'page) (if (derived-mode-p 'html-mode) (eemacs--page-comment) '("" "<!--" "-->"))) ((eq lang 'tags) '("" "{/*" "*/}"))
          ((and lang (fboundp 'eemacs--language-facts)) (cddr (eemacs--language-facts lang))))))

;;; ── Enter in a comment goes on with the comment ─────────────────────────

(defun eemacs--line-comment-starter ()
  "What starts a comment that runs to the end of the line here, or nil."
  (let ((s (or (car (eemacs--comment-at (line-beginning-position 0))) (and comment-start (string-trim comment-start)))))
    (cond ((equal s "") nil)
          ((and s (or (not (equal s (string-trim (or comment-start "")))) (string-empty-p (string-trim (or comment-end ""))))) s)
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
        ;; Enter on a line that has the sign alone, under a comment: the comment is over, and the sign goes
        (when (and (not pre) (looking-at-p "[ \t]*$"))
          (let ((sign (concat "[ \t]*" (regexp-quote s))))
            (when (save-excursion (and (zerop (forward-line -1)) (looking-at-p (concat sign "[ \t]*$")) (zerop (forward-line -1)) (looking-at-p (concat sign "[ \t]*[^ \t\n]"))))
              (let ((end (line-end-position)))
                (forward-line -1) (back-to-indentation) (delete-region (point) end)))))
        (when (and pre (not (looking-at-p (concat "[ \t]*" (regexp-quote s)))))   ; what moved down isn't one already
          (delete-horizontal-space)
          (delete-region (line-beginning-position) (point))
          (insert pre))))))
(add-hook 'post-self-insert-hook #'eemacs--continue-comment 90)
(defun eemacs--continue-block-comment ()
  "After Enter in a /** comment */ whose lines begin with a *, begin the new one so; and end the comment where nothing does yet."
  (when (and eemacs-beginner (eq last-command-event ?\n) (not (minibufferp)) (memq this-command '(newline eemacs-newline-below)))
    (let* ((state (save-excursion (syntax-ppss (line-beginning-position)))) (start (and (nth 4 state) (nth 8 state))))
      (when (and start (save-excursion (goto-char start) (looking-at-p "/\\*"))
                 (save-excursion (forward-line -1) (if (<= (line-beginning-position) start) (progn (goto-char start) (looking-at-p "/\\*\\*\\(?:[^*/]\\|$\\)")) (looking-at-p "[ \t]*\\*\\(?:[^/]\\|$\\)"))))
        (let ((col (save-excursion (goto-char start) (1+ (current-column)))) (first (save-excursion (forward-line -1) (<= (line-beginning-position) start))))
          (delete-horizontal-space)
          (cond ((looking-at-p "\\*/") (indent-to col))   ; (the end of it moved down)
                ((looking-at-p "\\*") (indent-to col))
                (t (indent-to col) (insert "* ")
                   (when (and first (eolp) (not (save-excursion (and (re-search-forward "\\*/\\|/\\*" nil t) (eq (char-before) ?/)))))
                     (save-excursion (insert "\n") (indent-to col) (insert "*/"))))))))))
(add-hook 'post-self-insert-hook #'eemacs--continue-block-comment 91)

(provide 'eemacs-comment-newline)
;;; eemacs-comment-newline.el ends here
