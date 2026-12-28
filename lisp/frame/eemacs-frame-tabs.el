;;; eemacs-frame-tabs.el --- panes and their tabs  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--file-buffers nil "(UNSORTED NEXT-ORDER SORTED): `eemacs--file-buffers' as last worked out.")
(defvar eemacs--next-order)
(defun eemacs--file-buffers ()
  "Buffers visiting files, in the order they were opened: the tab bar."
  (let (out)
    (dolist (b (buffer-list))
      (when (buffer-file-name b) (push b out)))
    ;; asked at every frame: sorted again only when the files open, or their order, changed
    (unless (and (equal out (car eemacs--file-buffers)) (eql eemacs--next-order (nth 1 eemacs--file-buffers)))
      (setq eemacs--file-buffers
            (list (copy-sequence out) eemacs--next-order
                  (sort out (lambda (a b) (< (eemacs--buffer-order a) (eemacs--buffer-order b)))))))
    (copy-sequence (nth 2 eemacs--file-buffers))))

(defvar-local eemacs--filler nil "Non-nil: the start page, shown because nothing was open.")
(put 'eemacs--filler 'permanent-local t)
(defvar-local eemacs--tabbed nil "Non-nil once a buffer that is no file was used: it keeps a tab.")
(put 'eemacs--tabbed 'permanent-local t)
(defvar-local eemacs--behind nil "Non-nil: a file opened for a page that is about many (Edit Results); it has a tab once it is shown itself.")
(put 'eemacs--behind 'permanent-local t)
(defun eemacs--tab-worthy-p (b)
  (and (buffer-live-p b) (not (buffer-local-value 'eemacs--behind b)) (not (eq b (bound-and-true-p gnus-dribble-buffer)))   ; (Gnus's own notes)
       (or (buffer-file-name b) (buffer-local-value 'eemacs--tabbed b))))
(defun eemacs--panes ()
  "The panes: the windows files open in (not the terminal's, nor a prompt's)."
  (seq-remove (lambda (w) (window-parameter w 'window-side)) (window-list nil 'no-minibuf (frame-first-window))))
(defun eemacs--pane (&optional w)
  "The pane commands act on: W, or the selected one (the one a prompt came from)."
  (let ((w (or w (if (window-minibuffer-p) (minibuffer-selected-window) (selected-window)))))
    (if (and w (not (window-parameter w 'window-side))) w (car (eemacs--panes)))))
(defun eemacs--pane-list (w)
  "Pane W's tabs, in the order they are kept."
  (seq-filter #'eemacs--tab-worthy-p (window-parameter w 'eemacs-tabs)))
(defun eemacs--pane-tabs (w)
  "Pane W's tabs as shown: the pinned ones first."
  (let ((tabs (eemacs--pane-list w)))
    (if (seq-some (lambda (b) (buffer-local-value 'eemacs--pinned b)) tabs)
        (append (seq-filter (lambda (b) (buffer-local-value 'eemacs--pinned b)) tabs)
                (seq-remove (lambda (b) (buffer-local-value 'eemacs--pinned b)) tabs))
      tabs)))
(defun eemacs--pane-add (w b)
  "Give B a tab in pane W, after the one it shows."
  (let ((tabs (eemacs--pane-list w)))
    (unless (memq b tabs)
      (let ((i (seq-position tabs (window-parameter w 'eemacs-tab-shown))))
        (set-window-parameter w 'eemacs-tabs
                              (if i (append (seq-take tabs (1+ i)) (list b) (seq-drop tabs (1+ i))) (append tabs (list b))))))))

(defvar eemacs--tabs-seen nil "What `eemacs--tabs-sync' last saw: nothing to do while it is the same.")
(defun eemacs--panes-of (ws)
  "The panes among the windows WS."
  (if (seq-some (lambda (w) (window-parameter w 'window-side)) ws)
      (seq-remove (lambda (w) (window-parameter w 'window-side)) ws)
    ws))

(defun eemacs--tabs-changed-p (panes sel)
  "Did a pane, what one shows, or the set of buffers change since last asked?"
  (let* ((all (buffer-list))
         (now (list sel (car all) (length all) (mapcar #'window-buffer panes) panes))
         (same (and (eq (nth 0 now) (nth 0 eemacs--tabs-seen)) (eq (nth 1 now) (nth 1 eemacs--tabs-seen))
                    (eql (nth 2 now) (nth 2 eemacs--tabs-seen)) (equal (nth 3 now) (nth 3 eemacs--tabs-seen))
                    (equal (nth 4 now) (nth 4 eemacs--tabs-seen)))))
    (setq eemacs--tabs-seen now)
    (not same)))

(defun eemacs--tabs-sync (panes sel)
  "Each pane has its own tabs, as in Zed: a split starts with the file it
shows, a file opened gets a tab in the pane it opened in, and whatever a
pane shows has one (Settings, a new file): something to come back to, and
to close.  Files opened behind the scenes join the selected pane."
  (when (and eemacs-beginner (eemacs--tabs-changed-p panes sel))
    (dolist (w panes)
      (unless (eq (window-parameter w 'eemacs-pane) w)   ; new: a split, or the first
        (set-window-parameter w 'eemacs-pane w)
        (set-window-parameter w 'eemacs-tab-shown nil)
        (set-window-parameter w 'eemacs-tabs (and (cdr panes) (eemacs--tab-worthy-p (window-buffer w)) (list (window-buffer w))))))
    (let ((sel (if (memq sel panes) sel (car panes))))
      (when sel
        (dolist (b (eemacs--file-buffers))
          (unless (seq-some (lambda (w) (memq b (window-parameter w 'eemacs-tabs))) panes) (eemacs--pane-add sel b)))))
    (dolist (w panes)
      (let* ((b (window-buffer w)) (name (buffer-name b)))
        (when (buffer-local-value 'eemacs--behind b) (with-current-buffer b (setq eemacs--behind nil)))
        (unless (or (buffer-file-name b) (buffer-local-value 'eemacs--tabbed b) (string-prefix-p " " name)
                    (member name '("*scratch*" "*Messages*")))
          (with-current-buffer b (setq eemacs--tabbed t)))
        (when (and (eemacs--tab-worthy-p b) (not (eq b (window-parameter w 'eemacs-tab-shown))))
          (eemacs--pane-add w b)
          (set-window-parameter w 'eemacs-tab-shown b)
          ;; the panel's terminal, picked by name in a pane: it is that pane's now
          ;; (later: the windows are being looked at)
          (when-let* (((and (fboundp 'eemacs-terminal-p) (eemacs-terminal-p b))) (panel (eemacs--terminal-window))
                      ((eq (window-buffer panel) b)))
            (run-with-timer 0 nil #'eemacs--terminal-panel-settle panel b nil)))
        ;; a start page nobody asked for (there was nothing else to show) goes
        ;; once there is; one that was opened stays till it is closed
        (when-let* ((start (get-buffer "Welcome"))
                    ((and (not (eq b start)) (buffer-local-value 'eemacs--filler start) (memq start (eemacs--pane-list w)))))
          (set-window-parameter w 'eemacs-tabs (delq start (eemacs--pane-list w))))))))
(add-to-list 'window-persistent-parameters '(eemacs-tabs . t))
(add-to-list 'window-persistent-parameters '(eemacs-tab-shown . t))

(defun eemacs--tab-row (b)
  (list (buffer-name b) (and (eemacs--unsaved-p b) t)
        (and eemacs-beginner (buffer-local-value 'eemacs--preview b) t)
        (and eemacs-beginner (buffer-local-value 'eemacs--pinned b) t)))

(defun eemacs--tab-buffers ()
  "The buffers with a tab in this pane, in order (Emacs Mode: every file)."
  (if (not eemacs-beginner) (eemacs--file-buffers)
    (let ((w (eemacs--pane)))
      (and w (eemacs--pane-tabs w)))))
(defvar-local eemacs--pinned nil "Non-nil: this file's tab stays, before the others.")
(put 'eemacs--pinned 'permanent-local t)

(defvar eemacs--order (make-hash-table :test 'eq :weakness 'key))
(defvar eemacs--next-order 0)
(defun eemacs--buffer-order (b)
  (or (gethash b eemacs--order)
      (puthash b (setq eemacs--next-order (1+ eemacs--next-order)) eemacs--order)))
(defun eemacs--note-visit () (eemacs--buffer-order (current-buffer)))
;; a new file's tab goes at the end, the way it does in every editor
(eemacs--hook-safely 'find-file-hook #'eemacs--note-visit)

(provide 'eemacs-frame-tabs)
;;; eemacs-frame-tabs.el ends here
