;;; eemacs-pages.el --- HTML, Vue, Svelte, templates: where a line goes, and tags that close themselves  -*- lexical-binding: t -*-

;;; A page is laid out by its tags, by the blocks of its template language ({#if} {% for %}
;;; <% if %> @if), and in a script or a style sheet by that one's brackets.  Emacs knew the tags
;;; alone, counted a component's script from the wrong column, and moved a line its writer
;;; had placed.  Here a new line goes a level in from what the line above opened, a line that closes
;;; something under what it closes, and no other line moves.
;;;
;;; And as a tag is typed: <div> gets its </div>, </ finishes itself, and Enter between the two
;;; opens them up.  In React's files too.

(require 'cl-lib)
(declare-function eemacs--page-part "eemacs-comment-newline") (declare-function eemacs--language-facts "engine.cpp")
(defvar eemacs-beginner) (defvar eemacs--code-moved)

(defconst eemacs--void-tags '("area" "base" "br" "col" "embed" "hr" "img" "input" "link" "meta" "param" "source" "track" "wbr"))
(defconst eemacs--loose-tags '("p" "li" "dt" "dd" "td" "th" "tr" "option" "thead" "tbody" "tfoot" "colgroup") "Tags whose end may be left out.")
(defconst eemacs--page-between
  (concat "{:[[:alpha:]]\\|{\\(?:else\\|elseif\\|elseifset\\)\\_>\\|<#\\(?:else\\|elseif\\|case\\|default\\|recover\\)\\_>\\|{{~?[ \t]*\\(?:else\\_>\\|\\^\\)\\|{%-?[ \t]*\\(?:else\\|elif\\|elseif\\|elsif\\|when\\|empty\\)\\_>"
          "\\|<%-?[ \t]*\\(?:else\\|elsif\\|when\\|rescue\\|}[ \t]*else\\)\\_>\\|<\\?php[ \t]+\\(?:}[ \t]*\\)?\\(?:else\\|elseif\\)\\_>\\|}[ \t]*@else\\_>\\|@\\(?:else\\|elseif\\|case\\|default\\|empty[ \t]*$\\)\\_>")
  "What ends one part of a template's block and begins the next.")
(defconst eemacs--page-close
  (concat "{/[[:alpha:]]\\|</[#@]\\|{{-?[ \t]*end\\_>\\|{{~?/\\|{%-?[ \t]*end\\|<%-?[ \t]*\\(?:end\\_>\\|}\\)\\|<\\?php[ \t]+\\(?:end[[:lower:]]+\\|}\\)\\|@end[[:lower:]]+\\|@\\(?:stop\\|show\\)\\_>")
  "What ends a block of a template.")
(defconst eemacs--page-open
  (concat "{#[[:alpha:]]\\|{{~?[#^][[:alpha:]>*]\\|{{-?[ \t]*\\(?:if\\|range\\|with\\|define\\|block\\)\\_>"
          "\\|{\\(?:if\\|ifset\\|foreach\\|for\\|while\\|section\\|block\\|define\\|capture\\|strip\\|literal\\|snippet\\|function\\)\\_>[^}\n]*}\\|<#\\(?:if\\|list\\|items\\|macro\\|function\\|switch\\|attempt\\|compress\\|escape\\|noparse\\)\\_>"
          "\\|{%-?[ \t]*\\(?:if\\|unless\\|for\\|block\\|macro\\|case\\|form\\|filter\\|with\\|autoescape\\|embed\\|apply\\|call\\|capture\\|tablerow\\|paginate\\|comment\\|blocktrans\\|blocktranslate\\|ifchanged\\|cache\\|raw\\|verbatim\\)\\_>"
          "\\|<%-?=?[ \t]*\\(?:if\\|unless\\|for\\|while\\|case\\)\\_>[^%\n]*%>\\|<%[^%\n]*\\(?:\\_<do\\(?:[ \t]*|[^|\n]*|\\)?\\|->\\|{\\)[ \t]*-?%>"
          "\\|<\\?php[ \t]+\\(?:if\\|for\\|foreach\\|while\\|switch\\)\\_>[^\n]*[:{][ \t]*\\?>\\|@[[:lower:]]+\\_>[^\n]*{[ \t]*$"
          "\\|@\\(?:if\\|for\\|foreach\\|forelse\\|while\\|unless\\|isset\\|auth\\|guest\\|can\\|cannot\\|push\\|switch\\|php\\|error\\|component\\|slot\\|once\\|verbatim\\|production\\|section([^,\n]*)[ \t]*$\\)\\(?:\\_>\\|$\\)")
  "What begins a block of a template: Svelte, Handlebars, Go, Smarty and Latte, FreeMarker, Jinja and Liquid, ERB and EJS, PHP, Angular, Blade.")

(defun eemacs--page-kind ()
  "Is a template's block begun, ended or parted at point?"
  (cond ((looking-at "@[[:lower:]]+\\_>[^\n]*{[ \t]*$") 'open) ((looking-at eemacs--page-between) 'between) ((looking-at eemacs--page-close) 'close) ((looking-at eemacs--page-open) 'open)))

(defun eemacs--tag-end (at)
  "(END . SELF) of the tag that begins at AT, SELF when it ends itself (<br />); nil: it has no end yet."
  (save-excursion
    (goto-char (1+ at))
    (let ((stop (min (point-max) (+ at 20000))) end)
      (while (and (not end) (re-search-forward "[\"'`{<>]" stop t))
        (pcase (char-before)
          (?> (unless (eq (char-before (1- (point))) ?=) (setq end (cons (point) (eq (char-before (1- (point))) ?/)))))
          (?< (setq end 'none))
          (?{ (let ((n 1)) (while (and (> n 0) (re-search-forward "[{}]" stop t)) (setq n (if (eq (char-before) ?{) (1+ n) (1- n)))) (when (> n 0) (setq end 'none))))
          (q (unless (search-forward (string q) stop t) (setq end 'none)))))
      (and (consp end) end))))
(defun eemacs--tag-at-p (code)
  "Is the < at point a tag's?  CODE: among code, where it may be a type's or a sign."
  (and (looking-at "<\\([[:alpha:]][^] \t\n/>(){}\"'=,;]*\\|\\)[ \t\n/>]")
       (or (not code) (and (save-excursion (skip-chars-backward " \t\n") (or (memq (char-before) '(nil ?\( ?, ?= ?? ?: ?& ?| ?{ ?} ?> ?\; ?\[)) (looking-back "\\_<\\(?:return\\|default\\|yield\\)" (max (point-min) (- (point) 8)))
                                                    ;; (text of a tag before it)
                                                    (and (looking-at-p "[ \t]*\n") (not (eq (char-before) ?\)))))) (or (> (match-end 1) (match-beginning 1)) (eq (char-after (1+ (point))) ?>))))))
(defun eemacs--tag-around (pos code)
  "Where the tag begins whose attributes POS is among, or nil."
  (save-excursion
    (goto-char (min (point-max) (1+ pos)))   ; (<> is one too)
    (let ((stop (max (point-min) (- pos 6000))) (found nil) (tries 6))
      (while (and (not found) (> tries 0) (re-search-backward "<[[:alpha:]>]" stop t))
        (setq tries (1- tries))
        (when (eemacs--tag-at-p code)
          (let ((end (eemacs--tag-end (point))))
            (if (or (null end) (> (car end) pos)) (setq found (point)) (setq tries 0)))))
      found)))

(defun eemacs--page-opens (from to code)
  "Has what is between FROM and TO a tag or a block without its end?  `in': the last tag is not whole itself."
  (save-excursion
    (goto-char from)
    (let ((n 0) (in nil))
      (while (and (not in) (< (point) to) (re-search-forward "<[/!>%?#@[:alpha:]]\\|{[#%{:/[:lower:]]\\|@[[:lower:]]\\|^[ \t]*}[ \t]*@" to t))
        (goto-char (match-beginning 0))
        (cond ((looking-at "<!--") (unless (search-forward "-->" nil t) (goto-char (point-max))))
              ((looking-at "</[^>#@\n][^>\n]*>?") (setq n (max 0 (1- n))) (goto-char (match-end 0)))
              ((eemacs--tag-at-p code)
               (let* ((name (downcase (match-string-no-properties 1))) (end (eemacs--tag-end (point))))
                 (cond ((or (null end) (> (car end) to)) (setq in t))
                       (t (goto-char (car end))
                          (unless (or (cdr end) (and (not code) (member name eemacs--void-tags))
                                      (and (not code) (member name eemacs--loose-tags) (not (looking-at-p "[ \t]*$"))))   ; <li>text: the end was left out
                            (setq n (1+ n)))))))
              (code (forward-char 1))
              (t (pcase (eemacs--page-kind)
                   ('open (setq n (1+ n))) ('close (setq n (max 0 (1- n)))) ('between (setq n (max 1 n)))
                   (_ (looking-at ".")))
                 (goto-char (max (1+ (point)) (min to (match-end 0)))))))
      (cond (in 'in) ((> n 0) t)))))

(defun eemacs--tag-opener (name pos code)
  "Where the tag begins that a </NAME> at POS ends; nil: none does.  NAME nil: whichever is open there, as (START . NAME)."
  (save-excursion
    (goto-char pos)
    (let ((ended nil) (found nil) (stop (max (point-min) (- pos 400000)))
          (re (if name (concat "<\\(?:/" (regexp-quote name) "[ \t\n]*>\\|" (regexp-quote name) "\\(?:[ \t\n/>]\\|\\'\\)\\)") "<[/>[:alpha:]]\\|-->")))
      (while (and (not found) (re-search-backward re stop t))
        (cond ((looking-at-p "-->") (search-backward "<!--" stop 'move))
              ((looking-at "</\\([^ \t\n>]*\\)")
               (push (match-string-no-properties 1) ended)
               ;; (what is in a script is no tag)
               (when (and (not name) (not code) (member (downcase (car ended)) '("script" "style"))) (re-search-backward (concat "<" (car ended) "\\_>") stop 'move) (pop ended)))
              ((eemacs--tag-at-p code)
               (let ((this (match-string-no-properties 1)) (end (eemacs--tag-end (point))))
                 (cond ((or (null end) (cdr end) (> (car end) pos) (and (not code) (member (downcase this) eemacs--void-tags))) nil)
                       ((null ended) (setq found (if name (point) (cons (point) this))))
                       ((equal (car ended) this) (pop ended))
                       ((member this ended) (setq ended (cdr (member this ended)))))))))
      found)))
(defun eemacs--block-opener (pos)
  "Where the block of a template begins that is ended or parted at POS."
  (save-excursion
    (goto-char pos)
    (let ((n 0) found)
      (while (and (not found) (re-search-backward "{[#%{/[:lower:]]\\|</?[%?#]\\|@[[:lower:]]" nil t))
        (when (and (eq (char-after) ?{) (eq (char-before) ?{)) (forward-char -1))   ; {{if: at its first {
        (pcase (eemacs--page-kind)
          ('close (setq n (1+ n)))
          ('open (if (= n 0) (setq found (point)) (setq n (1- n))))))
      found)))
(defconst eemacs--only-brackets
  (let ((table (make-char-table 'syntax-table '(1)))) (dolist (p '((?\( . "()") (?\) . ")(") (?\[ . "(]") (?\] . ")[") (?{ . "(}") (?} . "){")) table) (modify-syntax-entry (car p) (cdr p) table))))
(defun eemacs--column-of (pos) (and pos (save-excursion (goto-char pos) (current-indentation))))

(defun eemacs--tags-column (code)
  "The column of this line by the tags and blocks around it; nil: it stays.
CODE: this is a file of code with tags in it; `other' then means that they say nothing."
  (save-excursion
    (back-to-indentation)
    (let ((at (point)) around)
      (cond ((looking-at "</\\([^ \t\n>#@][^ \t\n>]*\\|\\)\\(?:[ \t\n>]\\|\\'\\)") (or (eemacs--column-of (eemacs--tag-opener (match-string-no-properties 1) at code)) (and code 'other)))
            ((and (looking-at "/?>") (setq around (eemacs--tag-around at code))) (eemacs--column-of around))
            ;; what is written over several lines in a page: {xs.map((x) => (, @if (a) {
            ((and (not code) (looking-at "[])}]"))
             (eemacs--column-of (with-syntax-table eemacs--only-brackets (let ((parse-sexp-lookup-properties nil) (parse-sexp-ignore-comments nil)) (ignore-errors (scan-lists (1+ at) -1 0))))))
            ((and (not code) (memq (eemacs--page-kind) '(close between))) (eemacs--column-of (eemacs--block-opener at)))
            ((not (eolp)) (and code 'other))
            ((progn (skip-chars-backward " \t\n") (bobp)) 0)
            ((and (not code) (save-excursion (and (search-backward "<!--" nil t) (not (search-forward "-->" at t))))) (current-indentation))
            (t (back-to-indentation)
               (setq around (eemacs--tag-around (point) code))
               (let* ((from (or around (point))) (opens (eemacs--page-opens from at code)) (base (eemacs--column-of from)))
                 (cond ((and around (eq opens 'in)) (current-indentation))   ; among the attributes still
                       ((and (not around) code (not opens)) 'other)
                       ((not opens) (if (and (not code) (save-excursion (goto-char at) (skip-chars-backward " \t\n") (memq (char-before) '(?\( ?\[ ?{)))) (+ base standard-indent) base))
                       ;; the page's largest parts are often not set in: as the next line has it
                       ((save-excursion (goto-char from) (and (looking-at-p "<\\(?:html\\|head\\|body\\)\\_>") (goto-char at) (skip-chars-forward " \t\n") (not (eobp)) (not (looking-at-p "</")) (= (current-indentation) base))) base)
                       (t (+ base standard-indent)))))))))

(defvar eemacs--page-at 1 "Where the cursor is, while its line's column is asked for.")
(defvar-local eemacs--part-of nil "The language this work buffer is set up for.")
(defun eemacs--part-column (lang)
  "The column of this line of a page's script or style sheet, in LANG."
  (let* ((bol (line-beginning-position)) (eol (line-end-position)) (event last-command-event) (level standard-indent) (tabs indent-tabs-mode) (vue (derived-mode-p 'eemacs-vue-mode))
         (from (save-excursion (if (re-search-backward "<\\(?:script\\|style\\|template\\)\\_>[^>]*>" nil t) (match-end 0) (goto-char (point-min)) (line-beginning-position 2)))) (tag (eemacs--column-of from)))
    (if (save-excursion (goto-char bol) (skip-chars-backward " \t\n") (<= (point) from))
        ;; its first line: as the line after it is, else as the other parts of the file are
        (and (save-excursion (goto-char bol) (looking-at-p "[ \t]*$"))
             (or (save-excursion (goto-char eol) (skip-chars-forward " \t\n") (and (not (eobp)) (not (looking-at-p "</")) (current-indentation)))
                 (save-excursion (goto-char (point-min))
                                 (let (found) (while (and (not found) (re-search-forward "^\\([ \t]*\\)<\\(?:script\\|style\\)\\_>[^>]*>[ \t]*\n\\([ \t]*\\)[^< \t\n]" nil t))
                                                (unless (= (match-beginning 0) (save-excursion (goto-char from) (line-beginning-position)))
                                                  (setq found (+ tag (- (string-width (match-string 2)) (string-width (match-string 1)))))))
                                      found))
                 (cond ((derived-mode-p 'eemacs-astro-mode) 0) (vue tag) (t (+ tag level)))))
      (let ((text (buffer-substring-no-properties from eol)) (back (- eol (max bol (min eol eemacs--page-at)))))
        (with-current-buffer (get-buffer-create " *eemacs part*" t)
          (unless (equal eemacs--part-of lang)
            (eemacs-code-mode)
            (pcase (or (cddr (eemacs--language-facts lang)) '("//" "/*" "*/"))
              (`(,line ,open ,close) (eemacs--code-setup line lang open close)))
            (setq eemacs--part-of lang))
          (setq buffer-undo-list t standard-indent level indent-tabs-mode tabs)
          (erase-buffer) (insert text) (goto-char (- (point-max) back))
          (let ((last-command-event event)) (eemacs--code-indentation)))))))

(defun eemacs--page-indentation ()
  "The column this line of a page belongs at; nil: it stays where it is."
  (let* ((eemacs--page-at (point))
         (part (save-excursion (back-to-indentation) (and (not (looking-at-p "</\\(?:script\\|style\\|template\\)\\_>")) (eemacs--page-language (point))))))
    (if part (eemacs--part-column part) (eemacs--tags-column nil))))
(defun eemacs--page-language (pos)
  "The language of the page's part at POS that isn't HTML, or nil."
  (or (and (derived-mode-p 'eemacs-astro-mode)
           (save-excursion (goto-char (point-min)) (and (looking-at "[ \t\n]*---[ \t]*$") (< (match-end 0) pos) (goto-char (match-end 0)) (or (not (re-search-forward "^---[ \t]*$" nil t)) (< pos (match-beginning 0))))) "typescript")
      (eemacs--page-part pos)))
(defun eemacs--page-indent-line ()
  (let ((col (eemacs--page-indentation)))
    (cond ((null col) 'noindent) ((<= (current-column) (current-indentation)) (indent-line-to col)) (t (save-excursion (indent-line-to col))))))
(defun eemacs--page-electric (char)
  "CHAR was typed: does the line close something now?"
  (save-excursion
    (let ((at (point)))
      (back-to-indentation)
      (and (< (- at (point)) 16)
           (or (and (memq char '(?\} ?\) ?\])) (= at (1+ (point)))) (and (eq char ?>) (looking-at-p "/?>") (<= at (match-end 0)))
               (and (or (<= ?a char ?z) (eq char ?/)) (looking-at "{[/:%{e]\\|</?[%?#]\\|@\\|}[ \t]*@") (memq (eemacs--page-kind) '(close between)) (<= at (match-end 0))))))))

;;; Tags that close themselves

(defun eemacs--tags-p (pos)
  "Can a tag be written at POS?  `code': it is a file of code that has them."
  (cond ((derived-mode-p 'html-mode 'mhtml-mode) (not (eemacs--page-language pos)))
        ((derived-mode-p 'nxml-mode) (not (nth 8 (save-excursion (syntax-ppss pos)))))
        ((derived-mode-p 'js-mode 'js-ts-mode 'tsx-ts-mode 'eemacs-typescriptreact-mode) (and (not (derived-mode-p 'js-json-mode)) (not (nth 8 (save-excursion (syntax-ppss pos)))) 'code))))
(defun eemacs--tag-unended-p (name start)
  "Are there more <NAME> than </NAME> around START?"
  (save-excursion
    (goto-char (max (point-min) (- start 200000)))
    (let ((n 0) (stop (min (point-max) (+ start 200000))) (re (concat "<\\(/\\)?" (regexp-quote name) "\\(?:[ \t\n/>]\\)")))
      (while (re-search-forward re stop t)
        (if (match-beginning 1) (setq n (1- n))
          (unless (cdr (save-excursion (eemacs--tag-end (match-beginning 0)))) (setq n (1+ n)))))
      (> n 0))))
(defvar-local eemacs--tag-finished nil "(POS . REST): what </ was finished with up to POS, less what has been typed of it since.")
(defun eemacs--tag-typed ()
  "After > of a tag its end is written too, after </ its name; Enter between a tag and its end opens them up."
  ;; who types the name all the same types over it
  (if (and eemacs--tag-finished (not (string-empty-p (cdr eemacs--tag-finished))) (= (1- (point)) (car eemacs--tag-finished)) (eq last-command-event (aref (cdr eemacs--tag-finished) 0)))
      (progn (delete-char -1) (setcdr eemacs--tag-finished (substring (cdr eemacs--tag-finished) 1)))
    (setq eemacs--tag-finished nil)
    (eemacs--tag-typed-1)))
(defun eemacs--tag-typed-1 ()
  (when (and (bound-and-true-p eemacs-beginner) (bound-and-true-p electric-pair-mode) (memq last-command-event '(?> ?/ ?\n)) (not buffer-read-only))
    (let ((at (point)))
      (pcase last-command-event
        (?> (when-let* (((not (memq (char-before (1- at)) '(?/ ?= ?- ?? ?%)))) (kind (eemacs--tags-p (1- at))) (start (eemacs--tag-around (1- at) (eq kind 'code))) ((eql at (car (eemacs--tag-end start)))))
              (let ((name (save-excursion (goto-char start) (eemacs--tag-at-p (eq kind 'code)) (match-string-no-properties 1))))
                (when (and (not (member (downcase name) eemacs--void-tags)) (eemacs--tag-unended-p name start))
                  (save-excursion (insert "</" name ">"))))))
        (?/ (when-let* (((eq (char-before (1- at)) ?<)) (kind (eemacs--tags-p (- at 2))) (open (eemacs--tag-opener nil (- at 2) (eq kind 'code))))
              (insert (cdr open) ">") (when (eq (char-after) ?>) (delete-char 1))
              ;; (the end that was written with the tag is the one that was typed)
              (when (and (looking-at (concat "</" (regexp-quote (cdr open)) ">")) (not (eemacs--tag-unended-p (cdr open) (car open)))) (delete-region (point) (match-end 0)))
              (setq eemacs--tag-finished (cons (point-marker) (concat (cdr open) ">")))
              (when (save-excursion (back-to-indentation) (looking-at-p "</")) (indent-according-to-mode))))
        (?\n (when (and (looking-at "[ \t]*</\\([^ \t\n>]*\\)>") (eemacs--tags-p at))
               (let ((name (match-string-no-properties 1)))
                 (when (save-excursion (skip-chars-backward " \t\n") (and (eq (char-before) ?>) (= (line-beginning-position 2) (save-excursion (goto-char at) (line-beginning-position)))
                                                                         (let ((start (eemacs--tag-around (1- (point)) nil))) (and start (progn (goto-char start) (eemacs--tag-at-p nil)) (equal name (match-string-no-properties 1))))))
                   (save-excursion (insert "\n") (indent-according-to-mode))
                   (indent-according-to-mode)))))))))
(defun eemacs--tags-on ()
  ;; (HTML's own / is no typed character, and says which tag it ends in a message)
  (when (and (derived-mode-p 'html-mode) (current-local-map))
    (let ((keys (make-sparse-keymap)))
      (set-keymap-parent keys (current-local-map))
      (define-key keys [remap sgml-slash] #'self-insert-command)
      (use-local-map keys)))
  (add-hook 'post-self-insert-hook #'eemacs--tag-typed 95 t))
(defun eemacs--page-on ()
  "Set a page up."
  (when (bound-and-true-p eemacs-beginner)
    (let ((emacs indent-line-function))
      ;; (a selection laid out anew is Emacs's work, where no formatter does it)
      (setq-local indent-region-function (lambda (beg end) (let ((indent-line-function emacs)) (indent-region-line-by-line beg end)))
                  indent-line-function #'eemacs--page-indent-line))
    (add-hook 'electric-indent-functions #'eemacs--page-electric nil t)
    (eemacs--tags-on)))
(add-hook 'html-mode-hook #'eemacs--page-on)   ; (`mhtml-mode' runs it too)
(dolist (hook '(js-mode-hook js-ts-mode-hook tsx-ts-mode-hook eemacs-typescriptreact-mode-hook eemacs-templ-mode-hook nxml-mode-hook)) (add-hook hook #'eemacs--tags-on))

(provide 'eemacs-pages)
;;; eemacs-pages.el ends here
