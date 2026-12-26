;;; eemacs-frame-loop.el --- the command loop the engine runs  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defun eemacs--command-loop ()
  "The top level: read and run commands until `kill-emacs'."
  (while t
    (condition-case err
        (catch 'top-level (recursive-edit))
      (quit nil)
      ;; an error that got past the command loop's own handler (one raised while an error was
      ;; being reported): said, and the editor goes on. Nothing a command does may end it.
      (error (ignore-errors
               (when (boundp 'eemacs--errors) (push (format "top level: %S" err) eemacs--errors))
               (message "%s" (error-message-string err)))))))

(provide 'eemacs-frame-loop)
;;; eemacs-frame-loop.el ends here
