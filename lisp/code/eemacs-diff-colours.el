;;; eemacs-diff-colours.el --- the code in a diff, coloured as code  -*- lexical-binding: t -*-

;;; Every diff a reader opens (All Changes, File History, Show Changes, a .patch)
;;; has its lines in the colours of the file they are of, over the red and the
;;; green.  diff-mode can do that by visiting each file in its own mode, which
;;; takes a third of a second for a screen of large hunks; the lexer that colours
;;; code in Markdown reads both sides of a hunk in well under a millisecond.  The
;;; words that differ between a line and what took its place are marked too, by
;;; core::word_diff: diff-mode starts a `diff' for every such place.

(require 'cl-lib)
(defvar eemacs-beginner) (defvar eemacs--lex-faces) (defvar diff-font-lock-syntax)
(declare-function eemacs--lex "engine.cpp") (declare-function eemacs--word-diff "engine.cpp") (declare-function eemacs--blend "eemacs-apps")
(defvar diff-refine)

(defconst eemacs--diff-above 300 "How many of a hunk's lines above what is coloured are read, for what they leave open (a comment).")

(defun eemacs--diff-file ()
  "The file the hunk at point is of, as its diff names it."
  (save-excursion
    (when (re-search-backward "^\\(?:\\+\\+\\+\\|\\*\\*\\*\\) \\([^\t\n]+\\)" nil t)
      (let ((new (match-string-no-properties 1)))
        (if (not (equal new "/dev/null")) new
          (and (re-search-backward "^--- \\([^\t\n]+\\)" (line-beginning-position -2) t) (match-string-no-properties 1)))))))

(defun eemacs--diff-side (sign lines file lo)
  "Colour LINES, (START END . SIGN) of a hunk of FILE from the top, as the side that has SIGN (?+ or ?-).
Lines before LO are only read.  What both sides have is coloured as the new one."
  (when (or (eq sign ?+) (seq-some (lambda (l) (eq (cddr l) sign)) lines))
    (let* ((rest (seq-filter (lambda (l) (memq (cddr l) (list ?\s sign))) lines))
           (runs (eemacs--lex (concat "/" file) (mapconcat (lambda (l) (buffer-substring-no-properties (min (1+ (car l)) (cadr l)) (cadr l))) rest "\n")))
           (at 0))
      ;; (runs come in order, none longer than its line)
      (pcase-dolist (`(,b ,e . ,k) runs)
        (let (n)
          (while (and rest (> b (+ at (setq n (max 0 (- (cadar rest) (caar rest) 1)))))) (setq at (+ at n 1) rest (cdr rest))))
        (let ((l (car rest)) (face (aref eemacs--lex-faces k)))
          (when (and face l (>= (car l) lo) (or (eq (cddr l) sign) (eq sign ?+)))
            (add-face-text-property (+ (car l) 1 (- b at)) (+ (car l) 1 (- e at)) face)))))))

(defun eemacs--diff-words (lines lo)
  "Mark in LINES the words that differ where some took others' place; what is before LO is left."
  (let ((rest lines) (text (lambda (ls) (mapconcat (lambda (l) (buffer-substring-no-properties (min (1+ (car l)) (cadr l)) (cadr l))) ls "\n")))
        (mark (lambda (ls spans face)
                (let ((at 0))
                  (dolist (s spans)
                    ;; (one that goes on over a line's end is marked on each)
                    (let ((b (car s)))
                      (while (< b (cdr s))
                        (let (n) (while (and ls (> b (+ at (setq n (max 0 (- (cadar ls) (caar ls) 1)))))) (setq at (+ at n 1) ls (cdr ls)))
                             (if (null ls) (setq b (cdr s))
                               (let ((e (min (cdr s) (+ at n))) (l (car ls)))
                                 (when (and (< b e) (>= (car l) lo)) (add-face-text-property (+ (car l) 1 (- b at)) (+ (car l) 1 (- e at)) face))
                                 (setq b (max (1+ b) (1+ e)))))))))))))
    (while rest
      (let (gone come)
        (while (and rest (not (eq (cddar rest) ?-))) (pop rest))
        (while (and rest (memq (cddar rest) '(?- ?\\))) (let ((l (pop rest))) (when (eq (cddr l) ?-) (push l gone))))
        (while (and rest (memq (cddar rest) '(?+ ?\\))) (let ((l (pop rest))) (when (eq (cddr l) ?+) (push l come))))
        (setq gone (nreverse gone) come (nreverse come))
        (when (and gone come)
          ;; as many lines as there were: each against its own
          (let ((pairs (if (= (length gone) (length come)) (cl-mapcar (lambda (a b) (cons (list a) (list b))) gone come) (list (cons gone come)))))
            (pcase-dolist (`(,a . ,b) pairs)
              (let ((d (eemacs--word-diff (funcall text a) (funcall text b))))
                (funcall mark a (car d) 'diff-refine-removed) (funcall mark b (cdr d) 'diff-refine-added)))))))))

(defun eemacs--diff-colour (limit)
  "A font-lock matcher that finds nothing, and colours the code of a diff between point and LIMIT."
  (when (and (bound-and-true-p eemacs-beginner) (fboundp 'eemacs--lex))
    (save-excursion
      (save-match-data
        (beginning-of-line)
        (let ((lo (point)) (more t))
          (unless (looking-at "@@") (unless (re-search-backward "^@@ " nil t) (goto-char lo)))
          (while more
            (if (not (or (looking-at "@@ ") (re-search-forward "^@@ " limit t))) (setq more nil)
              (beginning-of-line)
              (let ((file (eemacs--diff-file)) (lines nil) (n (count-lines (point) (max (point) lo))))
                (forward-line (max 1 (- n eemacs--diff-above)))
                (while (and (< (point) limit) (memq (char-after) '(?\s ?+ ?- ?\\ ?\n)) (not (looking-at "--- .*\n\\+\\+\\+ ")))
                  (push (cons (point) (cons (line-end-position) (if (eq (char-after) ?\n) ?\s (char-after)))) lines) (forward-line 1))
                (setq lines (nreverse lines) more (< (point) limit))
                (eemacs--diff-words lines lo)
                (when (and file lines)
                  (eemacs--diff-side ?+ lines file lo)
                  (eemacs--diff-side ?- lines file lo)))))))))
  nil)

(defun eemacs--diff-set-up ()
  (when (bound-and-true-p eemacs-beginner)
    (setq-local diff-font-lock-syntax nil diff-refine nil)
    (font-lock-add-keywords nil '((eemacs--diff-colour)) 'append)))
(add-hook 'diff-mode-hook #'eemacs--diff-set-up)
;; a line's red or green goes to the window's edge, and the words that differ have more of it
(defun eemacs--diff-washes (&rest _)
  (when (and (bound-and-true-p eemacs-beginner) (facep 'diff-refine-added))
    (let ((bg (face-attribute 'default :background nil t)))
      (pcase-dolist (`(,face ,over ,part) '((diff-added success 0.16) (diff-removed error 0.16) (diff-refine-added success 0.30) (diff-refine-removed error 0.34)))
        (when-let* ((c (eemacs--blend (face-attribute over :foreground nil t) bg part)))
          (set-face-attribute face nil :background c :foreground 'unspecified :inherit 'unspecified :extend (and (memq face '(diff-added diff-removed)) t)))))))
(with-eval-after-load 'diff-mode (eemacs--diff-washes) (add-hook 'enable-theme-functions #'eemacs--diff-washes))

(provide 'eemacs-diff-colours)
;;; eemacs-diff-colours.el ends here
