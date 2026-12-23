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
;;   Alt+Up/Down move line   Alt+Shift+Up/Down or Ctrl+Shift+D duplicate line
;;   Ctrl+B show / hide the project panel   Ctrl+` show / hide the terminal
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
  (eemacs--close-buffer (current-buffer)))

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
        (eemacs-mc--cursors (eemacs-mc-clear))
        ((minibufferp) (abort-minibuffers))
        ((use-region-p) (deactivate-mark))
        ((active-minibuffer-window) (abort-minibuffers))))

;;; Keymaps

;; bound below, but flymake.el doesn't autoload them: the keys and the
;; problems counter failed until something else had loaded it
(dolist (f '(flymake-goto-next-error flymake-goto-prev-error flymake-show-buffer-diagnostics))
  (autoload f "flymake" nil t))

(defun eemacs--outside-minibuffer (cmd)
  "Key filter: CMD outside the minibuffer; there the prompt's own keys stay."
  (unless (minibufferp) cmd))

(defun eemacs--bind (map key cmd &optional everywhere)
  (define-key map (kbd key)
              (if everywhere cmd `(menu-item "" ,cmd :filter eemacs--outside-minibuffer))))

(defconst eemacs--zed-keys
  ;; (KEY COMMAND EVERYWHERE): the Ctrl part of Zed's keymap (Cmd on a Mac)
  '(("s" eemacs-save) ("S-s" write-file) ("n" eemacs-new-file) ("o" find-file)
    ("w" eemacs-close) ("S-t" eemacs-reopen-closed) ("q" eemacs-quit)
    ("p" eemacs-quick-open) ("S-p" execute-extended-command) ("S-f" eemacs-search-project)
    ("f" eemacs-find) ("h" query-replace) ("g" goto-line) ("S-o" imenu)
    ("z" undo t) ("S-z" undo-redo t) ("y" undo-redo t)
    ("x" eemacs-cut t) ("c" eemacs-copy t) ("v" eemacs-paste t) ("a" eemacs-select-all t)
    ("l" eemacs-select-line) ("/" eemacs-comment) ("S-k" eemacs-delete-line)
    ("d" eemacs-mc-next) ("S-l" eemacs-mc-all) ("M-<up>" eemacs-mc-add-above) ("M-<down>" eemacs-mc-add-below)
    ("<return>" eemacs-newline-below) ("S-<return>" eemacs-newline-above)
    ("<backspace>" backward-kill-word t) ("<delete>" kill-word t)
    ("<tab>" eemacs-next-tab) ("S-<tab>" eemacs-previous-tab)
    ("<next>" eemacs-next-tab) ("<prior>" eemacs-previous-tab)
    ("\\" eemacs-split-right) ("SPC" completion-at-point) ("." eemacs-quick-fix)
    ("S-i" eemacs-format) ("S-m" flymake-show-buffer-diagnostics) ("S-g" eemacs-git)
    ("t" tab-new) ("S-w" tab-close) ("," eemacs--settings)
    ("b" eemacs-toggle-panel) ("S-d" eemacs-duplicate-line-down t) ("`" eemacs-terminal t)
    ("<home>" beginning-of-buffer t) ("<end>" end-of-buffer t)
    ("<left>" left-word t) ("<right>" right-word t)))

(defun eemacs--settings () "Settings." (interactive) (eemacs-show-page "Settings"))

(defun eemacs--unsaved-p (b)
  "Would killing buffer B lose text someone typed?"
  (and (buffer-modified-p b)
       (or (buffer-file-name b)
           (and (buffer-local-value 'eemacs--untitled b) (> (buffer-size b) 0)))))

(defun eemacs--choose (prompt &rest choices)
  "Ask PROMPT; the answer, one of CHOICES (offered in this order, found by
any part of them)."
  (let ((completion-styles '(basic substring)) (completion-ignore-case t))
    (completing-read prompt
                     (lambda (s p a)
                       (if (eq a 'metadata) '(metadata (display-sort-function . identity))
                         (complete-with-action a choices s p)))
                     nil t)))

(defun eemacs--may-close-p (b)
  "Whether to go on and kill buffer B: with unsaved text, ask (and save it
if that's the answer)."
  (cond ((not (eemacs--unsaved-p b)) t)
        ((not eemacs-beginner) (kill-buffer--possibly-save b))
        (t (pcase (eemacs--choose (format "Unsaved changes in %s: " (buffer-name b))
                                  "Save and close" "Close without saving" "Keep editing")
             ("Save and close" (with-current-buffer b (eemacs-save)) (not (buffer-modified-p b)))
             ("Close without saving" t)))))

;; GNU's `kill-buffer' asks about a modified file whoever calls it; elispp's
;; only when it is the command itself, so a click, a menu item or a package
;; could throw text away. Asked here for all of them, and only once.
(defvar eemacs--kill-allowed nil "The buffer the user just agreed to kill.")
(defun eemacs--kill-query ()
  (let ((b (current-buffer)))
    (or (not (eemacs--unsaved-p b))
        (progn (setq eemacs--kill-allowed nil)
               (and (eemacs--may-close-p b) (setq eemacs--kill-allowed b) t)))))
(add-hook 'kill-buffer-query-functions #'eemacs--kill-query)
(advice-add 'kill-buffer--possibly-save :around
            (lambda (ask b) (or (eq b eemacs--kill-allowed) (funcall ask b)))
            '((name . eemacs-asked)))

(defun eemacs-quit ()
  "Quit eemacs.  With unsaved files, ask once, as other editors do: save
them and quit, quit without saving, or keep editing.  In Emacs Mode this
is `save-buffers-kill-terminal', which asks file by file."
  (interactive)
  (if (not eemacs-beginner)
      (call-interactively #'save-buffers-kill-terminal)
    (let ((unsaved (seq-filter #'eemacs--unsaved-p (buffer-list))))
      (if (not unsaved)
          (kill-emacs)
        (let* ((names (mapconcat #'buffer-name unsaved ", "))
               (save (if (cdr unsaved) "Save all and quit" "Save and quit"))
               (pick (eemacs--choose (format "Unsaved changes in %s: " names)
                                     save "Quit without saving" "Keep editing")))
          (cond ((equal pick save)
                 (dolist (b unsaved) (with-current-buffer b (eemacs-save)))
                 (kill-emacs))
                ((equal pick "Quit without saving")
                 (dolist (b unsaved) (with-current-buffer b (set-buffer-modified-p nil)))
                 (kill-emacs))))))))

;;; The terminal panel (Zed's Ctrl+`): a real shell (term.el's ansi-term, a
;;; pty) in a pane along the bottom of the frame, started in the project.

(defcustom eemacs-terminal-shell nil
  "The terminal panel's shell; nil means $SHELL (or /bin/sh)."
  :type '(choice (const :tag "Your login shell" nil) string) :group 'eemacs)

(defun eemacs--terminal-buffer () (get-buffer "*Terminal*"))

(defun eemacs-terminal ()
  "Show the terminal panel, or hide it when it's what you're in."
  (interactive)
  (require 'term)
  (let* ((b (eemacs--terminal-buffer))
         (w (and b (get-buffer-window b))))
    (cond
     ((and w (eq w (selected-window))) (delete-window w))   ; in it: hide it
     (w (select-window w))
     (t
      (let* ((root (or (and (fboundp 'project-current) (project-current)
                            (project-root (project-current)))
                       default-directory))
             (live (and b (get-buffer-process b) b))
             (b (or live (get-buffer-create "*Terminal*")))
             (w (display-buffer b '((display-buffer-in-side-window)
                                    (side . bottom) (slot . 0)
                                    (window-height . 0.3)
                                    (preserve-size . (nil . t))))))
        (when w
          (select-window w)
          ;; the shell starts in the panel, so it's told the panel's size
          ;; (ansi-term reads the selected window's)
          (unless live
            (let ((default-directory root)
                  (shell (or eemacs-terminal-shell (getenv "SHELL") "/bin/sh")))
              ;; ansi-term's work, in this buffer and window: the shell is told
              ;; the panel's size (term-ansi-make-term reads the selected window)
              (with-current-buffer b (let ((inhibit-read-only t)) (erase-buffer)))
              (term-ansi-make-term "*Terminal*" shell)
              (with-current-buffer b
                (term-mode)
                (term-char-mode)
                (let (term-escape-char) (term-set-escape-char ?\C-x)))
              (set-window-buffer w b)))))))))

;; the shell's keys go to the shell, but the editor's own panel key closes it
(with-eval-after-load 'term
  (dolist (m (list term-raw-map term-mode-map))
    (define-key m (kbd "C-`") #'eemacs-terminal)
    (define-key m (kbd "s-`") #'eemacs-terminal))
  ;; modern shells (fish, zsh plugins) ask the terminal what it can do with
  ;; DCS strings (ESC P ... ESC \\); term.el doesn't know them and prints them.
  ;; Drop them, across output chunks, as a terminal that doesn't answer does.
  (defvar-local eemacs--dcs-pending nil)
  (advice-add 'term-emulate-terminal :filter-args
              (lambda (args)
                (let* ((proc (car args))
                       (buf (process-buffer proc))
                       (s (concat (and (buffer-live-p buf) (buffer-local-value 'eemacs--dcs-pending buf))
                                  (cadr args)))
                       (pending nil))
                  (setq s (replace-regexp-in-string "\eP[^\e]*\e\\\\" "" s t t))
                  (when (string-match "\eP[^\e]*\\'" s)   ; cut off mid-string: keep for next time
                    (setq pending (match-string 0 s) s (substring s 0 (match-beginning 0))))
                  ;; Primary Device Attributes (ESC [ c / ESC [ 0 c): every terminal
                  ;; answers, and fish 4 waits for the answer before its prompt;
                  ;; term.el doesn't answer, so say "a VT100 with advanced video"
                  (while (string-match "\e\\[0?c" s)
                    (setq s (replace-match "" t t s))
                    (when (process-live-p proc) (process-send-string proc "\e[?1;2c")))
                  (when (buffer-live-p buf)
                    (with-current-buffer buf (setq eemacs--dcs-pending pending)))
                  (list proc s)))
              '((name . eemacs-strip-dcs)))
  ;; a terminal is a program, not a file: nothing to undo
  (add-hook 'term-mode-hook (lambda () (setq buffer-undo-list t))))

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

(defvar-local eemacs--undo-stop nil
  "(t . buffer-undo-list) when the command began over a selection, or nil.")

(defun eemacs--undo-pre ()
  (setq eemacs--undo-stop nil)
  (when (and (use-region-p) (listp buffer-undo-list) (not (minibufferp)))
    (undo-boundary)                    ; the previous command ends here
    (setq eemacs--undo-stop (cons t buffer-undo-list))))   ; the list may be empty: hence the cons

(defun eemacs--undo-post ()
  (when (and eemacs--undo-stop (listp buffer-undo-list))
    ;; drop boundaries between the deletion and the typing
    (let ((l buffer-undo-list) (stop (cdr eemacs--undo-stop)))
      (while (and (consp l) (consp (cdr l)) (not (eq (cdr l) stop)))
        (if (null (cadr l)) (setcdr l (cddr l)) (setq l (cdr l))))))
  (setq eemacs--undo-stop nil))

;;; Multiple cursors (Ctrl+D, Ctrl+Shift+L, Ctrl+Alt+Up/Down, Alt+click)
;;;
;;; Point is the newest cursor (the view follows it, as in Zed); the others
;;; are markers.  After an editing or moving command runs at point, it is
;;; replayed at each other cursor, as multiple-cursors.el does, so the whole
;;; edit is one change: one Ctrl+Z undoes it at every cursor.

(defvar-local eemacs-mc--cursors nil
  "The other cursors: (POINT-MARKER MARK-MARKER-OR-NIL) each.")

(defconst eemacs-mc--each
  '(self-insert-command newline newline-and-indent delete-backward-char delete-char
    backward-delete-char-untabify delete-forward-char forward-char backward-char right-char left-char
    next-line previous-line forward-word backward-word right-word left-word
    move-beginning-of-line move-end-of-line beginning-of-line end-of-line
    kill-word backward-kill-word kill-line transpose-chars upcase-word downcase-word capitalize-word
    yank eemacs-paste eemacs-cut eemacs-tab eemacs-backtab indent-for-tab-command
    eemacs-delete-line eemacs-comment eemacs-duplicate-line-down eemacs-duplicate-line-up
    eemacs-newline-below eemacs-newline-above)
  "Commands that run at every cursor (the rest run once, at point).")

(defconst eemacs-mc--motion
  '(forward-char backward-char right-char left-char next-line previous-line forward-word backward-word
    right-word left-word move-beginning-of-line move-end-of-line beginning-of-line end-of-line)
  "Moving without Shift ends a selection, as in every editor.")

(defconst eemacs-mc--replaces-region
  '(self-insert-command newline newline-and-indent yank eemacs-paste
    delete-backward-char delete-char backward-delete-char-untabify delete-forward-char)
  "Commands that replace a selected region (the deletions just delete it).")

(defun eemacs-mc--cursor-at (pos)
  (seq-find (lambda (c) (= (marker-position (car c)) pos)) eemacs-mc--cursors))

(defun eemacs-mc--add (pt &optional mk)
  "Another cursor at PT (selecting from MK), unless one is there already."
  (unless (eemacs-mc--cursor-at pt)
    (push (list (copy-marker pt) (and mk (copy-marker mk))) eemacs-mc--cursors)))

(defun eemacs-mc--keep-point ()
  "Leave a cursor where point is (point is about to move to a new one)."
  (eemacs-mc--add (point) (and (region-active-p) (mark t))))

(defun eemacs-mc-clear ()
  "Back to one cursor."
  (interactive)
  (dolist (c eemacs-mc--cursors)
    (set-marker (car c) nil)
    (when (cadr c) (set-marker (cadr c) nil)))
  (setq eemacs-mc--cursors nil))

(defun eemacs-mc--select-word ()
  (let ((b (bounds-of-thing-at-point 'symbol)))
    (when b (goto-char (cdr b)) (push-mark (car b) t t) t)))

(defun eemacs-mc-next ()
  "Select the word at the cursor; again, add a cursor at its next occurrence."
  (interactive)
  (if (not (use-region-p))
      (eemacs-mc--select-word)
    (let* ((text (buffer-substring-no-properties (region-beginning) (region-end)))
           (case-fold-search nil)
           (hit (save-excursion
                  (goto-char (region-end))
                  (or (search-forward text nil t)
                      (progn (goto-char (point-min)) (search-forward text nil t))))))
      (if (or (null hit) (= hit (region-end)) (eemacs-mc--cursor-at hit))
          (message "No more matches")
        (eemacs-mc--keep-point)
        (goto-char hit)
        (push-mark (- hit (length text)) t t)))))

(defun eemacs-mc-all ()
  "A cursor at every occurrence of the selection (or of the word at the cursor)."
  (interactive)
  (when (or (use-region-p) (eemacs-mc--select-word))
    (let* ((text (buffer-substring-no-properties (region-beginning) (region-end)))
           (here (region-end))
           (case-fold-search nil))
      (save-excursion
        (goto-char (point-min))
        (while (search-forward text nil t)
          (unless (= (point) here) (eemacs-mc--add (point) (- (point) (length text))))))
      (message "%d cursors" (1+ (length eemacs-mc--cursors))))))

(defun eemacs-mc--add-line (n)
  "Keep a cursor here and put point N lines away, in the same column."
  (let ((col (current-column)) (here (point)))
    (deactivate-mark)
    (if (/= 0 (forward-line n))
        (goto-char here)                ; the first or last line: nowhere to go
      (move-to-column col)
      (let ((new (point)))
        (goto-char here)
        (eemacs-mc--keep-point)
        (goto-char new)
        (eemacs-mc-clear-at new)))))

(defun eemacs-mc-clear-at (pos)
  (let ((c (eemacs-mc--cursor-at pos)))
    (when c (setq eemacs-mc--cursors (delq c eemacs-mc--cursors)))))

(defun eemacs-mc-add-above () "Add a cursor on the line above." (interactive) (eemacs-mc--add-line -1))
(defun eemacs-mc-add-below () "Add a cursor on the line below." (interactive) (eemacs-mc--add-line 1))

(defun eemacs-mc-add-at (id line col)
  "Alt+click: a cursor where window ID was clicked (or remove the one there)."
  (let ((w (eemacs--window id)))
    (when w
      (select-window w)
      (let ((target (save-excursion (goto-char (point-min)) (forward-line line) (move-to-column col) (point))))
        (cond ((eemacs-mc--cursor-at target) (eemacs-mc-clear-at target))
              ((= target (point)))
              (t (eemacs-mc--keep-point) (deactivate-mark) (goto-char target)))))))

(defun eemacs-mc--run (cmd shifted)
  "Run CMD at this cursor (point and mark already set up)."
  (cond
   ((and mark-active (or (memq cmd eemacs-mc--replaces-region) (eq (get cmd 'delete-selection) t)))
    (delete-region (region-beginning) (region-end))
    (setq mark-active nil)
    (unless (memq cmd '(delete-backward-char delete-char backward-delete-char-untabify delete-forward-char))
      (call-interactively cmd)))
   ((memq cmd '(next-line previous-line))   ; the goal column is per cursor
    (when shifted (unless mark-active (push-mark nil t t)))
    (let ((col (current-column)))
      (forward-line (if (eq cmd 'next-line) 1 -1))
      (move-to-column col)))
   (t (call-interactively cmd))))

(defun eemacs-mc--each-p (cmd)
  "Does CMD run at every cursor? The list above, and anything that types:
modes' electric keys carry `delete-selection', as self-insert does."
  (or (memq cmd eemacs-mc--each)
      (and (symbolp cmd) (get cmd 'delete-selection) t)))

(defun eemacs-mc--post ()
  "After a command: replay it at the other cursors; merge cursors that met."
  (when (and eemacs-mc--cursors (not (minibufferp)))
    (cond
     ((memq this-command '(keyboard-quit undo undo-redo)) nil)
     ((eemacs-mc--each-p this-command)
      (let* ((cmd this-command)
             (shifted this-command-keys-shift-translated)
             (real-pt (point-marker))
             (real-mk (and (mark t) (copy-marker (mark t))))
             (real-active mark-active))
        (dolist (c eemacs-mc--cursors)
          (goto-char (car c))
          (if (cadr c) (progn (set-marker (mark-marker) (cadr c)) (setq mark-active t))
            (setq mark-active nil))
          (when (and mark-active (memq cmd eemacs-mc--motion) (not shifted)) (setq mark-active nil))
          (condition-case nil
              (let ((deactivate-mark nil) (this-command cmd))
                (eemacs-mc--run cmd shifted))
            (error nil))
          (set-marker (car c) (point))
          (if mark-active
              (setcar (cdr c) (if (cadr c) (set-marker (cadr c) (mark t)) (copy-marker (mark t))))
            (when (cadr c) (set-marker (cadr c) nil))
            (setcar (cdr c) nil)))
        (goto-char real-pt)
        (if real-mk (set-marker (mark-marker) real-mk) (set-marker (mark-marker) nil))
        (setq mark-active real-active)
        (set-marker real-pt nil)
        (when real-mk (set-marker real-mk nil)))
      ;; cursors that ran into each other (or into point) become one
      (let ((seen (list (point))) keep)
        (dolist (c (reverse eemacs-mc--cursors))
          (let ((p (marker-position (car c))))
            (if (memql p seen) (set-marker (car c) nil)
              (push p seen) (push c keep))))
        (setq eemacs-mc--cursors keep))))))

(defun eemacs--collapse-on-move ()
  "Plain arrows end a selection (as in every editor), shifted ones extend it."
  (when (and (use-region-p) (memq this-command eemacs-mc--motion)
             (not this-command-keys-shift-translated))
    (deactivate-mark)))

;;; The mode

(defvar eemacs--zed-saved nil "Values the mode changed, to put back.")

(defconst eemacs--zed-settings
  '((make-backup-files . nil) (create-lockfiles . nil) (use-short-answers . t)
    (scroll-conservatively . 101) (shift-select-mode . t)
    (save-interprogram-paste-before-kill . t) (isearch-wrap-pause . no) (isearch-lazy-count . t)
    (lazy-highlight-initial-delay . 0)
    ;; the frontends mark a problem's line in the gutter: flymake's own
    ;; margin glyph (‼) beside it would be a second marker
    (flymake-indicator-type . nil)
    ;; documentation is the hover card's (and Ctrl+K Ctrl+I's); eldoc writing
    ;; "string-literal / M-x eglot-code-actions: ..." under the code is Lisp
    (eldoc-display-functions . nil)
    ;; a quick fix is the gutter's bulb, not a "M-x ..." hint
    (eglot-code-action-indications . (margin))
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
        (setq eemacs--zed-saved
              (append (mapcar (lambda (s) (cons (car s) (if (default-boundp (car s)) (default-value (car s))
                                                          'eemacs--unbound)))
                              eemacs--zed-settings)
                      (list (cons 'delete-selection-mode delete-selection-mode)
                            (cons 'electric-pair-mode electric-pair-mode)
                            (cons 'transient-mark-mode transient-mark-mode))))
        (dolist (s eemacs--zed-settings) (set-default (car s) (cdr s)))
        (delete-selection-mode 1)
        (add-hook 'pre-command-hook #'eemacs--undo-pre -90)   ; before delete-selection's
        (add-hook 'post-command-hook #'eemacs--undo-post)
        (add-hook 'pre-command-hook #'eemacs--collapse-on-move)
        (add-hook 'post-command-hook #'eemacs-mc--post 50)
        (electric-pair-mode 1)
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
        ;; a library loaded later defaults it again (defcustom): unbind it
        ((guard (eq (cdr s) 'eemacs--unbound)) (makunbound (car s)))
        (_ (set-default (car s) (cdr s)))))
    (setq eemacs--zed-saved nil)))

(defun eemacs-set-profile (profile platform)
  "PROFILE `beginner' (Zed's keys and behaviour) or `emacs' (Emacs's).
PLATFORM `mac' keeps Ctrl as the text keys and puts Zed's on Cmd."
  (setq eemacs-beginner (eq profile 'beginner))
  (eemacs-zed-mode (if eemacs-beginner 1 -1))
  (setq eemacs-zed-ctrl (and eemacs-beginner (not (eq platform 'mac)))))

(defgroup eemacs nil "The eemacs editor." :group 'environment)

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

(provide 'eemacs-keys)
;;; eemacs-keys.el ends here
