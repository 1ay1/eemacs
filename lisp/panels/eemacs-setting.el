;;; eemacs-setting.el --- how the Settings page tells Lisp a choice  -*- lexical-binding: t -*-

;;; ── Settings ────────────────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)
(defvar term-buffer-maximum-size)

(defcustom eemacs-autosave nil
  "Save files by themselves: nil never, `focus' when eemacs stops being the
window in front, `delay' a second after you stop typing.  (They are saved as
they are: nothing is formatted or tidied behind your back.)"
  :type '(choice (const :tag "Off" nil) (const :tag "On focus change" focus) (const :tag "After a pause" delay))
  :group 'eemacs)
(defvar eemacs--autosaving nil)
(defun eemacs--autosave-all ()
  (let ((eemacs--autosaving t) (save-silently t) (inhibit-message t))
    (dolist (b (buffer-list))
      (with-current-buffer b
        (when (and buffer-file-name (buffer-modified-p) (not buffer-read-only)
                   (file-exists-p buffer-file-name) (verify-visited-file-modtime b))
          (ignore-errors (basic-save-buffer)))))))
(defun eemacs-autosave-focus-lost () (when (eq eemacs-autosave 'focus) (eemacs--autosave-all)))
(run-with-idle-timer 1 t (lambda () (when (and (eq eemacs-autosave 'delay) (not (active-minibuffer-window))) (eemacs--autosave-all))))
(dolist (f '(eemacs--tidy-before-save eemacs--format-before-save))
  (advice-add f :around (lambda (g &rest args) (unless eemacs--autosaving (apply g args))) '((name . eemacs-autosave))))

(defun eemacs--setting (symbol value)
  "The Settings page chose VALUE for SYMBOL."
  (funcall (or (get symbol 'custom-set) #'set-default) symbol value)
  (pcase symbol
    ('eemacs-auto-pairs (electric-pair-mode (if value 1 -1)))
    ('eemacs-vim (eemacs-vim--set value))
    ('eemacs-auto-reload (global-auto-revert-mode (if value 1 -1)))
    ((or 'eemacs-indent-size 'eemacs-indent-tabs)
     (when (fboundp 'eemacs--indent-like-file)
       (dolist (b (buffer-list)) (with-current-buffer b (eemacs--indent-like-file)))))
    ('eemacs-inline-hints (dolist (b (buffer-list)) (with-current-buffer b (eemacs--inline-hints))))
    ('eemacs-auto-install-servers   ; switched on: the files already open get theirs
     (when (and value (fboundp 'eemacs--maybe-eglot))
       (dolist (b (buffer-list)) (with-current-buffer b (when buffer-file-name (eemacs--maybe-eglot))))))
    ('eemacs-terminal-scrollback (setq term-buffer-maximum-size value))
    ('eemacs-terminal-height
     (setq eemacs--terminal-rows nil)   ; (a height it was dragged to before: this one now)
     (when-let* ((w (eemacs--terminal-window)))
       (ignore-errors (window-resize w (- (round (* value (frame-height))) (window-total-height w))))))))

(provide 'eemacs-setting)
;;; eemacs-setting.el ends here
