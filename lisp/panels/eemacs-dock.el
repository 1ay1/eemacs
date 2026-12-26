;;; eemacs-dock.el --- what the dock shows, and clicks in it  -*- lexical-binding: t -*-

;;; ── What the dock shows ─────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defvar eemacs--panel-rows nil "The rows and buttons last sent: (ROWS . BUTTONS), for the clicks on them.")

(defun eemacs-panel-set (kind)
  "The frame's dock now shows KIND (`files' is its own)."
  (setq eemacs--panel (and (memq kind '(git outline debug)) kind) eemacs--git-seen nil)
  (pcase eemacs--panel ('git (eemacs--git-keep-fresh)) ('outline (eemacs--outline-update))))

(defun eemacs--panel-state (sel)
  "The Git or Outline panel: (KIND TITLE EMPTY ROWS BUTTONS), or nil.
ROWS: (KIND DEPTH LABEL DETAIL LETTER CHECK CURRENT)."
  (pcase eemacs--panel
    ('debug (let ((p (eemacs-debug--panel))) (setq eemacs--panel-rows (cdr p)) (car p)))
    ('git
     (eemacs--git-keep-fresh)
     (let* ((rows (eemacs--git-rows)) (buttons (eemacs--git-buttons)) (n (length (nth 5 eemacs--git)))
            (file (buffer-file-name (window-buffer sel))))
       (setq eemacs--panel-rows (cons rows buttons))
       (list "git" (if (zerop n) "GIT" (format "GIT · %d %s" n (if (= n 1) "CHANGE" "CHANGES")))
             (if eemacs--git "No changes" "This folder isn't in version control")
             (mapcar (lambda (r)
                       (list (car r) 0 (nth 1 r) (nth 2 r) (if (nth 3 r) (string (nth 3 r)) "") (nth 4 r)
                             (and file (eq (car r) 'file) (string-suffix-p (car (nth 5 r)) file)
                                  (equal file (expand-file-name (car (nth 5 r)) (car eemacs--git))))))
                     rows)
             (mapcar (lambda (b) (list (car b) (nth 1 b))) buttons))))
    ('outline
     (with-current-buffer (window-buffer sel)
       (let* ((rows (cdr eemacs--outline)) (p (window-point sel)) (cur nil) (i 0))
         (dolist (r rows) (when (<= (nth 3 r) p) (setq cur i)) (setq i (1+ i)))
         (setq eemacs--panel-rows (list rows))
         (list "outline" "OUTLINE" (if eemacs--outline "Nothing to outline in this file" "")
               (seq-map-indexed (lambda (r n) (list 'item (nth 2 r) (car r) (or (nth 1 r) "") "" nil (eql n cur))) rows)
               nil))))))

(defun eemacs-panel-row (i)
  "A click on row I of the panel."
  (let ((r (nth i (car eemacs--panel-rows))))
    (eemacs--leave-prompt
      (pcase eemacs--panel
        ('debug (when r (funcall (nth 5 r))))
        ('outline (when r
                    (eemacs--nav-note t)
                    (push-mark nil t)
                    (goto-char (min (nth 3 r) (point-max)))
                    (back-to-indentation)
                    (recenter)
                    (eemacs--nav-note)))
        ('git (pcase (car r)
                ('item (eemacs-all-changes))
                ('header (eemacs-panel-check i))
                ('file (let ((file (expand-file-name (car (nth 5 r)) (car eemacs--git))))
                         (if (not (file-exists-p file)) (message "%s was deleted" (nth 1 r))
                           (eemacs--visit-preview file)
                           (eemacs--git-first-change (car (nth 5 r))))))))))))

(defun eemacs--git-first-change (path)
  "Go to the first line of PATH that differs from the last commit."
  (when-let* ((hunk (seq-find (lambda (l) (string-prefix-p "@@" l))
                              (eemacs--git-lines-in (car eemacs--git) "diff" "-U0" "HEAD" "--" path)))
              ((string-match "\\+\\([0-9]+\\)" hunk)))
    (goto-char (point-min))
    (forward-line (max 0 (1- (string-to-number (match-string 1 hunk)))))))

(defun eemacs-panel-check (i)
  "A click on row I's tick box: stage the file (or the whole group), or take it back."
  (let ((r (nth i (car eemacs--panel-rows))))
    (when (and r (eq eemacs--panel 'git))
      (eemacs--git-stage (if (eq (car r) 'header) (nth 5 r) (list (nth 5 r))) (/= 1 (nth 4 r))))))

(defun eemacs-panel-button (i)
  (when-let* ((b (nth i (cdr eemacs--panel-rows)))) (eemacs--leave-prompt (call-interactively (nth 2 b)))))

(defun eemacs-panel-menu (i)
  "A right click on row I."
  (let ((r (nth i (car eemacs--panel-rows))))
    (when (and r (eq eemacs--panel 'git) (eq (car r) 'file))
      (let* ((f (nth 5 r)) (m (make-sparse-keymap)) (file (expand-file-name (car f) (car eemacs--git)))
             (add (lambda (key label fn) (define-key-after m (vector key) (list 'menu-item label (lambda () (interactive) (funcall fn)))))))
        (funcall add 'open "Open File" (lambda () (find-file file)))
        (funcall add 'stage (if (= 1 (nth 4 r)) "Leave Out of the Commit" "Add to the Commit") (lambda () (eemacs-panel-check i)))
        (define-key-after m [sep] '(menu-item "--"))
        (funcall add 'copy "Copy Path" (lambda () (kill-new file) (message "Copied %s" (abbreviate-file-name file))))
        (funcall add 'discard "Discard Changes…" (lambda () (eemacs--git-discard f)))
        (setq eemacs--menu (list m nil (vconcat (eemacs--menu-items m))))))))

(defun eemacs-files-panel () "Show the project's files at the left, or hide them." (interactive) (eemacs--dock "files"))
(defun eemacs-outline-panel () "Show this file's functions and classes at the left." (interactive) (eemacs--dock "outline"))
(defun eemacs--dock (name)
  (if eemacs-has-panels (eemacs--run-in-frontend (concat "panel " name))
    (if (equal name "files") (eemacs-toggle-panel) (call-interactively #'eemacs-go-to-symbol))))

(provide 'eemacs-dock)
;;; eemacs-dock.el ends here
