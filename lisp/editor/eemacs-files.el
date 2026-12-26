;;; eemacs-files.el --- files and windows  -*- lexical-binding: t -*-

;;; ── Files and windows ───────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defun eemacs-save-all () "Save every file with changes." (interactive)
  (let ((n 0) (save-silently t))
    (dolist (b (buffer-list))
      (when (and (buffer-file-name b) (buffer-modified-p b)) (with-current-buffer b (eemacs-save)) (setq n (1+ n))))
    (message (if (zerop n) "Everything is saved" "Saved %d %s") n (if (= n 1) "file" "files"))))
(defun eemacs-save-as-is () "Save without formatting the file." (interactive)
  (let ((before-save-hook nil)) (remove-hook 'before-save-hook #'eemacs--format-before-save t) (unwind-protect (eemacs-save)
    (when (and (fboundp 'eglot-managed-p) (eglot-managed-p)) (add-hook 'before-save-hook #'eemacs--format-before-save nil t)))))
(defun eemacs-copy-path () "Copy this file's path." (interactive)
  (if (not buffer-file-name) (message "This isn't saved in a file yet")
    (kill-new buffer-file-name) (message "Copied %s" (abbreviate-file-name buffer-file-name))))

(defun eemacs--start (&rest command)
  "Run COMMAND on its own, outside eemacs."
  (let ((process-connection-type nil))
    (condition-case nil (set-process-query-on-exit-flag (apply #'start-process "eemacs-outside" nil
                                                                  (if (executable-find "setsid") (cons "setsid" command) command)) nil)
      (error (message "Couldn't start %s" (car command))))))
(defun eemacs-reveal-file ()
  "Show this file in the system's file manager."
  (interactive)
  (if (not eemacs-program) (message "Only a window can open the file manager")
    (if (eq system-type 'darwin) (eemacs--start "open" "-R" (or buffer-file-name default-directory))
      (eemacs--start "xdg-open" (expand-file-name default-directory)))))
(defun eemacs-new-window ()
  "Open another eemacs window."
  (interactive)
  (if eemacs-program (eemacs--start eemacs-program default-directory) (message "This eemacs can't open windows")))
(defvar eemacs--projects 'unread "Folders opened as projects, newest first.")
(defun eemacs--projects-file () (expand-file-name "projects" (file-name-directory (or (bound-and-true-p recentf-save-file) user-emacs-directory))))
(defun eemacs--projects ()
  (when (eq eemacs--projects 'unread)
    (setq eemacs--projects
          (ignore-errors (with-temp-buffer (insert-file-contents (eemacs--projects-file)) (read (current-buffer))))))
  (setq eemacs--projects (seq-filter (lambda (d) (and (stringp d) (file-directory-p d))) eemacs--projects)))
(defun eemacs--remember-project (dir)
  (setq eemacs--projects (seq-take (cons dir (delete dir (eemacs--projects))) 30))
  (ignore-errors (let ((inhibit-message t)) (write-region (prin1-to-string eemacs--projects) nil (eemacs--projects-file) nil 'silent))))

(defun eemacs--switch-project (dir)
  "Make DIR the project of this window: its files at the left; the files
open now close (asking about unsaved ones first)."
  (let* ((dir (file-name-as-directory (expand-file-name dir)))
         (files (seq-filter #'buffer-file-name (buffer-list)))
         (dirty (seq-filter #'buffer-modified-p files)))
    (cond
     ((not (file-directory-p dir)) (message "%s isn't a folder" (abbreviate-file-name (directory-file-name dir))))
     ((and dirty
           (pcase (eemacs--choose (format "%d %s unsaved changes." (length dirty) (if (cdr dirty) "files have" "file has"))
                                  "Save and open the folder" "Open without saving" "Stay here")
             ("Save and open the folder" (dolist (b dirty) (with-current-buffer b (eemacs-save))) nil)
             ("Open without saving" (dolist (b dirty) (with-current-buffer b (set-buffer-modified-p nil))) nil)
             (_ t)))
      (message "Still in %s" (abbreviate-file-name default-directory)))
     (t
      (eemacs--session-save)   ; this folder's, before leaving it
      (let ((old (ignore-errors (expand-file-name (eemacs-search--root)))))
        (when (and old (seq-some #'identity files)) (eemacs--remember-project (file-name-as-directory old))))
      (when (fboundp 'eemacs-debug-stop) (eemacs-debug-stop t))
      (let ((panes (eemacs--panes)))
        (dolist (w (window-list nil 'no-minibuf))
          (when (and (window-live-p w) (or (window-parameter w 'window-side) (not (eq w (car panes))))) (ignore-errors (delete-window w)))))
      (dolist (b (buffer-list))
        (when (or (buffer-file-name b) (buffer-local-value 'eemacs--tabbed b) (eemacs-terminal-p b) (equal (buffer-name b) "*Debug Console*"))
          (let ((kill-buffer-query-functions nil) (eemacs--closed nil)) (ignore-errors (kill-buffer b)))))
      (setq-default default-directory dir)
      (dolist (b (buffer-list)) (with-current-buffer b (unless buffer-file-name (setq default-directory dir))))
      (setq eemacs--back nil eemacs--forward nil eemacs--place nil eemacs--git nil eemacs--git-seen nil eemacs-debug--closed nil)
      (eemacs-welcome)
      (setq default-directory dir eemacs--session-root dir eemacs--session-written nil)
      (when eemacs--session-file   ; what was open there last time
        (eemacs--session-restore (file-name-directory eemacs--session-file))
        (setq default-directory dir))
      (eemacs--remember-project dir)
      (cl-incf eemacs--files-changed)
      (eemacs--run-in-frontend (concat "project " (directory-file-name dir)))
      (message "Opened %s" (abbreviate-file-name (directory-file-name dir)))))))

(defcustom eemacs-native-dialogs t
  "Ask for a file or a folder to open with the system's own dialog, as other
apps do, when there is one; nil always asks inside eemacs."
  :type 'boolean :group 'eemacs)
(defvar eemacs--dialog nil "The system dialog that is open.")

(defun eemacs--dialog-command (folder start)
  (cond ((eq system-type 'darwin)
         (list "osascript" "-e" (format "POSIX path of (choose %s with prompt %S default location POSIX file %S)"
                                        (if folder "folder" "file") (if folder "Open Folder" "Open File") start)))
        ((executable-find "zenity")
         `("zenity" "--file-selection" ,@(and folder '("--directory")) "--title" ,(if folder "Open Folder" "Open File")
           "--filename" ,start))
        ((executable-find "kdialog") (list "kdialog" (if folder "--getexistingdirectory" "--getopenfilename") start))))

(defun eemacs--ask-system (folder start then)
  "Ask for a file (a FOLDER) with the system's dialog, opened at START, and
call THEN with what was chosen.  Nil when there is no such dialog here: the
caller asks itself.  Nothing waits while it is open."
  (when-let* (((and eemacs-native-dialogs eemacs-program (not noninteractive)))
              (command (eemacs--dialog-command folder start)))
    (if (process-live-p eemacs--dialog) (message "The dialog is already open")
      (let ((out (generate-new-buffer " *eemacs-dialog*")))
        (setq eemacs--dialog
              (make-process
               :name "eemacs-dialog" :buffer out :noquery t :connection-type 'pipe :command command
               :stderr (get-buffer-create " *eemacs-dialog-errors*")
               :sentinel (lambda (p _)
                           (unless (process-live-p p)
                             (let ((path (string-trim (or (car (last (split-string (with-current-buffer out (buffer-string)) "\n" t))) ""))))
                               (kill-buffer out)
                               (when (and (zerop (process-exit-status p)) (not (string-empty-p path)) (file-exists-p path))
                                 ;; from the command loop: it may ask about unsaved files
                                 (run-with-timer 0 nil then path)))))))))
    t))

(defun eemacs-open-folder (&optional dir)
  "Open a folder as the project: its files at the left, with Quick Open and
Find in Project over it."
  (interactive)
  (let ((up (file-name-directory (directory-file-name (file-name-as-directory (expand-file-name (eemacs-search--root)))))))
    (cond (dir (eemacs--switch-project dir))
          ((eemacs--ask-system t up #'eemacs--switch-project))
          (t (eemacs--switch-project
              (let ((eemacs-complete-folder t)) (read-directory-name "Open folder: " up nil t)))))))

(defun eemacs-open-file ()
  "Open a file from anywhere on this computer."
  (interactive)
  (unless (eemacs--ask-system nil (expand-file-name default-directory) #'find-file)
    (call-interactively #'find-file)))

(defun eemacs-open-project ()
  "Open a folder you worked in before, or any other."
  (interactive)
  (let* ((here (file-name-as-directory (expand-file-name (eemacs-search--root)))) (other "Open another folder…")
         (roots (delete-dups
                 (append (mapcar #'abbreviate-file-name (remove here (eemacs--projects)))
                         (delq nil (mapcar (lambda (f) (let ((d (locate-dominating-file (file-name-directory f) ".git")))
                                                         (and d (not (equal (file-name-as-directory (expand-file-name d)) here))
                                                              (abbreviate-file-name (file-name-as-directory d)))))
                                           (seq-take (bound-and-true-p recentf-list) 200))))))
         (pick (apply #'eemacs--choose "Open recent project: " (append (seq-take roots 30) (list other)))))
    (if (equal pick other) (eemacs-open-folder) (eemacs--switch-project pick))))

(defun eemacs-project-symbols ()
  "Jump to a function or class anywhere in the project, by part of its name."
  (interactive)
  (if (not (and (fboundp 'eglot-managed-p) (eglot-managed-p) (eglot-server-capable :workspaceSymbolProvider)))
      (message "Finding symbols across the project needs a language server for this file")
    (let* ((server (eglot-current-server)) (hits nil)
           (pick (minibuffer-with-setup-hook
                     (lambda ()
                       (let ((mini (current-buffer)))
                         (setq-local eemacs-complete-dynamic-category 'symbol)
                         (setq-local eemacs-complete-dynamic
                                     (lambda (input)
                                       (if (string-empty-p input) nil
                                         (jsonrpc-async-request
                                          server :workspace/symbol (list :query input)
                                          :error-fn #'ignore :timeout-fn #'ignore
                                          :success-fn
                                          (lambda (found)
                                            (when (buffer-live-p mini)
                                              (with-current-buffer mini
                                                (when (equal input (minibuffer-contents-no-properties))
                                                  (setq hits (mapcar (lambda (s)
                                                                       (let* ((loc (plist-get s :location)) (file (eglot-uri-to-path (plist-get loc :uri))))
                                                                         (cons (format "%s  %s" (plist-get s :name) (file-name-nondirectory file)) loc)))
                                                                     (seq-take (append found nil) 200)))
                                                  (eemacs-complete--set-dynamic input (delete-dups (mapcar #'car hits))))))))
                                         'pending)))))
                   (read-from-minibuffer "Go to symbol in project: ")))
           (loc (cdr (assoc pick hits))))
      (when loc
        (find-file (eglot-uri-to-path (plist-get loc :uri)))
        (goto-char (car (eglot-range-region (plist-get loc :range))))))))

(defun eemacs--zoom (how)
  (if eemacs-has-panels (eemacs--run-in-frontend (concat "zoom " how)) (message "The terminal's own keys set the text size")))
(defun eemacs-zoom-in () "Larger text." (interactive) (eemacs--zoom "1"))
(defun eemacs-zoom-out () "Smaller text." (interactive) (eemacs--zoom "-1"))
(defun eemacs-zoom-reset () "Text at its usual size." (interactive) (eemacs--zoom "0"))

;; Which version control a file is under is asked of git: a program started
;; and waited for, at every file opened.  A beginner's window shows the branch
;; itself and nothing reads the answer before the file is on screen, so it is
;; asked for right after.  (Emacs Mode asks as Emacs does: its mode line and
;; an init.el's hooks may read it at once.)
(defun eemacs--vc-refresh ()
  (if (not (bound-and-true-p eemacs-beginner)) (vc-refresh-state)
    (let ((b (current-buffer)))
      (run-with-timer 0 nil (lambda ()
                              (when (buffer-live-p b)
                                (with-current-buffer b (ignore-errors (vc-refresh-state)))))))))
(when (memq 'vc-refresh-state (default-value 'find-file-hook))
  (let ((at (memq 'vc-refresh-state (default-value 'find-file-hook))))
    (setcar at 'eemacs--vc-refresh)))   ; in its place: hooks after it stay after it

(provide 'eemacs-files)
;;; eemacs-files.el ends here
