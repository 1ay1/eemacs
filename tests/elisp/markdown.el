;;; markdown.el --- writing Markdown: what the keys and the commands do to the text  -*- lexical-binding: t -*-
;; engine_tests.inc loads this with `rig-root' (an empty folder) set.  Its value: what went wrong.
(require 'cl-lib)
(defvar rig-root) (defvar md-bad nil)
(defun md--marked (s f)
  "What F makes of the text S: | is the cursor, and { the selection's other end."
  (with-temp-buffer
    (insert s)
    (eemacs-markdown-mode)
    (goto-char (point-min))
    (let ((sel (and (search-forward "{" nil t) (progn (delete-char -1) (copy-marker (point))))) (transient-mark-mode t) (eemacs-beginner t) (inhibit-message t))
      (goto-char (point-min)) (search-forward "|~") (delete-char -2)
      (when sel (push-mark sel t t))
      (funcall f)
      (insert "|~")
      (buffer-substring-no-properties (point-min) (point-max)))))
(defun md (s f want)
  (let ((got (condition-case e (md--marked s f) (error (format "%S" e)))))
    (unless (equal got want) (push (format "%S by %S\n -> %S\n not %S\n" s f got want) md-bad))))
(defun md-is (what want) (unless (equal what want) (push (format "%S\n not %S\n" what want) md-bad)))

;; Enter goes on with a list, a task, a quote; an empty item ends it; the numbers under it count on
(md "- one|~" #'eemacs-markdown-enter "- one\n- |~")
(md "- [x] done|~" #'eemacs-markdown-enter "- [x] done\n- [ ] |~")
(md "1. a|~\n2. b\n" #'eemacs-markdown-enter "1. a\n2. |~\n3. b\n")
(md "- one\n- |~" #'eemacs-markdown-enter "- one\n|~")
(md "> said|~" #'eemacs-markdown-enter "> said\n> |~")
(md "```\n- a|~\n```\n" #'eemacs-markdown-enter "```\n- a\n|~\n```\n")   ; code is code
;; Tab puts an item under the one above, Shift+Tab takes it out
(md "1. a\n2. b|~\n3. c\n" #'eemacs-markdown-tab "1. a\n   1. b|~\n2. c\n")
(md "- a\n  - b|~\n" #'eemacs-markdown-backtab "- a\n- b|~\n")
;; tables: the next cell, a new row after the last, rows and columns put in and taken out
(md "|a|b|\n|-|:-:|\n|x|~|yy|\n" #'eemacs-markdown-tab "| a   |  b  |\n| --- | :-: |\n| x   | |~yy  |\n")
(let ((tb "| a   | b   |\n| --- | --- |\n| x   | y|~   |\n"))
  (md tb #'eemacs-markdown-tab "| a   | b   |\n| --- | --- |\n| x   | y   |\n| |~    |     |\n")
  (md tb #'eemacs-markdown-table-add-column "| a   | b   |     |\n| --- | --- | --- |\n| x   | y   | |~    |\n")
  (md tb #'eemacs-markdown-table-delete-column "| a   |\n| --- |\n| |~x   |\n")
  (md tb #'eemacs-markdown-table-delete-row "| a   | |~b   |\n| --- | --- |\n"))
;; marks: around the word or the selection, and off again; headings; tasks
(md "a wo|~rd b" #'eemacs-markdown-bold "a **wo|~rd** b")
(md "a **wo|~rd** b" #'eemacs-markdown-bold "a wo|~rd b")
(md "a **{word|~** b" #'eemacs-markdown-italic "a ***word|~*** b")
(md "Title|~" #'eemacs-markdown-heading-deeper "# Title|~")
(md "# Title|~" #'eemacs-markdown-heading-higher "Title|~")
(md "- [ ] a|~" #'eemacs-markdown-toggle-task "- [x] a|~")
(md "see {this|~ now" (lambda () (kill-new "https://x.org/a") (eemacs-paste)) "see [this](https://x.org/a)|~ now")
;; lines pasted into a terminal go in as they are
(md "- a|~" (lambda () (eemacs--pasted "\r\n- b\r\n  - c")) "- a\n- b\n  - c|~")

;; a heading renamed: the links to it follow, however they are written and wherever they are
(let* ((dir rig-root) (a (concat dir "a b.md")) (b (concat dir "b.md")) (default-directory dir) (inhibit-message t) (enable-local-variables nil)
       (other "See [x](a%20b.md#set-up), [y](a%20b.md#set-up-1) and [z](#set-up).\r\n\n[d]: a%20b.md#set-up\n"))
  (make-directory (concat dir ".git") t)
  (write-region (concat "# Top\n\n[s](#set-up \"t\") [r][q] <a href=\"#set-up\">h</a> `[c](#set-up)` [two](#set-up-1)\n\n[q]: #set-up\n\n"
                        "## Set up\n\n```\n[c](#set-up)\n```\n\n## Set up\n") nil a nil 'silent)
  (let ((coding-system-for-write 'utf-8-unix)) (write-region other nil b nil 'silent))
  (with-current-buffer (find-file-noselect a)
    (eemacs--md-setup)
    (goto-char (point-min)) (search-forward "## Set")
    ;; where it is linked from, a line once, the file's own first
    (let (seen)
      (let ((xref-show-xrefs-function
             (lambda (f _) (setq seen (mapcar (lambda (x) (cons (file-name-nondirectory (xref-location-group (xref-item-location x))) (xref-location-line (xref-item-location x)))) (funcall f))))))
        (eemacs-find-references))
      (md-is (delete-dups seen) (if (executable-find "rg") '(("a b.md" . 3) ("a b.md" . 5) ("b.md" . 1) ("b.md" . 3)) '(("a b.md" . 3) ("a b.md" . 5)))))
    (cl-letf (((symbol-function 'read-string) (lambda (&rest _) "Install it"))) (eemacs-rename))
    (md-is (buffer-substring-no-properties (point-min) (point-max))
           (concat "# Top\n\n[s](#install-it \"t\") [r][q] <a href=\"#install-it\">h</a> `[c](#set-up)` [two](#set-up)\n\n[q]: #install-it\n\n"
                   "## Install it\n\n```\n[c](#set-up)\n```\n\n## Set up\n"))
    (set-buffer-modified-p nil) (kill-buffer))
  (when (executable-find "rg")
    (let ((read (lambda () (with-temp-buffer (let ((coding-system-for-read 'utf-8-unix)) (insert-file-contents b)) (buffer-string)))))
      (md-is (funcall read) "See [x](a%20b.md#install-it), [y](a%20b.md#set-up) and [z](#set-up).\r\n\n[d]: a%20b.md#install-it\n")
      (eemacs-undo-project-replace)
      (md-is (funcall read) other)))
  (delete-directory dir t))
(mapconcat #'identity (nreverse md-bad) "")
