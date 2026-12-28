;;; eemacs-quick-open.el --- Quick Open: the project's files, ranked as you type  -*- lexical-binding: t -*-

;;; Quick Open: the project's files listed by git (or rg) in the background and
;;; ranked natively (core::FileIndex), so a letter costs a millisecond in a
;;; project of any size.  The list is read again at each opening, behind it.

(defvar eemacs-files--again nil "The minibuffer to show the list in once it is read.")
(defvar eemacs-files--root nil)

(defun eemacs-files--read (root)
  "List ROOT's files in the background."
  (unless (process-live-p eemacs-files--proc)
    (let* ((default-directory root) (out (generate-new-buffer " *eemacs-files*"))
           (coding-system-for-read 'utf-8-unix))
      (setq eemacs-files--proc
            (make-process
             :name "eemacs-files" :file-handler t :buffer out :noquery t :connection-type 'pipe
             :command (cond ((locate-dominating-file root ".git")
                             '("git" "ls-files" "-z" "--cached" "--others" "--exclude-standard" "--deduplicate"))
                            ((executable-find "rg" t) '("rg" "--files" "--null"))
                            (t '("find" "." "-type" "f" "-not" "-path" "*/.*" "-printf" "%P\\0")))
             :sentinel
             (lambda (p _)
               (unless (process-live-p p)
                 (when (buffer-live-p out)
                   (eemacs--index-files root (with-current-buffer out (buffer-string)))
                   (kill-buffer out))
                 (when (and (buffer-live-p eemacs-files--again) eemacs-complete--active (equal root eemacs-files--root))
                   (with-current-buffer eemacs-files--again
                     (let ((input (minibuffer-contents-no-properties)))
                       (eemacs-complete--set-dynamic input (eemacs-files--match input))))))))))))

(defun eemacs-files--match (input)
  "The files for INPUT, best first; with none typed, the recent ones first."
  (let* ((input (replace-regexp-in-string ":[0-9]*\\'" "" input))   ; "main.c:42"
         (hits (mapcar (lambda (h) (propertize (car h) 'eemacs-matches (cdr h)))
                       (eemacs--rank-files eemacs-files--root input 300))))
    (if (not (string-empty-p input)) hits
      (let* ((here (buffer-file-name (window-buffer (minibuffer-selected-window)))) (root (expand-file-name eemacs-files--root))
             (recent (seq-take (seq-keep (lambda (f) (let ((f (expand-file-name f)))
                                                       (and (string-prefix-p root f) (not (equal f here)) (file-exists-p f)
                                                            (substring f (length root)))))
                                         (seq-take (append (delq nil (mapcar #'buffer-file-name (buffer-list)))
                                                           (bound-and-true-p recentf-list)) 60)) 20)))
        (delete-dups (append recent hits))))))

(defun eemacs-files--lines (input)
  (if (eemacs--indexed-p eemacs-files--root) (eemacs-files--match input) 'pending))

(defun eemacs-files-open ()
  "Open a file of the project by typing part of its name; NAME:42 goes to line 42."
  (interactive)
  (let* ((root (setq eemacs-files--root (file-name-as-directory (expand-file-name (eemacs-search--root)))))
         (typed nil)
         (pick (minibuffer-with-setup-hook
                   (lambda ()
                     (setq eemacs-files--again (current-buffer))
                     (eemacs-files--read root)
                     (add-hook 'minibuffer-exit-hook
                               (lambda () (setq typed eemacs-complete--input)) nil t)
                     (setq-local eemacs-complete-dynamic #'eemacs-files--lines)
                     (setq-local eemacs-complete-dynamic-category 'quick-open))
                 (read-from-minibuffer "Open: " nil nil nil 'file-name-history))))
    (unless (string-empty-p pick)
      (let ((file (expand-file-name pick root)))
        ;; (a name no file has opens nothing: making a file is New File's)
        (if (or (file-directory-p file) (not (file-exists-p file))) (message (if (file-directory-p file) "No file chosen" "No file is called that"))
          (find-file file)
          (when (and typed (string-match ":\\([0-9]+\\)\\'" typed))
            (goto-char (point-min))
            (forward-line (1- (string-to-number (match-string 1 typed))))))))))

(provide 'eemacs-quick-open)
;;; eemacs-quick-open.el ends here
