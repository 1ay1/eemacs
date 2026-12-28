;;; eemacs-panes.el --- panes and branches  -*- lexical-binding: t -*-

;;; ── Panes and branches ──────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defvar eemacs--zoomed nil "The panes as they were before one was zoomed.")
(defun eemacs-zoom-pane ()
  "Let this pane fill the window; again, bring the others back."
  (interactive)
  (cond ((window-parameter (selected-window) 'window-side)   ; the panel: all the height there is, and back
         (let ((w (selected-window)))
           (if (eq (window-parameter w 'eemacs-zoomed) (window-buffer w))
               (progn (set-window-parameter w 'eemacs-zoomed nil)
                      (ignore-errors (window-resize w (- (round (* 0.3 (frame-height))) (window-total-height w)))))
             (set-window-parameter w 'eemacs-zoomed (window-buffer w))
             (ignore-errors (window-resize w (window-max-delta w))))))
        ((not (one-window-p t)) (setq eemacs--zoomed (current-window-configuration)) (delete-other-windows))
        (eemacs--zoomed (let ((b (current-buffer)) (p (point)))
                          (set-window-configuration eemacs--zoomed)
                          (setq eemacs--zoomed nil)
                          (switch-to-buffer b nil t) (goto-char p)))
        (t (message "This is the only pane"))))
(defun eemacs-previous-pane () "Go to the pane before this one." (interactive) (other-window -1))
(defun eemacs-close-window ()
  "Close this workspace; the last one closes eemacs (asking about unsaved files)."
  (interactive)
  (if (cdr (funcall tab-bar-tabs-function)) (tab-close) (call-interactively #'eemacs-quit)))
(defun eemacs-definition-beside ()
  "Go to the definition in a pane beside this one."
  (interactive)
  (eemacs--out-of-panel)
  (select-window (split-window-right))
  (eemacs-go-to-definition))
(defun eemacs-switch-branch ()
  "Switch to another git branch, or start a new one: type its name."
  (interactive)
  (let ((root (eemacs--git-top)))
    (if (not root) (message "This folder isn't in version control")
      (let* ((all (eemacs--git-lines-in root "branch" "--sort=-committerdate" "--format=%(refname:short)"))
             (completion-styles '(basic substring)) (completion-ignore-case t)
             (to (string-trim
                  (completing-read "Switch to branch (a new name starts one): "
                                   (lambda (s p a)
                                     (if (eq a 'metadata) '(metadata (category . choice) (display-sort-function . identity))
                                       (complete-with-action a all s p)))))))
        (cond ((string-empty-p to))
              ((member to all) (eemacs--git-run root (format "Switching to %s…" to) (format "On %s" to) "switch" to))
              ((string-match-p "[][ ~^:?*\\]\\|\\.\\.\\|\\`[-/]\\|/\\'" to) (message "A branch can't be named %s" to))
              (t (eemacs--git-run root (format "Starting %s…" to) (format "On %s, a new branch" to) "switch" "-c" to)))))))

(provide 'eemacs-panes)
;;; eemacs-panes.el ends here
