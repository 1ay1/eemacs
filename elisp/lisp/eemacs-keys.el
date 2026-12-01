;;; eemacs-keys.el --- Beginner mode: the keys and behaviour of Zed  -*- lexical-binding: t -*-

;; Someone who has never used Emacs must not need to learn it.  With Emacs
;; Mode off, `eemacs-zed-mode' makes eemacs behave like Zed (and VS Code,
;; Sublime, every editor they know):
;;
;;   Ctrl+S save   Ctrl+O open   Ctrl+N new   Ctrl+W close   Ctrl+Shift+T reopen
;;   Ctrl+P go to file   Ctrl+Shift+P / F1 commands   Ctrl+Shift+F find in files
;;   Ctrl+F find (Enter next, Escape done)   Ctrl+H replace   Ctrl+G go to line
;;   Ctrl+Z undo   Ctrl+Shift+Z / Ctrl+Y redo
;;   Ctrl+X / C / V cut, copy, paste (the whole line when nothing is selected)
;;   Ctrl+A select all   Ctrl+L select line   Ctrl+/ comment   Ctrl+Shift+K delete line
;;   Alt+Up/Down move line   Alt+Shift+Up/Down duplicate line
;;   Ctrl+Enter / Ctrl+Shift+Enter new line below / above
;;   Tab / Shift+Tab indent / outdent   Ctrl+Backspace delete word
;;   Ctrl+Tab / Ctrl+PageDown next tab   Ctrl+\ split   Ctrl+Space complete
;;   F12 definition   Shift+F12 references   F2 rename   F8 next problem
;;   Ctrl+. quick fix   Ctrl+Shift+I format   Ctrl+Shift+M problems   Escape cancels
;;
;; and typing replaces the selection, Shift+arrows select, brackets and
;; quotes pair, and no backup or lock files appear next to your files.  On a
;; Mac the same keys are on Cmd (Ctrl stays the Cocoa/Emacs text keys).
;;
;; Its keymaps sit in `emulation-mode-map-alists', so they win over every
;; mode's keys, the way cua-mode's do; Emacs Mode turns it all off and
;; restores what it changed.  M-x and every Alt key keep working.

(defvar eemacs-beginner nil
  "Non-nil in eemacs's Beginner profile (`eemacs-zed-mode' is on).")
(defvar eemacs-zed-ctrl nil
  "Non-nil when Zed's Ctrl keys are active (a PC keyboard).")

;;; Commands

(defun eemacs--line-range ()
  "Whole lines covered by the region (or point's line): (BEG . END)."
  (let* ((rg (use-region-p))
         (a (if rg (region-beginning) (point)))
         (z (if rg (region-end) (point))))
    (cons (save-excursion (goto-char a) (line-beginning-position))
          (save-excursion (goto-char z)
                          (if (and rg (bolp) (> z a)) (point) (min (point-max) (line-beginning-position 2)))))))

(defun eemacs-copy ()
  "Copy the selection, or the whole line when nothing is selected."
  (interactive)
  (if (use-region-p)
      (progn (kill-ring-save (region-beginning) (region-end))
             (setq deactivate-mark nil))   ; the selection stays, as in every editor
    (let ((r (eemacs--line-range)))
      (kill-ring-save (car r) (cdr r))
      (message "Copied line"))))

(defun eemacs-cut ()
  "Cut the selection, or the whole line when nothing is selected."
  (interactive)
  (if (use-region-p)
      (kill-region (region-beginning) (region-end))
    (let ((r (eemacs--line-range)) (col (current-column)))
      (kill-region (car r) (cdr r))
      (move-to-column col))))

(defun eemacs-paste ()
  "Paste (over the selection, if any)."
  (interactive)
  (when (use-region-p) (delete-region (region-beginning) (region-end)))
  (yank))

(defun eemacs-select-all ()
  "Select the whole file."
  (interactive)
  (push-mark (point-max) t t)
  (goto-char (point-min)))

(defun eemacs-select-line ()
  "Select the line; again, the next one too."
  (interactive)
  (unless (use-region-p) (push-mark (line-beginning-position) t t))
  (forward-line 1))

(defun eemacs-delete-line ()
  "Delete the line (or every line of the selection)."
  (interactive)
  (let ((r (eemacs--line-range)) (col (current-column)))
    (delete-region (car r) (cdr r))
    (move-to-column col)))

(defun eemacs-comment ()
  "Comment out the line (or the selected lines); again, uncomment."
  (interactive)
  (if (not comment-start)
      (message "This kind of file has no comments")
    (let ((r (eemacs--line-range)) (rg (use-region-p)))
      (comment-or-uncomment-region (car r) (max (car r) (1- (cdr r))))
      (when rg (setq deactivate-mark nil)))))

(defun eemacs--move-lines (n)
  "Move the line (or the selected lines) N lines down (up if negative)."
  (let ((added (and (> (point-max) (point-min)) (/= (char-before (point-max)) ?\n))))
    (when added (save-excursion (goto-char (point-max)) (insert "\n")))
    (let* ((rg (use-region-p))
           (r (eemacs--line-range))
           (beg (car r)) (end (cdr r))
           (pt (- (point) beg)) (mk (and rg (- (mark) beg))))
      (unless (or (and (< n 0) (= beg (point-min)))
                  (and (> n 0) (>= end (point-max))))
        (let ((text (delete-and-extract-region beg end)))
          (goto-char beg)
          (forward-line n)
          (let ((p (point)))
            (insert text)
            (goto-char (+ p pt))
            (when rg (set-mark (+ p mk)) (setq deactivate-mark nil))))))
    (when added
      (save-excursion (goto-char (point-max)) (when (eq (char-before) ?\n) (delete-char -1))))))

(defun eemacs-move-line-up () "Move the line up." (interactive) (eemacs--move-lines -1))
(defun eemacs-move-line-down () "Move the line down." (interactive) (eemacs--move-lines 1))

(defun eemacs-duplicate-line-down ()
  "Duplicate the line below, and move to the copy."
  (interactive)
  (let ((col (current-column)))
    (duplicate-line)
    (forward-line 1)
    (move-to-column col)))

(defun eemacs-duplicate-line-up ()
  "Duplicate the line above (the cursor stays on the upper copy)."
  (interactive)
  (let ((col (current-column)))
    (duplicate-line)
    (move-to-column col)))

(defun eemacs-newline-below () "Start a new line below." (interactive)
  (end-of-line) (newline-and-indent))
(defun eemacs-newline-above () "Start a new line above." (interactive)
  (beginning-of-line) (newline) (forward-line -1) (indent-according-to-mode))

(defun eemacs--indent-width () (if (and (boundp 'standard-indent) (> standard-indent 0) indent-tabs-mode) tab-width tab-width))

(defun eemacs-tab ()
  "Indent the selected lines, or insert indentation at the cursor."
  (interactive)
  (if (use-region-p)
      (let ((r (eemacs--line-range)))
        (indent-rigidly (car r) (cdr r) (eemacs--indent-width))
        (setq deactivate-mark nil))
    (if indent-tabs-mode
        (insert "\t")
      (insert (make-string (- (eemacs--indent-width) (mod (current-column) (eemacs--indent-width))) ?\s)))))

(defun eemacs-backtab ()
  "Outdent the line (or the selected lines)."
  (interactive)
  (let ((r (eemacs--line-range)) (rg (use-region-p)))
    (indent-rigidly (car r) (cdr r) (- (eemacs--indent-width)))
    (when rg (setq deactivate-mark nil))))

(defvar-local eemacs--untitled nil "Non-nil in a new file not yet saved (it has a tab).")
(put 'eemacs--untitled 'permanent-local t)

(defun eemacs-new-file ()
  "A new, empty, untitled file."
  (interactive)
  (let ((b (generate-new-buffer "untitled")))
    (switch-to-buffer b)
    (text-mode)
    (setq eemacs--untitled t)))

(defun eemacs-save ()
  "Save the file (an untitled one asks where)."
  (interactive)
  (if buffer-file-name (save-buffer)
    (call-interactively #'write-file)
    (setq eemacs--untitled nil)))

(defvar eemacs--closed nil "Files closed, newest first (Ctrl+Shift+T reopens).")
(defun eemacs--note-closed ()
  (when buffer-file-name (push buffer-file-name eemacs--closed)))
(add-hook 'kill-buffer-hook #'eemacs--note-closed)

(defun eemacs-close ()
  "Close this file (asks first when it has unsaved changes)."
  (interactive)
  (kill-buffer (current-buffer)))

(defun eemacs-reopen-closed ()
  "Reopen the file closed last."
  (interactive)
  (let ((f (seq-find #'file-exists-p eemacs--closed)))
    (if f (progn (setq eemacs--closed (delete f eemacs--closed)) (find-file f))
      (message "No closed file to reopen"))))

(defun eemacs-quick-open ()
  "Go to a file in the project (or anywhere, outside a project)."
  (interactive)
  (if (and (fboundp 'project-current) (project-current))
      (call-interactively #'project-find-file)
    (call-interactively #'find-file)))

(defun eemacs-find ()
  "Find in this file; the selection, if any, is what's searched for."
  (interactive)
  (let ((s (and (use-region-p) (buffer-substring-no-properties (region-beginning) (region-end)))))
    (when s (goto-char (region-beginning)) (deactivate-mark))
    (isearch-mode t)
    (when (and s (not (string-match-p "\n" s))) (isearch-yank-string s))))

(defun eemacs-split-right ()
  "Split the pane; the cursor goes to the new one."
  (interactive)
  (select-window (split-window-right)))

(defun eemacs--file-tab (step)
  (let* ((tabs (eemacs--file-buffers))
         (i (or (seq-position tabs (current-buffer)) -1)))
    (when tabs (switch-to-buffer (nth (mod (+ i step) (length tabs)) tabs)))))
(defun eemacs-next-tab () "Next tab." (interactive) (eemacs--file-tab 1))
(defun eemacs-previous-tab () "Previous tab." (interactive) (eemacs--file-tab -1))

(defun eemacs-format ()
  "Format the file (with the language server when there is one)."
  (interactive)
  (if (and (fboundp 'eglot-managed-p) (eglot-managed-p))
      (call-interactively #'eglot-format-buffer)
    (indent-region (point-min) (point-max))))

(defun eemacs-quick-fix ()
  "Fixes and refactorings the language server offers here."
  (interactive)
  (if (and (fboundp 'eglot-managed-p) (eglot-managed-p))
      (call-interactively #'eglot-code-actions)
    (message "No quick fixes here")))

(defun eemacs-rename ()
  "Rename the symbol everywhere (needs a language server)."
  (interactive)
  (if (and (fboundp 'eglot-managed-p) (eglot-managed-p))
      (call-interactively #'eglot-rename)
    (message "Renaming needs a language server for this file")))

(defun eemacs-git ()
  "Version control: magit when installed, else Emacs's vc-dir."
  (interactive)
  (if (fboundp 'magit-status) (call-interactively 'magit-status)
    (vc-dir (or (and (project-current) (project-root (project-current))) default-directory))))

(defun eemacs-escape ()
  "Escape: close the popup, the prompt or the search, or drop the selection."
  (interactive)
  (cond ((and (fboundp 'eemacs-popup--open-p) (eemacs-popup--open-p)) (eemacs-popup-close))
        ((minibufferp) (abort-minibuffers))
        ((use-region-p) (deactivate-mark))
        ((active-minibuffer-window) (abort-minibuffers))))

;;; Keymaps

(defun eemacs--outside-minibuffer (cmd)
  "Key filter: CMD outside the minibuffer; there the prompt's own keys stay."
  (unless (minibufferp) cmd))

(defun eemacs--bind (map key cmd &optional everywhere)
  (define-key map (kbd key)
              (if everywhere cmd `(menu-item "" ,cmd :filter eemacs--outside-minibuffer))))

(defconst eemacs--zed-keys
  ;; (KEY COMMAND EVERYWHERE): the Ctrl part of Zed's keymap (Cmd on a Mac)
  '(("s" eemacs-save) ("S-s" write-file) ("n" eemacs-new-file) ("o" find-file)
    ("w" eemacs-close) ("S-t" eemacs-reopen-closed) ("q" save-buffers-kill-terminal)
    ("p" eemacs-quick-open) ("S-p" execute-extended-command) ("S-f" eemacs-search-project)
    ("f" eemacs-find) ("h" query-replace) ("g" goto-line) ("S-o" imenu)
    ("z" undo t) ("S-z" undo-redo t) ("y" undo-redo t)
    ("x" eemacs-cut t) ("c" eemacs-copy t) ("v" eemacs-paste t) ("a" eemacs-select-all t)
    ("l" eemacs-select-line) ("/" eemacs-comment) ("S-k" eemacs-delete-line)
    ("<return>" eemacs-newline-below) ("S-<return>" eemacs-newline-above)
    ("<backspace>" backward-kill-word t) ("<delete>" kill-word t)
    ("<tab>" eemacs-next-tab) ("S-<tab>" eemacs-previous-tab)
    ("<next>" eemacs-next-tab) ("<prior>" eemacs-previous-tab)
    ("\\" eemacs-split-right) ("SPC" completion-at-point) ("." eemacs-quick-fix)
    ("S-i" eemacs-format) ("S-m" flymake-show-buffer-diagnostics) ("S-g" eemacs-git)
    ("t" tab-new) ("S-w" tab-close) ("," eemacs--settings)
    ("<home>" beginning-of-buffer t) ("<end>" end-of-buffer t)
    ("<left>" left-word t) ("<right>" right-word t)))

(defun eemacs--settings () "Settings." (interactive) (eemacs-show-page "Settings"))

(defun eemacs--zed-map (mod)
  "A keymap with `eemacs--zed-keys' on modifier MOD (\"C-\" or \"s-\")."
  (let ((m (make-sparse-keymap)))
    (dolist (k eemacs--zed-keys)
      (eemacs--bind m (concat mod (car k)) (nth 1 k) (nth 2 k)))
    m))

(defvar eemacs-zed-ctrl-map (eemacs--zed-map "C-")
  "Zed's keys on Ctrl (a PC keyboard).")

(defvar eemacs-zed-map
  (let ((m (eemacs--zed-map "s-")))   ; Cmd on a Mac (harmless as Super elsewhere)
    (eemacs--bind m "<escape>" #'eemacs-escape t)
    (eemacs--bind m "<f1>" #'execute-extended-command)
    (eemacs--bind m "<f2>" #'eemacs-rename)
    (eemacs--bind m "<f8>" #'flymake-goto-next-error)
    (eemacs--bind m "S-<f8>" #'flymake-goto-prev-error)
    (eemacs--bind m "<f12>" #'xref-find-definitions)
    (eemacs--bind m "S-<f12>" #'xref-find-references)
    (eemacs--bind m "M-<up>" #'eemacs-move-line-up)
    (eemacs--bind m "M-<down>" #'eemacs-move-line-down)
    (eemacs--bind m "M-S-<up>" #'eemacs-duplicate-line-up)
    (eemacs--bind m "M-S-<down>" #'eemacs-duplicate-line-down)
    (eemacs--bind m "<tab>" #'eemacs-tab)
    (eemacs--bind m "TAB" #'eemacs-tab)
    (eemacs--bind m "<backtab>" #'eemacs-backtab)
    (eemacs--bind m "S-<tab>" #'eemacs-backtab)
    ;; a Mac's Cmd+arrows: line and file ends
    (eemacs--bind m "s-<left>" #'move-beginning-of-line t)
    (eemacs--bind m "s-<right>" #'move-end-of-line t)
    (eemacs--bind m "s-<up>" #'beginning-of-buffer t)
    (eemacs--bind m "s-<down>" #'end-of-buffer t)
    (eemacs--bind m "s-<backspace>" (lambda () (interactive) (kill-region (line-beginning-position) (point))) t)
    m)
  "Zed's keys that need no Ctrl (and Cmd's, on a Mac).")

;; ahead of every mode's keys; the completion popup (eemacs-code.el) goes
;; in front of these, so its RET/TAB/arrows win while it's open
(add-to-list 'emulation-mode-map-alists
             `((eemacs-zed-ctrl . ,eemacs-zed-ctrl-map) (eemacs-zed-mode . ,eemacs-zed-map)))
(when (boundp 'eemacs-popup-map)
  (add-to-list 'emulation-mode-map-alists `((eemacs-popup-mode . ,eemacs-popup-map))))

;; Find (Ctrl+F) the way a find bar works: Enter next, Shift+Enter previous,
;; Escape done (staying at the match), Ctrl+V pastes into the search
(defun eemacs--in-zed (cmd) (and (bound-and-true-p eemacs-zed-mode) cmd))
(with-eval-after-load 'isearch
  (dolist (b '(("<escape>" . isearch-exit) ("<return>" . isearch-repeat-forward)
               ("S-<return>" . isearch-repeat-backward) ("<f3>" . isearch-repeat-forward)
               ("S-<f3>" . isearch-repeat-backward) ("C-f" . isearch-repeat-forward)
               ("C-v" . isearch-yank-kill) ("s-v" . isearch-yank-kill) ("s-f" . isearch-repeat-forward)))
    (define-key isearch-mode-map (kbd (car b)) `(menu-item "" ,(cdr b) :filter eemacs--in-zed))))
(require 'isearch)

;; Zed's find wraps: a search typed below its last match finds it above
(defun eemacs--isearch-wrap ()
  (when (and (bound-and-true-p eemacs-zed-mode) (not isearch-success) (> (length isearch-string) 0)
             (not isearch-regexp))
    (let ((found (save-excursion
                   (goto-char (if isearch-forward (point-min) (point-max)))
                   (let ((case-fold-search isearch-case-fold-search))
                     (if isearch-forward (search-forward isearch-string nil t)
                       (search-backward isearch-string nil t))))))
      (when found
        (goto-char found)
        (setq isearch-success t isearch-wrapped t
              isearch-other-end (if isearch-forward (- found (length isearch-string))
                                  (+ found (length isearch-string))))))))
(add-hook 'isearch-update-post-hook #'eemacs--isearch-wrap)

;;; Typing over a selection is one change: one Ctrl+Z puts the selection back.
;;; (delete-selection-mode deletes in pre-command-hook, before the command
;;; loop's undo boundary, so the deleted text would join the previous
;;; command's undo group and the typing would be a group of its own.)

(defvar-local eemacs--undo-stop nil "buffer-undo-list when the command began.")

(defun eemacs--undo-pre ()
  (setq eemacs--undo-stop nil)
  (when (and (use-region-p) (listp buffer-undo-list) (not (minibufferp)))
    (undo-boundary)                    ; the previous command ends here
    (setq eemacs--undo-stop buffer-undo-list)))

(defun eemacs--undo-post ()
  (when (and eemacs--undo-stop (listp buffer-undo-list))
    ;; drop boundaries between the deletion and the typing
    (let ((l buffer-undo-list) (stop eemacs--undo-stop))
      (while (and (consp l) (consp (cdr l)) (not (eq (cdr l) stop)))
        (if (null (cadr l)) (setcdr l (cddr l)) (setq l (cdr l))))))
  (setq eemacs--undo-stop nil))

;;; The mode

(defvar eemacs--zed-saved nil "Values the mode changed, to put back.")

(defconst eemacs--zed-settings
  '((make-backup-files . nil) (create-lockfiles . nil) (use-short-answers . t)
    (scroll-conservatively . 101) (shift-select-mode . t)
    (save-interprogram-paste-before-kill . t) (isearch-wrap-pause . no))
  "Variables the way other editors behave (no foo~ or .#foo files, y/n answers,
no recentering jumps while scrolling).")

(define-minor-mode eemacs-zed-mode
  "Beginner mode: the keys and behaviour of Zed and other modern editors."
  :global t
  (if eemacs-zed-mode
      (progn
        (setq eemacs--zed-saved
              (append (mapcar (lambda (s) (cons (car s) (default-value (car s)))) eemacs--zed-settings)
                      (list (cons 'delete-selection-mode delete-selection-mode)
                            (cons 'electric-pair-mode electric-pair-mode)
                            (cons 'transient-mark-mode transient-mark-mode))))
        (dolist (s eemacs--zed-settings) (set-default (car s) (cdr s)))
        (delete-selection-mode 1)
        (add-hook 'pre-command-hook #'eemacs--undo-pre -90)   ; before delete-selection's
        (add-hook 'post-command-hook #'eemacs--undo-post)
        (electric-pair-mode 1)
        (transient-mark-mode 1))
    (remove-hook 'pre-command-hook #'eemacs--undo-pre)
    (remove-hook 'post-command-hook #'eemacs--undo-post)
    (dolist (s eemacs--zed-saved)
      (pcase (car s)
        ((or 'delete-selection-mode 'electric-pair-mode 'transient-mark-mode)
         (funcall (car s) (if (cdr s) 1 -1)))
        (_ (set-default (car s) (cdr s)))))
    (setq eemacs--zed-saved nil)))

(defun eemacs-set-profile (profile platform)
  "PROFILE `beginner' (Zed's keys and behaviour) or `emacs' (Emacs's).
PLATFORM `mac' keeps Ctrl as the text keys and puts Zed's on Cmd."
  (setq eemacs-beginner (eq profile 'beginner))
  (eemacs-zed-mode (if eemacs-beginner 1 -1))
  (setq eemacs-zed-ctrl (and eemacs-beginner (not (eq platform 'mac)))))

(provide 'eemacs-keys)
;;; eemacs-keys.el ends here
