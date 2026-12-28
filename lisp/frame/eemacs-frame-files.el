;;; eemacs-frame-files.el --- the project panel's file operations  -*- lexical-binding: t -*-

;;; The project panel's file operations (its right-click menu).  Each is a
;;; command that asks in the minibuffer, then tells the frame to rescan.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--files-changed 0
  "Bumped when an eemacs command adds, renames or deletes files: the frame's
project panel reads the folder again.")

(defun eemacs--file-buffers-under (path)
  "Buffers visiting PATH or a file under it."
  (let ((p (directory-file-name (expand-file-name path))))
    (seq-filter (lambda (b) (let ((f (buffer-file-name b)))
                              (and f (or (string= f p) (string-prefix-p (file-name-as-directory p) f)))))
                (buffer-list))))

(defun eemacs-panel-new-file (dir)
  "Make a file in DIR (asks its name; a/b/c.txt makes the folders) and open it."
  (interactive (list default-directory))
  (let* ((name (string-trim (read-string "New file name: ")))
         (f (expand-file-name name dir)))
    (cond ((string-empty-p name) (message "No name, no file"))
          ((file-exists-p f) (message "%s already exists" name) (find-file f))
          (t (make-directory (file-name-directory f) t)
             (write-region "" nil f nil 'silent)
             (cl-incf eemacs--files-changed)
             (find-file f)))))

(defun eemacs-panel-new-folder (dir)
  "Make a folder in DIR (asks its name)."
  (interactive (list default-directory))
  (let* ((name (string-trim (read-string "New folder name: ")))
         (d (expand-file-name name dir)))
    (cond ((string-empty-p name) (message "No name, no folder"))
          ((file-exists-p d) (message "%s already exists" name))
          (t (make-directory d t) (cl-incf eemacs--files-changed)
             (message "Made %s" name)))))

(defun eemacs-panel-rename-file (path)
  "Rename PATH (a file or folder); open buffers follow it."
  (interactive (list (or buffer-file-name (user-error "This isn't a file"))))
  (let* ((path (directory-file-name (expand-file-name path)))
         (old (file-name-nondirectory path))
         (name (string-trim
                (minibuffer-with-setup-hook
                    (lambda ()   ; the name selected, its extension kept, to type over
                      (when eemacs-beginner
                        (let ((beg (minibuffer-prompt-end)))
                          (push-mark beg t t)
                          (goto-char (+ beg (length (if (file-directory-p path) old (file-name-base old))))))))
                  (read-string "Rename to: " old))))
         (new (expand-file-name name (file-name-directory path))))
    (cond ((or (string-empty-p name) (string= name old)) nil)
          ((file-exists-p new) (message "%s already exists" name))
          (t (let ((bufs (eemacs--file-buffers-under path)))
               (make-directory (file-name-directory new) t)
               (rename-file path new)
               (dolist (b bufs)
                 (with-current-buffer b
                   (let ((modified (buffer-modified-p)))
                     (set-visited-file-name (concat new (substring buffer-file-name (length path))) t t)
                     (set-buffer-modified-p modified)))))
             (cl-incf eemacs--files-changed)
             (message "Renamed to %s" name)))))

(defun eemacs-open-to-side (file)
  "Open FILE in a pane beside this one."
  (when-let* ((w (eemacs--pane))) (select-window w))
  (select-window (split-window nil nil 'right))
  (find-file file))

(defun eemacs--free-name (path)
  "PATH, or when something is called that already \"NAME copy.EXT\", \"NAME copy 2.EXT\"..."
  (if (not (file-exists-p path)) path
    (let* ((dir (file-name-directory path)) (name (file-name-nondirectory path))
           (ext (if (file-directory-p path) "" (or (file-name-extension name t) "")))
           (base (substring name 0 (- (length name) (length ext)))) (k 1) new)
      (while (file-exists-p (setq new (concat dir base (if (= k 1) " copy" (format " copy %d" k)) ext))) (setq k (1+ k)))
      new)))

(defun eemacs-panel-duplicate-file (path)
  "Make a copy of PATH (a file or folder) beside it; a file's copy opens."
  (let* ((path (directory-file-name (expand-file-name path))) (new (eemacs--free-name path)))
    (if (file-directory-p path) (copy-directory path new t t t) (copy-file path new))
    (cl-incf eemacs--files-changed)
    (unless (file-directory-p new) (find-file new))
    (message "Made %s" (file-name-nondirectory new))))

(defun eemacs-panel-paste-file (from dir move)
  "Put FROM (a file or folder) into DIR: a copy, or itself with MOVE."
  (let* ((from (directory-file-name (expand-file-name from))) (dir (file-name-as-directory (expand-file-name dir)))
         (to (concat dir (file-name-nondirectory from))) (name (file-name-nondirectory from)))
    (cond ((not (file-exists-p from)) (message "%s isn't there any more" name))
          ((and (file-directory-p from) (string-prefix-p (file-name-as-directory from) dir)) (message "%s can't go into itself" name))
          ((and move (equal from to)) (message "%s is there already" name))
          ((and move (file-exists-p to)) (message "There is a %s there already" name))
          (move
           (let ((bufs (eemacs--file-buffers-under from)))
             (rename-file from to)
             (dolist (b bufs)
               (with-current-buffer b
                 (let ((modified (buffer-modified-p)))
                   (set-visited-file-name (concat to (substring buffer-file-name (length from))) t t)
                   (set-buffer-modified-p modified)))))
           (cl-incf eemacs--files-changed)
           (message "Moved %s" name))
          (t (let ((to (eemacs--free-name to)))
               (if (file-directory-p from) (copy-directory from to t t t) (copy-file from to))
               (cl-incf eemacs--files-changed)
               (message "Copied %s here" name))))))

(defcustom eemacs-delete-to-trash t
  "Deleting from the project panel moves to the system trash (undoable)."
  :type 'boolean :group 'eemacs)

(defun eemacs-panel-delete-file (path)
  "Move PATH (a file or folder) to the trash, after asking; its buffers close."
  (interactive (list (or buffer-file-name (user-error "This isn't a file"))))
  (let* ((path (directory-file-name (expand-file-name path)))
         (name (file-name-nondirectory path))
         (delete-by-moving-to-trash eemacs-delete-to-trash))
    (when (y-or-n-p (format (if eemacs-delete-to-trash "Move %s to the trash? " "Delete %s for good? ") name))
      (dolist (b (eemacs--file-buffers-under path))
        (with-current-buffer b (set-buffer-modified-p nil))
        (eemacs--close-buffer b))   ; its windows get the next tab, or the start page
      (if (file-directory-p path) (delete-directory path t t) (delete-file path t))
      (cl-incf eemacs--files-changed)
      (message (if eemacs-delete-to-trash "Moved %s to the trash" "Deleted %s") name))))

(defun eemacs-panel-reveal-file (path)
  "Show PATH in the system's file manager (Finder on a Mac)."
  (interactive (list (or buffer-file-name default-directory)))
  (let ((path (expand-file-name path)))
    (cond ((eemacs-remote-host path) (message "%s is on %s: a file manager here can't show it" (file-name-nondirectory path) (eemacs-remote--label (eemacs-remote-host path))))
          ((eq system-type 'darwin) (call-process "open" nil 0 nil "-R" path))
          ((executable-find "xdg-open")
           (call-process "xdg-open" nil 0 nil (if (file-directory-p path) path (file-name-directory path))))
          (t (message "No file manager to open")))))

(provide 'eemacs-frame-files)
;;; eemacs-frame-files.el ends here
