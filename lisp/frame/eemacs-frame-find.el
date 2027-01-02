;;; eemacs-frame-find.el --- the find bar's state  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--find-replace nil
  "What replaces a match while the find bar replaces too; nil: it only finds.")
(defvar eemacs--find-replace-focus nil
  "Typing goes to the replacement, not to what is searched for.")
(defvar eemacs--find-in nil
  "(BEG END OVERLAY): the selected lines the search is kept to.")
(defvar eemacs--find-caret nil
  "Where typing lands in the find bar's field that has the keys: a column, or nil for its end.")
(defvar eemacs--find-mark nil
  "The other end of what is selected in that field, or nil.")
(defvar eemacs--find-note nil
  "(QUERY . TEXT): what Replace All did, for the bar to say while QUERY is still what is searched for.")

(defun eemacs--find-state (w)
  "For a find bar: nil, or (QUERY CURRENT TOTAL FAILING REPLACE ACTIVE ASKING IN-SELECTION NOTE CARET MARK).
CARET and MARK: where typing lands in the field that has the keys and the
other end of what is selected there (nil: its end, nothing).
While isearch runs in W's buffer: REPLACE is what replaces a match (nil:
finding only), ACTIVE whether typing goes to it.  ASKING: query-replace is
asking at each match instead (`eemacs--replacing'), REPLACE is its
replacement.  IN-SELECTION: the search is kept to the lines selected.
NOTE: said in place of \"No results\" (\"12 replaced\", or what is wrong with
a pattern)."
  (with-current-buffer (window-buffer w)
    (cond
     ;; a web page's tab does the finding (eemacs-web.el): (QUERY K N CASE)
     ((bound-and-true-p eemacs--web-find)
      (let ((f eemacs--web-find))
        (list (car f) (nth 1 f) (nth 2 f) (and (not (string-empty-p (car f))) (eql (nth 2 f) 0)) nil nil nil nil nil
              (and (nth 4 f) (length (car f))) (and (nth 4 f) 0) t)))
     ((bound-and-true-p isearch-mode)
      (list isearch-string
            ;; (searching backwards isearch counts from the end: isearch-lazy-count-format)
            (let ((n (or isearch-lazy-count-current 0)) (all (or isearch-lazy-count-total 0)))
              (if (or (bound-and-true-p isearch-lazy-highlight-forward) (= n 0)) n (- all n -1)))
            (or isearch-lazy-count-total 0)
            (and (or (not isearch-success) isearch-error) t) eemacs--find-replace
            (and eemacs--find-replace eemacs--find-replace-focus t) nil (and eemacs--find-in t)
            (if isearch-error (if (equal isearch-error "incomplete input") "Unfinished pattern" isearch-error)
             (and (not isearch-success) (equal (car eemacs--find-note) isearch-string) (cdr eemacs--find-note)))
            eemacs--find-caret eemacs--find-mark))
     (eemacs--replacing
      (list (car eemacs--replacing) 0 (or (bound-and-true-p eemacs--replace-total) 0) nil (cdr eemacs--replacing)
            nil t nil)))))
(defvar eemacs--replace-total nil "How many matches a replace that asks at each found.")

(defvar eemacs--replacing nil "(FROM . TO) while query-replace asks at each match.")
(defun eemacs--note-replace (orig from to &rest args)
  (let ((eemacs--replacing (cons from to)))
    (apply orig from to args)))
(advice-add 'perform-replace :around #'eemacs--note-replace)

(provide 'eemacs-frame-find)
;;; eemacs-frame-find.el ends here
