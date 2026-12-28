;;; eemacs-remote-copy.el --- files between this computer and a server  -*- lexical-binding: t -*-

;; Upload and download, as a file manager would: drop files or folders on the
;; project panel of a server, or Download in its menu.  tar carries them over
;; the connection there is, so a thousand small files cost what one does, and
;; nothing here waits for it.  What arrives is put in its place when all of it
;; is there: a connection that drops halfway leaves nothing half done.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)
(require 'eemacs-remote)

(defvar eemacs--files-changed)
(declare-function eemacs--choose "eemacs-keys-maps") (declare-function eemacs--ask-system "eemacs-files")
(declare-function eemacs--shell-ask "eemacs-terminal") (declare-function eemacs-panel-paste-file "eemacs-frame-files")

(defcustom eemacs-download-folder nil
  "Where Download puts a server's files; nil: the desktop's own folder for it (~/Downloads)."
  :type '(choice (const :tag "The desktop's" nil) directory) :group 'eemacs-remote)

(defun eemacs-copy--download-folder ()
  (let ((dir (or eemacs-download-folder
                 (and (executable-find "xdg-user-dir")
                      (let ((d (string-trim (with-output-to-string
                                              (with-current-buffer standard-output
                                                (call-process "xdg-user-dir" nil t nil "DOWNLOAD"))))))
                        ;; (it says HOME when there is none)
                        (and (not (string-empty-p d)) (not (file-equal-p d "~")) d)))
                 "~/Downloads")))
    (make-directory dir t)
    (file-name-as-directory (expand-file-name dir))))

(defun eemacs-copy--q (s) (concat "'" (string-replace "'" "'\\''" s) "'"))
(defun eemacs-copy--names (files)
  "FILES as people read them: \"a.c\", \"3 files\"."
  (if (cdr files) (format "%d files" (length files)) (file-name-nondirectory (directory-file-name (car files)))))

(defconst eemacs-copy--settle
  "t=$(mktemp -d ./.eemacs-XXXXXX) || exit 1; trap 'rm -rf \"$t\"' EXIT; trap 'exit 1' HUP INT TERM; \
tar xf - -C \"$t\" || exit 1; \
for f in \"$t\"/* \"$t\"/.[!.]*; do [ -e \"$f\" ] || [ -L \"$f\" ] || continue; n=${f##*/}; \
if [ -d \"$n\" ] && [ -d \"$f\" ] && [ ! -L \"$f\" ]; then cp -Rp \"$f/.\" \"$n/\" || exit 1; else mv -f \"$f\" \"./$n\" || exit 1; fi; done"
  "For the shell where files arrive, in the folder they are for: in place when
all are there; a folder that was there gets what is new, and loses nothing.")

(defun eemacs-copy--copy (script what then)
  "Run SCRIPT (a pipe through ssh) here; WHAT says what it does; THEN is called with what it printed when it is done."
  (let* ((default-directory temporary-file-directory) (out (generate-new-buffer " *eemacs-copy*")) (began (float-time)) timer)
    (message "%s…" what)
    (setq timer (run-with-timer 3 3 (lambda () (unless (active-minibuffer-window) (message "%s… %d s" what (- (float-time) began))))))
    (make-process
     :name "eemacs-copy" :buffer out :noquery t :connection-type 'pipe
     :command (list "/bin/sh" "-c" script)
     :sentinel (lambda (p _)
                 (unless (process-live-p p)
                   (cancel-timer timer)
                   (let ((said (string-trim (with-current-buffer out (buffer-string)))))
                     (kill-buffer out)
                     (if (zerop (process-exit-status p)) (funcall then said)
                       (message "%s didn't work: %s" what
                                (let ((case-fold-search t))
                                  (cond ((string-match-p "permission denied" said) "you may not write there")
                                        ((string-match-p "no space left\\|quota exceeded" said) "the disk there is full")
                                        ((string-match-p "cannot stat\\|no such file" said) "it isn't there any more")
                                        ((string-empty-p said) "the connection was lost")
                                        (t (car (split-string said "\n")))))))))))))

(defun eemacs-copy--ssh-line (host script)
  "The shell's words for running SCRIPT on HOST."
  (mapconcat #'eemacs-copy--q (append (eemacs-remote--ssh host "-T") (list (eemacs-remote--shell-command "/" nil (list "/bin/sh" "-c" script)))) " "))

(defun eemacs-copy--send (host files start what then)
  "Put FILES of this computer in the folder of HOST that START, a line of shell, goes to."
  (let ((code (make-temp-file "eemacs-copy")))
    (eemacs-copy--copy
     (format "{ COPYFILE_DISABLE=1 tar cf - %s; echo $? >%s; } | %s; r=$?; c=$(cat %s); rm -f %s; [ $r = 0 ] && [ \"$c\" -le 1 ]"
             (mapconcat (lambda (f) (format "-C %s %s" (eemacs-copy--q (file-name-directory f)) (eemacs-copy--q (concat "./" (file-name-nondirectory f))))) files " ")
             (eemacs-copy--q code) (eemacs-copy--ssh-line host (concat start " || exit 1; " eemacs-copy--settle)) (eemacs-copy--q code) (eemacs-copy--q code))
     what then)))

(defun eemacs-upload (files dir)
  "Copy FILES (and folders), of this computer, into DIR on a server."
  (interactive
   (list (list (read-file-name "Upload: " "~/" nil t)) default-directory))
  (let* ((host (or (eemacs-remote-host dir) (user-error "%s isn't on a server" (abbreviate-file-name dir))))
         (dir (file-name-as-directory (expand-file-name dir)))
         (files (mapcar (lambda (f) (directory-file-name (expand-file-name f))) files))
         (there (seq-filter (lambda (f) (file-exists-p (concat dir (file-name-nondirectory f)))) files))
         (label (eemacs-remote--label host)) (names (eemacs-copy--names files)))
    (if (and there
             (not (equal (eemacs--choose (if (cdr there) (format "%d of them are there already." (length there))
                                           (format "There is a %s there already." (file-name-nondirectory (car there))))
                                         "Replace" "Cancel")
                         "Replace")))
        (message "Nothing was uploaded")
      (eemacs-copy--send
       host files (concat "cd " (eemacs-copy--q (file-remote-p dir 'localname))) (format "Uploading %s to %s" names label)
       (lambda (_)
         (cl-incf eemacs--files-changed)
         (message "Uploaded %s to %s" names label))))))

(defun eemacs--terminal-upload (name host files)
  "FILES of this computer were dropped on (or pasted into) terminal NAME, on HOST:
they are copied there, and it gets their names."
  (let ((files (mapcar (lambda (f) (directory-file-name (expand-file-name f))) files)))
    (eemacs-copy--send
     host files
     (concat "umask 077; d=${XDG_CACHE_HOME:-$HOME/.cache}/eemacs/dropped; mkdir -p \"$d\" && find \"$d\" -mindepth 1 -maxdepth 1 -mtime +7 -exec rm -rf {} + ; "
             (format-time-string "d=$d/%m%d-%H%M%S-%3N; ") "echo \"$d\"; mkdir -p \"$d\" && cd \"$d\"")
     (format "Copying %s to %s" (eemacs-copy--names files) (eemacs-remote--label host))
     (lambda (said)
       (let ((dir (car (last (split-string said "\n")))))
         (message "Copied %s to %s" (eemacs-copy--names files) (eemacs-remote--label host))
         (eemacs--shell-ask "insert" name
                            (concat (mapconcat (lambda (f)
                                                 (let ((p (concat dir "/" (file-name-nondirectory f))))
                                                   (if (string-match-p "\\`[-[:alnum:]_./+,:@%=]+\\'" p) p (eemacs-copy--q p))))
                                               files " ")
                                    " ")))))))

(defun eemacs-panel-drop-files (files dir)
  "FILES were dropped on folder DIR of the project panel: it gets a copy of each."
  (cond ((eemacs-remote-host dir) (eemacs-upload files dir))
        (t (dolist (f files) (eemacs-panel-paste-file f dir nil)))))

(defun eemacs-download (path)
  "Copy PATH, a file or folder of a server, to this computer's downloads."
  (interactive (list (or buffer-file-name (user-error "This isn't a file"))))
  (let* ((path (directory-file-name (expand-file-name path)))
         (host (or (eemacs-remote-host path) (user-error "%s is on this computer already" (file-name-nondirectory path))))
         (name (file-name-nondirectory path)) (at (file-remote-p path 'localname))
         (folder (eemacs-copy--download-folder)) (part (make-temp-file (concat folder ".eemacs-") t))
         (to (let ((base (if (file-directory-p path) name (file-name-sans-extension name)))
                   (ext (if (file-directory-p path) "" (or (file-name-extension name t) ""))) (k 1) (n (concat folder name)))
               (while (file-exists-p n) (setq k (1+ k) n (format "%s%s (%d)%s" folder base k ext)))
               n)))
    (eemacs-copy--copy
     (format "{ %s; echo $? >&3; } 3>%s | tar xf - -C %s && [ \"$(cat %s)\" = 0 ] && mv %s %s; r=$?; rm -rf %s; exit $r"
             (eemacs-copy--ssh-line host (format "tar cf - -C %s %s" (eemacs-copy--q (or (file-name-directory at) "/")) (eemacs-copy--q (concat "./" name))))
             (eemacs-copy--q (concat part "/.code")) (eemacs-copy--q part) (eemacs-copy--q (concat part "/.code"))
             (eemacs-copy--q (concat part "/" name)) (eemacs-copy--q to) (eemacs-copy--q part))
     (format "Downloading %s from %s" name (eemacs-remote--label host))
     (lambda (_) (message "Downloaded to %s" (abbreviate-file-name to))))))

(defun eemacs-panel-upload (dir)
  "Choose a file of this computer to put in DIR, a server's."
  (let ((then (lambda (f) (eemacs-upload (list f) dir))) (default-directory (expand-file-name "~/")))
    (unless (eemacs--ask-system nil default-directory then)
      (funcall then (read-file-name "Upload: " "~/" nil t)))))

(provide 'eemacs-remote-copy)
;;; eemacs-remote-copy.el ends here
