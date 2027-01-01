;;; eemacs-session.el --- the files that were open, the next time  -*- lexical-binding: t -*-

;;; ── The files that were open, the next time ─────────────────────────────

(require 'cl-lib)
(require 'seq)

(defcustom eemacs-restore-session t
  "Open a folder with the files that were open in it last time."
  :type 'boolean :group 'eemacs)
(defvar eemacs--session-root nil "The folder this window works in.")
(defvar eemacs--session-file nil "Where sessions are kept, or nil (nothing is read or written).")
(defvar eemacs--session-written nil)

(defun eemacs--session-now ()
  "(CURRENT (FILE . POINT)...): the files with a tab, in order, and the one in front."
  (let* ((sel (eemacs--pane)) seen files)
    (dolist (w (eemacs--panes))
      (dolist (b (eemacs--pane-tabs w))
        (when-let* ((f (buffer-file-name b)) ((not (member f seen))) ((not (buffer-local-value 'eemacs--preview b))))
          (push f seen)
          (push (cons f (let ((bw (get-buffer-window b))) (if bw (window-point bw) (with-current-buffer b (point))))) files))))
    (cons (and sel (buffer-file-name (window-buffer sel))) (nreverse files))))

(defun eemacs--session-save ()
  "Remember what is open in this folder."
  (when (and eemacs-beginner eemacs--session-file eemacs--session-root)
    (let ((now (cons eemacs--session-root (eemacs--session-now))))
      (unless (equal now eemacs--session-written)
        (setq eemacs--session-written now)
        (ignore-errors
          (let* ((all (and (file-exists-p eemacs--session-file)
                           (with-temp-buffer (insert-file-contents eemacs--session-file) (read (current-buffer)))))
                 (all (cons now (seq-remove (lambda (e) (equal (car-safe e) (car now))) all)))
                 (inhibit-message t) (print-length nil) (print-level nil))
            (write-region (prin1-to-string (seq-take all 40)) nil eemacs--session-file nil 'silent)))))))
(add-hook 'kill-emacs-hook #'eemacs--session-save)
(run-with-idle-timer 10 t #'eemacs--session-save)   ; a crash loses ten seconds of it

(defun eemacs--session-restore (config-dir)
  "Open what was open in this folder last time; nil if there is nothing to.
The file in front comes now, the others one at a time once the window is up."
  (setq eemacs--session-file (and (not (string-match-p "eemacs-no-config" config-dir)) (expand-file-name "sessions" config-dir)))
  (when-let* ((eemacs-restore-session) (eemacs-beginner) (eemacs--session-file) (eemacs--session-root)
              ((file-exists-p eemacs--session-file))
              (all (ignore-errors (with-temp-buffer (insert-file-contents eemacs--session-file) (read (current-buffer)))))
              (mine (cdr (assoc eemacs--session-root all)))
              (files (seq-filter (lambda (f) (and (stringp (car-safe f)) (file-regular-p (car f)))) (cdr mine))))
    (let* ((front (or (assoc (car mine) files) (car files))) (rest (remq front files))
           (place (lambda (f) (goto-char (min (point-max) (max (point-min) (if (integerp (cdr f)) (cdr f) 1))))))
           (order (lambda ()   ; the tabs as they were
                    (when-let* ((w (eemacs--pane)))
                      (set-window-parameter w 'eemacs-tabs (delq nil (mapcar (lambda (f) (find-buffer-visiting (car f))) files)))))))
      ;; (nothing can be asked before there is a window: one with a question isn't opened by itself)
      (condition-case nil (let ((inhibit-interaction t)) (find-file (car front)) (funcall place front)) (error nil))
      (setq eemacs--session-written (cons eemacs--session-root (eemacs--session-now)))
      (letrec ((next (lambda ()
                       (if (null rest) (funcall order)
                         (let ((f (pop rest)) (inhibit-message t))
                           (ignore-errors (let ((inhibit-interaction t)) (with-current-buffer (find-file-noselect (car f) t) (funcall place f))))
                           (funcall order)
                           (run-with-timer 0.02 nil next))))))
        (when rest (run-with-timer 0.05 nil next)))
      t)))

(provide 'eemacs-session)
;;; eemacs-session.el ends here
