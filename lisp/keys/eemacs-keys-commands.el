;;; eemacs-keys-commands.el --- Beginner mode: what a newcomer's keys run  -*- lexical-binding: t -*-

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
  "Select the whole file (in a prompt, what's typed: its label can't be typed over)."
  (interactive)
  (push-mark (point-max) t t)
  (goto-char (if (minibufferp) (minibuffer-prompt-end) (point-min))))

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

(defun eemacs--indent-width () (if indent-tabs-mode tab-width standard-indent))   ; as the file indents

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

(defun eemacs--utf-8-p ()
  "The UTF-8 coding system this file is saved in, or nil if it is another:
known, Emacs needn't read the whole text to choose one."
  (let* ((cs buffer-file-coding-system) (eol (and cs (coding-system-eol-type cs))))
    (when (memq (and cs (coding-system-base cs)) '(nil utf-8 undecided prefer-utf-8 us-ascii))
      (pcase eol (1 'utf-8-dos) (2 'utf-8-mac) (_ 'utf-8-unix)))))

(defun eemacs-save ()
  "Save the file (an untitled one asks where)."
  (interactive)
  (if buffer-file-name
      (let ((save-silently eemacs-beginner) (was (buffer-modified-p)))
        (message nil)
        (let ((coding-system-for-write (or coding-system-for-write (eemacs--utf-8-p)))) (save-buffer))
        ;; a word from the hooks (it couldn't be formatted) stays
        (when (and eemacs-beginner was (not (buffer-modified-p)) (not (current-message)))
          (message "Saved %s" (file-name-nondirectory buffer-file-name)))
        (when (and eemacs-beginner (not was) (not (current-message)))
          (message "No changes to save")))
    (eemacs-save-as)
    (setq eemacs--untitled nil)))

(defun eemacs-save-as ()
  "Save this file under another name."
  (interactive)
  (let ((save-silently eemacs-beginner))
    (call-interactively #'write-file)
    (cl-incf eemacs--files-changed)   ; the panel shows the new file
    (when (and eemacs-beginner buffer-file-name)
      (message "Saved %s" (file-name-nondirectory buffer-file-name)))))

(defvar eemacs--closed nil "Files closed, newest first (Ctrl+Shift+T reopens).")
(defun eemacs--note-closed ()
  (when buffer-file-name (push buffer-file-name eemacs--closed)))
(add-hook 'kill-buffer-hook #'eemacs--note-closed)

(defun eemacs-close ()
  "Close this tab (asks first when the file has unsaved changes); a pane with
none left closes."
  (interactive)
  (let ((w (selected-window)))
    (cond ((not eemacs-beginner) (eemacs--close-buffer (current-buffer)))
          ((window-parameter w 'window-side) (delete-window w))
          ((memq (current-buffer) (eemacs--pane-list w)) (eemacs--pane-close w (current-buffer)))
          ((cdr (eemacs--panes)) (delete-window w))
          (t (message "Nothing to close")))))

(defun eemacs-reopen-closed ()
  "Reopen the file closed last."
  (interactive)
  (let ((f (seq-find #'file-exists-p eemacs--closed)))
    (if f (progn (setq eemacs--closed (delete f eemacs--closed)) (find-file f))
      (message "No closed file to reopen"))))

(defun eemacs-quick-open ()
  "Go to a file in the project (or anywhere, outside a project)."
  (interactive)
  (if (or eemacs-beginner (and (fboundp 'project-current) (project-current)))
      (if eemacs-beginner (eemacs-files-open) (call-interactively #'project-find-file))
    (call-interactively #'find-file)))

(defun eemacs-find ()
  "Find in this file; the selection, if any, is what's searched for."
  (interactive)
  (if (bound-and-true-p eemacs--web-tab) (eemacs-web-find)
  (let* ((s (and (use-region-p) (buffer-substring-no-properties (region-beginning) (region-end))))
         ;; lines selected: the search is kept to them (and they stay marked)
         (lines (and s (string-match-p "\n" s) (cons (region-beginning) (region-end)))))
    (when s (goto-char (region-beginning)) (deactivate-mark))
    (isearch-mode t)
    (cond ((and lines isearch-mode (fboundp 'eemacs--find-keep-to)) (eemacs--find-keep-to (car lines) (cdr lines)))
          (s (isearch-yank-string s))))))

(defun eemacs-split-right ()
  "Split the pane; the cursor goes to the new one."
  (interactive)
  (when (fboundp 'eemacs--out-of-panel) (eemacs--out-of-panel))
  (select-window (split-window-right)))

(defun eemacs--file-tab (step)
  (let* ((tabs (eemacs--tab-buffers))
         (i (or (seq-position tabs (current-buffer)) -1)))
    (when tabs (switch-to-buffer (nth (mod (+ i step) (length tabs)) tabs)))))
(defun eemacs-next-tab () "Next tab." (interactive) (eemacs--file-tab 1))
(defun eemacs-previous-tab () "Previous tab." (interactive) (eemacs--file-tab -1))

(defun eemacs-format ()
  "Format the file (with the language server when there is one)."
  (interactive)
  (cond ((and (fboundp 'eglot-managed-p) (eglot-managed-p)) (call-interactively #'eglot-format-buffer))
        ;; no server: the mode's own indentation, where it has one (plain text's
        ;; lines up each line with the words above it)
        ((or (not (derived-mode-p 'prog-mode 'sgml-mode 'nxml-mode 'conf-mode)) (derived-mode-p 'eemacs-code-mode)
             (memq indent-line-function '(indent-relative indent-relative-first-indent-point)))
         (message "Nothing here formats %s: its language server would" (eemacs--mode-name)))
        (t (indent-region (point-min) (point-max)))))

(defun eemacs-quick-fix ()
  "Fixes and refactorings the language server offers here."
  (interactive)
  (if (and (fboundp 'eglot-managed-p) (eglot-managed-p))
      (call-interactively #'eglot-code-actions)
    (message "No quick fixes here")))

(defun eemacs-quick-fix-click (id)
  "A click on the gutter's bulb in window ID: the fixes offered at the cursor."
  (when-let* ((w (eemacs--window id)))
    (select-window w)
    ;; one fix on offer is made at once: say that, not "[eglot] applying 1 edits..."
    (let ((tick (buffer-chars-modified-tick)))
      (let ((inhibit-message (bound-and-true-p eemacs-beginner)))
        (call-interactively #'eemacs-quick-fix))
      (when (and (bound-and-true-p eemacs-beginner) (/= tick (buffer-chars-modified-tick)))
        (message "Fixed. Ctrl+Z undoes it")))))

(defun eemacs-sticky-click (id line)
  "A click on a line pinned at the top of window ID: go to LINE (0-based)."
  (when-let* ((w (eemacs--window id)))
    (select-window w)
    (unless (region-active-p) (push-mark nil t))
    (goto-char (point-min))
    (forward-line line)
    (back-to-indentation)))

(defun eemacs-rename ()
  "Rename the symbol everywhere (needs a language server)."
  (interactive)
  (if (and (fboundp 'eglot-managed-p) (eglot-managed-p))
      (let ((old (thing-at-point 'symbol t)))
        (if (not old) (message "Put the cursor on a name first")
          (let ((new (string-trim (minibuffer-with-setup-hook
                                      #'eemacs-select-all   ; typing replaces the old name
                                    (read-string (format "Rename %s to: " old) old)))))
            (unless (member new (list "" old))
              (eemacs--plainly (format "%s can't be renamed" old)
                (let ((inhibit-message t)) (eglot-rename new))
                (message "Renamed %s to %s" old new))))))
    (message "Renaming needs a language server for this file")))

(defun eemacs-git ()
  "Version control: magit when installed; else a beginner gets the everyday
things to choose from, and Emacs Mode vc-dir."
  (interactive)
  (let ((root (or (and (project-current) (project-root (project-current))) default-directory)))
    (cond ((and eemacs-beginner (bound-and-true-p eemacs-has-panels)) (eemacs--dock "git"))
          ((not (vc-responsible-backend root t))
           (message "This folder isn't in version control"))
          ((fboundp 'magit-status) (call-interactively 'magit-status))
          ((and eemacs-beginner (locate-dominating-file root ".git"))
           (eemacs--git-choose (expand-file-name (locate-dominating-file root ".git"))))
          (t (vc-dir root)))))

(defun eemacs--git-lines (&rest args)
  "What git ARGS prints, as lines (nil when it fails)."
  (ignore-errors (apply #'process-lines "git" "--no-optional-locks" args)))

(defun eemacs--reread-files ()
  "Show what files have now, where another program changed them."
  (let ((inhibit-message t))
    (dolist (b (buffer-list))
      (with-current-buffer b
        (when (and buffer-file-name (not (buffer-modified-p)) (file-exists-p buffer-file-name) (not (verify-visited-file-modtime b)))
          (ignore-errors (revert-buffer t t t)))))))

(defun eemacs--git-run (root busy done &rest args)
  "Run git ARGS in ROOT in the background; say BUSY, then DONE or git's error."
  (let ((default-directory root)
        (process-environment (append '("GIT_TERMINAL_PROMPT=0" "GIT_EDITOR=true") process-environment))
        (out (generate-new-buffer " *eemacs-git*")))
    (message "%s" busy)
    (make-process
     :name "eemacs-git" :buffer out :noquery t :connection-type 'pipe :command (cons "git" args)
     :sentinel (lambda (p _)
                 (unless (process-live-p p)
                   (let ((said (with-current-buffer out (string-trim (buffer-string)))))
                     (kill-buffer out)
                     (cl-incf eemacs--files-changed)   ; the panel reads git again
                     (eemacs--reread-files)
                     (message "%s" (if (zerop (process-exit-status p)) done
                                     (concat "Git: " (car (last (split-string said "\n"))))))))))))

(defun eemacs--git-choose (root)
  (let* ((default-directory root)
         (n (length (eemacs--git-lines "status" "--porcelain")))
         (branch (or (car (eemacs--git-lines "branch" "--show-current")) ""))
         (commit (format "Commit all changes (%d %s)" n (if (= n 1) "file" "files"))))
    (pcase (apply #'eemacs--choose (if (string-empty-p branch) "Git: " (format "Git, on %s: " branch))
                  (append (and (> n 0) (list commit "See all changes"))
                          '("Push" "Pull" "Switch branch" "New branch")))
      ((pred (equal commit))
       (save-some-buffers t (lambda () (and buffer-file-name (file-in-directory-p buffer-file-name root))))
       (let ((text (string-trim (read-string "Describe the change: "))))
         (if (string-empty-p text) (message "No description, nothing committed")
           (if (zerop (call-process "git" nil nil nil "add" "-A"))
               (eemacs--git-run root "Committing…" (format "Committed: %s" text) "commit" "-m" text)
             (message "Git couldn't add the files")))))
      ("See all changes" (vc-root-diff nil))
      ("Push" (if (eemacs--git-lines "rev-parse" "--abbrev-ref" "@{upstream}")
                  (eemacs--git-run root "Pushing…" "Pushed" "push")
                (eemacs--git-run root "Pushing…" (format "Pushed %s" branch) "push" "-u" "origin" "HEAD")))
      ("Pull" (eemacs--git-run root "Pulling…" "Up to date" "pull" "--ff-only"))
      ("Switch branch"
       (let ((to (apply #'eemacs--choose "Switch to branch: "
                        (eemacs--git-lines "branch" "--format=%(refname:short)"))))
         (eemacs--git-run root (format "Switching to %s…" to) (format "On %s" to) "switch" to)))
      ("New branch"
       (let ((name (replace-regexp-in-string "[ \t]+" "-" (string-trim (read-string "New branch name: ")))))
         (unless (string-empty-p name)
           (eemacs--git-run root (format "Making %s…" name) (format "On %s" name) "switch" "-c" name)))))))

(defun eemacs-escape ()
  "Escape: close the popup, the prompt or the search, stop filling in a
snippet, or drop the selection."
  (interactive)
  (cond ((and (fboundp 'eemacs-popup--open-p) (eemacs-popup--open-p)) (eemacs-popup-close))
        (eemacs-mc--cursors (eemacs-mc-clear))
        ((bound-and-true-p eemacs-snippet-mode) (deactivate-mark) (eemacs-snippet-exit))
        ((minibufferp) (abort-minibuffers))
        ((use-region-p) (deactivate-mark))
        ((active-minibuffer-window) (abort-minibuffers))))

(provide 'eemacs-keys-commands)
;;; eemacs-keys-commands.el ends here
