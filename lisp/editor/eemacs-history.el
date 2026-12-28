;;; eemacs-history.el --- Go Back and Go Forward  -*- lexical-binding: t -*-

;;; ── Back and forward ────────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defvar eemacs--back nil "Places left, newest first: (MARKER . LINE), or (FILE . LINE) once the file is closed.")
(defvar eemacs--forward nil)
(defvar eemacs--place nil "Where we were: (MARKER . LINE).")
(defvar eemacs--nav-moving nil)

(defun eemacs--nav-note (&optional leaving)
  "Notice a jump: another file, or more than a few lines away.  LEAVING:
this very place is about to be left."
  (let ((b (current-buffer)))
    (when (and eemacs-beginner (not eemacs--nav-moving) (not (minibufferp)) (eq b (window-buffer (selected-window)))
               (or buffer-file-name (bound-and-true-p eemacs--tabbed))
               (not (bound-and-true-p eemacs--filler)))   ; a start page nobody asked for is no place they were
      (let* ((line (line-number-at-pos)) (m (car eemacs--place)) (from (and m (marker-buffer m))))
        (when (and from (not leaving)
                   (or (not (eq from b)) (> (abs (- line (cdr eemacs--place))) 10))
                   (not (memq this-command '(eemacs-row-down eemacs-row-up eemacs-page-down eemacs-page-up next-line previous-line scroll-up-command scroll-down-command
                                             self-insert-command newline yank undo undo-redo))))
          (push eemacs--place eemacs--back)
          (when (nthcdr 100 eemacs--back) (setcdr (nthcdr 99 eemacs--back) nil))
          (setq eemacs--forward nil))
        (if (and m (eq from b) (not (memq eemacs--place eemacs--back)))
            (progn (set-marker m (point)) (setcdr eemacs--place line))
          (setq eemacs--place (cons (point-marker) line)))))))
(add-hook 'post-command-hook #'eemacs--nav-note 90)
(advice-add 'eemacs--moved-p :before (lambda () (with-demoted-errors "eemacs history: %S" (let ((this-command nil)) (eemacs--nav-note))))
            '((name . eemacs-history)))

(defun eemacs--nav-closing ()
  "This file is being closed: its places are found by name from now on."
  (when buffer-file-name
    (dolist (p (append eemacs--back eemacs--forward))
      (when (and (markerp (car p)) (eq (marker-buffer (car p)) (current-buffer)))
        (setcdr p (line-number-at-pos (car p)))
        (setcar p buffer-file-name)))))
(add-hook 'kill-buffer-hook #'eemacs--nav-closing)
(defun eemacs--nav-live-p (p)
  (if (stringp (car p)) (file-exists-p (car p)) (buffer-live-p (marker-buffer (car p)))))

(defun eemacs--nav-here-p (p)
  "Is place P the line the cursor is on?"
  (if (markerp (car p))
      (and (eq (marker-buffer (car p)) (current-buffer))
           (<= (line-beginning-position) (car p) (line-end-position)))
    (and buffer-file-name (equal (car p) buffer-file-name) (eql (cdr p) (line-number-at-pos)))))

(defun eemacs--nav (from to say)
  (let (p)
    (while (and (symbol-value from)
                (let ((q (pop (symbol-value from))))
                  (not (setq p (and (eemacs--nav-live-p q) (not (eemacs--nav-here-p q)) q))))))
    (if (not p) (message "%s" say)
      (let ((eemacs--nav-moving t))
        (push (cons (point-marker) (line-number-at-pos)) (symbol-value to))
        (if (markerp (car p)) (progn (switch-to-buffer (marker-buffer (car p))) (goto-char (car p)))
          (eemacs--visit-preview (car p))
          (goto-char (point-min))
          (forward-line (1- (cdr p))))
        (setq eemacs--place (cons (point-marker) (line-number-at-pos)))))))
(defun eemacs-go-back () "Go back to where you were before." (interactive) (eemacs--nav 'eemacs--back 'eemacs--forward "Nowhere to go back to"))
(defun eemacs-go-forward () "Undo Go Back." (interactive) (eemacs--nav 'eemacs--forward 'eemacs--back "Nowhere to go forward to"))
(defun eemacs--nav-any (places) (and (seq-some (lambda (p) (or (stringp (car p)) (buffer-live-p (marker-buffer (car p))))) places) t))

(provide 'eemacs-history)
;;; eemacs-history.el ends here
