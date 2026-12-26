;;; eemacs-indent.el --- indentation as the file already does it  -*- lexical-binding: t -*-

;;; Indentation: as the file already does it, else as Zed does (GNU's
;;; defaults are 2 columns of GNU style in C, and tabs of 8).

(require 'cl-lib)

(defconst eemacs--indent-vars
  '(standard-indent c-ts-mode-indent-offset c-basic-offset java-ts-mode-indent-offset
    js-indent-level typescript-ts-mode-indent-offset json-ts-mode-indent-offset css-indent-offset
    sh-basic-offset rust-ts-mode-indent-offset go-ts-mode-indent-offset lua-ts-mode-indent-offset
    ruby-indent-level cmake-ts-mode-indent-offset yaml-indent-offset)
  "What the major modes call the width of one level.")

(defun eemacs--guess-indent ()
  "How this file indents: `tabs', a number of spaces, or nil if it doesn't
say.  A level is the commonest step in from one line to the next."
  (save-excursion
    (save-restriction
      (widen)
      (goto-char (point-min))
      (let ((steps (make-vector 9 0)) (tabs 0) (spaces 0) (last 0) (n 0))
        (while (and (< n 600) (not (eobp)))
          (setq n (1+ n))
          (cond ((eq (char-after) ?\t) (setq tabs (1+ tabs)))
                ((looking-at " *[^ \t\n*]")   ; not a blank line, nor a /* * */ comment's
                 (let* ((ind (- (match-end 0) (match-beginning 0) 1)) (step (- ind last)))
                   (when (> ind 0) (setq spaces (1+ spaces)))
                   (when (<= 2 step 8) (aset steps step (1+ (aref steps step))))
                   (setq last ind))))
          (forward-line 1))
        (let ((best (max (aref steps 2) (aref steps 3) (aref steps 4) (aref steps 8))))
          (cond ((> tabs spaces) 'tabs)
                ((> best 0) (cl-find-if (lambda (w) (= (aref steps w) best)) '(4 2 8 3)))))))))

(defun eemacs--indent-like-file ()
  "Make new lines match the file, for a beginner; an .editorconfig wins."
  (when (and eemacs-beginner buffer-file-name (derived-mode-p 'prog-mode 'conf-mode 'text-mode)
             (not (and (bound-and-true-p editorconfig-mode) (locate-dominating-file buffer-file-name ".editorconfig"))))
    (let* ((guess (eemacs--guess-indent))
           (width (cond ((numberp guess) guess)
                        ((eq guess 'tabs) tab-width)
                        ((bound-and-true-p eemacs-indent-size))
                        ((derived-mode-p 'js-base-mode 'typescript-ts-base-mode 'css-base-mode 'json-ts-mode
                                         'yaml-ts-mode 'ruby-base-mode 'sgml-mode 'lua-ts-mode) 2)
                        (t 4))))
      (unless (derived-mode-p 'makefile-mode)   ; its tabs are syntax
        (setq-local indent-tabs-mode (or (eq guess 'tabs)
                                         (and (not guess) (or (bound-and-true-p eemacs-indent-tabs)
                                                              (derived-mode-p 'go-ts-mode))
                                              t)))
        (when (derived-mode-p 'go-ts-mode) (setq width tab-width))
        (dolist (v eemacs--indent-vars) (when (boundp v) (set (make-local-variable v) width)))))))
(add-hook 'after-change-major-mode-hook #'eemacs--indent-like-file 90)

(provide 'eemacs-indent)
;;; eemacs-indent.el ends here
