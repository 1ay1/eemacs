;;; eemacs-frame-clipboard.el --- the system clipboard  -*- lexical-binding: t -*-

;;; The system clipboard, the way a window-system Emacs has one: a kill
;;; is offered to the frontend (it writes the OS clipboard); text another
;;; app copied is handed to us when the window gains focus, and `yank'
;;; picks it up through `interprogram-paste-function'.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--clipboard-out nil "Text killed here, not yet given to the OS.")
(defvar eemacs--clipboard-seq 0 "Bumped on each kill, so the frontend copies it once.")
(defvar eemacs--clipboard-in nil "What another app put on the clipboard, if newer than our kills.")

(defun eemacs--select-text (text)
  (setq eemacs--clipboard-out text
        eemacs--clipboard-seq (1+ eemacs--clipboard-seq)
        eemacs--clipboard-in nil))

(defun eemacs--selection-value ()
  (prog1 eemacs--clipboard-in (setq eemacs--clipboard-in nil)))

(defun eemacs-clipboard-changed (text)
  "The frontend: the OS clipboard holds TEXT (the window gained focus)."
  (unless (or (equal text "") (equal text eemacs--clipboard-out) (equal text (car kill-ring)))
    (setq eemacs--clipboard-in text)))

(setq interprogram-cut-function #'eemacs--select-text
      interprogram-paste-function #'eemacs--selection-value)

(provide 'eemacs-frame-clipboard)
;;; eemacs-frame-clipboard.el ends here
