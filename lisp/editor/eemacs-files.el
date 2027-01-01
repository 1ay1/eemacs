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
    (let ((name (if (eemacs-remote-host buffer-file-name) (file-remote-p buffer-file-name 'localname) buffer-file-name)))   ; (a server's file, as it is called there)
      (kill-new name) (message "Copied %s" (abbreviate-file-name name)))))

(defun eemacs--start (&rest command)
  "Run COMMAND on its own, outside eemacs."
  (let ((process-connection-type nil) (default-directory (if (eemacs-remote-host) temporary-file-directory default-directory)))
    (condition-case nil (set-process-query-on-exit-flag (apply #'start-process "eemacs-outside" nil   ; (beside us, wherever the project is)
                                                                  (if (executable-find "setsid") (cons "setsid" command) command)) nil)
      (error (message "Couldn't start %s" (car command))))))
(defun eemacs-reveal-file ()
  "Show this file in the system's file manager."
  (interactive)
  (if (or (not eemacs-program) (eemacs-remote-host))
      (message (if eemacs-program "This file is on %s: a file manager here can't show it" "Only a window can open the file manager")
               (eemacs-remote--label (or (eemacs-remote-host) "")))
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
  (setq eemacs--projects (seq-filter (lambda (d) (and (stringp d) (or (eemacs-remote-host d) (file-directory-p d)))) eemacs--projects)))   ; (a server's: nobody goes there to look)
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
          (let ((kill-buffer-query-functions nil) (eemacs--closed nil) (eemacs--terminals-stay t)) (ignore-errors (kill-buffer b)))))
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
      (eemacs-remote--terminals-back)
      (message "Opened %s" (eemacs-remote-place-label (directory-file-name dir)))))))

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
                             (when (equal (current-message) "The dialog is already open") (message nil))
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
          ((eemacs-remote-host) (eemacs-remote-open-folder))
          ((eemacs--ask-system t up #'eemacs--switch-project))
          (t (eemacs--switch-project
              (let ((eemacs-complete-folder t)) (read-directory-name "Open folder: " up nil t)))))))

(defun eemacs-open-file ()
  "Open a file from anywhere on this computer."
  (interactive)
  (unless (and (not (eemacs-remote-host)) (eemacs--ask-system nil (expand-file-name default-directory) #'find-file))
    (call-interactively #'find-file)))

(defun eemacs-open-project ()
  "Open a folder you worked in before, or any other."
  (interactive)
  (let* ((here (file-name-as-directory (expand-file-name (eemacs-search--root)))) (other "Open another folder…")
         (roots (delete-dups
                 (append (mapcar #'abbreviate-file-name (remove here (eemacs--projects)))
                         (delq nil (mapcar (lambda (f) (let ((d (and (not (eemacs-remote-host f)) (locate-dominating-file (file-name-directory f) ".git"))))
                                                         (and d (not (equal (file-name-as-directory (expand-file-name d)) here))
                                                              (abbreviate-file-name (file-name-as-directory d)))))
                                           (seq-take (bound-and-true-p recentf-list) 200))))))
         (rows (mapcar (lambda (d) (cons (eemacs-remote-place-label d) d)) (seq-take roots 30))) (server "Connect to a server…")
         (pick (apply #'eemacs--choose "Open recent project: " (append (mapcar #'car rows) (list other server)))))
    (cond ((equal pick other) (eemacs-open-folder))
          ((equal pick server) (call-interactively #'eemacs-remote-open))
          (t (eemacs--switch-project (or (cdr (assoc pick rows)) pick))))))

(defun eemacs--rank-symbols (found input root)
  "(LABEL . LOCATION) for what a language server FOUND by INPUT, the best first.
The project's own come before a library's (ROOT is its folder), then a name
that is INPUT, one that starts with it, one that has it."
  (let ((want (downcase (car (last (split-string input "::\\|\\." t))))) rows)
    (dolist (s found)
      (let* ((loc (plist-get s :location)) (file (eglot-uri-to-path (plist-get loc :uri)))
             (name (plist-get s :name)) (low (downcase name)) (ours (string-prefix-p root file)))
        (push (list (+ (if ours 0 100000)
                       (cond ((equal low want) 0) ((string-prefix-p want low) 1000) ((string-search want low) 2000) (t 3000))
                       (min 900 (length name)))
                    ;; "class Store  src/main.py": the kind is drawn as a tile, the file beside it
                    (format "%s %s  %s" (downcase (or (alist-get (plist-get s :kind) eglot--symbol-kind-names) "symbol")) name (if ours (file-relative-name file root) (file-name-nondirectory file)))
                    loc)
              rows)))
    (mapcar (lambda (r) (cons (nth 1 r) (nth 2 r)))
            (seq-take (sort (nreverse rows) (lambda (a b) (< (car a) (car b)))) 200))))

(defun eemacs-project-symbols ()
  "Jump to a function or class anywhere in the project, by part of its name."
  (interactive)
  (if (not (and (fboundp 'eglot-managed-p) (eglot-managed-p) (eglot-server-capable :workspaceSymbolProvider)))
      (message "Finding symbols across the project needs a language server for this file")
    (let* ((server (eglot-current-server)) (hits nil) (root (expand-file-name (eemacs-search--root)))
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
                                                  (setq hits (eemacs--rank-symbols (append found nil) input root))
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

;; A file in a folder that isn't there yet (GNU: "Use M-x make-directory RET
;; RET to create the directory and its parents", and a question at the save):
;; saving it makes the folder.
(defun eemacs--folder-to-make ()
  (and (bound-and-true-p eemacs-beginner) buffer-file-name (not (file-remote-p buffer-file-name))
       (let ((dir (file-name-directory buffer-file-name))) (and (not (file-exists-p dir)) dir))))
(advice-add 'after-find-file :around
            (lambda (f &rest args)
              (if (not (eemacs--folder-to-make)) (apply f args)
                (let ((inhibit-message t)) (cl-letf (((symbol-function 'sit-for) #'ignore)) (apply f args)))
                (message "New file: saving it makes its folder too")))
            '((name . eemacs)))
(advice-add 'basic-save-buffer :before
            (lambda (&rest _) (when-let* ((dir (eemacs--folder-to-make))) (make-directory dir t)))
            '((name . eemacs-folder)))

;; every format the frame can draw (src/pictures) opens as a picture, not as its bytes
(defconst eemacs-picture-files "\\.\\(?:a?png\\|jpe?g\\|jfif\\|gif\\|webp\\|avif\\|hei[cf]\\|jxl\\|tiff?\\|bmp\\|ico\\|svg\\|x[bp]m\\|p[bgnp]m\\)\\'"
  "The files that are pictures.")
(add-to-list 'auto-mode-alist (cons eemacs-picture-files 'image-mode))

;; "Type M-x image-toggle-display to view the image as text": the picture's own bar has it
(defun eemacs--image-quietly (f &rest args)
  (if (not (bound-and-true-p eemacs-beginner)) (apply f args)
    ;; (which way up it lies: the frame turns it, and to look for that here is half the time it takes to open)
    (cl-letf ((inhibit-message t) ((symbol-function 'exif-parse-buffer) #'ignore)) (apply f args))))
(with-eval-after-load 'image-mode
  (dolist (f '(image-mode image-toggle-display)) (advice-add f :around #'eemacs--image-quietly)))

;; Emacs shows no pictures in a terminal, and leaves their bytes on the page;
;; the terminal's frame draws them itself: all it needs is to be told that it is one
(defvar eemacs--tui-pictures nil "The frame is a terminal's, which draws a picture's file by itself.")
(defun eemacs--picture-mode-in-terminal (f &rest args)
  (if (not (and eemacs--tui-pictures buffer-file-name)) (apply f args)
    (kill-all-local-variables)
    (setq major-mode 'image-mode mode-name "Image" buffer-read-only t truncate-lines t)
    (setq-local cursor-type nil)
    (use-local-map (let ((map (make-sparse-keymap)))
                     (set-keymap-parent map special-mode-map)
                     (define-key map (kbd "C-c C-c") #'image-toggle-display)
                     map))
    (run-mode-hooks)))
(defun eemacs--picture-toggle-in-terminal (f &rest args)
  "A drawing's text and back: a photograph has no text."
  (cond ((not eemacs--tui-pictures) (apply f args))
        ((not (eq major-mode 'image-mode)) (image-mode))
        ((string-match-p "\\.\\(?:svg\\|x[bp]m\\)\\'" (or buffer-file-name "")) (setq buffer-read-only nil) (image-mode-as-text))
        (t (message "This picture has no text to show"))))
(with-eval-after-load 'image-mode
  (advice-add 'image-mode :around #'eemacs--picture-mode-in-terminal)
  (advice-add 'image-toggle-display :around #'eemacs--picture-toggle-in-terminal))

;; a picture's own keys, as image viewers have them (the frame zooms it, drawn whole in its pane)
(with-eval-after-load 'image-mode
  (dolist (k '(("+" . eemacs-zoom-in) ("=" . eemacs-zoom-in) ("-" . eemacs-zoom-out) ("0" . eemacs-zoom-reset)))
    (define-key image-mode-map (kbd (car k))
                `(menu-item "" ,(cdr k) :filter ,(lambda (c) (and (bound-and-true-p eemacs-beginner) c))))))

;; Which version control a file is under is asked of git: programs started and
;; waited for, 20 to 70 ms at every file opened, with the keys waiting too.  A
;; beginner's window shows the branch itself and nothing needs the answer at
;; once: git is asked, and tells when it knows.  (Emacs Mode asks as Emacs
;; does: its mode line and an init.el's hooks may read it at once.)
(defvar eemacs--vc-ask) (declare-function eemacs--vc-told "eemacs-remote-files")
(defun eemacs--vc-refresh ()
  (let ((file buffer-file-name) (b (current-buffer)))
    (cond
     ((let ((host (and file (eemacs-remote-host file)))) (and host (eq (eemacs--remote-state host) 'up)))
      (eemacs-remote--vc-refresh))
     ((or (not (bound-and-true-p eemacs-beginner)) (null file) (file-remote-p file)) (vc-refresh-state))
     ;; (git keeps this one, if anything does; what else keeps files is asked as Emacs asks, once the file is shown)
     ((and (memq 'Git vc-handled-backends) (locate-dominating-file file ".git") (file-executable-p "/bin/sh") (executable-find "git"))
      (require 'vc-hooks)
      (let ((default-directory (file-name-directory file)) (process-environment (cons "GIT_OPTIONAL_LOCKS=0" process-environment)) (out ""))
        (ignore-errors
          (make-process :name "eemacs-git" :command (list "/bin/sh" "-c" (concat eemacs--vc-ask " 2>/dev/null") "sh" (file-name-nondirectory file)) :connection-type 'pipe :noquery t :coding 'utf-8-unix
                        :filter (lambda (_p s) (setq out (concat out s)))
                        :sentinel (lambda (p _e) (when (memq (process-status p) '(exit signal)) (eemacs--vc-told b file (eq (process-exit-status p) 0) out)))))))
     ((seq-some (lambda (d) (locate-dominating-file file d)) '(".hg" ".svn" ".bzr" ".jj" "CVS" "RCS" "SCCS" "_MTN"))
      (run-with-timer 0 nil (lambda () (when (buffer-live-p b) (with-current-buffer b (ignore-errors (vc-refresh-state))))))))))
(when (memq 'vc-refresh-state (default-value 'find-file-hook))
  (let ((at (memq 'vc-refresh-state (default-value 'find-file-hook))))
    (setcar at 'eemacs--vc-refresh)))   ; in its place: hooks after it stay after it

(provide 'eemacs-files)
;;; eemacs-files.el ends here
