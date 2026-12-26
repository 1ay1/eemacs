;;; eemacs-frame-customize.el --- Customize groups as a Settings tab  -*- lexical-binding: t -*-

;;; Settings from Customize.  The Settings page's Packages tab shows one
;;; Customize group's options as Lisp defines them (defcustom :type), and
;;; sets them with `customize-set-variable', so :set functions run.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--custom-group nil "The group the Settings page shows (nil: the first offered).")
(defvar eemacs--custom-tick 0 "Bumped whenever the page's content may have changed.")
(defvar eemacs--custom-reported -1 "The tick last sent to the frontend.")
(defvar eemacs--custom-page nil)

(defconst eemacs--custom-common-groups
  '(editing-basics fill indent killing paren-showing whitespace display-line-numbers
    isearch completion eglot flymake eldoc project vc dired tab-line which-key org)
  "Groups the Packages tab offers when they are loaded (after the major mode's).")

(defun eemacs--custom-has-vars (g)
  (cl-some (lambda (m) (and (eq (cadr m) 'custom-variable) (boundp (car m)))) (get g 'custom-group)))

(defun eemacs--custom-groups ()
  "Groups the Packages tab offers, most relevant first: the major mode of the
file being edited, then the modes active in it, then the common ones."
  (let* ((buf (or (seq-find #'buffer-file-name (buffer-list)) (window-buffer (selected-window))))
         (mode (buffer-local-value 'major-mode buf))
         (mg (intern (string-remove-suffix "-mode" (symbol-name mode))))
         (active (seq-filter (lambda (g) (let ((m (intern (format "%s-mode" g))))
                                           (and (boundp m) (buffer-local-value m buf))))
                             eemacs--custom-common-groups)))
    (seq-filter #'eemacs--custom-has-vars
                (delete-dups (append (list mg) active (copy-sequence eemacs--custom-common-groups))))))

(defun eemacs--custom-title (sym)
  "SYM as Customize titles it: dashes to spaces, words capitalized."
  (let ((s (capitalize (replace-regexp-in-string "-" " " (symbol-name sym)))))
    (replace-regexp-in-string " P\\'" "?" s)))

(defun eemacs--custom-choices (type)
  "For a `choice'/`radio' TYPE of constants: ((LABEL . VALUE) ...), else nil."
  (when (memq (car-safe type) '(choice radio))
    (let (out ok)
      (setq ok t)
      (dolist (a (cdr type))
        (cond ((keywordp a))                                     ; a :tag of the choice itself
              ((and (consp a) (memq (car a) '(const function-item variable-item)))
               (let* ((args (cdr a)) tag)
                 (while (keywordp (car args))
                   (when (eq (car args) :tag) (setq tag (cadr args)))
                   (setq args (cddr args)))
                 (push (cons (or tag (format "%s" (car args))) (car args)) out)))
              ((symbolp a) nil)                                  ; a stray keyword's value
              (t (setq ok nil))))
      (and ok out (<= (length out) 6) (nreverse out)))))

(defun eemacs--custom-item (sym)
  "(SYM TITLE DOC KIND OPTIONS VALUE-INDEX VALUE-TEXT CHANGED LISP)."
  (let* ((type (get sym 'custom-type))
         (val (default-value sym))
         (doc (let ((d (ignore-errors (documentation-property sym 'variable-documentation t))))
                (if (stringp d) (car (split-string d "\n")) "")))
         (std (get sym 'standard-value))
         (changed (and std (not (equal val (ignore-errors (eval (car std) t))))))
         (choices (eemacs--custom-choices type))
         (kind (cond ((eq type 'boolean) 'switch) (choices 'choice) (t 'other)))
         (idx (pcase kind
                ('switch (if val 1 0))
                ('choice (or (cl-position val choices :key #'cdr :test #'equal) -1))
                (_ 0))))
    (list sym (eemacs--custom-title sym) doc kind (mapcar #'car choices) idx
          (let ((print-length 4) (print-level 2)) (truncate-string-to-width (format "%S" val) 40 nil nil "…"))
          changed (let ((print-length nil) (print-level nil)) (prin1-to-string (custom-quote val))))))

(defun eemacs--custom-compute ()
  (let* ((groups (eemacs--custom-groups))
         (g (if (memq eemacs--custom-group groups) eemacs--custom-group (car groups)))
         (items nil) (n 0))
    (when g
      (dolist (m (get g 'custom-group))
        (when (and (eq (cadr m) 'custom-variable) (boundp (car m)) (< n 48))
          (push (eemacs--custom-item (car m)) items)
          (setq n (1+ n)))))
    (list (mapcar (lambda (x) (list x (eemacs--custom-title x))) groups) g (nreverse items))))

(defun eemacs--custom-state ()
  "(TICK PAGE-OR-NIL): the page only when it changed since last reported."
  (if (= eemacs--custom-reported eemacs--custom-tick)
      (list eemacs--custom-tick nil)
    (setq eemacs--custom-reported eemacs--custom-tick
          eemacs--custom-page (eemacs--custom-compute))
    (list eemacs--custom-tick eemacs--custom-page)))

(defun eemacs-custom-page (&optional group)
  "Show GROUP's options on the Settings page (nil: recompute the current one)."
  (when group (setq eemacs--custom-group group))
  (setq eemacs--custom-tick (1+ eemacs--custom-tick)))

(defun eemacs-custom-set (sym n)
  "From the Settings page: a switch flips SYM; a choice sets option N."
  (let* ((type (get sym 'custom-type)) (choices (eemacs--custom-choices type)))
    (cond ((eq type 'boolean) (customize-set-variable sym (not (default-value sym))))
          ((and choices (< -1 n (length choices))) (customize-set-variable sym (cdr (nth n choices))))
          (t (customize-variable sym)))
    (eemacs-custom-page)))

(provide 'eemacs-frame-customize)
;;; eemacs-frame-customize.el ends here
