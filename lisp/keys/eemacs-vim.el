;;; eemacs-vim.el --- Vim's keys, one switch away  -*- lexical-binding: t -*-

;; Settings › Editor › Vim keys.  The keys are evil's, the Emacs package that
;; is Vim: the first time the switch is turned on it is fetched, as the
;; Extensions page would.  What is here fits it to the editor around it: while
;; it commands (normal, visual, operator states) Ctrl+D, U, F, B, R, O, V, W
;; are Vim's; Ctrl+P, Ctrl+S, Ctrl+Shift+P and the rest stay what they are
;; everywhere else, and so do all of them while it inserts.  A page, a panel or
;; a terminal has its own keys, never Vim's.

(require 'seq)
(defvar evil-want-C-u-scroll) (defvar evil-want-C-i-jump) (defvar evil-want-keybinding) (defvar evil-undo-system) (defvar evil-mode)
(defvar evil-buffer-regexps) (defvar evil-state) (defvar evil-echo-state) (defvar evil-window-map) (defvar evil-want-C-w-in-emacs-state)
(defvar eemacs-beginner) (defvar evil-mode-line-format) (defvar evil-want-empty-ex-last-command) (defvar evil-ex-completion-map)
(declare-function evil-mode "evil") (declare-function eemacs-ext--install "eemacs-extensions") (declare-function eemacs-ext--installed-p "eemacs-extensions")

(defcustom eemacs-vim nil
  "Vim's keys and modes (the evil package, fetched when this is first turned on)."
  :type 'boolean :group 'eemacs)

(defconst eemacs-vim--commanding '(normal visual operator motion replace) "The states in which letters are commands.")
(defvar-local eemacs-vim--commands nil "Non-nil while letters are commands here: Vim's Ctrl keys are on.")

(defvar eemacs-vim-map
  (let ((m (make-sparse-keymap)))
    (dolist (b '(("C-d" . evil-scroll-down) ("C-u" . evil-scroll-up) ("C-f" . evil-scroll-page-down) ("C-b" . evil-scroll-page-up)
                 ("C-e" . evil-scroll-line-down) ("C-y" . evil-scroll-line-up) ("C-r" . evil-redo) ("C-o" . evil-jump-backward)
                 ("C-v" . evil-visual-block) ("C-]" . evil-jump-to-tag) ("C-^" . evil-switch-to-windows-last-buffer)
                 ("C-g" . evil-show-file-info) ("<escape>" . evil-force-normal-state)))
      (define-key m (kbd (car b)) (cdr b)))
    m)
  "Vim's Ctrl keys, ahead of the editor's own while it commands.")
(defvar-local eemacs-vim--typing nil "Non-nil while letters are text here, and Escape goes back to commanding.")
(defvar eemacs-vim-insert-map
  (let ((m (make-sparse-keymap))) (define-key m (kbd "<escape>") #'evil-normal-state) m))
(defconst eemacs-vim--maps `((eemacs-vim--commands . ,eemacs-vim-map) (eemacs-vim--typing . ,eemacs-vim-insert-map)))
(defun eemacs-vim--order ()
  "Whose key it is: Vim's few of ours, the editor's own (Ctrl+P, Ctrl+S), then the rest of Vim."
  (setq emulation-mode-map-alists
        (cons eemacs-vim--maps (append (delq 'evil-mode-map-alist (delq eemacs-vim--maps (copy-sequence emulation-mode-map-alists))) '(evil-mode-map-alist)))))

(defun eemacs-vim--state ()
  "The state here changed."
  ;; (evil puts its keys first again with every buffer it is turned on in)
  (unless (eq (car emulation-mode-map-alists) eemacs-vim--maps) (eemacs-vim--order))
  (setq eemacs-vim--commands (and eemacs-beginner (bound-and-true-p evil-local-mode) (memq evil-state eemacs-vim--commanding) t)
        eemacs-vim--typing (and eemacs-beginner (bound-and-true-p evil-local-mode) (eq evil-state 'insert))))

(defun eemacs-vim--start ()
  "Turn evil on, fitted to the editor."
  (unless (featurep 'evil)
    (setq evil-want-C-u-scroll t evil-want-C-i-jump t evil-undo-system 'undo-redo evil-want-C-w-in-emacs-state nil
          evil-want-empty-ex-last-command nil evil-mode-line-format nil)   ; (there is no mode line for it to be in: what it echoes says the state)
    ;; Emacs 31 has no such list of buffers for a global mode any more; evil 1.15 still looks at it
    (unless (boundp 'evil-mode-buffers) (set 'evil-mode-buffers nil)))
  (require 'evil)
  ;; pages, panels and terminals: keys of their own
  (dolist (re '("\\`\\*Terminal" "\\`Find in Project\\'" "\\`Settings\\'" "\\`Extensions\\'" "\\`Welcome\\'" "\\`Keyboard Shortcuts\\'" "\\`\\*Debug Console\\*\\'"))
    (add-to-list 'evil-buffer-regexps (cons re 'emacs)))
  (define-key eemacs-vim-map (kbd "C-w") evil-window-map)
  (define-key evil-ex-completion-map (kbd "<escape>") #'abort-recursive-edit)
  (dolist (s '(normal visual operator motion replace insert emacs))
    (add-hook (intern (format "evil-%s-state-entry-hook" s)) #'eemacs-vim--state))
  (add-hook 'evil-local-mode-hook #'eemacs-vim--state)
  (evil-mode 1)
  (eemacs-vim--order)
  (dolist (b (buffer-list)) (with-current-buffer b (eemacs-vim--state))))

(defun eemacs-vim--set (on)
  "The switch: ON, or off."
  (cond
   ((not on)
    (when (bound-and-true-p evil-mode) (evil-mode -1))
    (dolist (b (buffer-list)) (with-current-buffer b (setq eemacs-vim--commands nil eemacs-vim--typing nil))))
   ((locate-library "evil") (eemacs-vim--start))
   ((bound-and-true-p eemacs-extensions-offline) (message "Vim's keys have to be fetched first, and this build can't"))
   (t (require 'package)
      (message "Fetching Vim's keys…")
      (eemacs-ext--install 'evil))))

(defun eemacs-vim--came (sym)
  "SYM was installed: Vim's keys, when the switch waits for them."
  (when (and (eq sym 'evil) eemacs-vim)
    (if (not (locate-library "evil")) (message "Vim's keys couldn't be fetched: is there a connection?")
      (eemacs-vim--start)
      (message "Vim's keys are on. i types, Esc commands, :q isn't needed"))))
(add-hook 'eemacs-ext-installed-functions #'eemacs-vim--came)
(add-hook 'after-init-hook (lambda () (when (and eemacs-vim (locate-library "evil")) (with-demoted-errors "Vim keys: %S" (eemacs-vim--start)))) t)

(provide 'eemacs-vim)
;;; eemacs-vim.el ends here
