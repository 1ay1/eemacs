;;; eemacs-frontend.el --- what the frontends draw, asked of Lisp  -*- lexical-binding: t -*-

;; The engine calls `eemacs--frame-state' at each redisplay point (Lisp is
;; about to wait for input, or called `redisplay') and draws its answer.
;; It runs on every keystroke, so it stays small and allocation-light: no
;; text is returned here (buffers are mirrored by change events), only
;; which windows show what, where point is, and the echo/minibuffer lines.

(defvar eemacs--window-ids (make-hash-table :test 'eq)
  "Window object -> the small integer id the frontends know it by.")
(defvar eemacs--next-window-id 0)

(defun eemacs--window-id (w)
  (or (gethash w eemacs--window-ids)
      (puthash w (setq eemacs--next-window-id (1+ eemacs--next-window-id))
               eemacs--window-ids)))

(defun eemacs--forget-dead-windows ()
  (let (dead)
    (maphash (lambda (w _) (unless (window-live-p w) (push w dead))) eemacs--window-ids)
    (dolist (w dead) (remhash w eemacs--window-ids))))

(defun eemacs--layout (tree)
  "`window-tree' TREE as (window ID) / (side-by-side KIDS...) / (stacked KIDS...)."
  (if (windowp tree)
      (list 'window (eemacs--window-id tree))
    (cons (if (car tree) 'stacked 'side-by-side)
          (mapcar #'eemacs--layout (cddr tree)))))

(defun eemacs--mode-name ()
  (let ((s (condition-case nil (format-mode-line mode-name 0) (error ""))))
    (if (string-empty-p s) (capitalize (string-remove-suffix "-mode" (symbol-name major-mode))) s)))

(defun eemacs--frame-state ()
  "(SELECTED LAYOUT WINDOWS BUFFERS MINIBUFFER).
SELECTED: the id of the selected ordinary window (the one the minibuffer
was entered from, while it's active).
WINDOWS: (ID BUFFER POINT START MARK-OR-NIL) per window, in window order.
BUFFERS: (BUFFER NAME FILE MODIFIED READ-ONLY MODE) per displayed buffer.
MINIBUFFER: nil, or (PROMPT CONTENTS CURSOR) while it's active."
  (when (> (hash-table-count eemacs--window-ids) 64) (eemacs--forget-dead-windows))
  (let* ((mini (active-minibuffer-window))
         (sel (if (window-minibuffer-p (selected-window))
                  (or (minibuffer-selected-window) (frame-first-window))
                (selected-window)))
         (ws (window-list nil 'no-minibuf (frame-first-window)))
         (bufs nil)
         (wins (mapcar
                (lambda (w)
                  (let ((b (window-buffer w)))
                    (unless (memq b bufs) (push b bufs))
                    (list (eemacs--window-id w) b (window-point w) (window-start w)
                          (with-current-buffer b
                            (and (region-active-p) (mark t))))))
                ws)))
    (list (eemacs--window-id sel)
          (eemacs--layout (car (window-tree)))
          wins
          (mapcar (lambda (b)
                    (with-current-buffer b
                      (list b (buffer-name) (or buffer-file-name "")
                            (and (buffer-modified-p) t) (and buffer-read-only t)
                            (eemacs--mode-name))))
                  (nreverse bufs))
          (and mini
               (with-current-buffer (window-buffer mini)
                 (list (or (minibuffer-prompt) "")
                       (minibuffer-contents-no-properties)
                       (max 0 (- (point) (minibuffer-prompt-end)))))))))

(defun eemacs--command-loop ()
  "The top level: read and run commands until `kill-emacs'."
  (while t
    (condition-case nil
        (catch 'top-level (recursive-edit))
      (quit nil))))

(provide 'eemacs-frontend)
;;; eemacs-frontend.el ends here
