;;; eemacs-find-pattern.el --- what the find bar looks for  -*- lexical-binding: t -*-

;;; A pattern typed in the find bar is written the way every other editor (and
;;; Find in Project, which is ripgrep) has it: (a|b)+, \d, \bword\b, (?=x), and
;;; $1 in what replaces it.  It is read by the browser's reader of JavaScript's
;;; (web-regexp-read.el), which says it as an Emacs regexp.
;;;
;;; isearch runs the search: `isearch-regexp-function' is one of the three
;;; functions here, which make a regexp of what was typed.  Emacs Mode's own
;;; isearch, and its regexps, are as they were.

(require 'cl-lib)
(require 'subr-x)
(require 'web-regexp-read)

(defvar wjs--word) (defvar wjs--space)
(defvar isearch-regexp) (defvar isearch-regexp-function) (defvar isearch-string) (defvar isearch-case-fold-search)

(defvar eemacs--pattern-last nil "(STRING . REGEXP): the last one read; a search asks for it at each step.")
(defun eemacs-find-pattern (string &optional _lax)
  "The regular expression STRING, as other editors write them, as an Emacs regexp."
  (if (equal string (car eemacs--pattern-last)) (cdr eemacs--pattern-last)
    ;; as ripgrep does, line by line, unless the pattern names a line's end: \s+$ joins no lines
    (let* ((line (not (string-match-p "\\\\[nr]\\|\n" string)))
           (wjs--word '("[:alnum:]" ?_)) (wjs--space (if line '(?\s ?\t ?\r ?\v ?\f #xa0 #x3000 (#x2000 . #x200a)) '(?\s ?\t ?\n ?\r ?\v ?\f #xa0 #x3000 (#x2000 . #x200a))))
           (re (condition-case e (catch 'no (wrx--emacs (car (wrx--parse string "")) (if line "mel" "me")))
                 (invalid-regexp (signal (car e) (cdr e)))
                 (error (signal 'invalid-regexp (list (let ((m (format "%s" (cadr e)))) (if (string-match "/: \\(.*\\)\\'" m) (match-string 1 m) m))))))))
      (unless re (signal 'invalid-regexp (list "Not a pattern that can be searched for")))
      (setq eemacs--pattern-last (cons string re))
      re)))

(defconst eemacs--word-letter "[[:alnum:]_]")
(defun eemacs-find-word (string &optional _lax)
  "STRING itself, where it is a whole word: foo isn't in foo_bar."
  (let ((edge (lambda (c look) (if (string-match-p eemacs--word-letter (string c)) (concat look eemacs--word-letter "\\)") ""))))
    (if (string-empty-p string) ""
      (concat (funcall edge (aref string 0) "\\(?<!") (regexp-quote string) (funcall edge (aref string (1- (length string))) "\\(?!")))))
(defun eemacs-find-word-pattern (string &optional _lax)
  "What the pattern STRING finds, where it is a whole word."
  (concat "\\(?<!" eemacs--word-letter "\\)\\(?:" (eemacs-find-pattern string) "\\)\\(?!" eemacs--word-letter "\\)"))
(put 'eemacs-find-pattern 'isearch-message-prefix "pattern ")
(put 'eemacs-find-word 'isearch-message-prefix "word ")
(put 'eemacs-find-word-pattern 'isearch-message-prefix "word, pattern ")

(defun eemacs--find-pattern-p () "Is what is typed a pattern?"
  (or isearch-regexp (memq isearch-regexp-function '(eemacs-find-pattern eemacs-find-word-pattern))))
(defun eemacs--find-word-p () "Are only whole words found?"
  (and isearch-regexp-function (not (eq isearch-regexp-function 'eemacs-find-pattern))))

(defun eemacs--pattern-no-upper (f string regexp)
  "In a pattern \\S and \\D are no capitals that were typed."
  (if (memq isearch-regexp-function '(eemacs-find-pattern eemacs-find-word-pattern))
      (funcall f (replace-regexp-in-string "\\\\\\(?:[pP]{[^}]*}?\\|.\\)" "" string t t) nil)
    (funcall f string regexp)))
(advice-add 'isearch-no-upper-case-p :around #'eemacs--pattern-no-upper)

(defun eemacs-pattern-quote (string)
  "A pattern that finds STRING itself."
  (string-replace "\n" "\\n" (replace-regexp-in-string "[][\\.*+?^$(){}|]" "\\\\\\&" string t)))

(defun eemacs-pattern-replacement (to)
  "TO, what replaces a pattern's match, as `replace-match' has it: $1 (or \\1) is
the first group, $0 and $& all of the match, \\n a new line, \\t a tab."
  (let ((out nil) (i 0) (n (length to)))
    (while (< i n)
      (let* ((c (aref to i)) (next (and (< (1+ i) n) (aref to (1+ i)))) (two (+ i 2)))
        (pcase (and next c)
          ((and ?$ (guard (eq (string-match "${\\([0-9]\\)}" to i) i))) (push (if (equal (match-string 1 to) "0") "\\&" (concat "\\" (match-string 1 to))) out) (setq i (+ i 4)))
          ((and (or ?$ ?\\) (guard (<= ?1 next ?9))) (push (string ?\\ next) out) (setq i two))
          ((and (or ?$ ?\\) (guard (memq next '(?0 ?&)))) (push "\\&" out) (setq i two))
          ((and ?$ (guard (eq next ?$))) (push "$" out) (setq i two))
          ((and ?\\ (guard (eq next ?n))) (push "\n" out) (setq i two))
          ((and ?\\ (guard (eq next ?t))) (push "\t" out) (setq i two))
          ((and ?\\ (guard (eq next ?\\))) (push "\\\\" out) (setq i two))
          (_ (push (if (eq c ?\\) "\\\\" (string c)) out) (setq i (1+ i))))))
    (apply #'concat (nreverse out))))

;; the bar's buttons stay as they were left, from one search to the next
(defvar eemacs--find-kept nil "(CASE WORD PATTERN): the find bar's buttons, as last left.")
(defun eemacs--find-set-how (word pattern)
  (setq isearch-regexp nil
        isearch-regexp-function (cond ((and word pattern) 'eemacs-find-word-pattern) (word 'eemacs-find-word) (pattern 'eemacs-find-pattern))))
(defun eemacs--find-restore ()
  "A search began: how it looks for things, as the last one did."
  (pcase eemacs--find-kept
    (`(,case ,word ,pattern) (eemacs--find-set-how word pattern) (when case (setq isearch-case-fold-search nil)))))

(provide 'eemacs-find-pattern)
;;; eemacs-find-pattern.el ends here
