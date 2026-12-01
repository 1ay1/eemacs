;;; eemacs-init.el --- run init.el, and say what it set  -*- lexical-binding: t -*-

;; eemacs runs the user's init.el in elispp and asks this file what came of
;; it.  init.el is evaluated one top-level form at a time, as `load' would,
;; so each variable a setting stands for is recorded with the line of the
;; form that set it — even when the setting happens inside a function, a
;; `use-package' block or a file init.el loads.  Like Emacs, the first error
;; stops the file; the forms before it keep their effect.
;;
;; Startup must never stall, so while init.el runs nothing may ask a
;; question (there is no one to answer it yet) or reach for the network.

(defvar eemacs--watched nil "Symbols whose settings eemacs offers.")
(defvar eemacs--sets nil "(SYMBOL VALUE-AS-LISP LINE) for each set, newest first.")
(defvar eemacs--line 0 "Line of the top-level init.el form being evaluated.")

(defun eemacs--lisp-of (value)
  "VALUE as one would write it in init.el: \\='relative, t, 80, \"x\"."
  (let ((print-escape-newlines t) (print-length nil) (print-level nil))
    (if (and value (symbolp value) (not (eq value t)) (not (keywordp value)))
        (concat "'" (symbol-name value))
      (prin1-to-string value))))

(defun eemacs--definition-p ()
  "Non-nil while a variable is being defined rather than set.
A `defcustom' or `define-minor-mode' (in Emacs's libraries or a package)
gives its variable the default; that's not init.el choosing anything."
  (catch 'found
    (mapbacktrace (lambda (_evald fn _args _flags)
                    (when (memq fn '(custom-declare-variable defvar defconst))
                      (throw 'found t))))
    nil))

(defun eemacs--watch (symbol newval operation _where)
  (when (and (eq operation 'set) (not (eemacs--definition-p)))
    (push (list symbol (eemacs--lisp-of newval) eemacs--line) eemacs--sets)))

(defun eemacs--load-theme (orig theme &optional _no-confirm no-enable)
  "Around `load-theme' while init.el runs: record THEME, and load it
without asking (no one can answer yet).  A theme with no file on
`custom-theme-load-path' is one only a frontend draws (the terminal's
themes): it is recorded and enabled by name for the frontend to apply."
  (push (list 'load-theme (eemacs--lisp-of theme) eemacs--line) eemacs--sets)
  (if (locate-file (concat (symbol-name theme) "-theme.el") (custom-theme--load-path) '("" "c"))
      (funcall orig theme t no-enable)
    (setq custom-enabled-themes (cons theme (delq theme custom-enabled-themes)))
    t))

(defun eemacs--no-question (&rest _)
  (error "init.el asked a question while starting up, and eemacs cannot answer one yet"))

(defun eemacs--no-network (&rest args)
  (message "eemacs: packages are not installed from init.el yet (skipped %S)" (car args))
  nil)

(defconst eemacs--questions
  '(read-from-minibuffer read-string read-passwd read-number completing-read
    read-event read-char read-char-exclusive read-key y-or-n-p yes-or-no-p))
(defconst eemacs--network
  '(package-refresh-contents package-install package-vc-install package-upgrade-all))

(defun eemacs--guard (on)
  "Put the startup guards ON (or take them off)."
  (dolist (f eemacs--questions)
    (if on (advice-add f :override #'eemacs--no-question) (advice-remove f #'eemacs--no-question)))
  (dolist (f eemacs--network)
    (if on (advice-add f :override #'eemacs--no-network) (advice-remove f #'eemacs--no-network)))
  (if on (advice-add 'load-theme :around #'eemacs--load-theme)
    (advice-remove 'load-theme #'eemacs--load-theme)))

(defun eemacs--eval-file (file)
  "Evaluate FILE's top-level forms in order, as `load' would.
Stops at the first error, returning (LINE . MESSAGE); nil if all ran."
  (let ((source (with-temp-buffer
                  (insert-file-contents file)
                  (buffer-string))))
    (with-temp-buffer
      (set-syntax-table emacs-lisp-mode-syntax-table)
      (insert source)
      (goto-char (point-min))
      (catch 'stop
        (while t
          (forward-comment (buffer-size))
          (when (eobp) (throw 'stop nil))
          (setq eemacs--line (line-number-at-pos))
          (let ((form (condition-case err
                          (read (current-buffer))
                        (error (throw 'stop (cons eemacs--line (error-message-string err)))))))
            ;; the form may switch buffers; come back to the source after it
            (condition-case err
                (save-current-buffer (eval form t))
              (error (throw 'stop (cons eemacs--line (error-message-string err)))))))))))

(defun eemacs-run-init (file symbols)
  "Evaluate FILE, recording sets of SYMBOLS.
Returns a string: one \"SYMBOL\\x1fLINE\\x1fVALUE\" record per line for
each symbol's last set, then, if the file stopped early, a last record
\"\\x1eLINE\\x1fMESSAGE\"."
  (setq eemacs--sets nil eemacs--line 0)
  (dolist (s eemacs--watched) (remove-variable-watcher s #'eemacs--watch))
  (setq eemacs--watched symbols)
  (dolist (s symbols) (add-variable-watcher s #'eemacs--watch))
  (let ((failure nil)
        (load-file-name file) (load-true-file-name file) (user-init-file file)
        (user-emacs-directory (file-name-as-directory (file-name-directory file)))
        (standard-output (get-buffer-create " *eemacs-init-output*")))
    (eemacs--guard t)
    (unwind-protect
        (setq failure (eemacs--eval-file file))
      (eemacs--guard nil)
      (dolist (s symbols) (remove-variable-watcher s #'eemacs--watch))
      (setq eemacs--watched nil))
    (let ((seen nil) (out ""))
      (dolist (r eemacs--sets)               ; newest first: the first seen wins
        (unless (memq (car r) seen)
          (push (car r) seen)
          (setq out (concat out (symbol-name (car r)) "\x1f" (number-to-string (nth 2 r))
                            "\x1f" (nth 1 r) "\n"))))
      (when failure
        (setq out (concat out "\x1e" (number-to-string (car failure)) "\x1f"
                          (replace-regexp-in-string "\n" " " (cdr failure)) "\n")))
      out)))

(provide 'eemacs-init)
;;; eemacs-init.el ends here
