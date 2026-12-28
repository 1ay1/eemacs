;;; eemacs-frame-chrome.el --- clicks on the chrome: tabs, the mode line, breadcrumbs  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defun eemacs--pane-settle (w &optional next)
  "Pane W lost the tab it showed: show NEXT, or its last tab; without any
the pane closes, and the last pane shows the start page."
  (when (window-live-p w)
    (let ((tabs (eemacs--pane-tabs w)))
      (cond ((or (and next (memq next tabs)) tabs)
             (with-selected-window w (switch-to-buffer (if (memq next tabs) next (car (last tabs))) t t)))
            ((cdr (eemacs--panes)) (delete-window w))
            (t (with-selected-window w (eemacs-welcome)))))))

(defun eemacs--tab-beside (tabs buffer)
  "The tab to show when BUFFER's closes: the one after it, else the one before."
  (let ((i (seq-position tabs buffer)))
    (and i (or (nth (1+ i) tabs) (and (> i 0) (nth (1- i) tabs))))))

(defun eemacs--pane-close (w buffer)
  "Close BUFFER's tab in pane W.  The file itself closes with its last tab
\(asking first if that would lose text).  Returns nil if the user said no."
  (if (not (and eemacs-beginner (window-live-p w))) (eemacs--close-buffer buffer)
    (let ((next (eemacs--tab-beside (eemacs--pane-tabs w) buffer))
          (elsewhere (seq-some (lambda (o) (and (not (eq o w)) (memq buffer (eemacs--pane-list o)))) (eemacs--panes))))
      (if (not elsewhere) (eemacs--close-buffer buffer (list (cons w next)))
        (set-window-parameter w 'eemacs-tabs (delq buffer (eemacs--pane-list w)))
        (when (eq (window-buffer w) buffer) (eemacs--pane-settle w next))
        t))))

(defun eemacs--close-buffer (buffer &optional nexts)
  "Kill BUFFER, asking first if that would lose text.  Every pane that
showed it gets the tab beside it (NEXTS: (WINDOW . BUFFER) says which); a
pane left with none closes, the last one shows the start page.  Returns
nil if the user said no."
  (let* ((buffer (get-buffer buffer))
         (windows (and buffer (seq-remove (lambda (w) (window-parameter w 'window-side)) (get-buffer-window-list buffer nil t))))
         (nexts (append nexts
                        (mapcar (lambda (w) (cons w (eemacs--tab-beside (if eemacs-beginner (eemacs--pane-tabs w) (eemacs--file-buffers)) buffer)))
                                windows))))
    (when (and buffer (kill-buffer buffer))   ; asks (`eemacs--kill-query')
      (dolist (w windows)
        (if eemacs-beginner (eemacs--pane-settle w (cdr (assq w nexts)))
          (let ((next (cdr (assq w nexts))))
            (when (and (window-live-p w) (buffer-live-p next)) (with-selected-window w (switch-to-buffer next t t))))))
      t)))

(defun eemacs-tab-click (id name &optional close)
  "A click on NAME's tab in window ID: show it there; with CLOSE, the
tab's close button."
  (eemacs--leave-prompt
    (let ((w (eemacs--window id)) (b (get-buffer name)))
      (when b
        (if close
            (cond ((eemacs-terminal-p b) (eemacs--terminal-close b))   ; ends that shell
                  ((and w (window-parameter w 'window-side)) (delete-window w))
                  (w (eemacs--pane-close w b))
                  (t (eemacs--close-buffer b)))
          (when w (select-window w))
          (if (and w (window-parameter w 'window-side) (eemacs-terminal-p b)) (eemacs--terminal-show w b) (switch-to-buffer b)))))))

(defun eemacs-mode-line-click (id segment)
  "A click on SEGMENT (a symbol) of window ID's mode line, as Emacs's own
mode line does it: the buffer name switches buffers, the mode describes
itself, the branch opens version control, the coding system explains.
A beginner's opens the matching picker (`eemacs-status-click')."
  (eemacs--leave-prompt
    (let ((w (eemacs--window id)))
      (when w (select-window w))
      (pcase segment
        ((guard (and eemacs-beginner (eemacs-status-click segment))))
        ('buffer (call-interactively #'switch-to-buffer))
        ('major_mode (describe-mode))
        ('minor_modes (describe-mode))
        ('vc (if (fboundp 'magit-status) (call-interactively 'magit-status)
               (vc-dir (or (and (project-current) (project-root (project-current))) default-directory))))
        ('encoding (describe-current-coding-system))
        ('position (call-interactively #'goto-line))
        ('problems (call-interactively #'flymake-show-buffer-diagnostics))
        ('state (cond (buffer-read-only (message "%s is read-only" (buffer-name)))
                      ((buffer-modified-p) (eemacs-save))
                      (t (message "All changes saved"))))))))

(defun eemacs-crumb-click (id dir)
  "A click on a folder in window ID's breadcrumb: DIR in Dired; with DIR
nil (the file's own crumb), jump to a definition in it (imenu)."
  (eemacs--leave-prompt
    (let ((w (eemacs--window id)))
      (when w (select-window w))
      (if dir
          ;; a beginner picks one of the folder's files from a list (Dired is `ls -l', and a mode of its own)
          (if (bound-and-true-p eemacs-beginner)
              (let ((default-directory (file-name-as-directory dir))) (call-interactively #'find-file))
            (dired dir))
        (condition-case nil (call-interactively #'imenu)
          (imenu-unavailable (message "Nothing to jump to in %s" (buffer-name))))))))

(provide 'eemacs-frame-chrome)
;;; eemacs-frame-chrome.el ends here
