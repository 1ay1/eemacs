;;; eemacs-folding.el --- folding  -*- lexical-binding: t -*-

;;; ── Folding ─────────────────────────────────────────────────────────────
;;
;; By indentation, as Zed does: a line folds what is indented deeper below it,
;; and a closing bracket under it comes up beside the dots.  Any language.
;; (Markdown says how deep its headings and fences are: eemacs-markdown-edit.el.)

(require 'cl-lib)
(require 'seq)

(defvar-local eemacs--fold-column #'current-column
  "Says how deep the line is whose first letter point is on.")

(defun eemacs--fold-next (limit)
  "Go to the next line with text before LIMIT; its indentation, or nil."
  (let (col)
    (while (and (not col) (zerop (forward-line 1)) (< (point) limit))
      (skip-chars-forward " \t")
      (unless (eolp) (setq col (funcall eemacs--fold-column))))
    col))

(defun eemacs--fold-end ()
  "Where the block under this line ends, or nil if the line has none."
  (save-excursion
    (let ((parse-sexp-lookup-properties nil) (limit (point-max)) col end next)
      (forward-line 0)
      (skip-chars-forward " \t")
      (unless (eolp)
        (setq col (funcall eemacs--fold-column))
        (while (and (setq next (eemacs--fold-next limit)) (> next col)) (setq end (line-end-position)))
        (when end
          (if (and next (= next col) (memq (char-after) '(?\} ?\) ?\]))) (point) end))))))

(defun eemacs--fold-at (&optional pos)
  "The fold on POS's line, or nil."
  (save-excursion
    (when pos (goto-char pos))
    (seq-find (lambda (o) (and (overlay-get o 'eemacs-fold) (= (overlay-start o) (line-end-position))))
              (overlays-in (line-end-position) (1+ (line-end-position))))))

(defvar-local eemacs--fold-tick 0 "Counts the folds made and opened here: what the arrows drawn depend on.")
(put 'eemacs--fold-tick 'permanent-local t)
(add-hook 'after-change-major-mode-hook   ; the folds outlive a change of mode, what hides them doesn't
          (lambda () (when (> eemacs--fold-tick 0) (add-to-invisibility-spec '(eemacs-fold . t)))))
(defun eemacs--fold-open (o)
  (when (overlay-buffer o)
    (with-current-buffer (overlay-buffer o) (setq eemacs--fold-tick (1+ eemacs--fold-tick)))
    (delete-overlay o)))

(defun eemacs--fold-here ()
  "Fold the block under this line; nil if there's none."
  (when-let* (((not (eemacs--fold-at))) (end (eemacs--fold-end)))
    (add-to-invisibility-spec '(eemacs-fold . t))
    (let ((o (make-overlay (line-end-position) end nil t nil)))
      (overlay-put o 'eemacs-fold t)
      (overlay-put o 'invisible 'eemacs-fold)
      (overlay-put o 'evaporate t)
      (overlay-put o 'isearch-open-invisible #'eemacs--fold-open)
      (setq eemacs--fold-tick (1+ eemacs--fold-tick))
      ;; an edit inside (a paste, another cursor, undo) must be seen
      (dolist (h '(modification-hooks insert-in-front-hooks))
        (overlay-put o h (list (lambda (o after &rest _) (when after (eemacs--fold-open o))))))
      (when (< (line-end-position) (point) end) (goto-char (line-end-position)))
      o)))

(defun eemacs--fold-header ()
  "Go to the line whose block point is in, unless it folds by itself."
  (unless (or (eemacs--fold-at) (eemacs--fold-end))
    (let ((col (progn (back-to-indentation) (funcall eemacs--fold-column))) found)
      (while (and (not found) (zerop (forward-line -1)))
        (skip-chars-forward " \t")
        (when (and (not (eolp)) (< (funcall eemacs--fold-column) col)) (setq found t))))))

(defun eemacs-fold () "Fold the block the cursor is in." (interactive)
  (let ((p (point)))
    (eemacs--fold-header)
    (if (eemacs--fold-here) (end-of-line) (goto-char p) (message "Nothing to fold here"))))
(defun eemacs-unfold () "Open the fold on this line." (interactive)
  (let ((o (eemacs--fold-at))) (if o (eemacs--fold-open o) (message "Nothing folded on this line"))))
(defun eemacs-toggle-fold () "Fold the block at the cursor, or open it." (interactive)
  (if (eemacs--fold-at) (eemacs-unfold) (eemacs-fold)))
(defun eemacs-unfold-all () "Open every fold." (interactive)
  (setq eemacs--fold-tick (1+ eemacs--fold-tick))
  (when (and (called-interactively-p 'any)
             (not (seq-some (lambda (o) (overlay-get o 'eemacs-fold)) (overlays-in (point-min) (point-max)))))
    (message "Nothing is folded in this file"))
  (remove-overlays (point-min) (point-max) 'eemacs-fold t))
(defun eemacs-fold-all (&optional level)
  "Fold every outermost block (with LEVEL, those that deep)."
  (interactive)
  (eemacs-unfold-all)
  (let ((keep (point-marker)) (stack nil))
    (goto-char (point-min))
    (while (not (eobp))
      (skip-chars-forward " \t")
      (if (eolp) (forward-line 1)
        (let ((col (funcall eemacs--fold-column)))
          (while (and stack (>= (car stack) col)) (pop stack))
          (let ((deep (1+ (length stack))) o)
            (when (and (= deep (or level 1)) (setq o (eemacs--fold-here))) (goto-char (overlay-end o)))
            (push col stack)
            (forward-line 1)))))
    (goto-char keep)
    (unless (seq-some (lambda (o) (overlay-get o 'eemacs-fold)) (overlays-in (point-min) (point-max)))
      (message "Nothing to fold in this file"))
    (when-let* ((o (seq-find (lambda (o) (overlay-get o 'eemacs-fold)) (overlays-at (point))))) (goto-char (overlay-start o)))))

(defun eemacs-fold-click (id line)
  "A click on the fold arrow of LINE (0-based) in window ID."
  (when-let* ((w (eemacs--window id)))
    (with-selected-window w
      (save-excursion
        (goto-char (point-min))
        (forward-line line)
        (if (eemacs--fold-at) (eemacs-unfold) (eemacs--fold-here))))))

(defun eemacs--fold-marks (w)
  "Window W's lines with a fold arrow: (LINE . FOLDED) each, LINE 0-based."
  (when eemacs-beginner
    (with-current-buffer (window-buffer w)
      (when (and buffer-file-name (not (derived-mode-p 'eemacs-plain-mode)))
        (let* ((start (window-start w)) (h (+ 2 (window-body-height w)))
               (key (list (current-buffer) start h (buffer-chars-modified-tick) eemacs--fold-tick))
               (was (window-parameter w 'eemacs--folds)))
          (if (equal (car was) key) (cdr was)
            (save-excursion
              (let ((parse-sexp-lookup-properties nil) lines out)
                ;; the screen's lines, and one with text after them
                (goto-char start)
                (forward-line 0)
                (let ((line (1- (line-number-at-pos))) (n 0) (more t))
                  (while (and more (< n (+ h 40)))
                    (let ((o (eemacs--fold-at)))
                      (skip-chars-forward " \t")
                      (unless (eolp) (push (list line (funcall eemacs--fold-column) (and o t)) lines))
                      (when o (let ((from (point))) (goto-char (overlay-end o)) (setq line (+ line (count-lines from (point)) -1)))))
                    (setq n (1+ n) line (1+ line) more (and (zerop (forward-line 1)) (not (eobp))))
                    (when (and (>= n h) lines) (setq more nil))))
                (setq lines (nreverse lines))
                (while lines
                  (pcase-let ((`(,l ,col ,folded) (car lines)))
                    (when (or folded (and (cadr lines) (> (nth 1 (cadr lines)) col))) (push (cons l folded) out)))
                  (setq lines (cdr lines)))
                (set-window-parameter w 'eemacs--folds (cons key out))
                out))))))))

(provide 'eemacs-folding)
;;; eemacs-folding.el ends here
