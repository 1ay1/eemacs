;;; eemacs-git-panel.el --- the Git panel  -*- lexical-binding: t -*-

;;; ── The Git panel ───────────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defvar eemacs--panel nil "The dock's panel Lisp fills: `git', `outline', or nil (the files).")
(defvar eemacs--git nil
  "What `git status' last said: (ROOT BRANCH AHEAD BEHIND UPSTREAM-P FILES), FILES
a list of (PATH INDEX WORKTREE), the two status letters.")
(defvar eemacs--git-proc nil)
(defvar eemacs--git-again nil)

(defun eemacs--git-top ()
  "The repository the selected window's file (or the project) is in."
  (let* ((w (or (minibuffer-selected-window) (selected-window)))
         (dir (buffer-local-value 'default-directory (window-buffer w)))
         (top (or (locate-dominating-file dir ".git") (locate-dominating-file default-directory ".git"))))
    (and top (file-name-as-directory (expand-file-name top)))))

(defun eemacs--git-parse (root text)
  (let ((branch "") (ahead 0) (behind 0) (up nil) files (parts (split-string text "\0")))
    (while parts
      (let ((l (pop parts)))
        (cond
         ((string-prefix-p "# branch.head " l) (setq branch (substring l 14)))
         ((string-prefix-p "# branch.upstream " l) (setq up t))
         ((string-match "\\`# branch\\.ab \\+\\([0-9]+\\) -\\([0-9]+\\)" l)
          (setq ahead (string-to-number (match-string 1 l)) behind (string-to-number (match-string 2 l))))
         ((string-match "\\`1 \\(.\\)\\(.\\) \\(?:[^ ]+ \\)\\{6\\}" l)
          (push (list (substring l (match-end 0)) (aref l 2) (aref l 3)) files))
         ((string-match "\\`2 \\(.\\)\\(.\\) \\(?:[^ ]+ \\)\\{7\\}" l)   ; renamed: the old name follows
          (push (list (substring l (match-end 0)) (aref l 2) (aref l 3)) files)
          (pop parts))
         ((string-match "\\`u .. \\(?:[^ ]+ \\)\\{8\\}" l) (push (list (substring l (match-end 0)) ?U ?U) files))
         ((string-prefix-p "? " l) (push (list (substring l 2) ?? ??) files)))))
    (list root branch ahead behind up (nreverse files))))

(defun eemacs-git-refresh ()
  "Read git's status again, in the background."
  (if (process-live-p eemacs--git-proc) (setq eemacs--git-again t)
    (let ((root (eemacs--git-top)))
      (if (not root) (setq eemacs--git nil)
        (let ((default-directory root) (out (generate-new-buffer " *eemacs-git-status*")))
          (setq eemacs--git-again nil
                eemacs--git-proc
                (make-process
                 :name "eemacs-git-status" :file-handler t :buffer out :noquery t :connection-type 'pipe
                 :command '("git" "--no-optional-locks" "status" "--porcelain=v2" "--branch" "-z" "--untracked-files=all")
                 :sentinel (lambda (p _)
                             (unless (process-live-p p)
                               (when (and (buffer-live-p out) (zerop (process-exit-status p)))
                                 (setq eemacs--git (eemacs--git-parse root (with-current-buffer out (buffer-string)))))
                               (when (buffer-live-p out) (kill-buffer out))
                               (when eemacs--git-again (eemacs-git-refresh)))))))))))

(defvar eemacs--git-seen nil)
(defun eemacs--git-keep-fresh ()
  "The panel follows what happens to the files."
  (when (eq eemacs--panel 'git)
    (let ((now (list eemacs--files-changed (eemacs--git-top))))
      (unless (equal now eemacs--git-seen) (setq eemacs--git-seen now) (eemacs-git-refresh)))))
(add-hook 'after-save-hook (lambda () (when (eq eemacs--panel 'git) (eemacs-git-refresh))))
(add-hook 'focus-in-hook (lambda () (when (eq eemacs--panel 'git) (eemacs-git-refresh))))

(defun eemacs--git-staged (f)
  "1 when F's changes are all staged, 2 when some are, 0 when none."
  (pcase-let ((`(,_ ,x ,y) f))
    (cond ((memq x '(?. ?? ?U)) 0) ((eq y ?.) 1) (t 2))))

(defun eemacs--git-rows ()
  "The panel's rows: (KIND LABEL DETAIL LETTER CHECK DATA) each."
  (let* ((files (nth 5 eemacs--git))
         (groups `(("Conflicts" . ,(seq-filter (lambda (f) (eq (nth 1 f) ?U)) files))
                   ("Tracked" . ,(seq-remove (lambda (f) (memq (nth 1 f) '(?U ??))) files))
                   ("New files" . ,(seq-filter (lambda (f) (eq (nth 1 f) ??)) files))))
         rows)
    (pcase-dolist (`(,name . ,fs) groups)
      (when fs
        (let ((marks (mapcar #'eemacs--git-staged fs)))
          (push (list 'header name (number-to-string (length fs)) nil
                      (cond ((cl-every (lambda (m) (= m 1)) marks) 1) ((cl-every #'zerop marks) 0) (t 2)) fs)
                rows))
        (dolist (f fs)
          (let ((path (car f)) (l (if (eq (nth 2 f) ?.) (nth 1 f) (nth 2 f))))
            (push (list 'file (file-name-nondirectory path)
                        (directory-file-name (or (file-name-directory path) ""))
                        (pcase l (?? ?A) (?T ?M) (_ l)) (eemacs--git-staged f) f)
                  rows)))))
    (setq rows (nreverse rows))
    (if files (cons (list 'item "See all changes" "" nil nil nil) rows) rows)))

;; diff-mode's headings are black on grey blocks: here, the theme's own words
(with-eval-after-load 'diff-mode
  (when eemacs-beginner
    (pcase-dolist (`(,face . ,like) '((diff-header . font-lock-comment-face) (diff-file-header . font-lock-keyword-face)
                                      (diff-hunk-header . font-lock-comment-face) (diff-function . font-lock-comment-face)))
      (set-face-attribute face nil :background 'unspecified :foreground 'unspecified :weight 'unspecified :extend 'unspecified :inherit like))))

(defvar eemacs--all-changes-seen nil "(COUNT . FRONT): the files' state when All Changes was last read, and whether its tab was in front.")
(defvar eemacs--files-changed)
(defun eemacs--all-changes-fill (b root)
  "Read into B every change since the last commit in ROOT."
  (with-current-buffer b
    (let ((inhibit-read-only t) (at (point)))
      (setq default-directory root)
      (erase-buffer)
      (process-file "git" nil t nil "--no-pager" "diff" "--no-color" "HEAD")
      ;; the names and the changes; git's own bookkeeping isn't for reading
      (goto-char (point-min))
      (while (re-search-forward "^\\(?:diff --git\\|index\\) .*\n" nil t) (replace-match ""))
      (when (= (point-min) (point-max)) (insert "No changes since the last commit\n"))
      (unless (derived-mode-p 'diff-mode) (diff-mode))
      (setq buffer-read-only t eemacs--tabbed t mode-name "Changes")
      (setq-local display-line-numbers nil)
      (set-buffer-modified-p nil)
      (goto-char (min at (point-max))))))
(defun eemacs--all-changes-again (&rest _)
  "All Changes is read again when its tab is come back to, and when files or git's state changed under it."
  (when-let* ((b (get-buffer "All Changes")))
    (let ((front (and (eq (window-buffer) b) t)) (now (bound-and-true-p eemacs--files-changed)))
      (unless (equal eemacs--all-changes-seen (cons now front))
        (setq eemacs--all-changes-seen (cons now front))
        (when front
          (let ((w (selected-window)) (start (window-start)))
            (eemacs--all-changes-fill b (buffer-local-value 'default-directory b))
            (set-window-start w (min start (with-current-buffer b (point-max))))))))))
(add-hook 'post-command-hook #'eemacs--all-changes-again)
(add-hook 'buffer-list-update-hook #'eemacs--all-changes-again)

(defun eemacs-all-changes ()
  "Show every file's changes since the last commit, one after another."
  (interactive)
  (let* ((root (eemacs--git-top)) (default-directory (or root default-directory)))
    (if (not root) (message "This folder isn't in version control")
      (let ((b (get-buffer-create "All Changes")))
        (eemacs--all-changes-fill b root)
        (with-current-buffer b (goto-char (point-min)))
        (setq eemacs--all-changes-seen (cons (bound-and-true-p eemacs--files-changed) t))
        (switch-to-buffer b)))))

;; what became of one file: its commits, newest first, and what each did to it
(declare-function eemacs--blame-age "eemacs-blame")
(defun eemacs--file-history-read (text file)
  "`git log's TEXT about FILE: (LABEL HASH NAME-THEN) each."
  (let ((seen (make-hash-table :test 'equal)) out)
    (dolist (c (split-string text "\1" t))
      (pcase-let* ((`(,hash ,at ,who ,rest) (split-string c "\0")) (lines (split-string (or rest "") "\n" t))
                   (label (format "%s  (%s, %s)" (or (car lines) "") who (eemacs--blame-age (string-to-number (or at "0"))))))
        ;; (two may read the same)
        (when (gethash label seen) (setq label (format "%s %s" label (substring hash 0 7))))
        (puthash label t seen)
        (push (list label hash (or (cadr lines) (file-name-nondirectory file))) out)))
    (nreverse out)))
(defvar eemacs--file-history-proc nil)
(defun eemacs--file-history (file done)
  "Call DONE with FILE's commits, newest first, through its renames; nobody waits for git meanwhile."
  (when (process-live-p eemacs--file-history-proc) (delete-process eemacs--file-history-proc))
  (let ((default-directory (file-name-directory file)) (out (generate-new-buffer " *eemacs-history*")))
    (setq eemacs--file-history-proc
          (make-process :name "eemacs-history" :file-handler t :buffer out :noquery t :connection-type 'pipe :coding 'utf-8-unix
                        :command (list "git" "--no-pager" "log" "--follow" "-n" "500" "--name-only" "--format=%x01%H%x00%at%x00%an%x00%s" "--" (file-name-nondirectory file))
                        :sentinel (lambda (p _)
                                    (unless (process-live-p p)
                                      (let ((text (and (buffer-live-p out) (with-current-buffer out (buffer-string)))) (mine (eq p eemacs--file-history-proc)))
                                        (when (buffer-live-p out) (kill-buffer out))
                                        (when mine
                                          (setq eemacs--file-history-proc nil)
                                          (run-with-timer 0 nil done (and (eql 0 (process-exit-status p)) text (eemacs--file-history-read text file)))))))))
    ;; (a long history takes git seconds)
    (message "Reading the history of %s…" (file-name-nondirectory file))))
(defun eemacs--file-history-show (file root commit)
  "What COMMIT, one of `eemacs--file-history', did to FILE."
  (let ((b (get-buffer-create (format "%s @ %s" (file-name-nondirectory file) (substring (nth 1 commit) 0 7)))))
    (with-current-buffer b
      (let ((inhibit-read-only t))
        (setq default-directory (expand-file-name root))
        (erase-buffer)
        (process-file "git" nil '(t nil) nil "--no-pager" "show" "--no-color" "--format=%s%n%n%an, %ad%n%b" "--date=format:%e %B %Y, %H:%M" "-M" (nth 1 commit) "--" (concat ":/" (nth 2 commit)))
        (goto-char (point-min))
        (while (re-search-forward "^\\(?:diff --git\\|index\\) .*\n" nil t) (replace-match ""))
        (diff-mode)
        (setq buffer-read-only t eemacs--tabbed t mode-name "Changes")
        (setq-local display-line-numbers nil)
        (set-buffer-modified-p nil) (goto-char (point-min))))
    (switch-to-buffer b)))
(defun eemacs-file-history ()
  "Choose one of this file's commits, and see what it changed in it."
  (interactive)
  (let* ((file buffer-file-name) (root (and file (locate-dominating-file file ".git"))) (from (current-buffer)))
    (cond ((null file) (message "Open a file first"))
          ((null root) (message "This file isn't in version control"))
          (t (eemacs--file-history
              file
              (lambda (all)
                (cond ((null all) (message "This file hasn't been committed yet"))
                      ;; (who has gone on to something else isn't asked)
                      ((or (minibufferp (window-buffer (selected-window))) (not (eq from (window-buffer (selected-window))))) (message nil))
                      (t (message nil)
                         (let* ((pick (completing-read (format "History of %s: " (file-name-nondirectory file))
                                                       (lambda (s p a) (if (eq a 'metadata) '(metadata (display-sort-function . identity) (cycle-sort-function . identity)) (complete-with-action a all s p))) nil t))
                                (c (assoc pick all)))
                           (when c (eemacs--file-history-show file root c)))))))))))

(defun eemacs--git-call (&rest args)
  "Run git ARGS in the panel's repository, now; say what went wrong."
  (let ((default-directory (car eemacs--git)))
    (with-temp-buffer
      (unless (zerop (apply #'process-file "git" nil t nil args))
        (message "Git: %s" (car (last (split-string (string-trim (buffer-string)) "\n")))))
      (eemacs-git-refresh))))

(declare-function eemacs--conflicted-files "eemacs-conflicts")
(declare-function eemacs-git-sync "eemacs-git-more") (declare-function eemacs-git-more "eemacs-git-more")
(defun eemacs--git-stage (files on)
  ;; ticking a file says its conflicts are settled: not while the markers are in it
  (when-let* ((left (and on (eemacs--conflicted-files files (car eemacs--git)))))
    (setq files (seq-difference files left #'eq))
    (find-file (expand-file-name (car (car left)) (car eemacs--git)))
    (message "%s still has merge conflicts. Settle them, then tick it" (file-name-nondirectory (car (car left)))))
  (when files
    (apply #'eemacs--git-call
           (append (cond (on '("add" "-A" "--"))
                         ((eemacs--git-lines-in (car eemacs--git) "rev-parse" "-q" "--verify" "HEAD") '("reset" "-q" "HEAD" "--"))
                         (t '("rm" "-q" "--cached" "--")))   ; nothing committed yet
                   (mapcar #'car files)))))
(defun eemacs--git-lines-in (dir &rest args)
  (let ((default-directory dir)) (apply #'eemacs--git-lines args)))

(defun eemacs-git-commit ()
  "Commit what is ticked in the Git panel; with nothing ticked, every change
to the files git knows."
  (interactive)
  (let* ((root (car eemacs--git)) (files (nth 5 eemacs--git))
         (staged (seq-filter (lambda (f) (/= 0 (eemacs--git-staged f))) files))
         (tracked (seq-remove (lambda (f) (eq (nth 1 f) ??)) files)))
    (cond ((null root) (message "This folder isn't in version control"))
          ((and (null staged) (null tracked)) (message (if files "Tick the new files to commit first" "Nothing to commit")))
          (t
           (save-some-buffers t (lambda () (and buffer-file-name (file-in-directory-p buffer-file-name root))))
           (let ((text (string-trim (read-string (if staged (format "Commit message (%d ticked): " (length staged))
                                                   "Commit message (all tracked changes): ")))))
             (if (string-empty-p text) (message "No message, nothing committed")
               (apply #'eemacs--git-run root "Committing…" (format "Committed: %s" text)
                      (append '("commit") (unless staged '("-a")) (list "-m" text)))))))))

(defun eemacs--git-buttons ()
  "(LABEL PRIMARY COMMAND) each."
  (let* ((root (car eemacs--git)) (ahead (or (nth 2 eemacs--git) 0)) (behind (or (nth 3 eemacs--git) 0))
         (files (nth 5 eemacs--git))
         (staged (seq-count (lambda (f) (/= 0 (eemacs--git-staged f))) files)))
    (when root
      (delq nil (list (and files (list (if (> staged 0) (format "Commit %d %s…" staged (if (= staged 1) "file" "files")) "Commit All…")
                  t #'eemacs-git-commit))
            (cond ((and (> behind 0) (> ahead 0)) (list (format "Combine ↓%d ↑%d" behind ahead) nil #'eemacs-git-sync))
                  ((> behind 0)
                   (list (format "Pull ↓%d" behind) nil
                         (lambda () (interactive) (eemacs--git-run root "Pulling…" "Up to date" "pull" "--ff-only"))))
                  ((or (> ahead 0) (not (nth 4 eemacs--git)))
                   (list (if (> ahead 0) (format "Push ↑%d" ahead) "Publish") nil
                         (lambda () (interactive)
                           (if (nth 4 eemacs--git) (eemacs--git-run root "Pushing…" "Pushed" "push")
                             (eemacs--git-run root "Publishing…" "Published" "push" "-u" "origin" "HEAD")))))
                  (t (list "Fetch" nil (lambda () (interactive) (eemacs--git-run root "Fetching…" "Fetched" "fetch")))))
            (list "More…" nil #'eemacs-git-more))))))

(defun eemacs--git-discard (f)
  "Throw away F's changes, after asking."
  (let ((file (expand-file-name (car f) (car eemacs--git))))
    (when (equal "Discard" (eemacs--choose (format "Throw away the changes to %s?" (file-name-nondirectory file)) "Keep them" "Discard"))
      (if (eq (nth 1 f) ??) (progn (move-file-to-trash file) (cl-incf eemacs--files-changed) (eemacs-git-refresh))
        (eemacs--git-call "checkout" "HEAD" "--" (car f)))
      (when-let* ((b (find-buffer-visiting file)))
        (if (file-exists-p file) (with-current-buffer b (revert-buffer t t t))
          (with-current-buffer b (set-buffer-modified-p nil)) (eemacs--close-buffer b)))
      (message "Threw away the changes to %s" (file-name-nondirectory file)))))

(provide 'eemacs-git-panel)
;;; eemacs-git-panel.el ends here
