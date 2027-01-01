;;; eemacs-frame-hover.el --- documentation for what the pointer rests on  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--hover-doc nil
  "The documentation `eemacs-hover' found: (WINDOW-ID LINE COL TEXT MARKDOWN-P).")
(defvar eemacs--hover-seq 0)

(defun eemacs-hover (id line col)
  "Find the documentation for what's at LINE (1-based) and COL in window
ID, the way eldoc does at point (`eldoc-documentation-functions': the
language server's hover, Emacs Lisp's docstrings...), without moving point.
The answer is `eemacs--hover-doc' (the frame draws a card from it)."
  (setq eemacs--hover-doc nil)
  (let ((w (eemacs--window-by-id id)) (seq (cl-incf eemacs--hover-seq)))
    (when (window-live-p w)
      (with-current-buffer (window-buffer w)
        (save-excursion
          (goto-char (point-min))
          (forward-line (1- line))
          (eemacs--goto-col col)
          (let* ((docs nil) (pending 0) (done nil)
                 ;; a language server's answer comes as it wrote it (Markdown) when
                 ;; nothing in Emacs renders it first: the card draws it
                 (md (and (fboundp 'eglot-managed-p) (eglot-managed-p)
                          (functionp (bound-and-true-p eglot-documentation-renderer))))
                 (finish (lambda (found)
                           (when (and (= seq eemacs--hover-seq) found)
                             (setq eemacs--hover-doc
                                   (list id line col (mapconcat #'identity (nreverse found) "\n\n") md))))))
            (run-hook-wrapped
             'eldoc-documentation-functions
             (lambda (f)
               ;; what's under the pointer, not the call around it; and nothing
               ;; that marks the buffer there (the quick-fix sign is the cursor's)
               (unless (memq f '(eglot-signature-eldoc-function eglot-highlight-eldoc-function
                                 eglot-code-action-suggestion flymake-eldoc-function))   ; (a problem is in the card already)
               (let* ((mine nil)
                      (cb (lambda (s &rest _)
                            (when (and (stringp s) (not (string-empty-p s))) (push (substring-no-properties s) docs))
                            (setq mine t)
                            (when (and (zerop (cl-decf pending)) done) (funcall finish docs)))))
                 (cl-incf pending)
                 (let ((r (condition-case nil (funcall f cb) (error nil))))
                   (cond ((stringp r) (funcall cb r))
                         ((and (not r) (not mine)) (funcall cb nil))))))
               nil))
            (setq done t)
            (when (zerop pending) (funcall finish docs))
            ;; Emacs Lisp's eldoc gives the bare arglist: a card says what the
            ;; function is, as a language server's hover does
            (when (and (derived-mode-p 'emacs-lisp-mode 'lisp-interaction-mode) (= seq eemacs--hover-seq))
              (when-let* ((sym (symbol-at-point)) ((fboundp sym)))
                (let* ((args (help-function-arglist sym t))
                       (sig (format "%s%s" sym (if (listp args) (format " %s" (or args "()")) "")))
                       (doc (ignore-errors (documentation sym t)))
                       (first (and doc (car (split-string doc "\n\n")))))
                  (setq eemacs--hover-doc
                        (list id line col (if first (concat sig "\n\n" (string-trim first)) sig))))))))))))

(provide 'eemacs-frame-hover)
;;; eemacs-frame-hover.el ends here
