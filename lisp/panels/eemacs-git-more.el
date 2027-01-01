;;; eemacs-git-more.el --- what one does with git now and then  -*- lexical-binding: t -*-

;; Setting changes aside and bringing them back, taking back the last commit,
;; changing it, and meeting a server that has other commits: the things a
;; newcomer otherwise looks up.  None of them can lose work: what would part
;; this repository from its server is not done, and said.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)
(declare-function eemacs--git-top "eemacs-git-panel") (declare-function eemacs--git-lines-in "eemacs-git-panel")
(declare-function eemacs--git-run "eemacs-keys-commands") (declare-function eemacs--choose "eemacs-keys-maps")

(defun eemacs--git-root-or-say ()
  (or (eemacs--git-top) (user-error "This folder isn't in version control")))

(defun eemacs--git-save-all (root)
  "Git sees files, not what is typed and not saved."
  (let ((save-silently t)) (save-some-buffers t (lambda () (and buffer-file-name (file-in-directory-p buffer-file-name root))))))

(defun eemacs-git-set-aside ()
  "Put every change since the last commit away, to bring back later."
  (interactive)
  (let ((root (eemacs--git-root-or-say)))
    (eemacs--git-save-all root)
    (cond ((null (eemacs--git-lines-in root "rev-parse" "-q" "--verify" "HEAD")) (message "Make a first commit, then changes can be set aside"))
          ((null (eemacs--git-lines-in root "status" "--porcelain")) (message "No changes to set aside"))
          (t (let ((name (string-trim (read-string "A name for these changes (or none): "))))
               (apply #'eemacs--git-run root "Setting the changes aside…" "Set aside. \"Bring Changes Back\" has them"
                      (append '("stash" "push" "--include-untracked") (unless (string-empty-p name) (list "-m" name)))))))))

(defun eemacs--git-aside (root)
  "What was set aside in ROOT, newest first: (LABEL . REF) each."
  (mapcar (lambda (l)
            (pcase-let ((`(,ref ,when ,what) (split-string l "\t")))
              ;; "On main: the name", "WIP on main: 1a2b3c the commit it was made on"
              (cons (format "%s  (%s)" (if (string-match "\\`On [^:]+: \\(.+\\)" what) (match-string 1 what)
                                         (replace-regexp-in-string "\\`WIP on \\([^:]+\\): [0-9a-f]+ " "on \\1, after: " what))
                            when)
                    ref)))
          (eemacs--git-lines-in root "stash" "list" "--format=%gd%x09%cr%x09%gs")))

(defun eemacs-git-bring-back ()
  "Put changes that were set aside back into the files."
  (interactive)
  (let* ((root (eemacs--git-root-or-say)) (all (eemacs--git-aside root)))
    (if (null all) (message "Nothing was set aside")
      (let ((ref (if (cdr all) (cdr (assoc (apply #'eemacs--choose "Bring back: " (mapcar #'car all)) all)) (cdar all))))
        (when ref
          (eemacs--git-save-all root)
          (eemacs--git-run root "Bringing the changes back…" "The changes are back" "stash" "pop" ref))))))

(defun eemacs--git-on-server-p (root)
  "Has the last commit of ROOT left this computer?"
  (and (eemacs--git-lines-in root "branch" "-r" "--contains" "HEAD") t))

(defun eemacs-git-undo-commit ()
  "Take back the last commit; its changes stay in the files."
  (interactive)
  (let* ((root (eemacs--git-root-or-say)) (subject (car (eemacs--git-lines-in root "log" "-1" "--format=%s"))))
    (cond ((null subject) (message "There is no commit yet"))
          ((eemacs--git-on-server-p root)
           ;; others may have it: undone by another commit, not by pretending
           (when (equal "Commit the opposite" (eemacs--choose (format "\"%s\" was pushed already. " subject) "Commit the opposite" "Leave it"))
             (eemacs--git-run root "Undoing the commit…" (format "Undone by a new commit: %s" subject) "revert" "--no-edit" "HEAD")))
          ((null (eemacs--git-lines-in root "rev-parse" "-q" "--verify" "HEAD~1")) (message "The first commit can't be undone"))
          (t (eemacs--git-run root "Undoing the commit…" (format "Undone: %s. Its changes are still here" subject) "reset" "--soft" "HEAD~1")))))

(defun eemacs-git-amend ()
  "Add what is ticked to the last commit, and give it another message."
  (interactive)
  (let* ((root (eemacs--git-root-or-say)) (lines (eemacs--git-lines-in root "log" "-1" "--format=%B")))
    (cond ((null lines) (message "There is no commit yet"))
          ((eemacs--git-on-server-p root) (message "The last commit was pushed already: make a new one"))
          (t (eemacs--git-save-all root)
             (let ((text (string-trim (read-string "Message of the last commit: " (car lines)))))
               (if (string-empty-p text) (message "No message, nothing changed")
                 (eemacs--git-run root "Changing the last commit…" (format "Changed: %s" text)
                                  "commit" "--amend" "-m" (string-trim (string-join (cons text (cdr lines)) "\n")))))))))

(defun eemacs-git-sync ()
  "Take the server's commits in beside yours, then push both."
  (interactive)
  (let ((root (eemacs--git-root-or-say)))
    (eemacs--git-save-all root)
    (eemacs--git-run root "Combining with the server's commits…" "Combined. Push to send yours" "pull" "--no-rebase" "--no-edit")))

(defun eemacs-git-more ()
  "The rest of what the Git panel does."
  (interactive)
  (let ((root (eemacs--git-root-or-say)))
    (pcase (apply #'eemacs--choose "Git: "
                  (append '("Set changes aside") (and (eemacs--git-aside root) '("Bring changes back"))
                          '("Undo last commit" "Change last commit" "Switch branch" "History of this file" "Fetch")))
      ("Set changes aside" (eemacs-git-set-aside))
      ("Bring changes back" (eemacs-git-bring-back))
      ("Undo last commit" (eemacs-git-undo-commit))
      ("Change last commit" (eemacs-git-amend))
      ("Switch branch" (call-interactively #'eemacs-switch-branch))
      ("History of this file" (call-interactively #'eemacs-file-history))
      ("Fetch" (eemacs--git-run root "Fetching…" "Fetched" "fetch")))))

(provide 'eemacs-git-more)
;;; eemacs-git-more.el ends here
