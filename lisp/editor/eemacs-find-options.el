;;; eemacs-find-options.el --- Find: case, words, patterns, all at once  -*- lexical-binding: t -*-

;;; ── Find: case, words, patterns, all at once ────────────────────────────

(require 'cl-lib)
(require 'seq)
(defvar isearch-regexp) (defvar isearch-regexp-function) (defvar isearch-opoint) (defvar isearch-success)
(defvar isearch-forward) (defvar isearch-error) (defvar isearch-other-end) (defvar isearch-case-fold-search) (defvar isearch-string)

(defun eemacs-find-option (what)
  "The find bar's Aa / word / .* buttons."
  (when (and (bound-and-true-p eemacs--web-find) (eq what 'case)) (eemacs-web-find-case))
  (when isearch-mode
    (pcase what
      ;; (isearch's own toggle stops for a second to say what it did: the bar shows it)
      ('case (cl-letf (((symbol-function 'sit-for) #'ignore) (inhibit-message t)) (isearch-toggle-case-fold)))
      ('word (eemacs--find-set-how (not (eemacs--find-word-p)) (eemacs--find-pattern-p)))
      ('regexp (eemacs--find-set-how (eemacs--find-word-p) (not (eemacs--find-pattern-p)))))
    (unless (eq what 'all) (setq eemacs--find-kept (let ((o (eemacs--find-options))) (if (eq what 'case) o (cons (car eemacs--find-kept) (cdr o))))))
    (when (eq what 'all) (eemacs-find-all))
    ;; what it stood on may not match any more: from where the search began
    (when (and isearch-mode (not (eq what 'all)) (not (string-empty-p isearch-string)))
      (goto-char isearch-opoint)
      (setq isearch-success t isearch-error nil isearch-other-end nil)
      (isearch-search)
      (isearch-push-state)
      (isearch-update))))
(defun eemacs--find-options ()
  "(MATCH-CASE WHOLE-WORD REGEXP) for the find bar."
  (if (bound-and-true-p eemacs--web-find) (list (and (nth 3 eemacs--web-find) t) nil nil)
    (list (null isearch-case-fold-search) (and (eemacs--find-word-p) t) (and (eemacs--find-pattern-p) t))))

(defun eemacs-find-all ()
  "Select every match, with a cursor at each."
  (interactive)
  (let* ((re (eemacs--find-regexp))
         (case-fold-search (eemacs--find-fold))
         (lo (if eemacs--find-in (marker-position (nth 0 eemacs--find-in)) (point-min)))
         (hi (if eemacs--find-in (marker-position (nth 1 eemacs--find-in)) (point-max)))
         (n 0) spans)
    (unless (string-empty-p isearch-string)
      (save-excursion
        (goto-char lo)
        (while (and (< (point) hi) (< n 10000) (re-search-forward re hi t))
          (if (= (match-beginning 0) (match-end 0)) (unless (eobp) (forward-char 1))
            (setq n (1+ n)) (push (cons (match-beginning 0) (match-end 0)) spans)))))
    (isearch-exit)
    (if (not spans) (message "No matches")
      (let ((here (or (seq-find (lambda (s) (<= (car s) (point) (cdr s))) spans) (car spans))))
        (eemacs-mc-clear)
        (eemacs-mc--add-all (mapcar (lambda (s) (cons (cdr s) (car s))) (delq here spans)))
        (goto-char (cdr here))
        (push-mark (car here) t t)
        (message "%d selected" n)))))

(defun eemacs--find-again (back)
  (cond ((bound-and-true-p eemacs--web-find) (if back (eemacs-web-find-previous) (eemacs-web-find-next)))
        ;; (a find bar's Previous after a Next goes to the match before, not to the other end of this one)
        (isearch-mode
         (unless (string-empty-p isearch-string)   ; (nothing typed yet: nothing to go to, and no word about "previous search strings")
         ;; turning round, from the far end of the match it is at: or the first step would find that match again
         (when (and isearch-success isearch-other-end (not (eq isearch-forward (not back)))) (goto-char isearch-other-end))
         (if back (isearch-repeat-backward) (isearch-repeat-forward))))
        ((string-empty-p (or isearch-string "")) (eemacs-find))
        (t (let ((case-fold-search (eemacs--find-fold)) (from (point)))
             (when back (goto-char (min from (or (match-beginning-of-last) from))))
             (let ((re (eemacs--find-regexp)))
               (if (or (if back (re-search-backward re nil t) (re-search-forward re nil t))
                       (progn (goto-char (if back (point-max) (point-min)))
                              (if back (re-search-backward re nil t) (re-search-forward re nil t))))
                   (progn (goto-char (match-end 0)) (push-mark (match-beginning 0) t t))
                 (goto-char from)
                 (message "%s isn't in this file" isearch-string)))))))
(defun match-beginning-of-last () (and (region-active-p) (region-beginning)))
(defun eemacs-find-next () "The next match of what was searched for last." (interactive) (eemacs--find-again nil))
(defun eemacs-find-previous () "The match before." (interactive) (eemacs--find-again t))

(provide 'eemacs-find-options)
;;; eemacs-find-options.el ends here
