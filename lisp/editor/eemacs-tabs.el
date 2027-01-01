;;; eemacs-tabs.el --- preview tabs, a tab's menu, pins  -*- lexical-binding: t -*-

;;; ── Preview tabs, and more about tabs ───────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defcustom eemacs-preview-tabs t
  "A file opened with a click shows in a preview tab, which the next one takes
over; editing it, or a double click, keeps it." :type 'boolean :group 'eemacs)
(defvar-local eemacs--preview nil)
(put 'eemacs--preview 'permanent-local t)

(defun eemacs--keep-tab () (setq eemacs--preview nil))
(defvar eemacs--keep-next nil "Non-nil: the file opened next keeps its tab (the panel was double clicked).")
(defun eemacs--visit-preview (file)
  (let* ((w (eemacs--pane)) (new (not (find-buffer-visiting file)))
         (old (and w (seq-find (lambda (b) (and (buffer-local-value 'eemacs--preview b) (not (buffer-modified-p b)))) (eemacs--pane-list w)))))
    (find-file file)
    (when eemacs--keep-next (setq eemacs--keep-next nil eemacs--preview nil new nil))   ; a double click: a tab to keep
    (when (and new eemacs-beginner eemacs-preview-tabs buffer-file-name)
      (setq eemacs--preview t)
      (add-hook 'first-change-hook #'eemacs--keep-tab nil t)
      (when (and old (not (eq old (current-buffer))))
        ;; its tab's place, too
        (set-window-parameter w 'eemacs-tabs (cl-substitute (current-buffer) old (eemacs--pane-list w)))
        (set-window-parameter w 'eemacs-tab-shown (current-buffer))
        (unless (or (get-buffer-window old t)
                    (seq-some (lambda (o) (memq old (eemacs--pane-list o))) (eemacs--panes)))
          (let ((eemacs--closed nil)) (kill-buffer old)))))))
(defun eemacs-open-from-panel (file)
  "A click on FILE in the project panel: visit it in the selected window
\(the window the minibuffer came from, when one is open)."
  (eemacs--leave-prompt (if eemacs-beginner (eemacs--visit-preview file) (find-file file))))
(defun eemacs-tab-keep (name)
  "A double click on NAME's tab."
  (when-let* ((b (get-buffer name))) (with-current-buffer b (eemacs--keep-tab))))

(defun eemacs--close-many (keep say)
  "Close the tabs KEEP is nil for; files with unsaved changes stay."
  (let ((n 0) (stay 0) (pane (eemacs--pane)))
    (dolist (b (eemacs--tab-buffers))
      (unless (or (funcall keep b) (buffer-local-value 'eemacs--pinned b))
        (if (and (eemacs--unsaved-p b) (not (cdr (get-buffer-window-list b nil t)))) (setq stay (1+ stay))
          (when (eemacs--pane-close pane b) (setq n (1+ n))))))
    (message "%s" (cond ((> stay 0) (format "%d with unsaved changes stay open" stay)) ((zerop n) say)
                        (t (format "Closed %d %s" n (if (= n 1) "file" "files")))))))
(defun eemacs-close-others () "Close every file but this one." (interactive)
  (let ((me (current-buffer))) (eemacs--close-many (lambda (b) (eq b me)) "No other files are open")))
(defun eemacs-close-all () "Close every file." (interactive) (eemacs--close-many #'ignore "No files are open"))
(defun eemacs-close-saved () "Close the files with nothing to save." (interactive) (eemacs-close-all))
(defun eemacs--close-side (left)
  (let* ((tabs (eemacs--tab-buffers)) (i (or (seq-position tabs (current-buffer)) 0)))
    (eemacs--close-many (lambda (b) (let ((k (seq-position tabs b))) (if left (>= k i) (<= k i))))
                        (if left "No files to the left" "No files to the right"))))
(defun eemacs-close-left () "Close the files left of this one." (interactive) (eemacs--close-side t))
(defun eemacs-close-right () "Close the files right of this one." (interactive) (eemacs--close-side nil))

(defun eemacs--go-tab (n)
  (let* ((tabs (eemacs--tab-buffers)) (b (if n (nth n tabs) (car (last tabs)))))
    (when b (switch-to-buffer b))))
(defun eemacs--move-tab (d)
  (let* ((w (eemacs--pane)) (tabs (copy-sequence (eemacs--pane-list w))) (i (seq-position tabs (current-buffer))) (j (and i (+ i d))))
    (when (and j (>= j 0) (< j (length tabs)))
      (cl-rotatef (nth i tabs) (nth j tabs))
      (set-window-parameter w 'eemacs-tabs tabs))))
(defun eemacs-move-tab-left () "Move this file's tab left." (interactive) (eemacs--move-tab -1))
(defun eemacs-move-tab-right () "Move this file's tab right." (interactive) (eemacs--move-tab 1))

(defvar eemacs--recent-tabs nil "The files being stepped through with Ctrl+Tab, as they were when it began.")
(defun eemacs-switch-recent (&optional back)
  "Go to the file used before this one; again at once, the one before that."
  (interactive)
  (let ((again (and (memq last-command '(eemacs-switch-recent eemacs-switch-recent-back)) eemacs--recent-tabs)))
    (unless again
      (let ((tabs (eemacs--tab-buffers)))
        (setq eemacs--recent-tabs (seq-filter (lambda (b) (memq b tabs)) (buffer-list)))))
    (let* ((l (seq-filter #'buffer-live-p eemacs--recent-tabs)) (n (length l)) (i (or (seq-position l (current-buffer)) 0)))
      (if (< n 2) (message "No other file is open")
        (switch-to-buffer (nth (mod (+ i (if back -1 1)) n) l) nil t)))))
(defun eemacs-switch-recent-back () "The other way round." (interactive) (eemacs-switch-recent t))

;;; A tab's own menu, and pins

(defun eemacs-pin-tab (&optional buffer)
  "Pin this file's tab, before the others, where closing them leaves it; or unpin it."
  (interactive)
  (with-current-buffer (or buffer (current-buffer))
    (setq eemacs--pinned (not eemacs--pinned) eemacs--preview nil)
    (message "%s %s" (if eemacs--pinned "Pinned" "Unpinned") (buffer-name))))

(defun eemacs--pane-put (w b before)
  "Give B a tab in pane W: in front of BEFORE's (a buffer), last (`end'),
or after the one W shows (nil)."
  (let* ((tabs (delq b (copy-sequence (eemacs--pane-list w)))) (i (and (bufferp before) (seq-position tabs before))))
    (cond (i (set-window-parameter w 'eemacs-tabs (append (seq-take tabs i) (list b) (seq-drop tabs i))))
          ((eq before 'end) (set-window-parameter w 'eemacs-tabs (append tabs (list b))))
          (t (set-window-parameter w 'eemacs-tabs tabs) (eemacs--pane-add w b)))))

(defun eemacs--new-pane (of side b)
  "A pane on SIDE of pane OF (`left', `right', `above', `below') whose one tab is B's."
  (let ((w (split-window of nil side)))
    (set-window-parameter w 'eemacs-pane w)
    (set-window-parameter w 'eemacs-tabs (list b))
    (set-window-buffer w b)
    (set-window-parameter w 'eemacs-tab-shown b)
    w))

(defun eemacs--drop-tab (src dst b edge before)
  "B's tab leaves pane SRC for pane DST: in front of BEFORE's tab there (see
`eemacs--pane-put'), or, with EDGE, in a new pane on that side of DST."
  (cond
   ((not (and (window-live-p src) (window-live-p dst) (buffer-live-p b) (or edge before (not (eq src dst))))) nil)
   ((window-parameter dst 'window-side)   ; onto the panel: only a terminal has a place there
    (when (eemacs-terminal-p b) (eemacs--terminal-dock b before)))
   ((window-parameter src 'window-side)   ; out of it: the panel keeps its others
    (let ((next (and (eemacs-terminal-p b) (eemacs--tab-beside (eemacs--panel-terminals) b)))
          (even (and (fboundp 'eemacs--panes-even-p) (eemacs--panes-even-p))))
      (if edge (setq dst (eemacs--new-pane dst edge b))
        (eemacs--pane-put dst b before)
        (set-window-buffer dst b)
        (set-window-parameter dst 'eemacs-tab-shown b))
      (eemacs--terminal-panel-settle src b next)
      (when (window-live-p dst) (select-window dst))
      (when (and edge even) (balance-windows))))
   (t
    (let ((next (eemacs--tab-beside (eemacs--pane-tabs src) b))
          (alone (and (eq src dst) (null (cdr (eemacs--pane-list src)))))
          (even (and (fboundp 'eemacs--panes-even-p) (eemacs--panes-even-p))))
      (cond (alone nil)   ; its only tab, within its own pane: nothing would change
            ((and (eq src dst) (not edge)) (eemacs--pane-put dst b before))   ; along its own strip
            (t (if edge (setq dst (eemacs--new-pane dst edge b))
                 (eemacs--pane-put dst b before)
                 (set-window-buffer dst b)
                 (set-window-parameter dst 'eemacs-tab-shown b))
               (with-current-buffer b (setq eemacs--preview nil))
               (set-window-parameter src 'eemacs-tabs (delq b (eemacs--pane-list src)))
               (when (eq (window-buffer src) b) (eemacs--pane-settle src next))
               (when (window-live-p dst) (select-window dst))
               (when (and edge even) (balance-windows))))))))

(defun eemacs-drop-tab (from to name &optional edge before)
  "NAME's tab was dragged from pane FROM and dropped on pane TO: it moves
there.  Dropped near an EDGE of TO (`left', `right', `above', `below'), it
gets a new pane of its own on that side.  Dropped on TO's tabs, it goes in
front of the tab named BEFORE (`end': after the last)."
  (eemacs--leave-prompt
    (eemacs--drop-tab (eemacs--window from) (eemacs--window to) (get-buffer name) edge
                      (if (stringp before) (get-buffer before) before))))

(defun eemacs-drop-file (file to &optional edge)
  "FILE was dragged from the project panel and dropped on pane TO: it opens
there, to stay; near an EDGE of TO, in a new pane on that side."
  (eemacs--leave-prompt
    (when-let* ((dst (eemacs--window to)) ((file-regular-p file)))
      (if (not edge)
          (progn (select-window dst) (setq eemacs--keep-next t) (eemacs--visit-preview file))
        (let ((even (and (fboundp 'eemacs--panes-even-p) (eemacs--panes-even-p)))
              (b (find-file-noselect file)))
          (select-window (eemacs--new-pane dst edge b))
          (when even (balance-windows)))))))

(defun eemacs--move-tab-toward (side)
  "This tab goes to the pane on SIDE; where there is none, to a new one there."
  (let* ((w (eemacs--pane)) (b (window-buffer w)) (to (window-in-direction side w)))
    (cond ((and to (memq to (eemacs--panes))) (eemacs--drop-tab w to b nil nil))
          ((cdr (eemacs--pane-list w)) (eemacs--drop-tab w w b side nil))
          (t (message "This pane has only this tab: nothing to move it away from")))))
(defun eemacs-move-tab-to-pane-right () "Move this tab to the pane on the right (a new one, if there is none)."
       (interactive) (eemacs--move-tab-toward 'right))
(defun eemacs-move-tab-to-pane-left () "Move this tab to the pane on the left (a new one, if there is none)."
       (interactive) (eemacs--move-tab-toward 'left))
(defun eemacs-move-tab-to-pane-above () "Move this tab to the pane above (a new one, if there is none)."
       (interactive) (eemacs--move-tab-toward 'above))
(defun eemacs-move-tab-to-pane-below () "Move this tab to the pane below (a new one, if there is none)."
       (interactive) (eemacs--move-tab-toward 'below))

(defun eemacs-focus-pane (id)
  (eemacs--leave-prompt (when-let* ((w (eemacs--window id))) (select-window w))))

(declare-function eemacs-terminal-p "eemacs-terminal") (declare-function eemacs--terminal-dock "eemacs-terminal")
(declare-function eemacs--panel-terminals "eemacs-terminal") (declare-function eemacs--terminal-panel-settle "eemacs-terminal")
(declare-function eemacs-terminal-tab-menu "eemacs-terminal")
(declare-function eemacs--previewable "eemacs-preview") (declare-function eemacs-preview "eemacs-preview") (declare-function eemacs-preview-beside "eemacs-preview")
(defun eemacs-tab-menu (id name)
  "A right click on NAME's tab in window ID."
  (if (and (get-buffer name) (fboundp 'eemacs-terminal-p) (eemacs-terminal-p (get-buffer name))) (eemacs-terminal-tab-menu name)
  (when-let* ((b (get-buffer name)) (w (eemacs--window id)))
    (let* ((m (make-sparse-keymap)) (n 0) (file (buffer-file-name b))
           (in (lambda (cmd) (lambda () (interactive) (select-window w) (switch-to-buffer b) (call-interactively cmd))))
           (add (lambda (label cmd &optional keys)
                  (define-key-after m (vector (intern (format "i%d" (setq n (1+ n)))))
                    (if label (append (list 'menu-item label cmd) (and keys (list :keys keys))) '(menu-item "--"))))))
      (funcall add "Close" (lambda () (interactive) (eemacs--pane-close w b)) "C-w")
      (funcall add "Close Others" (funcall in #'eemacs-close-others) "C-M-t")
      (funcall add "Close to the Left" (funcall in #'eemacs-close-left))
      (funcall add "Close to the Right" (funcall in #'eemacs-close-right))
      (funcall add "Close All" (funcall in #'eemacs-close-all))
      (funcall add nil nil)
      (funcall add (if (buffer-local-value 'eemacs--pinned b) "Unpin Tab" "Pin Tab") (lambda () (interactive) (eemacs-pin-tab b)))
      (funcall add nil nil)
      (when (with-current-buffer b (eemacs--previewable))
        (funcall add "Preview" (funcall in #'eemacs-preview) "C-S-v")
        (funcall add "Preview Beside" (funcall in #'eemacs-preview-beside) "C-k v")
        (funcall add nil nil))
      (funcall add "Split Right" (funcall in (eemacs--split-to 'right)) "C-\\")
      (funcall add "Split Down" (funcall in (eemacs--split-to 'below)))
      (funcall add "Split Left" (funcall in (eemacs--split-to 'left)))
      (funcall add "Split Up" (funcall in (eemacs--split-to 'above)))
      (funcall add nil nil)
      (funcall add "Move to Pane on the Right" (funcall in #'eemacs-move-tab-to-pane-right) "C-k M-<right>")
      (funcall add "Move to Pane Below" (funcall in #'eemacs-move-tab-to-pane-below) "C-k M-<down>")
      (funcall add "Move to Pane on the Left" (funcall in #'eemacs-move-tab-to-pane-left) "C-k M-<left>")
      (funcall add "Move to Pane Above" (funcall in #'eemacs-move-tab-to-pane-above) "C-k M-<up>")
      (when file
        (funcall add nil nil)
        (funcall add "Copy Path" (lambda () (interactive) (kill-new file) (message "Copied %s" (abbreviate-file-name file))))
        (funcall add "Copy Relative Path"
                 (lambda () (interactive)
                   (let ((r (file-relative-name file (with-current-buffer b (eemacs-search--root))))) (kill-new r) (message "Copied %s" r))))
        (funcall add "Show in File Manager" (funcall in #'eemacs-reveal-file))
        (funcall add nil nil)
        (funcall add "Find in This Folder…" (funcall in #'eemacs-find-in-folder))
        (funcall add "Open Terminal Here" (funcall in #'eemacs-terminal-here))
        (funcall add "Rename…" (lambda () (interactive) (eemacs-panel-rename-file file))))
      (setq eemacs--menu (list m nil (vconcat (eemacs--menu-items m))))))))

(provide 'eemacs-tabs)
;;; eemacs-tabs.el ends here
