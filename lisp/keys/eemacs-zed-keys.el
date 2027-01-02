;;; eemacs-zed-keys.el --- Zed's keys that Emacs gave another meaning, and Ctrl+K's  -*- lexical-binding: t -*-

;;; Keys Zed has that Emacs gave another meaning (some of them destructive).

(require 'cl-lib)
(require 'seq)
(defvar isearch-mode-map)

(defun eemacs-delete-subword-left () "Delete back to the start of this part of the word." (interactive)
  (let ((p (point))) (eemacs-subword-left) (delete-region (point) p)))
(defun eemacs-delete-subword-right () "Delete to the end of this part of the word." (interactive)
  (let ((p (point))) (eemacs-subword-right) (delete-region p (point))))
(defun eemacs-scroll-line-up () "Scroll the text down a line; the cursor stays." (interactive) (ignore-errors (scroll-down 1)))
(defun eemacs-scroll-line-down () "Scroll the text up a line; the cursor stays." (interactive) (ignore-errors (scroll-up 1)))
;; Page Up / Down take the cursor along, at its place on the screen (a line scrolled leaves it where it is)
(dolist (c '(scroll-up-command scroll-down-command))
  (advice-add c :around (lambda (f &rest args)
                          (let ((scroll-preserve-screen-position (if (bound-and-true-p eemacs-beginner) 'always scroll-preserve-screen-position)))
                            (apply f args)))
              '((name . eemacs-page))))

(defvar-local eemacs--edits nil "Where this file was changed, newest first (markers).")
(defvar-local eemacs--edit-at nil "How far back Previous Edit has gone.")
(defvar eemacs--edits-by '(nil . 0) "(KEY . N): how many places the key pressed last has noted.")
(defun eemacs--note-edit (beg _end _len)
  (unless (eq (car eemacs--edits-by) num-input-keys) (setq eemacs--edits-by (cons num-input-keys 0)))
  (when (and (< (cdr eemacs--edits-by) 8)   ; (one Replace All isn't a hundred thousand places one was at)
             buffer-file-name (not undo-in-progress)
             (not (and eemacs--edits (marker-position (car eemacs--edits))
                       (save-excursion (goto-char beg)
                                       (<= (line-beginning-position) (car eemacs--edits) (line-end-position))))))
    (push (copy-marker beg) eemacs--edits)
    (setcdr eemacs--edits-by (1+ (cdr eemacs--edits-by)))
    (setq eemacs--edit-at nil)
    (when-let* ((old (nthcdr 40 eemacs--edits))) (mapc (lambda (m) (set-marker m nil)) (cdr old)) (setcdr old nil))))
(add-hook 'after-change-functions #'eemacs--note-edit)
(defun eemacs--edit-go (step say)
  (let* ((i (+ (or eemacs--edit-at -1) step)) (m (and (>= i 0) (nth i eemacs--edits))))
    (if (not (and m (marker-position m))) (message "%s" say)
      (setq eemacs--edit-at i)
      (goto-char m))))
(defun eemacs-previous-edit () "Go to where this file was changed before." (interactive) (eemacs--edit-go 1 "No earlier change in this file"))
(defun eemacs-next-edit () "Go to the change made after this one." (interactive) (eemacs--edit-go -1 "No later change in this file"))

(defun eemacs-open-changed-files ()
  "Open every file changed since the last commit."
  (interactive)
  (let* ((root (eemacs--git-top))
         (files (and root (let ((default-directory root))
                            (ignore-errors (process-lines "git" "ls-files" "--modified" "--others" "--exclude-standard"))))))
    (cond ((not root) (message "This folder isn't in version control"))
          ((null files) (message "No files changed since the last commit"))
          (t (dolist (f (seq-take files 30)) (ignore-errors (find-file (expand-file-name f root))))
             (message "Opened %d changed file%s" (min 30 (length files)) (if (cdr files) "s" ""))))))

(defconst eemacs--key-names '(("prior" . "Page Up") ("next" . "Page Down") ("return" . "Enter") ("RET" . "Enter") ("escape" . "Esc") ("ESC" . "Esc")
                              ("SPC" . "Space") ("TAB" . "Tab") ("up" . "↑") ("down" . "↓") ("left" . "←") ("right" . "→")))
(defun eemacs--key-name (keys)
  "KEYS the way a keyboard writes them: Alt+U."
  (mapconcat (lambda (k)
               (let ((case-fold-search nil))
                 (setq k (replace-regexp-in-string "C-" "Ctrl+" k t t) k (replace-regexp-in-string "M-" "Alt+" k t t)
                       k (replace-regexp-in-string "S-" "Shift+" k t t))
                 (cond ((string-match "<\\([^>]+\\)>\\'\\|\\(RET\\|ESC\\|SPC\\|TAB\\)\\'" k)
                        (let ((name (or (match-string 1 k) (match-string 2 k))))
                          (concat (substring k 0 (match-beginning 0)) (or (cdr (assoc name eemacs--key-names)) (capitalize name)))))
                       ((string-match "\\(.*\\+\\)\\([a-z]\\)\\'" k) (concat (match-string 1 k) (upcase (match-string 2 k))))
                       (t k))))
             (split-string (eemacs-complete--key-text keys) " ") ", "))
(defun eemacs-no-shortcut ()
  "A key with a meaning only Emacs gave it: here it does nothing, and says so."
  (interactive)
  (message "%s isn't a shortcut. Ctrl+Shift+P lists every command" (eemacs--key-name (this-command-keys-vector))))

;; A page that takes no typing (Settings, a list) binds its letters to
;; `undefined': "t is undefined".  A beginner's letter there does nothing,
;; as in every editor; a chord says it isn't one.
(defun eemacs--undefined (orig &rest args)
  (cond ((not (bound-and-true-p eemacs-beginner)) (apply orig args))
        ((let ((k (this-command-keys-vector)))
           (and (= (length k) 1) (characterp (aref k 0)) (>= (aref k 0) 32))))
        (t (eemacs-no-shortcut))))
(advice-add 'undefined :around #'eemacs--undefined)

(defconst eemacs--alias-keys
  (mapcar (lambda (k) (vconcat (kbd k))) '("C-e" "C-j" "C-<f4>" "C-<f2>" "C-S-<down>" "C-+" "C-=" "C-M--" "C-M-_" "M-S-<f12>" "C-S-e"
                  "C-M-S-<down>" "C-M-S-<up>" "C-M-o" "C-M-e" "C-M-g" "C-M-S-g" "C-M-S-w" "C-<f6>" "M-S-r" "C-S-r" "C-M-r" "C-S-SPC"
                  "C-S-n" "<f1>"))
  "Second keys for what has another: they work, the other one is shown.")

;; asked for a folder: nothing in the list is chosen until an arrow moves there, so Enter opens the one typed
(defvar eemacs--folder-asked nil)
(advice-add 'eemacs-complete--compute :after
            (lambda (&rest _)
              (when (and (bound-and-true-p eemacs-complete-folder) (minibufferp))
                (let ((input (minibuffer-contents-no-properties)))
                  (unless (equal input eemacs--folder-asked)
                    (setq eemacs--folder-asked input)
                    ;; folders only, and not the hidden ones
                    (let ((dirs (seq-filter (lambda (c) (and (string-suffix-p "/" c) (not (string-prefix-p "." c))))
                                            (append eemacs-complete--all nil))))
                      (setq eemacs-complete--all (vconcat dirs) eemacs-complete--total (length dirs) eemacs-complete--offset 0))
                    (when (string-suffix-p "/" input) (setq eemacs-complete--index -1))))))
            '((name . eemacs-folder)))
(add-hook 'minibuffer-setup-hook (lambda () (setq eemacs--folder-asked nil)))

(defvar eemacs--ctrl-k-map
  (let ((m (make-sparse-keymap)))
    (pcase-dolist
        (`(,k . ,c)
         `(("C-l" . eemacs-toggle-fold) ("C-0" . eemacs-fold-all) ("C-j" . eemacs-unfold-all)
           ,@(mapcar (lambda (n) (cons (format "C-%d" n) (lambda () (interactive) (eemacs-fold-all n)))) (number-sequence 1 9))
           ("C-z" . eemacs-toggle-wrap) ("z" . eemacs-toggle-wrap) ("v" . eemacs-preview-beside) ("S-<return>" . eemacs-pin-tab)
           ("C-t" . eemacs-choose-theme) ("m" . eemacs-choose-language) ("r" . eemacs-reveal-file) ("p" . eemacs-copy-path)
           ("s" . eemacs-save-as-is) ("C-o" . eemacs-open-folder) ("C-q" . fill-paragraph) ("q" . fill-paragraph)
           ("C-c" . eemacs-comment) ("C-d" . eemacs-mc-next) ("C-i" . eemacs-show-documentation) ("TAB" . eemacs-show-documentation)
           ("w" . eemacs-close-all) ("u" . eemacs-close-saved) ("e" . eemacs-close-left) ("t" . eemacs-close-right)
           ("C-w" . eemacs-close-all) ("C-/" . eemacs-comment) ("C-b" . eemacs-git)
           ("C-r" . eemacs-revert-change) ("C-s" . eemacs-keyboard-shortcuts) ("C-p" . execute-extended-command)
           ("<up>" . ,(eemacs--split-to 'above)) ("<down>" . ,(eemacs--split-to 'below))
           ("<left>" . ,(eemacs--split-to 'left)) ("<right>" . ,(eemacs--split-to 'right))
           ("C-<up>" . ,(eemacs--pane-toward 'above)) ("C-<down>" . ,(eemacs--pane-toward 'below))
           ("C-<left>" . ,(eemacs--pane-toward 'left)) ("C-<right>" . ,(eemacs--pane-toward 'right))
           ("S-<up>" . eemacs-swap-pane-up) ("S-<down>" . eemacs-swap-pane-down)
           ("S-<left>" . eemacs-swap-pane-left) ("S-<right>" . eemacs-swap-pane-right)
           ("M-<up>" . eemacs-move-tab-to-pane-above) ("M-<down>" . eemacs-move-tab-to-pane-below)
           ("M-<left>" . eemacs-move-tab-to-pane-left) ("M-<right>" . eemacs-move-tab-to-pane-right)))
      (define-key m (kbd k) c))
    m)
  "What Ctrl+K begins.")
(fset 'eemacs-ctrl-k eemacs--ctrl-k-map)

(pcase-dolist
    (`(,k ,c ,all)
     '(("C-k" eemacs-ctrl-k) ("C-]" eemacs-indent-lines) ("C-+" eemacs-zoom-in t) ("C-=" eemacs-zoom-in t) ("C--" eemacs-zoom-out t) ("C-0" eemacs-zoom-reset t)
       ("C-e" eemacs-quick-open) ("C-j" eemacs-terminal-toggle) ("C-~" eemacs-terminal-new) ("C-S-`" eemacs-terminal-new) ("C-t" eemacs-project-symbols) ("C-r" eemacs-open-project)
       ("C-S-n" eemacs-new-window) ("C-S-e" eemacs-files-panel) ("C-S-b" eemacs-outline-panel) ("C-S-g" eemacs-git)
       ("C-S-j" eemacs-join-lines) ("C-{" eemacs-fold) ("C-}" eemacs-unfold) ("C-|" eemacs-matching-bracket)
       ("C-;" eemacs-ui-display-line-numbers-mode)
       ("C-<tab>" eemacs-switch-recent) ("C-S-<tab>" eemacs-switch-recent-back) ("C-S-<iso-lefttab>" eemacs-switch-recent-back)
       ("C-S-<next>" eemacs-move-tab-right) ("C-S-<prior>" eemacs-move-tab-left)
       ("C-S-<down>" eemacs-mc-next) ("C-<f4>" eemacs-close) ("C-<f2>" eemacs-mc-all) ("C-<f12>" eglot-find-typeDefinition)
       ("C-M-t" eemacs-close-others) ("C-M-s" eemacs-save-all) ("C-M--" eemacs-go-back) ("C-M-_" eemacs-go-forward)
       ("C-M-S-b" eemacs-switch-branch) ("C-M-g" eemacs-find-next) ("C-M-S-g" eemacs-find-previous)
       ("C-S-SPC" eemacs-suggest) ("C-<f6>" other-window) ("C-M-<f12>" eemacs-definition-beside)
       ("C-S-h" eemacs-replace-in-project) ("C-S-v" eemacs-preview) ("C-S-r" eemacs-run-again)
       ("C-u" eemacs-undo-selection) ("C-M-S-<down>" eemacs-duplicate-line-down) ("C-M-S-<up>" eemacs-duplicate-line-up)
       ("C-M-<left>" eemacs-subword-left) ("C-M-<right>" eemacs-subword-right)
       ("<menu>" eemacs-menu-here) ("S-<f10>" eemacs-menu-here) ("C-'" eemacs-show-changes) ("C-\"" eemacs-all-changes) ("C-S-<f10>" eemacs-definition-beside) ("C-M-S-w" eemacs-close-others)
       ;; Emacs had these for something else (a paragraph jump, deleting a line or an expression)
       ("C->" eemacs-send-to-terminal)
       ("C-<up>" eemacs-scroll-line-up) ("C-<down>" eemacs-scroll-line-down)
       ("C-S-<backspace>" eemacs-previous-edit) ("C-M-S-<backspace>" eemacs-next-edit)
       ("C-M-<backspace>" eemacs-delete-subword-left) ("C-M-h" eemacs-delete-subword-left)
       ("C-M-<delete>" eemacs-delete-subword-right) ("C-M-d" eemacs-delete-subword-right)
       ("C-M-," eemacs-open-init-file) ("C-M-e" eemacs-expand-selection) ("C-M-o" eemacs-open-project)
       ("C-M-r" eemacs-run-again) ("C-M-p" eemacs-replay-keystrokes) ("C-M-f" eemacs-search-project)
       ("M-<left>" eemacs-go-back) ("M-<right>" eemacs-go-forward)))
  (eemacs--bind eemacs-zed-ctrl-map k c all))
(pcase-dolist
    (`(,k ,c)
     `(("<f3>" eemacs-find-next) ("S-<f3>" eemacs-find-previous) ("M-S-<f12>" eemacs-find-references) ("M-g r" eemacs-all-changes)
       ("M-g m" eemacs-open-changed-files) ("M-<prior>" scroll-down-command) ("M-<next>" scroll-up-command)
       ("M-S-<right>" eemacs-expand-selection) ("M-S-<left>" eemacs-shrink-selection)
       ("S-<escape>" eemacs-zoom-pane) ("<f6>" other-window) ("S-<f6>" eemacs-previous-pane)
       ("M-<f12>" eemacs-definition-beside) ("M-S-a" eemacs-comment) ("M-S-t" eemacs-run-task) ("M-S-r" eemacs-run-task) ("M-t" eemacs-run-again)
       ("M-S-o" eglot-code-action-organize-imports)
       ("M-." eemacs-next-change) ("M-," eemacs-previous-change)
       ,@(mapcar (lambda (n) (list (format "M-%d" n) (lambda () (interactive) (eemacs--go-tab (1- n))))) (number-sequence 1 9))
       ("M-0" ,(lambda () (interactive) (eemacs--go-tab nil)))))
  (eemacs--bind eemacs-zed-map k c))
;; the arrows go by rows where long lines wrap
(pcase-dolist (`(,from . ,to) '((next-line . eemacs-row-down) (previous-line . eemacs-row-up)
                                (move-end-of-line . eemacs-row-end) (scroll-up-command . eemacs-page-down) (scroll-down-command . eemacs-page-up)))
  (define-key eemacs-zed-map (vector 'remap from)
              `(menu-item "" ,to :filter ,(lambda (c) (and (not (minibufferp)) (eemacs--wrap-cols) c)))))
(define-key eemacs-zed-map [remap move-beginning-of-line] '(menu-item "" eemacs-row-start :filter eemacs--where-typed))
;; Ctrl+1..9 go to a pane (Emacs's would repeat the next key that many times)
(dotimes (i 9) (eemacs--bind eemacs-zed-ctrl-map (format "C-%d" (1+ i)) (eemacs--focus-pane i)))
;; while finding, as in Zed's bar
(pcase-dolist (`(,k . ,what) '(("M-c" . case) ("M-w" . word) ("M-r" . regexp) ("M-RET" . all) ("M-<return>" . all)))
  (define-key isearch-mode-map (kbd k)
              `(menu-item "" ,(lambda () (interactive) (eemacs-find-option what)) :filter eemacs--in-zed)))

;; Emacs's own Alt and Ctrl+Alt chords mean nothing to a newcomer, and some
;; delete, transpose or repeat: where Zed has no key either, the key says it
;; is no shortcut and does nothing.  Only where text is typed: a prompt, a
;; terminal and an extension's own screen keep their keys.  (Alt+X stays: the
;; way to every command.)
(defun eemacs--where-typed (cmd)
  (and (not (minibufferp)) (or buffer-file-name (derived-mode-p 'prog-mode 'text-mode)) cmd))
(dolist (k (append (mapcan (lambda (c) (list (format "M-%c" c) (format "C-M-%c" c))) (number-sequence ?a ?z))
                   (mapcar (lambda (n) (format "C-M-%d" n)) (number-sequence 0 9))
                   '("M--" "C-M--" "M-SPC" "C-M-SPC" "M-\\" "M-^" "M-!" "M-&" "M-:" "M-%" "M-$" "M-@" "M-~" "M-'" "M-=" "M-|"
                     "M-`" "M-{" "M-}" "M-(" "M-)" "M-;" "M-?" "C-M-%" "C-M-\\" "C-M-/" "C-M-.")))
  (let ((v (kbd k)))
    (unless (or (member k '("M-x" "C-M-m" "C-M-i"))   ; the last two are Alt+Enter and Alt+Tab
                (seq-some (lambda (m) (let ((b (lookup-key m v))) (and b (not (numberp b)))))
                          (list eemacs-zed-map eemacs-zed-ctrl-map)))
      (define-key eemacs-zed-map v '(menu-item "" eemacs-no-shortcut :filter eemacs--where-typed)))))

(provide 'eemacs-zed-keys)
;;; eemacs-zed-keys.el ends here
