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

;;; What isn't prose: code between fences, front matter, $$ maths $$, comments.
;;; Read once for each state of the text; the colours, the headings, the keys
;;; (eemacs-markdown-edit.el) and the folds all ask it.

(defvar-local eemacs--md-blocks nil "(TICK . VECTOR) as `eemacs--md-blocks' read it.")
(defconst eemacs--md-opener
  "^[ \t>]*\\(?:\\(?:[-*+]\\|[0-9]+[.)]\\)[ \t]+\\)?\\(```+\\|~~~+\\|\\$\\$\\|<!--\\)"
  "A line that may open a block that isn't prose.")

(defun eemacs--md-blocks ()
  "The blocks here that aren't prose, a vector of (BEG END KIND LANG FROM TO CLOSED).
KIND is `code', `front', `maths' or `comment'; what is in it goes FROM..TO."
  (let ((tick (buffer-chars-modified-tick)))
    (unless (eql (car eemacs--md-blocks) tick)
      (let (out)
        (save-excursion
          (save-restriction
            (widen)
            (save-match-data
              (goto-char (point-min))
              (when (looking-at "\\(---\\|\\+\\+\\+\\)[ \t]*\n")
                (let ((from (match-end 0)) (yaml (equal (match-string 1) "---")))
                  (goto-char from)
                  (if (re-search-forward (if yaml "^\\(?:---\\|\\.\\.\\.\\)[ \t]*$" "^\\+\\+\\+[ \t]*$") nil t)
                      (push (list (point-min) (point) 'front (if yaml "yaml" "toml") from (line-beginning-position) t) out)
                    (goto-char (point-min)))))
              (while (re-search-forward eemacs--md-opener nil t)
                (let* ((run (match-string-no-properties 1)) (at (match-beginning 1)) (bol (line-beginning-position)) (eol (line-end-position))
                       (from (min (point-max) (1+ eol))))
                  (cond
                   ((equal run "<!--")
                    (let ((shut (search-forward "-->" nil t)))
                      (push (list at (or shut (point-max)) 'comment "" at (or shut (point-max)) (and shut t)) out)
                      (goto-char (or shut (point-max)))))
                   ((equal run "$$")
                    ;; (closed on its own line, or before an empty one: else it is only two dollars)
                    (let ((stop (save-excursion (if (re-search-forward "^[ \t]*$" nil t) (point) (point-max)))))
                      (if (search-forward "$$" stop t) (push (list at (point) 'maths "" at (point) t) out)
                        (goto-char eol))))
                   ;; ("```like this```" on one line is code in a sentence)
                   ((and (eq (aref run 0) ?`) (search-forward "`" eol t)) (goto-char eol))
                   (t
                    (skip-chars-forward " \t{.")
                    (let ((lang (buffer-substring-no-properties (point) (progn (skip-chars-forward "^ \t\n`{},") (point)))))
                      (goto-char eol)
                      (let ((shut (re-search-forward (concat "^[ \t>]*" run (substring run 0 1) "*[ \t]*$") nil t)))
                        (push (list bol (or shut (point-max)) 'code lang from (if shut (line-beginning-position) (point-max)) (and shut t)) out)
                        (goto-char (or shut (point-max)))))))))))
        (setq eemacs--md-blocks (cons tick (vconcat (nreverse out)))))))
    (cdr eemacs--md-blocks)))

;; A letter typed in a line of text moves the blocks after it and changes none:
;; reading a long file again for each took longer than drawing it.
(defvar-local eemacs--md-plain-change nil "Non-nil while a change is made that can't open or close a block.")
(defun eemacs--md-plain-line-p ()
  (save-excursion
    (save-match-data
      (forward-line 0)
      (not (or (looking-at-p "[ \t]*$") (re-search-forward "``\\|~~\\|\\$\\|<!\\|--\\|\\+\\+\\|\\.\\." (line-end-position) t))))))
(defun eemacs--md-before-change (beg end)
  (setq eemacs--md-plain-change
        (and eemacs--md-blocks (eql (car eemacs--md-blocks) (buffer-chars-modified-tick))
             (save-excursion (goto-char beg) (and (<= end (line-end-position)) (eemacs--md-plain-line-p))))))
(defun eemacs--md-after-change (beg end old)
  (when (and eemacs--md-plain-change (save-excursion (goto-char beg) (and (<= end (line-end-position)) (eemacs--md-plain-line-p))))
    (let ((by (- end beg old)) (last (point-max)))
      (unless (= by 0)
        (seq-do (lambda (b)
                  (when (> (nth 1 b) beg)
                    (let ((at b))   ; BEG, END, then FROM and TO
                      (dolist (skip '(1 3 1 0))
                        (when (> (car at) beg) (setcar at (+ (car at) by)))
                        (setq at (nthcdr skip at)))))
                  (unless (nth 6 b) (setcar (cdr b) last) (setcar (nthcdr 5 b) last)))
                (cdr eemacs--md-blocks)))
      (setcar eemacs--md-blocks (buffer-chars-modified-tick))))
  (setq eemacs--md-plain-change nil))

(defun eemacs--md-block-index (pos)
  "Which block starts last at or before POS: its index, -1 before the first."
  (let* ((v (eemacs--md-blocks)) (lo 0) (hi (length v)))
    (while (< lo hi)
      (let ((mid (/ (+ lo hi) 2)))
        (if (<= (car (aref v mid)) pos) (setq lo (1+ mid)) (setq hi mid))))
    (1- lo)))
(defun eemacs--md-block-at (pos)
  "The block POS is in, or nil: it is in prose."
  (let ((i (eemacs--md-block-index pos)))
    (when (>= i 0)
      (let ((b (aref (eemacs--md-blocks) i)))
        (and (if (memq (nth 2 b) '(code front)) (<= pos (nth 1 b)) (and (> pos (car b)) (< pos (nth 1 b)))) b)))))

;;; Headings

(defun eemacs--md-plain (s)
  "Heading S as it reads: without the marks of links, code and emphasis."
  (setq s (replace-regexp-in-string "[ \t]+#+[ \t]*\\'" "" s))
  (setq s (replace-regexp-in-string "!?\\[\\([^]\n]*\\)\\]\\(?:([^)\n]*)\\|\\[[^]\n]*\\]\\)" "\\1" s))
  (setq s (replace-regexp-in-string "<[^>\n]+>\\|\\*+\\|`+\\|~~" "" s))
  (string-trim (replace-regexp-in-string "\\(\\`\\|[^[:alnum:]]\\)_+\\([^_\n]+\\)_+\\([^[:alnum:]]\\|\\'\\)" "\\1\\2\\3" s)))

(defun eemacs--md-slug (s)
  "The name GitHub gives a heading that reads S, for links to it."
  (replace-regexp-in-string " " "-" (replace-regexp-in-string "[^[:alnum:] _-]" "" (downcase s))))

(defvar-local eemacs--md-headings nil "(TICK . HEADINGS) as `eemacs--md-headings' read them.")
(defun eemacs--md-headings ()
  "The headings here in order: (LEVEL TEXT POS SLUG) each."
  (let ((tick (buffer-chars-modified-tick)))
    (unless (eql (car eemacs--md-headings) tick)
      (let ((seen (make-hash-table :test 'equal)) out)
        (save-excursion
          (save-restriction
            (widen)
            (save-match-data
              (goto-char (point-min))
              (while (re-search-forward "^\\(?: \\{0,3\\}\\(#\\{1,6\\}\\)\\(?:[ \t]+\\(.*\\)\\)?\\|\\(=+\\|--+\\)[ \t]*\\)$" nil t)
                (let ((pos (line-beginning-position)) (eol (line-end-position)) (level (and (match-beginning 1) (- (match-end 1) (match-beginning 1))))
                      (text (or (match-string-no-properties 2) "")) (under (match-string-no-properties 3)))
                  (unless (eemacs--md-block-at pos)
                    (when under   ; a line of text with a rule under it
                      (save-excursion
                        (when (and (zerop (forward-line -1)) (looking-at "[ ]\\{0,3\\}\\([^ \t\n#>|].*\\)$") (not (looking-at "[ ]*\\(?:[-*+]\\|[0-9]+[.)]\\)[ \t]"))
                                   (not (looking-at "[-=*_ ]+$")) (not (eemacs--md-block-at (point))))
                          (setq level (if (eq (aref under 0) ?=) 1 2) text (match-string-no-properties 1) pos (point)))))
                    (when level
                      (let* ((text (eemacs--md-plain text)) (slug (eemacs--md-slug text)) (name slug) (n (gethash slug seen)))
                        ;; (the second "Usage" is #usage-1)
                        (when n
                          (while (gethash (setq name (format "%s-%d" slug n)) seen) (setq n (1+ n)))
                          (puthash slug (1+ n) seen))
                        (puthash name 1 seen)
                        (push (list level text pos name) out))))
                  (goto-char eol))))))
        (setq eemacs--md-headings (cons tick (nreverse out)))))
    (cdr eemacs--md-headings)))

(defun eemacs--md-place (name)
  "Where a link to #NAME goes in this text: a heading, or a place its HTML names; nil for nowhere."
  (let* ((want (downcase (decode-coding-string (url-unhex-string name) 'utf-8)))
         (h (seq-find (lambda (h) (equal (nth 3 h) want)) (eemacs--md-headings))))
    (if h (nth 2 h)
      (save-excursion
        (save-restriction
          (widen)
          (goto-char (point-min))
          (and (re-search-forward (concat "<[a-z0-9]+[^>\n]*[ \t]\\(?:id\\|name\\)=[\"']" (regexp-quote want) "[\"']") nil t) (match-beginning 0)))))))

(defun eemacs--md-imenu ()
  "The headings, for Go to Symbol."
  (delq nil (mapcar (lambda (h) (unless (string-empty-p (nth 1 h)) (cons (nth 1 h) (nth 2 h)))) (eemacs--md-headings))))

(defun eemacs--md-outline ()
  "The headings as the outline's rows, each under the one it is a part of."
  (let (stack rows)
    (dolist (h (eemacs--md-headings))
      (unless (string-empty-p (nth 1 h))
        (while (and stack (>= (car stack) (car h))) (pop stack))
        (push (list (nth 1 h) nil (length stack) (nth 2 h) nil) rows)
        (push (car h) stack)))
    (nreverse rows)))
;; (the outline takes a name apart at its dots and brackets, as code's are: "Version 1.2 (beta)" isn't)
(advice-add 'eemacs--outline-read :before-until
            (lambda () (and (derived-mode-p 'eemacs-markdown-mode 'markdown-ts-mode 'markdown-mode) (eemacs--md-outline)))
            '((name . eemacs-markdown)))

;;; Colours

(defun eemacs--md-fences (limit)
  "Colour what isn't prose between point and LIMIT: the code in fences as its language.
The code is not Markdown: a `# comment' in it is no heading, nor `*args' the
start of emphasis.  Font-lock's matcher: it paints, and matches nothing."
  (let* ((start (point)) (v (eemacs--md-blocks)) (i (max 0 (eemacs--md-block-index start))))
    (while (and (< i (length v)) (< (car (aref v i)) limit))
      (pcase-let* ((`(,beg ,end ,kind ,lang ,from ,to) (aref v i)) (lo (max beg start)) (hi (min end limit)))
        (when (< lo hi)
          (put-text-property lo hi 'face (if (eq kind 'maths) 'font-lock-constant-face 'font-lock-comment-face))
          (when (memq kind '(code front))
            (setq lo (max from start) hi (min to limit))
            (when (< lo hi)
              (put-text-property lo hi 'face nil)
              ;; (what is above in the block says what this is; a block of thousands of lines is
              ;; somebody's data, left as it is)
              (when (and (fboundp 'eemacs--lex) (not (string-empty-p lang)) (< (- hi from) 60000))
                (pcase-dolist (`(,b ,e . ,k) (eemacs--lex lang (buffer-substring-no-properties from hi)))
                  (let ((b (+ from b)) (e (+ from e)) (face (aref eemacs--lex-faces k)))
                    (when (and face (< b hi) (> e lo))
                      (put-text-property (max b lo) (min e hi) 'face face)))))))))
      (setq i (1+ i))))
  nil)

(defun eemacs--md-rule (re)
  "A matcher of RE for font-lock that passes over what is in code, and what a \\ keeps as it is."
  (lambda (limit)
    (let (found)
      (while (and (not found) (re-search-forward re limit t))
        (let* ((at (or (match-beginning 1) (match-beginning 0))) (f (get-text-property at 'face)))
          (if (or (eq f 'font-lock-string-face) (and (consp f) (memq 'font-lock-string-face f)) (eq (char-before at) ?\\))
              (goto-char (max (1+ at) (1+ (match-beginning 0))))
            (setq found t))))
      found)))

(defconst eemacs--md-keywords
  `(("\\(?:^\\|[^`\\\\]\\)\\(\\(`+\\)[^`\n]\\(?:.*?[^`\n]\\)?\\2\\)" 1 'font-lock-string-face)
    ;; headings, both kinds
    ("^ \\{0,3\\}#\\{1,6\\}\\(?:[ \t].*\\)?$" 0 '(bold font-lock-keyword-face) prepend)
    ("^\\( \\{0,3\\}[^] \t\n#>|*+=-].*\\)\n\\(==+\\|--+\\)[ \t]*$" (1 '(bold font-lock-keyword-face) prepend) (2 'font-lock-comment-face))
    ;; quotes, and their alerts
    ("^ \\{0,3\\}>[ \t]*\\(\\[!\\(?:NOTE\\|TIP\\|IMPORTANT\\|WARNING\\|CAUTION\\)\\]\\)" 1 '(bold font-lock-type-face))
    ("^ \\{0,3\\}>.*$" 0 'font-lock-comment-face append)
    ;; lists and their boxes; what is done steps back
    ("^[ \t>]*\\([-*+]\\|[0-9]+[.)]\\)[ \t]" 1 'font-lock-builtin-face prepend)
    ("^[ \t>]*\\(?:[-*+]\\|[0-9]+[.)]\\)[ \t]+\\(\\[ \\]\\)[ \t]" 1 '(bold font-lock-builtin-face) prepend)
    ("^[ \t>]*\\(?:[-*+]\\|[0-9]+[.)]\\)[ \t]+\\(\\[[xX]\\].*\\)$" 1 'font-lock-comment-face prepend)
    ;; links: written out, by name, to a note, bare; and where the names are said
    ("^ \\{0,3\\}\\(\\[[^]\n]+\\]:\\)[ \t]*\\([^ \t\n]*\\)" (1 'font-lock-type-face prepend) (2 'font-lock-constant-face))
    (,(eemacs--md-rule "!?\\(\\[\\([^]\n]*\\)\\]\\)(\\([^()\n]*\\(?:([^()\n]*)[^()\n]*\\)*\\))") (2 'font-lock-function-name-face append) (3 'font-lock-constant-face t))
    (,(eemacs--md-rule "\\(\\[\\([^]\n]+\\)\\]\\)\\[\\([^]\n]*\\)\\]") (2 'font-lock-function-name-face append) (3 'font-lock-type-face append))
    (,(eemacs--md-rule "\\(\\[\\^[^]\n ]+\\]\\)") 1 'font-lock-type-face append)
    (,(eemacs--md-rule "\\(<\\(?:https?://\\|mailto:\\)[^>\n ]+>\\|\\_<https?://[^] \t\n<>)\"]+\\)") 1 'font-lock-constant-face append)
    ;; emphasis
    (,(eemacs--md-rule "\\(\\*\\*\\*[^* \t\n][^*\n]*\\*\\*\\*\\|\\_<___[^_ \t\n][^_\n]*___\\_>\\)") 1 'bold-italic append)
    (,(eemacs--md-rule "\\(?:^\\|[^*\n]\\)\\(\\*\\*[^* \t\n]\\(?:[^*\n]\\|\\*[^*\n]+\\*\\)*\\*\\*\\)") 1 'bold append)
    (,(eemacs--md-rule "\\(?:^\\|[^_[:alnum:]\n]\\)\\(__[^_ \t\n][^\n]*?__\\)\\(?:[^_[:alnum:]]\\|$\\)") 1 'bold append)
    (,(eemacs--md-rule "\\(?:^\\|[^*\n]\\)\\(\\*[^* \t\n]\\(?:[^*\n]*[^* \t\n]\\)?\\*\\)\\(?:[^*]\\|$\\)") 1 'italic append)
    (,(eemacs--md-rule "\\(?:^\\|[^_[:alnum:]\n]\\)\\(_[^_ \t\n]\\(?:[^\n]*?[^_ \t\n]\\)?_\\)\\(?:[^_[:alnum:]]\\|$\\)") 1 'italic append)
    (,(eemacs--md-rule "\\(~~[^~\n]+~~\\)") 1 '(:strike-through t) append)
    ;; $maths$ (not "$5 and $6"), HTML, a table's lines, two spaces that end a line
    (,(eemacs--md-rule "\\(?:^\\|[^$[:alnum:]\n]\\)\\(\\$[^$ \t\n]\\(?:[^$\n]*[^$ \t\n]\\)?\\$\\)\\(?:[^$[:digit:]]\\|$\\)") 1 'font-lock-constant-face append)
    (,(eemacs--md-rule "\\(<!--.*?-->\\)") 1 'font-lock-comment-face t)
    (,(eemacs--md-rule "\\(</?[[:alpha:]][[:alnum:]-]*\\(?:[ \t][^<>\n]*\\)?/?>\\)") 1 'font-lock-preprocessor-face append)
    ("^[ \t>]*|[ \t]*:?-+:?[ \t]*|[-:| \t]*$" 0 'font-lock-comment-face t)
    (,(eemacs--md-rule "\\(|\\)") 1 'font-lock-punctuation-face append)
    ("[^ \t\n]\\(  +\\)$" 1 '(:underline t))
    (eemacs--md-fences))
  "The colours of Markdown's text.")

(defun eemacs--md-extend-change (beg end _old)
  "A rule typed under a line makes that line a heading: colour from the line above."
  (save-excursion (goto-char beg) (cons (line-beginning-position 0) (progn (goto-char end) (line-beginning-position 2)))))

(define-derived-mode eemacs-markdown-mode text-mode "Markdown"
  "Markdown with its headings, emphasis, code and links coloured."
  (setq-local font-lock-defaults '(eemacs--md-keywords t)
              font-lock-extend-after-change-region-function #'eemacs--md-extend-change
              imenu-create-index-function #'eemacs--md-imenu
              comment-start "<!-- " comment-end " -->")
  ;; a fence typed or taken away changes what everything under it is
  (setq-local jit-lock-contextually t))
;; Emacs has a Markdown mode only with a grammar or a package installed
(unless (seq-some (lambda (e) (and (stringp (car e)) (string-match-p (car e) "x.md") (commandp (cdr e)) (not (eq (cdr e) 'markdown-ts-mode-maybe))))
                  auto-mode-alist)
  (add-to-list 'auto-mode-alist '("\\.\\(?:md\\|markdown\\|mdx\\)\\'" . eemacs-markdown-mode)))

(provide 'eemacs-markdown)
;;; eemacs-markdown.el ends here
