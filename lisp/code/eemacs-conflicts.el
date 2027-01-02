;;; eemacs-conflicts.el --- merge conflicts, settled where they stand  -*- lexical-binding: t -*-

;;; A file git left with conflicts opens with both sides tinted, each named, and
;;; over every conflict what can be done with it: keep yours, keep theirs, keep
;;; both.  F7 and Shift+F7 go from one to the next.  The marker lines stay the
;;; file's text (undo, saving and other programs see nothing new): the buttons
;;; are drawn in place of the seven `<' of the first.

(require 'cl-lib)
(defvar eemacs-beginner) (defvar eemacs--git)
(declare-function eemacs--blend "eemacs-apps") (declare-function eemacs-git-refresh "eemacs-git-panel")

(defface eemacs-conflict-yours '((t :extend t)) "Your side of a merge conflict." :group 'eemacs)
(defface eemacs-conflict-theirs '((t :extend t)) "The other side of a merge conflict." :group 'eemacs)
(defface eemacs-conflict-base '((t :extend t)) "What both sides of a merge conflict started from." :group 'eemacs)
(defface eemacs-conflict-line '((t :inherit shadow :extend t)) "A merge conflict's marker lines." :group 'eemacs)
(defface eemacs-conflict-button '((t :weight bold)) "What can be done with a merge conflict." :group 'eemacs)

(defun eemacs--conflict-colours (&rest _)
  "The sides as washes of the theme's own colours."
  (let ((bg (face-attribute 'default :background nil t)))
    (cl-flet ((wash (face over part) (when-let* ((c (eemacs--blend (face-attribute over :foreground nil t) bg part))) (set-face-attribute face nil :background c))))
      (wash 'eemacs-conflict-yours 'success 0.18)
      ;; (no face is blue in every theme, and the two must be told apart in all of them)
      (when-let* ((c (eemacs--blend "#3b82f6" bg 0.24))) (set-face-attribute 'eemacs-conflict-theirs nil :background c))
      (wash 'eemacs-conflict-base 'shadow 0.12) (wash 'eemacs-conflict-line 'shadow 0.16) (wash 'eemacs-conflict-button 'shadow 0.45)
      (set-face-attribute 'eemacs-conflict-button nil :foreground (face-attribute 'default :foreground nil t)))))

(defvar-local eemacs--conflicts nil "The buffer's conflicts, top to bottom: [START YOURS-END BASE-END THEIRS-START THEIRS-END END], markers' and sides' places.")
(defvar-local eemacs--conflicts-timer nil)
(defvar-local eemacs--conflicts-on nil "Non-nil: this buffer had conflicts; its changes are watched.")

(defun eemacs--conflicts-read ()
  "Find the buffer's conflicts.  START: the line `<<<<<<<'; YOURS-END: where your side ends (at `|||||||' or `=======');
BASE-END: where what both started from does; THEIRS-START and THEIRS-END; END: after the line `>>>>>>>'."
  (save-excursion
    (save-restriction
      (widen) (goto-char (point-min))
      (let ((case-fold-search nil) out)
        (while (re-search-forward "^<<<<<<<\\(?: .*\\)?$" nil t)
          (let* ((start (line-beginning-position)) (next nil)
                 (find (lambda (re) (and (re-search-forward (concat "^\\(?:" re "\\|\\(<<<<<<<\\)\\)\\(?: .*\\)?$") nil t) (not (match-beginning 1)) (line-beginning-position))))
                 (first (funcall find "|||||||\\|=======")) (base (and first (eq (char-after first) ?|)))
                 (mid (if base (funcall find "=======") first)) (end (and mid (funcall find ">>>>>>>"))))
            ;; (one that isn't whole is somebody typing, or a text about conflicts)
            (if end (progn (goto-char end) (forward-line 1)
                           (push (vector start first mid (save-excursion (goto-char mid) (forward-line 1) (point)) end (point)) out))
              (setq next (save-excursion (goto-char start) (forward-line 1) (point))) (goto-char next))))
        (nreverse out)))))

(defun eemacs--conflicts-in-p (text) "Does TEXT hold a merge conflict?" (let ((case-fold-search nil)) (string-match-p "^<<<<<<<\\(?: .*\\)?\n\\(?:.*\n\\)*?=======\n\\(?:.*\n\\)*?>>>>>>>" text)))

(defun eemacs--conflict-overlay (from to &rest props)
  (let ((o (make-overlay from to nil t nil)))
    (overlay-put o 'eemacs-conflict t) (overlay-put o 'evaporate t)
    (while props (overlay-put o (pop props) (pop props)))
    o))
(defun eemacs--conflict-name (at)
  "What the marker line at AT calls its side."
  (save-excursion (goto-char (min (+ at 7) (point-max))) (string-trim (buffer-substring-no-properties (point) (line-end-position)))))

(defun eemacs--conflicts-draw ()
  "Look the buffer over again, and draw what is there."
  (setq eemacs--conflicts-timer nil)
  (let ((was (length eemacs--conflicts)))
    (setq eemacs--conflicts (eemacs--conflicts-read))
    (save-restriction
      (widen)
      (remove-overlays (point-min) (point-max) 'eemacs-conflict t)
      (dolist (c eemacs--conflicts)
        (pcase-let ((`[,start ,yours-end ,mid ,theirs-start ,theirs-end ,end] c))
          (let ((side (lambda (at) (save-excursion (goto-char at) (forward-line 1) (point)))))
            (eemacs--conflict-overlay (funcall side start) yours-end 'face 'eemacs-conflict-yours)
            (when (< yours-end mid) (eemacs--conflict-overlay (funcall side yours-end) mid 'face 'eemacs-conflict-base))
            (eemacs--conflict-overlay theirs-start theirs-end 'face 'eemacs-conflict-theirs)
            (dolist (at (delete-dups (list start yours-end mid theirs-end))) (eemacs--conflict-overlay at (funcall side at) 'face 'eemacs-conflict-line 'priority -1))
            ;; each of the seven `<' stands for a button, or what is between two
            (let ((at start))
              (cl-flet ((show (text &optional command help)
                          (apply #'eemacs--conflict-overlay at (1+ at) 'display (propertize text 'face (if command 'eemacs-conflict-button 'eemacs-conflict-line)) 'face (if command 'eemacs-conflict-button 'eemacs-conflict-line)
                                 (and command (list 'keymap (let ((m (make-sparse-keymap))) (define-key m [mouse-1] command) (define-key m [mouse-2] command) m)
                                                    'follow-link t 'mouse-face 'highlight 'help-echo help)))
                          (setq at (1+ at))))
                (show " Keep Yours " (eemacs--conflict-does c 'yours) "Take your side, and drop theirs")
                (show " ")
                (show " Keep Theirs " (eemacs--conflict-does c 'theirs) "Take their side, and drop yours")
                (show " ")
                (show " Keep Both " (eemacs--conflict-does c 'both) "Take both sides, yours first")
                (show "  ")
                (show "yours:")))
            (eemacs--conflict-overlay theirs-end (+ theirs-end 7) 'display "theirs:" 'face 'eemacs-conflict-line)
            (when (< yours-end mid) (eemacs--conflict-overlay yours-end (+ yours-end 7) 'display "before:" 'face 'eemacs-conflict-line))
            (ignore end)))))
    (eemacs--conflicts-problems)
    (when (and (> was 0) (null eemacs--conflicts) buffer-file-name)
      (message "Every conflict in %s is settled. Save it, then tick it in the Git panel" (file-name-nondirectory buffer-file-name)))))

(defun eemacs--conflict-does (c what)
  "A command that settles C as WHAT, wherever it is by then."
  (let ((m (copy-marker (aref c 0))))
    (lambda (&optional _e) (interactive "e")
      (when (and (marker-buffer m) (buffer-live-p (marker-buffer m)))
        (with-current-buffer (marker-buffer m) (goto-char m) (eemacs--conflict-keep what))))))

(defun eemacs--conflict-at (&optional pos)
  "The conflict around POS (point), read afresh."
  (let ((pos (or pos (point)))) (seq-find (lambda (c) (and (<= (aref c 0) pos) (< pos (max (1+ (aref c 0)) (aref c 5))))) (eemacs--conflicts-read))))
(defun eemacs--conflict-keep (what)
  "Settle the conflict at point: WHAT stays (`yours', `theirs', `both')."
  (let ((c (eemacs--conflict-at)))
    (if (null c) (message "There is no conflict here. F7 goes to the next one")
      (barf-if-buffer-read-only)
      (pcase-let ((`[,start ,yours-end ,_mid ,theirs-start ,theirs-end ,end] c))
        (let* ((yours (buffer-substring (save-excursion (goto-char start) (forward-line 1) (point)) yours-end)) (theirs (buffer-substring theirs-start theirs-end))
               (text (pcase what ('yours yours) ('theirs theirs) (_ (concat yours theirs)))))
          ;; one change: one undo brings the conflict back
          (undo-boundary)
          (goto-char start) (delete-region start end) (insert text) (goto-char start)
          (undo-boundary)
          (eemacs--conflicts-draw)
          (when eemacs--conflicts (message "%s" (let ((n (length eemacs--conflicts))) (format "%d %s left in this file (F7: the next)" n (if (= n 1) "conflict" "conflicts"))))))))))

(defun eemacs-keep-yours () "Settle the conflict at the cursor with your side." (interactive) (eemacs--conflict-keep 'yours))
(defun eemacs-keep-theirs () "Settle the conflict at the cursor with their side." (interactive) (eemacs--conflict-keep 'theirs))
(defun eemacs-keep-both () "Settle the conflict at the cursor with both sides, yours first." (interactive) (eemacs--conflict-keep 'both))

(defun eemacs--conflict-go (forward)
  (let* ((all (eemacs--conflicts-read)) (starts (mapcar (lambda (c) (aref c 0)) all)) (here (line-beginning-position))
         (to (if forward (or (seq-find (lambda (p) (> p here)) starts) (car starts)) (or (seq-find (lambda (p) (< p here)) (reverse starts)) (car (last starts))))))
    (if (null to) (message "No merge conflicts in this file")
      (push-mark nil t) (goto-char to)
      (message "Conflict %d of %d" (1+ (seq-position starts to)) (length starts)))))
(defun eemacs-next-conflict () "Go to the next merge conflict, from the last to the first." (interactive) (eemacs--conflict-go t))
(defun eemacs-previous-conflict () "Go to the merge conflict before this one." (interactive) (eemacs--conflict-go nil))

(defun eemacs--conflicts-changed (beg end _len)
  "The text changed: look again once it rests (an undo brings conflicts back)."
  (when (and (or eemacs--conflicts (and (< (- end beg) 1000000) (save-excursion (goto-char beg) (beginning-of-line) (re-search-forward "^\\(?:<<<<<<<\\|>>>>>>>\\)" (save-excursion (goto-char end) (line-end-position)) t))))
             (not eemacs--conflicts-timer))
    (let ((b (current-buffer))) (setq eemacs--conflicts-timer (run-with-timer 0.15 nil (lambda () (when (buffer-live-p b) (with-current-buffer b (eemacs--conflicts-draw)))))))))

(defun eemacs--conflicts-look (&optional quiet)
  "A file was opened, or read again: has it conflicts?  QUIET: nothing is said, and the cursor stays."
  (when (and (bound-and-true-p eemacs-beginner) buffer-file-name (not (bound-and-true-p smerge-mode)))
    ;; (not through a log of hundreds of megabytes: nobody merges one, and it is a quarter of the time it takes to open)
    (when (or eemacs--conflicts (and (< (buffer-size) 30000000) (save-excursion (save-restriction (widen) (goto-char (point-min)) (let ((case-fold-search nil)) (re-search-forward "^<<<<<<<\\(?: \\|$\\)" nil t))))))
      (eemacs--conflicts-draw)
      (when (and eemacs--conflicts (not eemacs--conflicts-on))
        (setq eemacs--conflicts-on t)
        (eemacs--conflict-colours)
        (add-hook 'after-change-functions #'eemacs--conflicts-changed nil t)))
    ;; the first is what one came for
    (when (and eemacs--conflicts (not quiet) (= (point) (point-min))) (goto-char (aref (car eemacs--conflicts) 0)))
    (when (and eemacs--conflicts (not quiet)) (let ((n (length eemacs--conflicts))) (message "%d merge %s in this file (F7: the next)" n (if (= n 1) "conflict" "conflicts"))))))
(eemacs--hook-safely 'find-file-hook #'eemacs--conflicts-look 90)
(eemacs--hook-safely 'after-revert-hook #'eemacs--conflicts-look)
;; (another mode, a parser's once that is here, forgets what the buffer knew)
(defun eemacs--conflicts-new-mode () (when buffer-file-name (eemacs--conflicts-look t)))
(eemacs--hook-safely 'after-change-major-mode-hook #'eemacs--conflicts-new-mode 90)
(add-hook 'enable-theme-functions #'eemacs--conflict-colours)

;; to a language server the markers are mistakes, and so is half of what is between them: its problems wait till they are gone
(defvar-local eemacs--conflicts-quiet nil "Non-nil: the buffer's problems are held back.")
(defun eemacs--conflicts-problems ()
  "Hold the buffer's problems back while it has conflicts; show them after."
  (cond ((and eemacs--conflicts (bound-and-true-p flymake-mode)) (setq eemacs--conflicts-quiet t) (flymake-mode -1))
        ((and (null eemacs--conflicts) eemacs--conflicts-quiet) (setq eemacs--conflicts-quiet nil) (flymake-mode 1))))
(eemacs--hook-safely 'flymake-mode-hook #'eemacs--conflicts-problems)
;; (what was asked before it went off is answered after, and would still be drawn)
(with-eval-after-load 'flymake
  (advice-add 'flymake--handle-report :before-until (lambda (&rest _) (and eemacs--conflicts-quiet t)) '((name . eemacs-conflicts))))

;; a formatter would make one text of both sides
(dolist (f '(eemacs--format-before-save eemacs--tool-format-on-save)) (advice-add f :before-until (lambda (&rest _) (and eemacs--conflicts t)) '((name . eemacs-conflicts) (depth . -90))))

;; Emacs's own mode for this would draw over it
(with-eval-after-load 'smerge-mode
  (advice-add 'smerge-start-session :before-until (lambda (&rest _) (bound-and-true-p eemacs-beginner)) '((name . eemacs))))

(defun eemacs--conflicted-files (files root)
  "Those of FILES, the Git panel's, in ROOT that git calls conflicted and that still are."
  (seq-filter (lambda (f) (and (eq (nth 1 f) ?U)
                               (let ((file (expand-file-name (car f) root)))
                                 (and (file-readable-p file)
                                      (eemacs--conflicts-in-p (or (when-let* ((b (find-buffer-visiting file))) (with-current-buffer b (save-restriction (widen) (buffer-substring-no-properties (point-min) (point-max)))))
                                                                  (with-temp-buffer (insert-file-contents file) (buffer-string))))))))
              files))

(provide 'eemacs-conflicts)
;;; eemacs-conflicts.el ends here
