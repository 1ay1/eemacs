;;; eemacs-wrap.el --- long lines on several rows  -*- lexical-binding: t -*-

;;; ── Long lines on several rows ──────────────────────────────────────────
;;
;; The window breaks them (core::DisplayMap); `eemacs--wrap-rows' is the same
;; rule asked from here, so the arrows, Home, End and the page keys go by rows.

(require 'cl-lib)
(require 'seq)

(defcustom eemacs-soft-wrap nil
  "Continue lines longer than the window on the next row.
Text and Markdown always do, for a beginner." :type 'boolean :group 'eemacs)
(defvar-local eemacs--wrap 'unset "This buffer's own choice (Ctrl+K Z).")
(put 'eemacs--wrap 'permanent-local t)

(defun eemacs--wrap-p ()
  "Do this buffer's long lines wrap?"
  (cond ((minibufferp) nil)
        ((not eemacs-beginner) (bound-and-true-p visual-line-mode))
        ((or (derived-mode-p 'special-mode 'term-mode 'comint-mode 'eemacs-plain-mode)
             (not (or buffer-file-name eemacs--untitled)))
         nil)
        ((not (eq eemacs--wrap 'unset)) eemacs--wrap)
        (t (or eemacs-soft-wrap (derived-mode-p 'text-mode 'markdown-mode 'markdown-ts-mode)
               (and (eq major-mode 'fundamental-mode) (< (buffer-size) 1000000)
                    (not (string-match-p "\\.\\(?:csv\\|tsv\\|tab\\)\\'" (or buffer-file-name ""))))))))   ; (a row is a line)

(defun eemacs-toggle-wrap ()
  "Wrap this file's long lines, or stop."
  (interactive)
  (setq eemacs--wrap (not (eemacs--wrap-p)))
  (message (cond ((not eemacs-has-panels) "Long lines wrap in the window, not in a terminal")
                 (eemacs--wrap "Long lines wrap") (t "Long lines go past the edge"))))

(defun eemacs-wrap-columns (id cols)
  "The frontend's window ID holds COLS cells a row."
  (when-let* ((w (eemacs--window id))) (set-window-parameter w 'eemacs--wrap-cols cols)))
(defun eemacs--wrap-cols ()
  (and (eemacs--wrap-p) (window-parameter (selected-window) 'eemacs--wrap-cols)))
(defun eemacs--rows-here ()
  "This line's rows: (INDENT START...), the first starting at 0."
  (let ((r (eemacs--wrap-rows (buffer-substring-no-properties (line-beginning-position) (line-end-position))
                              (eemacs--wrap-cols) tab-width)))
    (cons (car r) (cons 0 (cdr r)))))
(defun eemacs--row-at (rows col)
  "The index in ROWS of the row column COL is on."
  (let ((k 0) (i 0)) (dolist (s (cdr rows)) (when (<= s col) (setq k i)) (setq i (1+ i))) k))

(defvar eemacs--row-goal nil)
(defun eemacs--move-rows (n)
  (let* ((rows (eemacs--rows-here)) (col (- (point) (line-beginning-position))) (k (eemacs--row-at rows col))
         (x (if (and eemacs--row-goal (memq last-command '(eemacs-row-down eemacs-row-up))) eemacs--row-goal
              (+ (- col (nth k (cdr rows))) (if (> k 0) (car rows) 0))))
         (down (> n 0)) (go t))
    (setq eemacs--row-goal x)
    (dotimes (_ (abs n))
      (when go
        (cond ((and down (< (1+ k) (length (cdr rows)))) (setq k (1+ k)))
              ((and (not down) (> k 0)) (setq k (1- k)))
              ((if down (save-excursion (end-of-line) (eobp)) (save-excursion (forward-line 0) (bobp)))
               (goto-char (if down (point-max) (point-min))) (setq go nil))
              (t (let ((from (point)))   ; past what is folded away
                   (forward-line (if down 1 -1))
                   (while (and (not (if down (eobp) (bobp))) (invisible-p (point))) (forward-line (if down 1 -1)))
                   (if (invisible-p (point)) (progn (goto-char from) (setq go nil))
                     (setq rows (eemacs--rows-here) k (if down 0 (1- (length (cdr rows)))))))))))
    (when go
      (let* ((from (nth k (cdr rows))) (next (nth (1+ k) (cdr rows))) (bol (line-beginning-position))
             (to (+ from (max 0 (- x (if (> k 0) (car rows) 0))))))
        (goto-char (min (line-end-position) (+ bol (if next (min to (1- next)) to))))))))
(defun eemacs-row-down (&optional n) "Down a row." (interactive "^p") (eemacs--move-rows (or n 1)))
(defun eemacs-row-up (&optional n) "Up a row." (interactive "^p") (eemacs--move-rows (- (or n 1))))
(defun eemacs-row-start ()
  "To the start of the row, then to the line's first letter, then to the very start."
  (interactive "^")
  (let* ((bol (line-beginning-position)) (rows (and (eemacs--wrap-cols) (eemacs--rows-here)))
         (s (if rows (+ bol (nth (eemacs--row-at rows (- (point) bol)) (cdr rows))) bol))
         (text (save-excursion (back-to-indentation) (point))))
    (goto-char (cond ((and (> s text) (/= s (point))) s) ((/= text (point)) text) (t bol)))))
(defun eemacs-row-end ()
  "To the end of the row, then of the line."
  (interactive "^")
  (let* ((bol (line-beginning-position)) (rows (eemacs--rows-here)) (next (nth (1+ (eemacs--row-at rows (- (point) bol))) (cdr rows)))
         (e (if next (+ bol next -1) (line-end-position))))
    (goto-char (if (= e (point)) (line-end-position) e))))
(defun eemacs--page-rows (dir)
  "Move the window and point a screenful of rows."
  (let ((left (max 1 (- (window-body-height) 2))) (p (window-start)) more)
    (save-excursion
      (goto-char p)
      (setq more t)
      (while (and more (> left 0))
        (when (< dir 0) (setq more (zerop (forward-line -1))))
        (setq left (- left (length (cdr (eemacs--rows-here)))))
        (when (> dir 0) (setq more (and (zerop (forward-line 1)) (not (eobp))))))
      (setq p (line-beginning-position)))
    (if (and (< dir 0) (= p (window-start))) (goto-char (point-min))
      (set-window-start nil p)
      (goto-char p))))
(defun eemacs-page-down () "Down a screenful." (interactive "^") (eemacs--page-rows 1))
(defun eemacs-page-up () "Up a screenful." (interactive "^") (eemacs--page-rows -1))
(dolist (c '(eemacs-row-down eemacs-row-up eemacs-row-start eemacs-row-end))
  (add-to-list 'eemacs-mc--each-more c))

(provide 'eemacs-wrap)
;;; eemacs-wrap.el ends here
