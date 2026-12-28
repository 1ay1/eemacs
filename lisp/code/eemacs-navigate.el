;;; eemacs-navigate.el --- navigation keys every editor has  -*- lexical-binding: t -*-

;;; Navigation keys every editor has (Emacs's own stay: M-. M-? M-,)

(require 'cl-lib)

(global-set-key (kbd "<f12>") #'xref-find-definitions)
(global-set-key (kbd "S-<f12>") #'xref-find-references)
;; F2 is Emacs's two-column prefix: rename takes it only for a beginner
(global-set-key (kbd "<f2>")
                `(menu-item "" eglot-rename
                            :filter ,(lambda (cmd) (if (bound-and-true-p eemacs-beginner) cmd
                                                     (lookup-key global-map (kbd "C-x 6"))))))

(defun eemacs-definition-at (id line col)
  "\\[xref-find-definitions] for the identifier clicked in window ID (\u2318/Ctrl-click)."
  (eemacs-click id line col)
  (call-interactively (if (bound-and-true-p eemacs-beginner) #'eemacs-go-to-definition #'xref-find-definitions)))

(defun eemacs-popup--state ()
  "For the frontends: nil, or (POINT-WHERE-IT-STARTS INDEX OFFSET TOTAL ROWS
DOC TYPED) with ROWS the shown candidates as (TEXT KIND DETAIL), DOC what is
known about the selected one and TYPED the letters it was narrowed by."
  (when (eemacs-popup--open-p)
    (let* ((ann (or (plist-get eemacs-popup--props :annotation-function)
                    (completion-metadata-get (completion-metadata "" eemacs-popup--table nil) 'annotation-function)))
           (kindf (plist-get eemacs-popup--props :company-kind))
           (end (min (length eemacs-popup--items) (+ eemacs-popup--offset eemacs-auto-complete-count)))
           (rows nil) (i eemacs-popup--offset))
      (while (< i end)
        (let* ((c (aref eemacs-popup--items i))
               (k (and kindf (ignore-errors (funcall kindf c)))) (kind (and k (symbol-name k)))
               (a (and ann (ignore-errors (funcall ann c)))) (note (and a (string-trim (substring-no-properties a)))))
          (push (list (string-trim-left (substring-no-properties c) "[ •]+")   ; clangd's mark for "adds an #include"
                      kind
                      ;; (eglot says the kind when the server says nothing more: the tile does already,
                      ;; and clangd's "Interface" is any type's other name)
                      (and note (not (and kind (equal (downcase note) (string-replace "-" "" kind)))) note))
                rows))
        (setq i (1+ i)))
      (list (marker-position eemacs-popup--beg) eemacs-popup--index eemacs-popup--offset
            (length eemacs-popup--items) (nreverse rows)
            (and (eq (car eemacs-popup--doc) (aref eemacs-popup--items eemacs-popup--index)) (cdr eemacs-popup--doc))
            (buffer-substring-no-properties eemacs-popup--beg (min (point-max) (max eemacs-popup--beg (min (point) eemacs-popup--end))))))))

(provide 'eemacs-navigate)
;;; eemacs-navigate.el ends here
