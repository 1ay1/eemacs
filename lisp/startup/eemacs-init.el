;;; eemacs-init.el --- run init.el as Emacs would, and install what it asks for  -*- lexical-binding: t -*-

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
(require 'cl-lib)
(require 'seq)
(when (fboundp 'eemacs--seq-install) (eemacs--seq-install))   ; seq.el's searches without a throw each
(require 'subr-x)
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

(defvar eemacs--install-queue nil
  "Packages init.el asked to install while starting up, oldest first.")

(defun eemacs--no-network (&rest args)
  "While init.el runs: a `package-install' of a missing package is queued
for `eemacs-install-queued' (after startup, in another process); the
rest of the network (refreshing archives, upgrades) waits for it too."
  (let ((pkg (car args)))
    (when (and (symbolp pkg) pkg
               (not (and (fboundp 'package-installed-p) (package-installed-p pkg))))
      (unless (memq pkg eemacs--install-queue)
        (setq eemacs--install-queue (append eemacs--install-queue (list pkg))))))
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
  (setq eemacs--sets nil eemacs--line 0 eemacs--init-file file
        user-init-file file)   ; GNU leaves it set: M-x find-user-init-file, packages
  (dolist (s eemacs--watched) (remove-variable-watcher s #'eemacs--watch))
  (setq eemacs--watched symbols)
  (dolist (s symbols) (add-variable-watcher s #'eemacs--watch))
  (let ((failure nil)
        (load-file-name file) (load-true-file-name file)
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

;;; Installing what init.el asked for.  GNU's package-install downloads
;;; while startup waits; here startup never waits: the packages install in
;;; a child process (this program with --batch-eval, set by the frontend in
;;; `eemacs--installer'), then they are activated and init.el runs again so
;;; their `use-package' blocks take effect, as on the next launch in GNU.

(defvar eemacs--installer nil
  "(PROGRAM ARGS...) that evaluates the Lisp form given after ARGS in a
fresh process, or nil if this host can't start one.")
(defvar eemacs--init-file nil "The init.el last run by `eemacs-run-init'.")
(defvar eemacs--install-process nil)

(defun eemacs--install-form (pkgs)
  "The child's work: install PKGS into this `package-user-dir'."
  `(progn
     (require 'package)
     (setq package-user-dir ,package-user-dir
           package-archives ',package-archives
           package-check-signature ',(bound-and-true-p package-check-signature))
     (package-initialize)
     (package-refresh-contents)
     (let (failed)
       (dolist (p ',pkgs)
         (condition-case err (package-install p)
           (error (push (format "%s: %s" p (error-message-string err)) failed))))
       (when failed (error "%s" (mapconcat #'identity (nreverse failed) "; "))))))

(defun eemacs-install-queued ()
  "Install the packages init.el asked for while starting up, without
holding up the editor; then load them and run init.el again."
  (interactive)
  (let ((pkgs eemacs--install-queue))
    (cond
     ((null pkgs) nil)
     ((process-live-p eemacs--install-process) nil)
     ((null eemacs--installer)
      (message "eemacs: can't install %s here (no installer)" (mapconcat #'symbol-name pkgs ", ")))
     (t
      (setq eemacs--install-queue nil)
      (message "Installing %s…" (mapconcat #'symbol-name pkgs ", "))
      (let ((out (generate-new-buffer " *eemacs-install*")))
        (setq eemacs--install-process
              (make-process
               :name "eemacs-install" :buffer out :noquery t :connection-type 'pipe
               :command (append eemacs--installer
                                (list (let ((print-length nil) (print-level nil))
                                        (prin1-to-string (eemacs--install-form pkgs)))))
               :sentinel (lambda (proc _event)
                           (unless (process-live-p proc)
                             (eemacs--installed pkgs (process-exit-status proc)
                                                (with-current-buffer (process-buffer proc) (buffer-string)))
                             (kill-buffer (process-buffer proc)))))))))))

(defun eemacs--installed (pkgs status output)
  "The installer for PKGS ended with STATUS: activate what it installed and
run init.el again, or say why it failed."
  (package-initialize)   ; reads package-user-dir again: the new packages activate
  (let ((missing (cl-remove-if #'package-installed-p pkgs)))
    (if (and (= status 0) (null missing))
        (let ((failure (and eemacs--init-file (file-readable-p eemacs--init-file)
                            (let ((user-init-file eemacs--init-file))
                              (eemacs--guard t)
                              (unwind-protect (eemacs--eval-file eemacs--init-file)
                                (eemacs--guard nil))))))
          (if failure
              (message "Installed %s; init.el line %d: %s" (mapconcat #'symbol-name pkgs ", ")
                       (car failure) (cdr failure))
            (message "Installed %s" (mapconcat #'symbol-name pkgs ", "))))
      (message "Couldn't install %s: %s" (mapconcat #'symbol-name (or missing pkgs) ", ")
               (string-trim (or (car (last (split-string output "\n" t))) ""))))))

(provide 'eemacs-init)
;;; eemacs-init.el ends here
