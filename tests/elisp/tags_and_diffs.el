;;; tags_and_diffs.el --- a tag's names change together; a diff's code has its colours  -*- lexical-binding: t -*-
;; engine_tests.inc loads this with `rig-root' (an empty folder) set.  Its value: what went wrong.
(require 'cl-lib)
(defvar rig-root) (defvar td-bad nil) (defvar eemacs-beginner)
(defun td-is (name what want) (unless (equal what want) (push (format "%s: %S\n not %S\n" name what want) td-bad)))
(defun td-type (command &rest args) (let ((this-command command) (last-command-event (or (car args) ?x))) (if args (self-insert-command 1 (car args)) (funcall command 1)) (run-hooks 'post-command-hook)))
(defun td-edit (file text &rest keys)
  "TEXT, with | where the cursor is, in FILE after KEYS: characters, or commands."
  (let* ((eemacs-beginner t) (f (expand-file-name file rig-root)) (b (progn (write-region (string-replace "|" "" text) nil f nil 'quiet) (find-file-noselect f))))
    (unwind-protect
        (save-window-excursion
          (switch-to-buffer b)
          (electric-pair-local-mode 1)
          (goto-char (1+ (string-search "|" text)))
          (dolist (k keys) (if (characterp k) (td-type 'self-insert-command k) (td-type k)))
          (buffer-substring-no-properties (point-min) (point-max)))
      (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b))))

(dolist (file '("a.html" "a.xml" "a.jsx"))
  (cl-flet ((is (name text keys want) (td-is (concat name ", " file) (apply #'td-edit file text keys) want)))
    (is "the end follows" "<div|><p>x</p></div>\n" '(?s) "<divs><p>x</p></divs>\n")
    (is "the start follows" "<div><p>x</p></div|>\n" '(delete-backward-char delete-backward-char ?l) "<dl><p>x</p></dl>\n")
    (is "all of it" "<b|>x</b>\n" '(delete-backward-char ?e ?m) "<em>x</em>\n")
    (is "its own, not the one inside" "<div|><div>x</div><div /></div>\n" '(?2) "<div2><div>x</div><div /></div2>\n")
    (is "the one inside" "<div><div|>x</div></div>\n" '(?2) "<div><div2>x</div2></div>\n")
    (is "an attribute is only its own" "<div|>x</div>\n" '(?\s ?a) "<div a>x</div>\n")
    (is "nor what is in one" "<div id=\"d|\">x</div>\n" '(?x) "<div id=\"dx\">x</div>\n")
    (is "text is text" "<div>div|</div>\n" '(?x) "<div>divx</div>\n")
    (is "one that has no end" "<div|>\n<p>x</p>\n" '(?x) "<divx>\n<p>x</p>\n")))
(td-is "one with no end to it" (td-edit "a.html" "<br|>x</br>\n" ?x) "<brx>x</br>\n")
(td-is "a type isn't a tag" (td-edit "a.tsx" "const a = useState<str|>('</str>');\n" ?x) "const a = useState<strx>('</str>');\n")
(td-is "a component" (td-edit "a.jsx" "const a = <Foo.Ba| on={() => { return 1 > 0 }}>x</Foo.Ba>;\n" ?r) "const a = <Foo.Bar on={() => { return 1 > 0 }}>x</Foo.Bar>;\n")
(let ((eemacs-rename-tags nil)) (td-is "off" (td-edit "a.html" "<div|>x</div>\n" ?s) "<divs>x</div>\n"))
;; one undo, both back; what a formatter does is left alone
(let* ((eemacs-beginner t) (f (expand-file-name "u.html" rig-root)) (b (progn (write-region "<div>x</div>\n" nil f nil 'quiet) (find-file-noselect f))))
  (with-current-buffer b
    (buffer-enable-undo) (goto-char 5) (undo-boundary) (td-type 'self-insert-command ?s) (undo-boundary)
    (td-is "both" (buffer-string) "<divs>x</divs>\n")
    (primitive-undo 1 (progn (while (null (car buffer-undo-list)) (pop buffer-undo-list)) buffer-undo-list))
    (td-is "undone" (buffer-string) "<div>x</div>\n")
    (goto-char 5) (let ((this-command 'eemacs-save)) (insert "z")) (td-is "not a person's" (buffer-string) "<divz>x</div>\n")
    (set-buffer-modified-p nil))
  (kill-buffer b))

;; what is typed whole, and nothing else begins so: no list of one that says the same
(with-temp-buffer
  (switch-to-buffer (current-buffer))
  (let ((eemacs-popup--auto t))
    (cl-flet ((shown (typed words) (erase-buffer) (insert typed) (eemacs-popup--hide) (eemacs-popup--completion-in-region (point-min) (point-max) words) (length eemacs-popup--items)))
      (td-is "only itself" (shown "article" '("article" "aside")) 0)
      (td-is "itself and more" (shown "article" '("article" "articles")) 2)
      (td-is "another" (shown "artic" '("article")) 1))
    (erase-buffer) (insert "artic") (eemacs-popup--completion-in-region (point-min) (point-max) '("article")) (insert "le")
    (let ((this-command 'self-insert-command)) (eemacs-popup--refresh 'typed)) (td-is "typed to its end" (eemacs-popup--open-p) nil))
  (eemacs-popup--hide))

;;; ── diffs ───────────────────────────────────────────────────────────────
(require 'diff-mode)
(defun td-faces (diff)
  "What of DIFF is coloured as code: (TEXT . FACE)..."
  (with-temp-buffer
    (insert diff) (let ((eemacs-beginner t)) (diff-mode) (font-lock-ensure))
    (let ((p (point-min)) out)
      (while (< p (point-max))
        (let* ((e (next-single-property-change p 'face nil (point-max))) (f (get-text-property p 'face)) (f (seq-find (lambda (x) (and (symbolp x) (seq-contains-p eemacs--lex-faces x))) (if (listp f) f (list f)))))
          (when (and f (save-excursion (goto-char p) (beginning-of-line) (looking-at-p "[-+ ]\\(?:[^-+]\\|$\\)"))) (if (and out (eq (cddar out) p) (eq (cadar out) f)) (setcar out (cons (concat (caar out) (buffer-substring-no-properties p e)) (cons f e)))
                      (push (cons (buffer-substring-no-properties p e) (cons f e)) out)))   ; (a marked word may part a run)
          (setq p e)))
      (mapcar (lambda (o) (cons (car o) (cadr o))) (nreverse out)))))
(let ((all (td-faces "--- a/x.py\n+++ b/x.py\n@@ -1,3 +1,3 @@ def g():\n def f():\n-    return \"a\"\n+    return 12  # n\n")))
  (td-is "context" (cdr (assoc "def" all)) 'font-lock-keyword-face)
  (td-is "what went" (cdr (assoc "\"a\"" all)) 'font-lock-string-face)
  (td-is "what came" (list (cdr (assoc "12" all)) (cdr (assoc "# n" all))) '(font-lock-number-face font-lock-comment-face))
  (td-is "each side's" (seq-count (lambda (x) (equal (car x) "return")) all) 2))
(td-is "what is open goes on, on its own side" (mapcar #'cdr (td-faces "--- a/x.c\n+++ b/x.c\n@@ -1,4 +1,4 @@\n-/* one\n+int one;\n-   two */\n+int two;\n"))
       '(font-lock-comment-face font-lock-type-face font-lock-punctuation-face font-lock-comment-face font-lock-type-face font-lock-punctuation-face))
(td-is "one that is gone" (and (assoc "return" (td-faces "--- a/x.py\n+++ /dev/null\n@@ -1,1 +0,0 @@\n-return 1\n")) t) t)
(defun td-marked (diff)
  "The words DIFF marks as other."
  (with-temp-buffer
    (insert diff) (let ((eemacs-beginner t)) (diff-mode) (font-lock-ensure))
    (let ((p (point-min)) out)
      (while (< p (point-max))
        (let* ((e (next-single-property-change p 'face nil (point-max))) (f (ensure-list (get-text-property p 'face))) (k (seq-find (lambda (x) (memq x '(diff-refine-removed diff-refine-added))) f)))
          (when k (if (and out (eq (nth 2 (car out)) p) (eq (cadar out) k)) (setcar out (list (concat (caar out) (buffer-substring-no-properties p e)) k e)) (push (list (buffer-substring-no-properties p e) k e) out)))
          (setq p e)))
      (mapcar (lambda (o) (cons (if (eq (cadr o) 'diff-refine-added) '+ '-) (car o))) (nreverse out)))))
(td-is "the words that differ" (td-marked "--- a/x.py\n+++ b/x.py\n@@ -1,2 +1,2 @@\n-a = é + foo(1)\n-b = 2\n+a = é + bar(1)\n+b = 3\n") '((- . "foo") (- . "2") (+ . "bar") (+ . "3")))
(td-is "over other lines" (td-marked "--- a/x.py\n+++ b/x.py\n@@ -1,1 +1,2 @@\n-call(one, two, three)\n+call(one, two,\n+     three, four)\n") '((+ . ", four")))
(td-is "nothing alike" (td-marked "--- a/x.py\n+++ b/x.py\n@@ -1,1 +1,1 @@\n-import os\n+def f(x): return x\n") nil)
(td-is "no language" (td-faces "--- a/x\n+++ b/x\n@@ -1,1 +1,1 @@\n-if a\n+if b\n") nil)
(let ((eemacs-beginner nil)) (with-temp-buffer (diff-mode) (td-is "Emacs users have Emacs's" diff-font-lock-syntax t)))

(apply #'concat (nreverse td-bad))
