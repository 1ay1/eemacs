;;; eemacs-at-hand.el --- what opening code needs, in the startup snapshot  -*- lexical-binding: t -*-

;; The first file of a language waited while Emacs read its mode, the project
;; and version control code and eglot from disk: between the click and the file,
;; and again just after it, when keys are typed.  Loaded here, once, they are in
;; the snapshot every start is restored from.
;;
;; What one of them learns of the computer or the user's folder as it loads is
;; asked again at each start (`eemacs--at-hand-anew'): the snapshot was made on
;; another day.

(require 'cl-lib)
(require 'seq)

(defvar eemacs--at-hand nil "The features this file loaded.")
(defvar eemacs--at-hand-asked nil
  "(VARIABLE FORM . VALUE): what depends on the computer or the user's folder, and the value it was given.")
(defvar package-activated-list)
(declare-function eemacs-complete--jargon-name-p "eemacs-complete")

(defun eemacs--at-hand-anew ()
  "Ask again what was asked as the snapshot was made, but for what has been set since."
  (dolist (a eemacs--at-hand-asked)
    (when (and (boundp (car a)) (equal (default-value (car a)) (cddr a)))
      (with-demoted-errors "At hand: %S"
        (let ((v (eval (cadr a) t)))
          (set-default (car a) v)
          (setcdr (cdr a) v))))))

(defun eemacs--at-hand-note (files)
  "Remember the variables of FILES (of `load-history') to ask again."
  (let (out)
    (dolist (f files)
      (dolist (v (cdr f))
        (when-let* (((symbolp v)) ((boundp v)) (form (car (get v 'standard-value)))
                    ((string-match-p "executable-find\\|user-emacs-\\(?:dir\\|file\\)\\|getenv\\|system-name\\|temporary-file\\|file-exists\\|file-directory-p"
                                     (format "%S" form))))
          (push (cons v (cons form (default-value v))) out))))
    (when (boundp 'js-js-tmpdir) (push (cons 'js-js-tmpdir (cons '(locate-user-emacs-file "js/js") js-js-tmpdir)) out))
    (setq eemacs--at-hand-asked out)))

(defun eemacs--at-hand-newer (&optional installed)
  "An installed package of a library loaded here is the one its user wants: it is loaded over it.
\(Its autoloads alone wouldn't do: they leave a function alone that is there.)
INSTALLED are the packages made loadable; nil, package.el's own list."
  (when-let* ((installed (or installed (bound-and-true-p package-activated-list)))
              (newer (seq-filter (lambda (f) (memq f installed)) eemacs--at-hand)))
    (setq eemacs--at-hand (seq-difference eemacs--at-hand newer #'eq) features (seq-difference features newer #'eq))
    (dolist (f newer)
      (condition-case err (require f)
        (error (message "eemacs: %s, installed, doesn't load: %s" f (error-message-string err)))))))

(unless (getenv "EEMACS_NOT_AT_HAND")
  (let ((before features) (files load-history) (inhibit-message t))
    (dolist (f '(project vc vc-git vc-dir jsonrpc flymake eglot treesit c-ts-mode cc-mode python typescript-ts-mode js json-ts-mode
                 ;; what every start with a custom.el of ours reads
                 cl-extra cus-load cus-start display-fill-column-indicator hl-line tab-line which-key delsel elec-pair
                 recentf autorevert time-date))
      (condition-case err (require f nil t)
        (error (message "eemacs: %s isn't at hand: %s" f (error-message-string err)))))
    (setq eemacs--at-hand (seq-difference features before #'eq))
    (eemacs--at-hand-note (seq-remove (lambda (f) (memq f files)) load-history)))
  (mapatoms (lambda (s) (when (commandp s) (eemacs-complete--jargon-name-p (symbol-name s)))))   ; (the first palette)
  (add-hook 'eemacs--at-start-hook #'eemacs--at-hand-anew)
  (advice-add 'package-activate-all :after (lambda (&rest _) (eemacs--at-hand-newer)) '((name . eemacs-at-hand))))

(provide 'eemacs-at-hand)
;;; eemacs-at-hand.el ends here
