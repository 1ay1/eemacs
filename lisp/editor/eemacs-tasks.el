;;; eemacs-tasks.el --- tasks: run something in the terminal  -*- lexical-binding: t -*-

;;; ── Tasks: run something in the terminal ────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defvar eemacs--last-task nil)
(defun eemacs--tasks ()
  "What this project offers to run."
  (let* ((root (eemacs-search--root)) (at (lambda (f) (expand-file-name f root))) (file buffer-file-name) out)
    (when (file-exists-p (funcall at "package.json"))
      (ignore-errors
        (let ((run (cond ((file-exists-p (funcall at "pnpm-lock.yaml")) "pnpm run ") ((file-exists-p (funcall at "yarn.lock")) "yarn ") (t "npm run "))))
          (with-temp-buffer
            (insert-file-contents (funcall at "package.json"))
            (dolist (s (alist-get 'scripts (json-parse-buffer :object-type 'alist))) (push (concat run (symbol-name (car s))) out))))))
    (when (file-exists-p (funcall at "Cargo.toml")) (setq out (append '("cargo test" "cargo run" "cargo build") out)))
    (when (file-exists-p (funcall at "go.mod")) (setq out (append '("go test ./..." "go run ." "go build ./...") out)))
    (when (or (file-exists-p (funcall at "Makefile")) (file-exists-p (funcall at "makefile")))
      (with-temp-buffer
        (insert-file-contents (funcall at (if (file-exists-p (funcall at "Makefile")) "Makefile" "makefile")))
        (goto-char (point-min))
        (while (re-search-forward "^\\([A-Za-z0-9][A-Za-z0-9_-]*\\) *:\\(?:[^=]\\|$\\)" nil t) (push (concat "make " (match-string 1)) out))))
    (when (file-directory-p (funcall at "build")) (when (file-exists-p (funcall at "CMakeLists.txt")) (push "cmake --build build" out)))
    (when file
      (let ((f (shell-quote-argument (file-relative-name file root))))
        (pcase (file-name-extension file)
          ("py" (push (concat "python3 " f) out)) ("sh" (push (concat "sh " f) out)) ("js" (push (concat "node " f) out)) ("rb" (push (concat "ruby " f) out)))))
    (delete-dups (append (and eemacs--last-task (list eemacs--last-task)) out))))

(defun eemacs-run-task (&optional again)
  "Run one of the project's tasks, or any command, in the terminal."
  (interactive)
  (save-some-buffers t (lambda () (and buffer-file-name t)))
  (let* ((tasks (eemacs--tasks)) (root (eemacs-search--root)) (here (selected-window))
         (task (if (and again eemacs--last-task) eemacs--last-task
                 (string-trim (completing-read "Run: " (lambda (s p a) (if (eq a 'metadata) '(metadata (category . task) (display-sort-function . identity))
                                                                         (complete-with-action a tasks s p))))))))
    (unless (string-empty-p task)
      (setq eemacs--last-task task)
      (let ((w (and (eemacs--terminal-buffer) (get-buffer-window (eemacs--terminal-buffer)))))
        (unless (and w (get-buffer-process (eemacs--terminal-buffer))) (let ((default-directory root)) (eemacs-terminal))))
      (when-let* ((p (get-buffer-process (eemacs--terminal-buffer))))
        (process-send-string p (concat task "\n")))
      (when (window-live-p here) (select-window here)))))
(defun eemacs-run-again () "Run the last task again." (interactive) (eemacs-run-task t))

(provide 'eemacs-tasks)
;;; eemacs-tasks.el ends here
