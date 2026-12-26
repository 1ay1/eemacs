;;; init.el --- a GNU Emacs user's, as eemacs finds it  -*- lexical-binding: t -*-
;; No package-initialize: GNU activates installed packages before init.el.
(setq eemacs-test-gnu-init
      (list (bound-and-true-p eemacs-test-early)
            (eq (eemacs-fixture-hello) 'hello)))
