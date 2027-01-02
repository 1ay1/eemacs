;;; eemacs-keys-maps.el --- the keymaps of Beginner mode  -*- lexical-binding: t -*-

;;; Keymaps

;; bound below, but flymake.el doesn't autoload them: the keys and the
;; problems counter failed until something else had loaded it

(dolist (f '(flymake-goto-next-error flymake-goto-prev-error flymake-show-buffer-diagnostics))
  (autoload f "flymake" nil t))

(defconst eemacs--openers
  '(eemacs-quick-open execute-extended-command eemacs-search-project eemacs-find eemacs-go-to-symbol
    find-file eemacs-open-file eemacs-git eemacs-new-file eemacs--settings eemacs-extensions eemacs-replace eemacs-save-as)
  "Commands that open something else: from a prompt they replace it, as one
palette replaces another in Zed.  Not Go to Line: its key, Ctrl+G, cancels.")
(defconst eemacs--files-own
  '(eemacs-save eemacs-close eemacs-reopen-closed eemacs-select-line eemacs-comment eemacs-delete-line eemacs-mc-next
    eemacs-mc-all eemacs-toggle-panel eemacs-next-tab eemacs-previous-tab eemacs-suggest eemacs-quick-fix eemacs-format
    eemacs-split-right eemacs-close-window eemacs-project-symbols eemacs-open-project eemacs-undo-selection eemacs-quit)
  "Commands for the file: their keys do nothing while a prompt is asking.")
(defun eemacs--outside-minibuffer (cmd)
  "Key filter: CMD outside the minibuffer; there the prompt's own keys stay.
A key that is the file's (Ctrl+S, Ctrl+W) does nothing in a beginner's prompt:
underneath it is one of Emacs's, that would search or cut in what was typed."
  (cond ((bound-and-true-p eemacs-complete--asking-keys) cmd)   ; the palette, for the key to show
        ((and eemacs-beginner (memq cmd eemacs--openers) (active-minibuffer-window))
         (lambda () (interactive) (eemacs--leave-prompt (call-interactively cmd))))
        ((not (minibufferp)) cmd)
        ((and eemacs-beginner (memq cmd eemacs--files-own)) #'ignore)))

(defun eemacs--bind (map key cmd &optional everywhere)
  (define-key map (kbd key)
              (if everywhere cmd `(menu-item "" ,cmd :filter eemacs--outside-minibuffer))))

(defconst eemacs--zed-keys
  ;; (KEY COMMAND EVERYWHERE): the Ctrl part of Zed's keymap (Cmd on a Mac)
  '(("s" eemacs-save) ("S-s" eemacs-save-as) ("n" eemacs-new-file) ("o" eemacs-open-file)
    ("w" eemacs-close) ("S-t" eemacs-reopen-closed) ("q" eemacs-quit)
    ("p" eemacs-quick-open) ("S-p" execute-extended-command) ("S-f" eemacs-search-project)
    ("f" eemacs-find) ("h" eemacs-replace) ("g" goto-line) ("S-o" eemacs-go-to-symbol)
    ("z" undo t) ("y" undo-redo t) ("S-z" undo-redo t)   ; the last is the one shown
    ("x" eemacs-cut t) ("c" eemacs-copy t) ("v" eemacs-paste t) ("a" eemacs-select-all t)
    ("l" eemacs-select-line) ("/" eemacs-comment) ("S-k" eemacs-delete-line)
    ("d" eemacs-mc-next) ("S-l" eemacs-mc-all) ("M-<up>" eemacs-mc-add-above) ("M-<down>" eemacs-mc-add-below)
    ("<return>" eemacs-newline-below) ("S-<return>" eemacs-newline-above)
    ("<backspace>" eemacs-delete-word-left t) ("<delete>" eemacs-delete-word-right t)
    ("<tab>" eemacs-next-tab) ("S-<tab>" eemacs-previous-tab)
    ("<next>" eemacs-next-tab) ("<prior>" eemacs-previous-tab)
    ("\\" eemacs-split-right) ("SPC" eemacs-suggest) ("." eemacs-quick-fix)
    ("S-i" eemacs-format) ("S-m" eemacs-problems) ("S-g" eemacs-git)
    ("S-w" eemacs-close-window) ("," eemacs--settings) ("S-x" eemacs-extensions)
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
any part of them; y and n answer Yes and No)."
  (let ((completion-styles '(basic substring)) (completion-ignore-case t))
    (minibuffer-with-setup-hook
        (lambda ()
          (when (member "Yes" choices)
            ;; (in a map of this question's own: `local-set-key' would write y and n into the
            ;; map every prompt that must match shares, and the palette after it would answer
            ;; "No" to the first n typed)
            (let ((m (make-sparse-keymap)))
              (set-keymap-parent m (current-local-map))
              (dolist (k '(("y" . "Yes") ("n" . "No")))
                (define-key m (car k) (lambda () (interactive)
                                        (delete-minibuffer-contents) (insert (cdr k)) (exit-minibuffer))))
              (use-local-map m)))
          ;; a few answers ("Save and close", "Close without saving", "Keep editing"): a letter
          ;; goes to the one that starts with it, and never hides the others
          (when (and (not (member "Yes" choices)) (<= (length choices) 5) (fboundp 'eemacs-complete--goto))
            (let ((m (make-sparse-keymap)))
              (set-keymap-parent m (current-local-map))
              (define-key m [remap self-insert-command]
                          (lambda () (interactive)
                            (let* ((c (downcase (string last-command-event)))
                                   (i (seq-position choices c (lambda (choice c) (string-prefix-p c (downcase choice))))))
                              (when i (eemacs-complete--goto i)))))
              (use-local-map m))))
      (completing-read prompt
                       (lambda (s p a)
                         (if (eq a 'metadata) '(metadata (category . choice) (display-sort-function . identity))
                           (complete-with-action a choices s p)))
                       nil t))))

(defconst eemacs--plain-questions
  '(("\\`\\(.*\\) has changed since visited or saved\\. +Save anyway" . "%s was changed on disk since you opened it. Save over that")
    ("\\`File [`'\u2018]?\\(.*?\\)['\u2019]? \\(?:already \\)?exists; overwrite" . "%s is there already. Replace it")
    ("\\`\\(.*\\) changed on disk; really edit the buffer" . "%s was changed on disk since you opened it. Edit this copy anyway"))
  "(REGEXP . WORDS): questions of Emacs's where yes can lose work, in plain words; No is the answer Enter gives.")

(defun eemacs--yes-or-no (ask prompt)
  "A beginner answers a yes/no question with a click, the arrows or y / n."
  (if (or (not eemacs-beginner) noninteractive executing-kbd-macro) (funcall ask prompt)
    (let* ((q (replace-regexp-in-string "[ ?]*\\((y or n)\\|(yes or no)\\)?[ :]*\\'" "" prompt))
           (plain (seq-some (lambda (e) (and (string-match (car e) q)
                                             (format (cdr e) (file-name-nondirectory (match-string 1 q)))))
                            eemacs--plain-questions)))
      (equal "Yes" (if plain (eemacs--choose (concat plain "?") "No" "Yes")
                     (eemacs--choose (concat q "?") "Yes" "No"))))))
(dolist (f '(y-or-n-p yes-or-no-p))
  (advice-add f :around #'eemacs--yes-or-no '((name . eemacs-choose))))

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

;;; (The terminal panel is eemacs-terminal.el.)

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
    (eemacs--bind m "<f7>" #'eemacs-next-conflict)
    (eemacs--bind m "S-<f7>" #'eemacs-previous-conflict)
    (eemacs--bind m "<f8>" #'eemacs-next-problem)
    (eemacs--bind m "S-<f8>" #'eemacs-previous-problem)
    (eemacs--bind m "<f12>" #'eemacs-go-to-definition)
    (eemacs--bind m "S-<f12>" #'eemacs-find-references)
    (eemacs--bind m "M-<up>" #'eemacs-move-line-up)
    (eemacs--bind m "M-<down>" #'eemacs-move-line-down)
    (eemacs--bind m "M-S-<up>" #'eemacs-duplicate-line-up)
    (eemacs--bind m "M-S-<down>" #'eemacs-duplicate-line-down)
    (eemacs--bind m "M-z" #'eemacs-toggle-wrap)   ; (as VS Code has it; Zed's is Ctrl+K Z)
    (eemacs--bind m "<tab>" #'eemacs-tab)
    (eemacs--bind m "TAB" #'eemacs-tab)
    (eemacs--bind m "<backtab>" #'eemacs-backtab)
    (eemacs--bind m "S-<tab>" #'eemacs-backtab)
    ;; a Mac's Cmd+arrows: line and file ends
    (eemacs--bind m "s-<left>" #'move-beginning-of-line t)
    (eemacs--bind m "s-<right>" #'move-end-of-line t)
    (eemacs--bind m "s-<up>" #'beginning-of-buffer t)
    (eemacs--bind m "s-<down>" #'end-of-buffer t)
    (eemacs--bind m "s-<backspace>" (lambda () (interactive "*") (delete-region (line-beginning-position) (point))) t)
    (define-key m [remap backward-kill-word] #'eemacs-delete-word-left)
    (define-key m [remap kill-word] #'eemacs-delete-word-right)
    m)
  "Zed's keys that need no Ctrl (and Cmd's, on a Mac).")

;; ahead of every mode's keys; the completion popup (lisp/code/) goes
;; in front of these, so its RET/TAB/arrows win while it's open
(add-to-list 'emulation-mode-map-alists
             `((eemacs-zed-ctrl . ,eemacs-zed-ctrl-map) (eemacs-zed-mode . ,eemacs-zed-map)))
(when (boundp 'eemacs-snippet-map)   ; Tab goes to a snippet's next place to fill in
  (add-to-list 'emulation-mode-map-alists `((eemacs-snippet-mode . ,eemacs-snippet-map))))
(when (boundp 'eemacs-popup-map)
  (add-to-list 'emulation-mode-map-alists `((eemacs-popup-mode . ,eemacs-popup-map))))

;; Find (Ctrl+F) the way a find bar works: Enter next, Shift+Enter previous,
;; Escape done (the match selected), Ctrl+V pastes into the search
(defun eemacs-find-leave ()
  "Close the find bar; the match it was at is selected."
  (interactive)
  (let ((beg (and isearch-success (not (string-empty-p isearch-string)) isearch-other-end)))
    (isearch-exit)
    (when (and beg (/= beg (point)) eemacs-beginner (not (bound-and-true-p eemacs-vim)))
      (push-mark beg t t))))
(defun eemacs--in-zed (cmd) (and (bound-and-true-p eemacs-zed-mode) cmd))
(defun eemacs--in-replace (cmd) (and (bound-and-true-p eemacs-zed-mode) eemacs--find-replace cmd))
(with-eval-after-load 'isearch
  (dolist (b '(("<escape>" . eemacs-find-leave) ("<return>" . eemacs-find-enter)
               ("S-<return>" . eemacs-find-previous) ("<f3>" . eemacs-find-next)
               ("S-<f3>" . eemacs-find-previous) ("C-f" . eemacs-find-next)
               ("C-v" . isearch-yank-kill) ("s-v" . isearch-yank-kill) ("s-f" . isearch-repeat-forward)))
    (define-key isearch-mode-map (kbd (car b)) `(menu-item "" ,(cdr b) :filter eemacs--in-zed)))
  (define-key isearch-mode-map (kbd "RET")
              `(menu-item "" eemacs-find-enter :filter ,(lambda (cmd) (if (bound-and-true-p eemacs-zed-mode) cmd 'isearch-exit))))
  ;; the bar's fields are text fields: the arrows, Home and End move in them
  ;; (not in the file, with the bar gone), Shift selects, Ctrl+A is all of it
  (dolist (b '(("<left>" . eemacs-find-left) ("<right>" . eemacs-find-right) ("<home>" . eemacs-find-home) ("<end>" . eemacs-find-end)
               ("S-<left>" . eemacs-find-select-left) ("S-<right>" . eemacs-find-select-right)
               ("S-<home>" . eemacs-find-select-home) ("S-<end>" . eemacs-find-select-end)
               ("C-a" . eemacs-find-select-all) ("s-a" . eemacs-find-select-all) ("<delete>" . eemacs-find-delete-forward)
               ("<deletechar>" . eemacs-find-delete-forward)))
    (define-key isearch-mode-map (kbd (car b)) `(menu-item "" ,(cdr b) :filter eemacs--in-find-bar)))
  (dolist (b '(("C-c" . eemacs-find-copy) ("C-x" . eemacs-find-cut)))
    (define-key isearch-mode-map (kbd (car b)) `(menu-item "" ,(cdr b) :filter eemacs--in-find-selection)))
  ;; while it replaces too: Tab is the other field, Ctrl+Alt+Enter (Zed's
  ;; Ctrl+Enter) every match.  Ctrl+H, isearch's help in Emacs Mode, is Replace.
  (dolist (b '(("<tab>" . eemacs-find-other-field) ("TAB" . eemacs-find-other-field)
               ("C-M-<return>" . eemacs-find-replace-all) ("C-<return>" . eemacs-find-replace-all)))
    (define-key isearch-mode-map (kbd (car b)) `(menu-item "" ,(cdr b) :filter eemacs--in-replace)))
  (let ((help (lookup-key isearch-mode-map (kbd "C-h"))))
    (define-key isearch-mode-map (kbd "C-h")
                `(menu-item "" eemacs-replace :filter ,(lambda (cmd) (if (bound-and-true-p eemacs-zed-mode) cmd help))))))

;; Replace (Ctrl+H) is the find bar with a second field, as in every editor:
;; what is searched for is found as it is typed, Tab goes to what replaces
;; it, Enter replaces the match the search is at and goes to the next, and
;; Ctrl+Alt+Enter replaces them all.  With lines selected, only in them.
(defvar isearch-filter-predicate) (defvar isearch-lazy-highlight-last-string)
(defface eemacs-find-scope '((t :inherit secondary-selection))
  "The lines a find-and-replace is kept to." :group 'eemacs)

(defun eemacs--find-regexp ()
  "What the running search looks for, as a regexp."
  (cond ((functionp isearch-regexp-function) (funcall isearch-regexp-function isearch-string))
        (isearch-regexp-function (word-search-regexp isearch-string))
        (isearch-regexp isearch-string) (t (regexp-quote isearch-string))))
(defun eemacs--find-fold ()
  (and isearch-case-fold-search (isearch-no-upper-case-p isearch-string isearch-regexp)))

(defun eemacs--find-replacement ()
  "What replaces a match, as `replace-match' has it."
  (if (and (eemacs--find-pattern-p) (not isearch-regexp)) (eemacs-pattern-replacement eemacs--find-replace) eemacs--find-replace))

(defun eemacs--find-in-p (beg end)
  (and (or (null eemacs--find-in) (and (>= beg (nth 0 eemacs--find-in)) (<= end (nth 1 eemacs--find-in))))
       (isearch-filter-visible beg end)))
(defun eemacs--find-keep-to (beg end)
  "Keep the search that follows to BEG..END, and mark them."
  (let ((o (make-overlay beg end)))
    (overlay-put o 'face 'eemacs-find-scope)
    (setq eemacs--find-in (list (copy-marker beg) (copy-marker end t) o))
    (setq-local isearch-filter-predicate #'eemacs--find-in-p)))
(defun eemacs--find-replace-end ()
  ;; (Emacs's own line for the search stays in the echo area when it ends with nothing typed)
  (when (and (bound-and-true-p eemacs-beginner) (string-match-p "I-search" (or (current-message) ""))) (message nil))
  (setq eemacs--find-replace nil eemacs--find-replace-focus nil eemacs--find-note nil)
  (when eemacs--find-in
    (let ((b (marker-buffer (nth 0 eemacs--find-in))))
      (when (buffer-live-p b) (with-current-buffer b (kill-local-variable 'isearch-filter-predicate))))
    (delete-overlay (nth 2 eemacs--find-in))
    (set-marker (nth 0 eemacs--find-in) nil)
    (set-marker (nth 1 eemacs--find-in) nil)
    (setq eemacs--find-in nil)))
(add-hook 'isearch-mode-end-hook #'eemacs--find-replace-end)

(defun eemacs--find-changed ()
  "The text changed under the search: its matches are counted and marked again."
  (setq isearch-lazy-highlight-last-string nil isearch-other-end nil))

(defun eemacs-replace ()
  "Find and replace in this file (or in the selected lines)."
  (interactive)
  (barf-if-buffer-read-only)
  (unless isearch-mode (eemacs-find))   ; (with lines selected it keeps to them)
  (when isearch-mode
    ;; what to find is there already (it was selected, or typed): on to what replaces it
    (setq eemacs--find-replace (or eemacs--find-replace "")
          eemacs--find-replace-focus (not (string-empty-p isearch-string)))
    (isearch-update)))

(defun eemacs-find-toggle-replace ()
  "The find bar's arrow: show the field that replaces, or only find."
  (when isearch-mode
    (if eemacs--find-replace (setq eemacs--find-replace nil eemacs--find-replace-focus nil)
      (barf-if-buffer-read-only)
      (setq eemacs--find-replace "" eemacs--find-replace-focus (not (string-empty-p isearch-string))))
    (isearch-update)))

(defun eemacs-find-focus (replace)
  "A click in one of the find bar's fields: typing goes to it."
  (when (and isearch-mode eemacs--find-replace)
    (setq eemacs--find-replace-focus (and replace t))
    (isearch-message)))
(defun eemacs-find-other-field ()
  "From what is searched for to what replaces it, and back."
  (interactive)
  (eemacs-find-focus (not eemacs--find-replace-focus)))

(defun eemacs-find-enter ()
  "Enter in the find bar: the next match; in the field that replaces, replace this one."
  (interactive)
  (cond ((and eemacs--find-replace eemacs--find-replace-focus) (eemacs-find-replace-one))
        ((bound-and-true-p eemacs-vim--commands) (isearch-exit))   ; (after "/", Enter goes there, and n is the next)
        (t (eemacs-find-next))))
(declare-function eemacs-find-next "eemacs-find-options") (declare-function eemacs-find-previous "eemacs-find-options")

(defun eemacs-find-replace-one ()
  "Replace the match the search is at, and go to the next."
  (interactive)
  (when (and isearch-mode eemacs--find-replace)
    (if (not (and isearch-success isearch-other-end (not (string-empty-p isearch-string))
                  (/= (point) isearch-other-end)))
        (isearch-repeat-forward)   ; on no match yet: to the next one
      (let ((beg (min (point) isearch-other-end)) (end (max (point) isearch-other-end))
            (re (eemacs--find-regexp)) (case-fold-search (eemacs--find-fold)))
        (condition-case nil
            (progn
              (goto-char beg)
              (if (and (looking-at re) (= (match-end 0) end))
                  (replace-match (eemacs--find-replacement) t (not (eemacs--find-pattern-p)))
                (delete-region beg end)
                (insert eemacs--find-replace))
              (eemacs--find-changed)
              (isearch-repeat-forward))
          (error (goto-char end) (message "That can't be put in its place: check the \\ in it")))))))

(defun eemacs-find-replace-all ()
  "Replace every match (in the selected lines, when the search is kept to them)."
  (interactive)
  (when (and isearch-mode eemacs--find-replace (not (string-empty-p isearch-string)))
    (let ((re (eemacs--find-regexp)) (case-fold-search (eemacs--find-fold))
          (to (eemacs--find-replacement)) (literal (not (eemacs--find-pattern-p))) (n 0)
          (end (copy-marker (if eemacs--find-in (nth 1 eemacs--find-in) (point-max)) t)))
      (condition-case nil
          ;; what is replaced are the matches there are now, the ones marked: not one that replacing another makes
          (let* ((start (if eemacs--find-in (nth 0 eemacs--find-in) (point-min))) found
                 (find (lambda (most)
                         (setq found nil n 0)
                         (goto-char start)
                         (while (and (<= n most) (< (point) end) (re-search-forward re end t))
                           (if (= (match-beginning 0) (match-end 0)) (if (< (point) end) (forward-char 1) (goto-char end))
                             (push (match-data t) found)
                             (setq n (1+ n))))))
                 (all (lambda () (dolist (m found) (set-match-data m) (replace-match to t literal)))))
            (save-excursion
              (funcall find eemacs--many-changes)
              (if (<= n eemacs--many-changes) (funcall all)
                ;; (`face': the old words' colour on the new ones, till they are parsed)
                (unless (setq n (and (fboundp 'elispp-replace-all) (elispp-replace-all re to literal start end 'face)))
                  (funcall find most-positive-fixnum)
                  (eemacs--at-once start (marker-position end) all)))))
        (error (message "That can't be put in its place: check the \\ in it")))
      (set-marker end nil)
      ;; the search goes on, with nothing left to find (unless what replaced it has it)
      (eemacs--find-changed)
      (goto-char (min isearch-opoint (point-max)))
      (setq isearch-success t isearch-error nil)
      (isearch-search)
      (isearch-push-state)
      (isearch-update)
      (when (> n 0)
        (setq eemacs--find-note (cons isearch-string (format "%d replaced" n)))
        (message "Replaced %d %s" n (if (= n 1) "match" "matches"))))))

;; typing, while the field that replaces has the keyboard
(defun eemacs--find-replacing-p () (and isearch-mode eemacs--find-replace eemacs--find-replace-focus))

;; The field with the keys, as a text field: a caret that isn't at its end,
;; and a selection.  With neither (`eemacs--find-caret' and `-mark' nil)
;; typing and erasing are isearch's own, at the end.
(defun eemacs--in-find-bar (cmd) (and (bound-and-true-p eemacs-zed-mode) (bound-and-true-p eemacs-has-panels) cmd))
(defun eemacs--in-find-selection (cmd) (and eemacs--find-mark (eemacs--in-find-bar cmd)))
(defun eemacs--find-text () (if (eemacs--find-replacing-p) eemacs--find-replace isearch-string))
(defun eemacs--find-at () (or eemacs--find-caret (length (eemacs--find-text))))
(defun eemacs--find-editing-p () (and (or eemacs--find-caret eemacs--find-mark) (eemacs--in-find-bar t)))
(defun eemacs--find-go (to &optional select)
  "The caret to column TO of the field; SELECT: what it passes is selected."
  (let* ((n (length (eemacs--find-text))) (from (eemacs--find-at)) (to (max 0 (min n to))))
    (setq eemacs--find-mark (and select (let ((m (or eemacs--find-mark from))) (and (/= m to) m)))
          eemacs--find-caret (and (or (< to n) eemacs--find-mark) to))
    (isearch-update)))
(defun eemacs--find-put (text caret)
  "The field is TEXT now, the caret at CARET in it, nothing selected."
  (setq eemacs--find-mark nil eemacs--find-caret (and (< caret (length text)) caret))
  (if (eemacs--find-replacing-p) (progn (setq eemacs--find-replace text) (isearch-update))
    ;; searched for again from where the match it was at began
    (when isearch-other-end (goto-char (min (point) isearch-other-end)))
    (setq isearch-string text isearch-message (mapconcat #'isearch-text-char-description text "")
          isearch-success t isearch-error nil isearch-other-end nil)
    (unless (string-empty-p text) (isearch-search))
    (isearch-push-state)
    (isearch-update)))
(defun eemacs--find-insert (s)
  "S where the caret is, in place of what is selected."
  (let* ((text (eemacs--find-text)) (at (eemacs--find-at)) (lo (min at (or eemacs--find-mark at))) (hi (max at (or eemacs--find-mark at))))
    (eemacs--find-put (concat (substring text 0 lo) s (substring text hi)) (+ lo (length s)))))
(defun eemacs--find-erase (forward)
  "Erase what is selected, else the character before (FORWARD: after) the caret."
  (let* ((text (eemacs--find-text)) (at (eemacs--find-at))
         (lo (if eemacs--find-mark (min at eemacs--find-mark) (if forward at (max 0 (1- at)))))
         (hi (if eemacs--find-mark (max at eemacs--find-mark) (if forward (min (length text) (1+ at)) at))))
    (if (= lo hi) (isearch-update) (eemacs--find-put (concat (substring text 0 lo) (substring text hi)) lo))))
(defun eemacs-find-left () (interactive)
  (eemacs--find-go (if eemacs--find-mark (min eemacs--find-mark (eemacs--find-at)) (1- (eemacs--find-at)))))
(defun eemacs-find-right () (interactive)
  (eemacs--find-go (if eemacs--find-mark (max eemacs--find-mark (eemacs--find-at)) (1+ (eemacs--find-at)))))
(defun eemacs-find-home () (interactive) (eemacs--find-go 0))
(defun eemacs-find-end () (interactive) (eemacs--find-go (length (eemacs--find-text))))
(defun eemacs-find-select-left () (interactive) (eemacs--find-go (1- (eemacs--find-at)) t))
(defun eemacs-find-select-right () (interactive) (eemacs--find-go (1+ (eemacs--find-at)) t))
(defun eemacs-find-select-home () (interactive) (eemacs--find-go 0 t))
(defun eemacs-find-select-end () (interactive) (eemacs--find-go (length (eemacs--find-text)) t))
(defun eemacs-find-select-all ()
  "All of the field that has the keys: what is typed next takes its place."
  (interactive)
  (let ((n (length (eemacs--find-text))))
    (setq eemacs--find-mark (and (> n 0) 0) eemacs--find-caret (and (> n 0) n))
    (isearch-update)))
(defun eemacs-find-delete-forward () (interactive) (eemacs--find-erase t))
(defun eemacs--find-selected ()
  (let ((at (eemacs--find-at)) (mark (or eemacs--find-mark (user-error "Nothing is selected in the find bar"))))
    (substring (eemacs--find-text) (min at mark) (max at mark))))
(defun eemacs-find-copy () (interactive) (kill-new (eemacs--find-selected)) (isearch-update))
(defun eemacs-find-cut () (interactive) (kill-new (eemacs--find-selected)) (eemacs--find-erase nil))
(defun eemacs--find-field-reset (&rest _) (setq eemacs--find-caret nil eemacs--find-mark nil))
(add-hook 'isearch-mode-hook #'eemacs--find-field-reset)
(add-hook 'isearch-mode-end-hook #'eemacs--find-field-reset)
(advice-add 'eemacs-find-focus :before #'eemacs--find-field-reset)

(defun eemacs--find-replace-type (f &rest args)
  (cond ((eemacs--find-editing-p) (eemacs--find-insert (string (or (car args) last-command-event))))
        ((not (eemacs--find-replacing-p)) (apply f args))
        (t (setq eemacs--find-replace (concat eemacs--find-replace (string (or (car args) last-command-event))))
           (isearch-message))))
(defun eemacs--find-replace-erase (f &rest args)
  (cond ((eemacs--find-editing-p) (eemacs--find-erase nil))
        ((not (eemacs--find-replacing-p)) (apply f args))
        (t (unless (string-empty-p eemacs--find-replace) (setq eemacs--find-replace (substring eemacs--find-replace 0 -1)))
           (isearch-message))))
(defun eemacs--find-replace-paste (f &rest args)
  (cond ((eemacs--find-editing-p) (eemacs--find-insert (car (split-string (current-kill 0) "\n"))))
        ((not (eemacs--find-replacing-p)) (apply f args))
        (t (setq eemacs--find-replace (concat eemacs--find-replace (car (split-string (current-kill 0) "\n"))))
           (isearch-message))))
(with-eval-after-load 'isearch
  (advice-add 'isearch-printing-char :around #'eemacs--find-replace-type)
  (advice-add 'isearch-delete-char :around #'eemacs--find-replace-erase)
  (advice-add 'isearch-del-char :around #'eemacs--find-replace-erase)
  (advice-add 'isearch-yank-kill :around #'eemacs--find-replace-paste))
;; a terminal has no find bar: its echo line says what replaces, after what is searched for
(defun eemacs--find-replace-said (s)
  (if (and eemacs--find-replace (bound-and-true-p eemacs-zed-mode))
      (concat s (if eemacs--find-replace-focus "   \u2192 replace with: " "   replace with: ") eemacs--find-replace
              (if eemacs--find-replace-focus "\u258f" "") "   (Tab: the other field, Enter: replace, Ctrl+Alt+Enter: all)")
    s))
(with-eval-after-load 'isearch (advice-add 'isearch-message-suffix :filter-return #'eemacs--find-replace-said))

(require 'isearch)
(defun eemacs-find-step (step)
  "The find bar's buttons: STEP `next', `previous' or `close'."
  (when (bound-and-true-p eemacs--web-find)
    (pcase step ('next (eemacs-web-find-next)) ('previous (eemacs-web-find-previous)) (_ (eemacs-web-find-close))))
  (when isearch-mode
    (pcase step
      ('next (eemacs-find-next)) ('previous (eemacs-find-previous)) (_ (eemacs-find-leave)))))

;; Zed's find wraps: a search typed below its last match finds it above
(defun eemacs--isearch-wrap ()
  (when (and (bound-and-true-p eemacs-zed-mode) (not isearch-success) (> (length isearch-string) 0)
             (not isearch-error))
    (let ((found (save-excursion
                   (let ((lo (if eemacs--find-in (marker-position (nth 0 eemacs--find-in)) (point-min)))
                         (hi (if eemacs--find-in (marker-position (nth 1 eemacs--find-in)) (point-max)))
                         (case-fold-search isearch-case-fold-search) (re (eemacs--find-regexp)))
                     (goto-char (if isearch-forward lo hi))
                     (and (if isearch-forward (re-search-forward re hi t) (re-search-backward re lo t))
                          (cons (match-beginning 0) (match-end 0)))))))
      (when found
        (goto-char (if isearch-forward (cdr found) (car found)))
        (setq isearch-success t isearch-wrapped t
              isearch-other-end (if isearch-forward (car found) (cdr found)))))))
(add-hook 'isearch-update-post-hook #'eemacs--isearch-wrap)

(provide 'eemacs-keys-maps)
;;; eemacs-keys-maps.el ends here
