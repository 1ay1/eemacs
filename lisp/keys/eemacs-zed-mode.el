;;; eemacs-zed-mode.el --- Beginner mode itself, and the profile  -*- lexical-binding: t -*-

;;; The mode

(defvar eemacs--zed-saved nil "Values the mode changed, to put back.")

;; Off, `suggest-key-bindings' also drops the prompt's metadata: the palette
;; would no longer know it lists commands
(advice-add 'read-extended-command :around
            (lambda (f &rest args) (let ((suggest-key-bindings t)) (apply f args)))
            '((name . eemacs-palette)))

(defconst eemacs--zed-settings
  '((make-backup-files . nil) (create-lockfiles . nil) (use-short-answers . t)
    (tab-width . 4)
    ;; a `)' typed before a `)' goes over it, as in every editor. (Asking whether
    ;; that keeps the file balanced reads the file to both ends at each bracket.)
    (electric-pair-preserve-balance . nil)
    ;; (lisp/editor/ tidies the ends of lines and of the file on saving)
    ;; "Can't guess python-indent-offset, using defaults: 4"
    (python-indent-guess-indent-offset-verbose . nil)
    ;; "File x is large (46 MiB), really open? (y, n or l)": it opens in no time
    (large-file-warning-threshold . nil)
    ;; the pair is lit already; "Mismatched parentheses" was wrong in Python
    (blink-matching-paren . nil)
    ;; a bracket and its pair are lit with the cursor on either side of one,
    ;; as in every editor (GNU's: only before an opening, after a closing one)
    (show-paren-when-point-inside-paren . t)
    ;; quotes come in pairs, so nothing to keep from blinking; it parses at every key
    (jit-lock-antiblink-grace . nil)
    ;; Go to Symbol reads the file as it is, without a "*Rescan*" row
    (imenu-auto-rescan . t)
    ;; uses of a name: a list to pick from, as every other choice
    (xref-show-xrefs-function . eemacs--show-uses)
    (scroll-conservatively . 101) (shift-select-mode . t)
    ;; Page Up / Down take the cursor a screenful, and to the first / last line when there is less
    ;; than that left (Emacs's: the cursor stays where it is on the page, and the ends are an error)
    (scroll-error-top-bottom . t)
    (save-interprogram-paste-before-kill . t) (isearch-wrap-pause . no) (isearch-lazy-count . t)
    ;; Escape on a find bar with nothing typed closes it (Emacs's: a second, plain "Search:" prompt)
    (search-nonincremental-instead . nil)
    (lazy-highlight-initial-delay . 0)
    ;; the frontends mark a problem's line in the gutter: flymake's own
    ;; margin glyph (‼) beside it would be a second marker
    (flymake-indicator-type . nil)
    ;; documentation is the hover card's (and Ctrl+K Ctrl+I's); eldoc writing
    ;; "string-literal / M-x eglot-code-actions: ..." under the code is Lisp
    (eldoc-display-functions . nil)
    ;; "You can run the command ‘eemacs-save’ with C-s"
    (suggest-key-bindings . nil)
    ;; a quick fix is the gutter's bulb, not a "M-x ..." hint
    (eglot-code-action-indications . (margin))
    ;; documentation comes as the language server wrote it (Markdown): the
    ;; hover card draws its headings and colours its code
    (eglot-documentation-renderer . text-mode)
    ;; Quick Open is fuzzy, as Zed's: "g12h" finds sub/g12.h, best first
    ;; (Emacs 31's scored flex style), for file names only
    (completion-category-overrides . ((project-file (styles flex basic)) (file (styles basic partial-completion flex)))))
  "Variables the way other editors behave (no foo~ or .#foo files, y/n answers,
no recentering jumps while scrolling).")

(define-minor-mode eemacs-zed-mode
  "Beginner mode: the keys and behaviour of Zed and other modern editors."
  :global t
  (if eemacs-zed-mode
      (progn
        ;; on while already on: what's saved stays the user's own
        (unless eemacs--zed-saved
          (setq eemacs--zed-saved
                (append (mapcar (lambda (s) (cons (car s) (if (default-boundp (car s)) (default-value (car s))
                                                            'eemacs--unbound)))
                                eemacs--zed-settings)
                        (list (cons 'delete-selection-mode delete-selection-mode)
                              (cons 'electric-pair-mode electric-pair-mode)
                              (cons 'transient-mark-mode transient-mark-mode)))))
        (dolist (s eemacs--zed-settings) (set-default (car s) (cdr s)))
        (delete-selection-mode 1)
        (add-hook 'pre-command-hook #'eemacs--undo-pre -90)   ; before delete-selection's
        (add-hook 'post-command-hook #'eemacs--undo-post)
        (add-hook 'pre-command-hook #'eemacs--collapse-on-move)
        (add-hook 'post-command-hook #'eemacs-mc--post 50)
        (electric-pair-mode (if (and (boundp 'eemacs-auto-pairs) (not eemacs-auto-pairs)) -1 1))
        (transient-mark-mode 1))
    (remove-hook 'pre-command-hook #'eemacs--undo-pre)
    (remove-hook 'post-command-hook #'eemacs--undo-post)
    (remove-hook 'pre-command-hook #'eemacs--collapse-on-move)
    (remove-hook 'post-command-hook #'eemacs-mc--post)
    (dolist (b (buffer-list)) (with-current-buffer b (when eemacs-mc--cursors (eemacs-mc-clear))))
    (dolist (s eemacs--zed-saved)
      (pcase (car s)
        ((or 'delete-selection-mode 'electric-pair-mode 'transient-mark-mode)
         (funcall (car s) (if (cdr s) 1 -1)))
        ;; it had no value then: its library's own default now, if the library has come
        ;; since (its defcustom saw a value and left it, and nothing would bind it again);
        ;; else unbound, for the defcustom to come
        ((guard (eq (cdr s) 'eemacs--unbound))
         (if-let* ((std (get (car s) 'standard-value)))
             (condition-case nil (set-default (car s) (eval (car std) t)) (error (makunbound (car s))))
           (makunbound (car s))))
        (_ (set-default (car s) (cdr s)))))
    (setq eemacs--zed-saved nil)))

(defun eemacs-set-profile (profile platform)
  "PROFILE `beginner' (Zed's keys and behaviour) or `emacs' (Emacs's).
PLATFORM `mac' keeps Ctrl as the text keys and puts Zed's on Cmd."
  (setq eemacs-beginner (eq profile 'beginner))
  (when (boundp 'eemacs-profile) (set 'eemacs-profile profile))   ; (the window's own switch comes this way too)
  (eemacs-zed-mode (if eemacs-beginner 1 -1))
  (setq eemacs-zed-ctrl (and eemacs-beginner (not (eq platform 'mac)))))

(defgroup eemacs nil "The eemacs editor." :group 'environment)

(defcustom eemacs-auto-pairs t
  "Typing an opening bracket or quote adds the one that closes it."
  :type 'boolean :group 'eemacs)
(defcustom eemacs-auto-reload t
  "A file another program changed comes back into its unmodified buffer."
  :type 'boolean :group 'eemacs)
(defcustom eemacs-indent-size nil
  "Columns per level where a file doesn't say (nil: its language's usual)."
  :type '(choice (const nil) integer) :group 'eemacs)
(defcustom eemacs-indent-tabs nil
  "Indent with tab characters where a file doesn't say."
  :type 'boolean :group 'eemacs)

(defcustom eemacs-profile 'beginner
  "How eemacs talks to you: `beginner' (plain names, Zed's keys) or `emacs'."
  :type '(choice (const beginner) (const emacs)) :group 'eemacs)

(defun eemacs-toggle-emacs-mode ()
  "Turn Emacs Mode on or off, and keep it that way next time (custom.el)."
  (interactive)
  (let ((to (if eemacs-beginner 'emacs 'beginner)))
    (eemacs-set-profile to (if (eq system-type 'darwin) 'mac 'pc))
    (setq eemacs-profile to)
    (when custom-file
      (require 'cus-edit)
      ;; GNU refuses to save from "emacs -q"; custom.el was read, so it's safe
      (let ((user-init-file (or user-init-file custom-file)))
        (with-demoted-errors "Couldn't save the profile: %S"
          (customize-save-variable 'eemacs-profile to))))
    (message (if (eq to 'emacs)
                 "Emacs Mode on — Lisp names and C-x notation"
               "Emacs Mode off — plain names and familiar shortcuts"))))

(provide 'eemacs-zed-mode)
;;; eemacs-zed-mode.el ends here
