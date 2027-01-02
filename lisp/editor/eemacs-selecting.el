;;; eemacs-selecting.el --- selecting and editing  -*- lexical-binding: t -*-

;;; ── Selecting and editing ───────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)
(defvar eemacs--parses) (defvar treesit-primary-parser)

(defvar-local eemacs--grown nil "The selections `eemacs-expand-selection' grew from: (BEG . END), newest first.")
(defun eemacs--enclosing (beg end)
  "The smallest thing larger than BEG..END: a syntax node, a word, a line."
  (or (and (bound-and-true-p treesit-primary-parser) (not (assq (current-buffer) eemacs--parses))
           (let ((n (treesit-node-on beg end)))
             (while (and n (<= (- (treesit-node-end n) (treesit-node-start n)) (- end beg))) (setq n (treesit-node-parent n)))
             (and n (cons (treesit-node-start n) (treesit-node-end n)))))
      (seq-find (lambda (b) (and b (<= (car b) beg) (>= (cdr b) end) (> (- (cdr b) (car b)) (- end beg))))
                (save-excursion
                  (goto-char beg)
                  (list (bounds-of-thing-at-point 'symbol) (ignore-errors (bounds-of-thing-at-point 'list))
                        (cons (line-beginning-position) (line-end-position))
                        (bounds-of-thing-at-point 'paragraph) (cons (point-min) (point-max)))))))
(defun eemacs-expand-selection ()
  "Select the thing around the selection: a word, an argument, a statement, a block."
  (interactive)
  (let* ((beg (if (use-region-p) (region-beginning) (point))) (end (if (use-region-p) (region-end) (point)))
         (more (eemacs--enclosing beg end)))
    (unless (and (use-region-p) (equal (cons beg end) (cdr-safe (car eemacs--grown)))) (setq eemacs--grown nil))
    (when more
      (push (cons (cons beg end) more) eemacs--grown)
      (goto-char (cdr more))
      (push-mark (car more) t t))))
(defun eemacs-shrink-selection ()
  "Undo Expand Selection, a step at a time."
  (interactive)
  (let ((was (car (pop eemacs--grown))))
    (when was
      (goto-char (cdr was))
      (if (= (car was) (cdr was)) (deactivate-mark) (push-mark (car was) t t)))))

(defun eemacs-undo-selection ()
  "Take back the last change to what is selected: the cursor added last, the
last Expand Selection, or the selection itself."
  (interactive)
  (cond ((and (boundp 'eemacs-mc--cursors) eemacs-mc--cursors)
         ;; point is the one added last: back to the one before it
         (pcase-let ((`(,pt ,mk) (pop eemacs-mc--cursors)))
           (goto-char pt)
           (if mk (push-mark (marker-position mk) t t) (deactivate-mark))
           (set-marker pt nil) (when mk (set-marker mk nil))))
        (eemacs--grown (eemacs-shrink-selection))
        ((use-region-p) (deactivate-mark))
        (t (eemacs-go-back))))
(defun eemacs--focus-pane (n)
  (lambda () (interactive)
    (let ((w (nth n (eemacs--panes)))) (if w (select-window w) (message "There is no pane %d" (1+ n))))))

(defun eemacs-join-lines ()
  "Join the next line to this one (or the selected lines into one)."
  (interactive)
  (let* ((beg (and (use-region-p) (region-beginning)))
         (end (and beg (save-excursion (goto-char (region-end)) (if (and (bolp) (< beg (point))) (1- (point)) (point))))))
    (when beg (goto-char beg) (deactivate-mark))
    (if (not (and beg (< (pos-eol) end))) (delete-indentation t)
      ;; (the last to the one above it, and up: down from the first, each is at the
      ;; end of a longer line, and ten thousand took a quarter of a minute)
      (let ((last (copy-marker (save-excursion (goto-char end) (back-to-indentation) (point))))
            (parse-sexp-lookup-properties nil))   ; (or the file is parsed again for each, to know a bracket)
        (delete-indentation nil beg end)
        (goto-char last) (skip-chars-backward " \t")
        (set-marker last nil)))))
;;; What one does to lines and words: to the ones selected, else to the whole
;;; file (lines) or the word at the cursor (letters).

(defvar sort-fold-case)
(defun eemacs--lines-chosen ()
  "(BEG END WHAT): the whole lines the selection touches, else all of the file."
  (if (use-region-p)
      (list (save-excursion (goto-char (region-beginning)) (line-beginning-position))
            (save-excursion (goto-char (region-end)) (if (and (bolp) (> (point) (region-beginning))) (point) (line-end-position)))
            "the selected lines")
    (list (point-min) (point-max) "the file")))
(defun eemacs--on-lines (what f)
  "Do F to (BEG END) of the chosen lines, as one undo, and say WHAT was done."
  (barf-if-buffer-read-only)
  (pcase-let ((`(,beg ,end ,where) (eemacs--lines-chosen)))
    (let ((n (count-lines beg end)) (tick (buffer-chars-modified-tick)))
      (deactivate-mark)
      (save-excursion (funcall f beg end))
      (message (if (= tick (buffer-chars-modified-tick)) "Nothing to change: %s" what)
               (format "%d %s of %s" n (if (= n 1) "line" "lines") where)))))
(defun eemacs-sort-lines () "Sort the selected lines, or the whole file, from A to Z." (interactive)
  (eemacs--on-lines "Sorted %s" (lambda (b e) (let ((sort-fold-case t)) (sort-lines nil b e)))))
(defun eemacs-sort-lines-down () "Sort the selected lines, or the whole file, from Z to A." (interactive)
  (eemacs--on-lines "Sorted %s, Z to A" (lambda (b e) (let ((sort-fold-case t)) (sort-lines t b e)))))
(defun eemacs-unique-lines () "Remove the lines that repeat an earlier one." (interactive)
  (eemacs--on-lines "Duplicates removed from %s" (lambda (b e) (let ((inhibit-message t)) (delete-duplicate-lines b e)))))
(defun eemacs-reverse-lines () "Put the selected lines, or the whole file, in the opposite order." (interactive)
  (eemacs--on-lines "Reversed %s" (lambda (b e) (when (> (count-lines b e) 1) (reverse-region b e)))))
(defun eemacs-trim-spaces () "Remove the spaces at the ends of the selected lines, or of every line." (interactive)
  (eemacs--on-lines "Trimmed %s" (lambda (b e) (delete-trailing-whitespace b e))))
(defun eemacs--on-letters (f)
  "Do F to (BEG END) of the selection, which stays selected, else of the word at the cursor."
  (barf-if-buffer-read-only)
  (let* ((sel (use-region-p))
         (b (if sel (cons (region-beginning) (region-end)) (bounds-of-thing-at-point 'symbol))))
    (if (null b) (message "No word at the cursor")
      (let ((at (point)) (mk (and sel (mark))))
        (funcall f (car b) (cdr b))
        (goto-char at)
        (when sel (set-mark mk) (setq deactivate-mark nil))))))
(defun eemacs-upper-case () "Make the selection, or the word at the cursor, capitals." (interactive)
  (eemacs--on-letters #'upcase-region))
(defun eemacs-lower-case () "Make the selection, or the word at the cursor, small letters." (interactive)
  (eemacs--on-letters #'downcase-region))
(defun eemacs-title-case () "Begin each word of the selection, or the word at the cursor, with a capital." (interactive)
  (eemacs--on-letters #'capitalize-region))

(defun eemacs-matching-bracket ()
  "Go to the bracket that matches the one at the cursor, or that encloses it."
  (interactive)
  (cond ((and (char-after) (eq (char-syntax (char-after)) ?\()) (forward-sexp))
        ((and (char-before) (eq (char-syntax (char-before)) ?\))) (backward-sexp))
        (t (condition-case nil (backward-up-list nil t t) (error (message "No bracket around the cursor"))))))
(defun eemacs-indent-lines () "Indent the line, or the selected lines." (interactive)
  (let ((r (eemacs--line-range)) (rg (use-region-p)))
    (indent-rigidly (car r) (cdr r) (eemacs--indent-width))
    (when rg (setq deactivate-mark nil))))
(defun eemacs-subword-left () "Back to the start of a word's part (camelCase)." (interactive "^") (require 'subword) (subword-backward 1))
(defun eemacs-subword-right () "To the end of a word's part (camelCase)." (interactive "^") (require 'subword) (subword-forward 1))

(provide 'eemacs-selecting)
;;; eemacs-selecting.el ends here
