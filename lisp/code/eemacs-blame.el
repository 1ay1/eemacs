;;; eemacs-blame.el --- inline blame: who last changed the cursor's line  -*- lexical-binding: t -*-

;;; Inline blame: who last changed the cursor's line, at its end (Zed, GitLens)

(require 'cl-lib)

(defcustom eemacs-inline-blame t
  "Show who last changed the cursor's line, and when, at the line's end."
  :type 'boolean :group 'eemacs-code)

(defvar eemacs--blame nil
  "What the frontends draw: (WINDOW-ID LINE TEXT), LINE 1-based, or nil.")
(defvar eemacs--blame-key nil)
(defvar eemacs--blame-proc nil)
(defvar eemacs--blame-none nil "The file git last had nothing to say about.")

(defun eemacs--blame-age (secs)
  (let ((d (- (float-time) secs)))
    (cond ((< d 90) "just now")
          ((< d 5400) (format "%d minutes ago" (round d 60)))
          ((< d 129600) (format "%d hours ago" (round d 3600)))
          ((< d 1209600) (format "%d days ago" (round d 86400)))
          ((< d 5259600) (format "%d weeks ago" (round d 604800)))
          ((< d 47336400) (format "%d months ago" (round d 2629800)))
          (t (format "%d years ago" (round d 31557600))))))

(defvar eemacs--blame-me 'unknown)

(defun eemacs--blame-parse (out)
  "The note for `git blame --porcelain' OUT of one line."
  (let ((get (lambda (k) (and (string-match (concat "^" k " \\(.*\\)$") out) (match-string 1 out)))))
    (when-let* ((author (funcall get "author")))
      (if (string-prefix-p "0000000000000000000000000000000000000000" out)
          nil   ; the bar in the gutter says so already
        (when (eq eemacs--blame-me 'unknown)
          (setq eemacs--blame-me (ignore-errors (string-trim (shell-command-to-string "git config user.name")))))
        (format "%s, %s • %s" (if (equal author eemacs--blame-me) "You" author)
                (eemacs--blame-age (string-to-number (or (funcall get "author-time") "0")))
                (or (funcall get "summary") ""))))))

(defun eemacs--blame-update ()
  "On idle: blame the selected window's cursor line, unsaved edits included
\(`git blame --contents -'), in the background."
  (let* ((w (selected-window)) (b (window-buffer w)) (file (buffer-file-name b)))
    (if (not (and eemacs-inline-blame file (not (minibufferp b))
                  (locate-dominating-file file ".git")))
        (setq eemacs--blame nil eemacs--blame-key nil)
      (with-current-buffer b
        (let* ((line (line-number-at-pos (window-point w)))
               (key (list w b line (buffer-chars-modified-tick))))
          (unless (equal key eemacs--blame-key)
            ;; (the note is for a line of a file: another file's same line has its own, or none)
            (when (and eemacs--blame (not (and (eq b (nth 1 eemacs--blame-key)) (equal (cadr eemacs--blame) line)))) (setq eemacs--blame nil))
            (setq eemacs--blame-key key)
            (when (process-live-p eemacs--blame-proc) (delete-process eemacs--blame-proc))
            (if (equal file eemacs--blame-none) (setq eemacs--blame nil)
            (let* ((id (eemacs--window-id w)) (out (generate-new-buffer " *eemacs-blame*"))
                   (edited (buffer-modified-p))
                   (default-directory (file-name-directory file))
                   (p (make-process
                       :name "eemacs-blame" :file-handler t :buffer out :noquery t :connection-type 'pipe
                       :command `("git" "blame" "--porcelain" "-L" ,(format "%d,%d" line line)
                                  ,@(and edited '("--contents" "-")) "--" ,(file-name-nondirectory file))
                       :sentinel (lambda (proc _)
                                   (unless (process-live-p proc)
                                     ;; git doesn't know the file: ask again once it's saved
                                     (when (and (eq proc eemacs--blame-proc) (= 128 (process-exit-status proc)))
                                       (setq eemacs--blame-none file))
                                     (when (and (eq proc eemacs--blame-proc) (not (zerop (process-exit-status proc))))
                                       (setq eemacs--blame nil))
                                     (when (and (eq proc eemacs--blame-proc) (zerop (process-exit-status proc)))
                                       (let ((note (eemacs--blame-parse (with-current-buffer out (buffer-string)))))
                                         (setq eemacs--blame (and note (list id line note)))))
                                     (kill-buffer out))))))
              (setq eemacs--blame-proc p)
              ;; it may have answered (or refused) before reading it all
              (when edited
                (ignore-errors (save-restriction (widen) (process-send-region p (point-min) (point-max)))
                               (process-send-eof p)))))))))))
(add-hook 'after-save-hook (lambda () (setq eemacs--blame-none nil)))

(defvar eemacs--blame-timer (run-with-idle-timer 0.4 t #'eemacs--blame-update))

(provide 'eemacs-blame)
;;; eemacs-blame.el ends here
