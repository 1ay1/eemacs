;;; eemacs-startup.el --- starting up: init files, the first buffer, what was open  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defun eemacs--run-startup-hook (hook)
  "Run HOOK as GNU's startup does, but an error in one function is a
message, not a dead startup; nothing in it may ask a question."
  (when (fboundp 'eemacs--guard) (eemacs--guard t))
  (unwind-protect
      (condition-case err (run-hooks hook)
        (error (message "Error in %s (%s): %s" hook (car err) (error-message-string err))))
    (when (fboundp 'eemacs--guard) (eemacs--guard nil))))

(defun eemacs--before-init (args)
  "Before init.el, as GNU's `command-line' leaves things: ARGS (the files
and folders asked for) in `command-line-args', and `after-init-time' nil
until init.el is done (packages test it to tell init time from later)."
  (setq command-line-args (cons "eemacs" args)
        after-init-time nil))

(defun eemacs-open-init-file ()
  "Visit your init file: the one that ran at startup (your GNU Emacs
init.el when eemacs loaded it), else eemacs's own init.el beside custom.el."
  (interactive)
  (when (active-minibuffer-window) (abort-minibuffers))
  (find-file (or (and user-init-file (file-exists-p user-init-file) user-init-file)
                 (and custom-file (expand-file-name "init.el" (file-name-directory custom-file)))
                 (locate-user-emacs-file "init.el"))))

(declare-function eemacs--at-hand-anew "eemacs-at-hand")
(defun eemacs--gnu-pre-init (init-file)
  "Before a GNU Emacs INIT-FILE (~/.emacs.d/init.el), as GNU's startup does:
`user-emacs-directory' is its directory (where its elpa/ lives),
early-init.el beside it loads, then installed packages activate unless
early-init.el turned `package-enable-at-startup' off."
  (let ((dir (file-name-directory init-file)))
    ;; ~/.emacs and ~/.emacs.el keep ~/.emacs.d/ as GNU does
    (unless (string-match-p "/\\.emacs\\(\\.el\\)?\\'" init-file)
      (setq user-emacs-directory (file-name-as-directory dir))
      (eemacs--at-hand-anew))
    (setq package-user-dir (expand-file-name "elpa" user-emacs-directory))
    (let ((early (expand-file-name "early-init.el" user-emacs-directory)))
      (when (file-readable-p early)
        (setq early-init-file early)
        (with-demoted-errors "early-init.el: %S" (load early nil t t))))
    (when (bound-and-true-p package-enable-at-startup)
      (require 'package)
      (with-demoted-errors "package-activate-all: %S" (package-activate-all)))))

(defun eemacs-open-init-line (line)
  "Visit the init file at LINE: where Settings says a setting is made."
  (eemacs-open-init-file)
  (goto-char (point-min))
  (forward-line (max 0 (1- line))))

(defun eemacs--after-init ()
  "After init.el, before the command line's files: `after-init-hook'."
  (setq after-init-time (current-time))
  (eemacs--run-startup-hook 'after-init-hook))

(defun eemacs--reread-pictures (tries)
  "Visit again the pictures that opened as text, once images can be drawn.
The window says so only some moments after it opens; a terminal never does."
  (when-let* ((as-text (seq-filter (lambda (b)
                                     (and (buffer-file-name b) (eq (buffer-local-value 'major-mode b) 'fundamental-mode)
                                          (not (buffer-modified-p b))
                                          (eq (assoc-default (buffer-file-name b) auto-mode-alist #'string-match-p) 'image-mode)))
                                   (buffer-list))))
    (cond ((eemacs--images-p)
           (dolist (b as-text) (with-current-buffer b (ignore-errors (revert-buffer t t))))
           (message nil))
          ((> tries 0) (run-with-timer 0.05 nil #'eemacs--reread-pictures (1- tries))))))

(defun eemacs--initial-buffer ()
  "`initial-buffer-choice' as GNU's `command-line-1' reads it: a file, a
function returning a buffer, or t for *scratch*; nil if unset or broken."
  (condition-case err
      (let ((b (cond ((stringp initial-buffer-choice) (find-file-noselect initial-buffer-choice))
                     ((functionp initial-buffer-choice) (funcall initial-buffer-choice))
                     ((eq initial-buffer-choice t) (get-scratch-buffer-create)))))
        (and (buffer-live-p b) b))
    (error (message "initial-buffer-choice: %s" (error-message-string err)) nil)))

(defvar recentf-list)
(defvar recentf-save-file-coding-system)
(defvar eemacs--recentf-saved nil "The recent files as last read or written.")
(defun eemacs--recentf-save (f &rest args)
  "Around `recentf-save-list', which runs as the editor quits: nothing is
written when nothing changed, and what is written is written as the file
says it is.  Left to itself the first write of a session asks every coding
system whether it could write the text, which reads every character set:
most of the time quitting took."
  (unless (equal recentf-list eemacs--recentf-saved)
    (let ((coding-system-for-write recentf-save-file-coding-system))
      (apply f args))
    (setq eemacs--recentf-saved (copy-sequence recentf-list))))

(defun eemacs--scratch-setup ()
  "*scratch* as GNU's startup leaves it: in `initial-major-mode', saying what it is for."
  (when-let* ((b (get-buffer "*scratch*")))
    (with-current-buffer b
      (when (eq major-mode 'fundamental-mode) (ignore-errors (funcall initial-major-mode)))
      (when (and initial-scratch-message (zerop (buffer-size)))
        (insert (substitute-command-keys initial-scratch-message))
        (set-buffer-modified-p nil)))))

(defun eemacs-start (config-dir welcome)
  "At launch: remember recent files in CONFIG-DIR; with WELCOME and no
file open, show the start page (a beginner's first sight; Emacs users
get *scratch*, as Emacs gives them).
Then, as GNU's startup ends: `initial-buffer-choice' (which wins over the
start page), `emacs-startup-hook' and `window-setup-hook' (dashboard and
friends show themselves from there)."
  (require 'recentf)
  (setq recentf-save-file (expand-file-name "recent" config-dir)
        recentf-max-saved-items 30
        recentf-exclude '("/\\.git/")   ; (what git asks to have written isn't a file to come back to)
        recentf-auto-cleanup 'never)
  (let ((inhibit-message t)) (recentf-mode 1))   ; no "Loading .../recent...done"
  (setq eemacs--recentf-saved (copy-sequence recentf-list))
  (advice-add 'recentf-save-list :around #'eemacs--recentf-save)
  ;; a file changed on disk (a git checkout, a formatter, another editor)
  ;; comes back into its unmodified buffer, as every modern editor does
  (setq auto-revert-verbose nil
        global-auto-revert-non-file-buffers nil)
  (global-auto-revert-mode (if (and (boundp 'eemacs-auto-reload) (not eemacs-auto-reload)) -1 1))
  (when (fboundp 'eemacs-search-project)
    (global-set-key (kbd "s-F") #'eemacs-search-project))
  ;; a picture given on the command line was read before the frame could show one,
  ;; and came out as its bytes, to be typed into: read again, now that it can
  (eemacs--reread-pictures 40)
  (let ((chosen (eemacs--initial-buffer)))
    (cond (chosen (switch-to-buffer chosen))
          ;; the files that were open here last time, as other editors do
          ((and welcome (null (eemacs--file-buffers)) (fboundp 'eemacs--session-restore)
                (eemacs--session-restore config-dir)))
          ((and welcome (null (eemacs--file-buffers)))
           (eemacs-welcome))))
  ;; what was typed and not saved when the last one died
  (when (fboundp 'eemacs--unsaved-start) (eemacs--unsaved-start config-dir))
  (eemacs--run-startup-hook 'emacs-startup-hook)
  (eemacs--run-startup-hook 'window-setup-hook)
  ;; (once the first frame is out: its mode is Lisp to load, and nobody is looking at it yet)
  (run-with-idle-timer 0.2 nil #'eemacs--scratch-setup)
  ;; packages init.el asked for: installed now, in another process
  (when (fboundp 'eemacs-install-queued) (eemacs-install-queued))
  ;; a package custom.el/init.el turned on loads with "Loading X...done";
  ;; GNU's startup message covers it, here it just goes (errors stay)
  (let ((cur (current-message)))
    (when (and cur (string-match-p "\\`Loading .*\\(done\\|\\.\\.\\.\\)\\'" cur))
      (message nil))))

(defun eemacs--recent ()
  "Recent files for the start page, newest first (open ones too)."
  (and (bound-and-true-p recentf-mode)
       (let ((n 0) out)
         (dolist (f recentf-list)
           (when (< n 8) (push f out) (setq n (1+ n))))
         (nreverse out))))

(defun eemacs-workspace (op &optional index)
  "A click in the workspace tab bar: OP is `select', `close' or `new'
(INDEX is 0-based), done by `tab-bar', which keeps each tab's windows."
  (eemacs--leave-prompt
    (pcase op
      ('select (tab-bar-select-tab (1+ index)))
      ('close (tab-bar-close-tab (1+ index)))
      ('new (tab-bar-new-tab)))))

(provide 'eemacs-startup)
;;; eemacs-startup.el ends here
