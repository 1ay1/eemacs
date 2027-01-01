;;; eemacs-remote-files.el --- files on a server, named as TRAMP names them  -*- lexical-binding: t -*-

;; "/ssh:HOST:/path" is a file on HOST, for every part of Emacs: this is the
;; `file-name-handler-alist' handler that makes it so.  TRAMP's own handler
;; does the same through a shell, a question at a time; here the answers come
;; from core::remote, which knows them already (include/eemacs/core/remote.hpp).
;; A host that cannot run its helper (no Python there) is left to TRAMP, over
;; the same connection.
;;
;; Making the connection is eemacs-remote.el's.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar tramp-mode) (defvar tramp-use-connection-share) (defvar tramp-ssh-controlmaster-options)
(declare-function tramp-file-name-handler "tramp")
(declare-function eemacs-remote--connect "eemacs-remote")
(declare-function eemacs-remote--ssh "eemacs-remote")

(defgroup eemacs-remote nil "Files and projects on other computers, over ssh." :group 'files)
(defcustom eemacs-remote-fast t
  "Reach /ssh: files through eemacs's own connection; nil leaves them to TRAMP."
  :type 'boolean :group 'eemacs-remote)

(defconst eemacs-remote--regexp "\\`/ssh:\\(\\(?:\\[[^]|/]*\\]\\|[^]|/:[]\\)+\\):"
  "A name on a host reached directly; (through others, /ssh:a|ssh:b:, is TRAMP's).")
(defvar eemacs-remote--tramp nil "Hosts TRAMP reaches: they can't run the helper.")
(defvar eemacs-remote--left nil "Hosts disconnected from, or that let nobody in: gone back to only when asked to.")
(defvar eemacs-remote--ops (make-hash-table :test 'eq) "What the handler does, by the operation's name.")
(defvar eemacs-remote--programs (make-hash-table :test 'equal) "(HOST . PROGRAM) → (PATH . TIME): where programs are.")
(defvar eemacs-remote--envs (make-hash-table :test 'equal) "HOST → its login shell's environment.")
(defvar eemacs-remote--since (make-hash-table :test 'equal)
  "HOST → when what it said of its programs was last known to be so (nil: it may not be).")

;;; ── Asking without waiting ──────────────────────────────────────────────

(defvar eemacs-remote--waiting nil "((N . FUNCTION)...): who wants the answer to N.")
(defun eemacs-remote--post (host request fn)
  "Ask HOST for REQUEST; FN is called with the answer's fields, nil when it could not."
  (push (cons (eemacs--remote-post host request) fn) eemacs-remote--waiting))
(defun eemacs-remote--answered (n)
  (let ((w (assq n eemacs-remote--waiting)) (fields (eemacs--remote-answer n)))
    (when w
      (setq eemacs-remote--waiting (delq w eemacs-remote--waiting))
      (funcall (cdr w) fields))))

;;; ── Names ───────────────────────────────────────────────────────────────

(defsubst eemacs-remote--split (file)
  "FILE as (PREFIX HOST . PATH), or nil when it isn't on a host."
  (when (string-match eemacs-remote--regexp file)
    (cons (substring file 0 (match-end 0)) (cons (match-string 1 file) (substring file (match-end 0))))))
(defun eemacs-remote-host (&optional file)
  "The host FILE (this buffer's folder) is on, or nil: it is on this computer."
  (save-match-data
    (let ((file (or file default-directory)))
      (and (stringp file) (cadr (eemacs-remote--split file))))))
(defun eemacs-remote--home (host) (car (eemacs--remote-info host)))

(defun eemacs-remote--need (host)
  "Be connected to HOST, or signal.  Only what the person asked for makes a
connection: `non-essential' work (completion, a timer) does without, and
a host that was left is not gone back to because something looks for a file."
  (unless (or (memq (eemacs--remote-state host) '(up lost)) (member host eemacs-remote--tramp))
    (if (or non-essential noninteractive (member host eemacs-remote--left)) (signal 'remote-file-error (list "Not connected to" host))
      (eemacs-remote--connect host)))
  t)

(defun eemacs-remote--plain (op args)
  "OP as if no file were remote: Emacs's own, which asks us for its parts."
  (let ((inhibit-file-name-handlers
         (append '(eemacs-remote-handler tramp-file-name-handler tramp-autoload-file-name-handler tramp-completion-file-name-handler)
                 (and (eq inhibit-file-name-operation op) inhibit-file-name-handlers)))
        (inhibit-file-name-operation op))
    (apply op args)))

(defun eemacs-remote-handler (op &rest args)
  "Emacs's OP on ARGS, one of them a file on a host."
  (save-match-data
    (if (or (not eemacs-remote-fast)
            (and eemacs-remote--tramp (not (eq op 'eemacs-host))
                 (seq-some (lambda (a) (and (stringp a) (member (eemacs-remote-host a) eemacs-remote--tramp)))
                           (cons default-directory args))))
        (progn
          (require 'tramp)
          ;; (when TRAMP wants Emacs's own OP it inhibits its handlers: so do we, or we would send it back there)
          (if (and (eq op inhibit-file-name-operation) (memq 'tramp-file-name-handler inhibit-file-name-handlers)) (eemacs-remote--plain op args)
            (apply #'tramp-file-name-handler op args)))
      (let ((f (gethash op eemacs-remote--ops)))
        (if f (apply f args) (eemacs-remote--plain op args))))))

(defmacro eemacs-remote--def (op args &rest body)
  (declare (indent 2) (debug t))
  `(puthash ',op (lambda ,args ,@body) eemacs-remote--ops))
(defmacro eemacs-remote--at (file &rest body)
  "BODY with FILE's `prefix', `host' and `path', connected to the host."
  (declare (indent 1) (debug t))
  `(let* ((at (eemacs-remote--split (expand-file-name ,file))) (prefix (car at)) (host (cadr at)) (path (cddr at)))
     (ignore prefix path)
     (eemacs-remote--need host)
     ,@body))
(defmacro eemacs-remote--name (file &rest body)
  "BODY with FILE's `prefix', `host' and `path' as they are written: asks nobody."
  (declare (indent 1) (debug t))
  `(let* ((at (eemacs-remote--split ,file)) (prefix (car at)) (host (cadr at)) (path (cddr at)))
     (ignore prefix host path)
     ,@body))

(eemacs-remote--def expand-file-name (name &optional dir)
  (let ((dir (or dir default-directory "/")))
    (cond
     ((not (eemacs-remote--split name))
      (if (file-name-absolute-p name) (eemacs-remote--plain 'expand-file-name (list name dir))
        (expand-file-name (if (string-empty-p name) dir (concat (file-name-as-directory dir) name)))))
     (t (eemacs-remote--name name
          (when (or (string-empty-p path) (not (string-prefix-p "/" path)))
            ;; the home folder: known once we are there
            (let ((home (or (eemacs-remote--home host) (and (not non-essential) (progn (eemacs-remote--need host) (eemacs-remote--home host))))))
              (setq path (cond ((not home) path)
                               ((string-empty-p path) (concat home "/"))
                               ((string-match "\\`~\\(/\\|\\'\\)" path) (concat home (substring path 1)))
                               ((string-prefix-p "~" path) path)
                               (t (concat home "/" path))))))
          (concat prefix (if (string-prefix-p "/" path) (let (file-name-handler-alist) (expand-file-name path "/")) path)))))))

(eemacs-remote--def file-name-directory (file)
  (eemacs-remote--name file (concat prefix (file-name-directory path))))
(eemacs-remote--def file-name-nondirectory (file) (eemacs-remote--name file (file-name-nondirectory path)))
(eemacs-remote--def file-name-as-directory (file)
  (eemacs-remote--name file (concat prefix (if (string-empty-p path) "" (file-name-as-directory path)))))
(eemacs-remote--def directory-file-name (file)
  (eemacs-remote--name file (concat prefix (if (string-empty-p path) "" (directory-file-name path)))))
(eemacs-remote--def unhandled-file-name-directory (_file) nil)
(eemacs-remote--def file-name-case-insensitive-p (_file) nil)
(eemacs-remote--def substitute-in-file-name (file)
  (eemacs-remote--name file
    (concat prefix (let (file-name-handler-alist)   ; "/a//b", "/a/~/b": what is typed last counts
                     (if (string-match "\\(?:.*/\\)?\\(~/.*\\)\\'" path) (match-string 1 path)
                       (if (string-match ".*/\\(/.*\\)\\'" path) (match-string 1 path) path))))))
(eemacs-remote--def abbreviate-file-name (file)
  (eemacs-remote--name file
    (let ((home (eemacs-remote--home host)))
      (concat prefix (if (and home (> (length home) 1) (or (equal path home) (string-prefix-p (concat home "/") path)))
                         (concat "~" (substring path (length home)))
                       path)))))
(eemacs-remote--def file-remote-p (file &optional identification connected)
  (eemacs-remote--name (if (eemacs-remote--split file) file (expand-file-name file))
    (when (or (not connected) (eq connected 'never) (eq (eemacs--remote-state host) 'up))
      (pcase identification
        ('nil prefix)
        ('method "ssh")
        ('user (and (string-match "\\`\\([^@]+\\)@" host) (match-string 1 host)))
        ('host (replace-regexp-in-string "\\`[^@]*@" "" host))
        ('localname path)
        ('hop nil)
        (_ prefix)))))

;;; ── What a file is ──────────────────────────────────────────────────────

(defun eemacs-remote--true (host path)
  "PATH on HOST with every link in it followed."
  (let ((rest (split-string path "/" t)) (at "") (hops 0))
    (while rest
      (let* ((name (pop rest)) (next (concat at "/" name)))
        (cond ((equal name "."))
              ((equal name "..") (setq at (string-remove-suffix "/" (or (file-name-directory at) ""))))
              (t (let ((to (eemacs--remote-test host next ?l)))
                   (if (or (not to) (> (setq hops (1+ hops)) 40)) (setq at next)
                     (setq rest (append (split-string to "/" t) rest))
                     (when (string-prefix-p "/" to) (setq at ""))))))))
    (if (string-empty-p at) "/" at)))

(eemacs-remote--def file-truename (file &rest _)
  (eemacs-remote--at file
    (concat prefix (eemacs-remote--true host path) (and (string-suffix-p "/" path) (not (equal path "/")) "/"))))

(pcase-dolist (`(,op . ,what) '((file-exists-p . ?e) (file-directory-p . ?d) (file-regular-p . ?f) (file-readable-p . ?r)
                                (file-executable-p . ?x)))
  (puthash op (lambda (file) (condition-case e (eemacs-remote--at file (eemacs--remote-test host path what))
                               ;; (asked in passing about a host nobody has connected to: not there)
                               (remote-file-error (unless non-essential (signal (car e) (cdr e))))))
           eemacs-remote--ops))
(eemacs-remote--def file-writable-p (file)
  (eemacs-remote--at file
    (if (eemacs--remote-test host path ?e) (eemacs--remote-test host path ?w)
      (eemacs--remote-test host (directory-file-name (or (file-name-directory (directory-file-name path)) "/")) ?w))))
(eemacs-remote--def file-accessible-directory-p (file)
  (eemacs-remote--at file (and (eemacs--remote-test host path ?d) (eemacs--remote-test host path ?x))))
(eemacs-remote--def access-file (file doing)
  (eemacs-remote--at file
    (cond ((not (eemacs--remote-test host path ?e)) (signal 'file-missing (list doing "No such file or directory" file)))
          ((not (eemacs--remote-test host path ?r)) (signal 'permission-denied (list doing "Permission denied" file))))))
(eemacs-remote--def file-symlink-p (file) (eemacs-remote--at file (eemacs--remote-test host path ?l)))
(eemacs-remote--def file-attributes (file &optional format)
  (eemacs-remote--at file (eemacs--remote-attributes host path (or format 'integer))))
(eemacs-remote--def file-modes (file &optional flag)
  (eemacs-remote--at file
    (if (and (eq flag 'nofollow) (eemacs--remote-test host path ?l)) #o777 (eemacs--remote-test host path ?m))))
(eemacs-remote--def file-newer-than-file-p (a b)
  (let ((ta (file-attribute-modification-time (file-attributes a))) (tb (file-attribute-modification-time (file-attributes b))))
    (and ta (or (not tb) (time-less-p tb ta)))))
(eemacs-remote--def file-selinux-context (_file) '(nil nil nil nil))
(eemacs-remote--def set-file-selinux-context (&rest _) nil)
(eemacs-remote--def file-acl (_file) nil)
(eemacs-remote--def set-file-acl (&rest _) nil)
(eemacs-remote--def file-system-info (file)
  (eemacs-remote--at file
    (ignore-errors (mapcar #'string-to-number (eemacs--remote-ask host "Getting file system info" file (list "space" path))))))

(defun eemacs-remote--modified (host path)
  "When the file PATH leads to was last changed, or nil."
  (if (eemacs--remote-test host path ?l) (eemacs--remote-test host (eemacs-remote--true host path) ?t)
    (eemacs--remote-test host path ?t)))
(eemacs-remote--def set-visited-file-modtime (&optional time)
  (set-visited-file-modtime (or time (eemacs-remote--at buffer-file-name (or (eemacs-remote--modified host path) -1)))))
(eemacs-remote--def verify-visited-file-modtime (&optional buffer)
  (with-current-buffer (or buffer (current-buffer))
    (or (not buffer-file-name)
        (eemacs-remote--name buffer-file-name
          (or (not (eq (eemacs--remote-state host) 'up))   ; (nothing can be said, and nothing written over it either)
              (let ((had (visited-file-modtime)) (now (eemacs-remote--modified host path)))
                (cond ((eq had 0) t) ((eq had -1) (not now)) (t (and now (time-equal-p had now))))))))))

;;; ── Folders ─────────────────────────────────────────────────────────────

(defun eemacs-remote--names (host path match nosort count format)
  "((NAME . ATTRIBUTES)...) of the folder PATH, as `directory-files' chooses and orders them."
  (let ((all (mapcar (lambda (e) (cons (car e) (cddr e))) (eemacs--remote-list host path format))))
    (dolist (dot '(".." ".")) (push (cons dot (and format (eemacs--remote-attributes host (file-name-concat path dot) format))) all))
    (when match (setq all (seq-filter (lambda (e) (string-match-p match (car e))) all)))
    (unless nosort (setq all (sort all (lambda (a b) (string< (car a) (car b))))))
    (if count (seq-take all count) all)))
(eemacs-remote--def directory-files (dir &optional full match nosort count)
  (eemacs-remote--at dir
    (let ((base (concat prefix (file-name-as-directory path))))
      (mapcar (lambda (e) (if full (concat base (car e)) (car e))) (eemacs-remote--names host path match nosort count nil)))))
(eemacs-remote--def directory-files-and-attributes (dir &optional full match nosort format count)
  (eemacs-remote--at dir
    (let ((base (concat prefix (file-name-as-directory path))))
      (mapcar (lambda (e) (cons (if full (concat base (car e)) (car e)) (cdr e)))
              (eemacs-remote--names host path match nosort count (or format 'integer))))))
(eemacs-remote--def file-name-all-completions (file dir)
  (eemacs-remote--at dir
    (let ((names (mapcar (lambda (e) (if (cadr e) (concat (car e) "/") (car e))) (eemacs--remote-list host path nil))))
      (all-completions file (append names '("./" "../"))))))
(eemacs-remote--def file-name-completion (file dir &optional predicate)
  (let* ((all (delete "./" (delete "../" (file-name-all-completions file dir))))
         (kept (seq-remove (lambda (n) (seq-some (lambda (x) (string-suffix-p x n)) completion-ignored-extensions)) all))
         (default-directory (file-name-as-directory (expand-file-name dir))))
    (try-completion file (or kept all) predicate)))

(eemacs-remote--def insert-directory (file switches &optional wildcard full)
  (eemacs-remote--at file
    (let* ((switches (if (stringp switches) (split-string-and-unquote switches) switches))
           (switches (delete "--dired" (copy-sequence switches)))
           (there (cond (wildcard (or (file-name-directory path) "/")) (full path) (t (or (file-name-directory (directory-file-name path)) "/"))))
           (what (file-name-nondirectory (if (or wildcard (not full)) (directory-file-name path) path)))
           (r (eemacs--remote-run
               host there
               (cond (wildcard (list "/bin/sh" "-c" (format "ls %s -- %s" (mapconcat #'shell-quote-argument switches " ") what)))
                     (full `("ls" ,@switches "."))
                     (t `("ls" ,@switches "-d" "--" ,(if (string-empty-p what) "/" what))))
               nil '("LC_ALL=C" "LC_CTYPE=C.UTF-8"))))
      (unless (equal (car r) "0")
        (signal 'file-error (list "Listing directory" (string-trim (decode-coding-string (nth 2 r) 'utf-8)) file)))
      (insert (decode-coding-string (nth 1 r) 'utf-8)))))

;;; ── Bytes ───────────────────────────────────────────────────────────────

(defvar eemacs-remote--folder nil "This session's folder for files on their way.")
(defvar eemacs-remote--copies 0)
(defun eemacs-remote--here (path)
  "A name on this computer for a copy of PATH: what goes by a file's name still can."
  (unless (and eemacs-remote--folder (file-directory-p eemacs-remote--folder))
    (setq eemacs-remote--folder (let ((temporary-file-directory (or (getenv "XDG_RUNTIME_DIR") temporary-file-directory)))
                                  (make-temp-file "eemacs-ssh-" t)))
    (add-hook 'kill-emacs-hook (lambda () (ignore-errors (delete-directory eemacs-remote--folder t)))))
  (let ((dir (expand-file-name (number-to-string (cl-incf eemacs-remote--copies)) eemacs-remote--folder)))
    (make-directory dir)
    (expand-file-name (let ((n (file-name-nondirectory path))) (if (string-empty-p n) "file" n)) dir)))
(defun eemacs-remote--drop (copy) (ignore-errors (delete-directory (file-name-directory copy) t)))

(eemacs-remote--def file-local-copy (file)
  (eemacs-remote--at file (let ((copy (eemacs-remote--here path))) (eemacs--remote-get host path copy) copy)))
(eemacs-remote--def load (file &optional noerror nomessage nosuffix must-suffix)
  (let ((found (locate-file file '("") (if nosuffix '("") (append (get-load-suffixes) '(""))) #'file-regular-p)))
    (if (not found) (unless noerror (signal 'file-missing (list "Cannot open load file" "No such file or directory" file)))
      (let ((copy (file-local-copy found)))
        (unwind-protect (load copy noerror nomessage t must-suffix) (eemacs-remote--drop copy))))))

(eemacs-remote--def insert-file-contents (file &optional visit beg end replace)
  (barf-if-buffer-read-only)
  (eemacs-remote--at file
    (let ((name (expand-file-name file)) copy done)
      (unwind-protect
          (condition-case err
              (progn
                (eemacs--remote-prefetch host path)
                (when (eemacs--remote-test host path ?d) (signal 'file-error (list "Read error" "Is a directory" name)))
                (setq copy (eemacs-remote--here path))
                (eemacs--remote-get host path copy)
                (let* ((when (and visit (eemacs-remote--modified host path)))
                       (r (let ((buffer-file-name (if visit nil buffer-file-name))) (insert-file-contents copy visit beg end replace))))
                  (when visit
                    (setq buffer-file-name name)
                    (set-visited-file-modtime when)
                    (set-buffer-modified-p nil))
                  (setq done (list name (cadr r)))))
            (error (when visit   ; (a file not made yet is visited all the same)
                     (setq buffer-file-name name)
                     (set-visited-file-modtime -1)
                     (set-buffer-modified-p nil))
                   (signal (car err) (cdr err))))
        (when copy (eemacs-remote--drop copy)))
      done)))

(defvar-local eemacs-remote--save-later nil "Non-nil: a save of this buffer waits for its server.")
(defun eemacs-remote--put-or-later (host copy path visit how)
  "Write COPY to PATH on HOST.  A file being saved while HOST is away is saved when it is back."
  (condition-case err (progn (eemacs--remote-put host copy path how 0) (when (eq visit t) (setq eemacs-remote--save-later nil)))
    (remote-file-error
     (if (not (and (eq visit t) (buffer-modified-p))) (signal (car err) (cdr err))
       (setq eemacs-remote--save-later t)
       (eemacs-remote--mend-now host)
       (user-error "%s can't be reached: this is saved as soon as it is back" (replace-regexp-in-string "#.*" "" host))))))

(eemacs-remote--def write-region (start end file &optional append visit _lockname new)
  (eemacs-remote--at file
    (when (and new (not (eq new 'excl)) (eemacs--remote-test host path ?e)
               (not (y-or-n-p (format "File %s exists; overwrite? " (abbreviate-file-name file)))))
      (signal 'file-already-exists (list "File already exists" file)))
    (let ((copy (eemacs-remote--here path)))
      (unwind-protect
          (progn
            ;; what is written, in the coding it is saved in, is Emacs's to say
            (let ((create-lockfiles nil) (buffer-file-name nil)) (write-region start end copy nil 'no-message))
            (eemacs-remote--put-or-later host copy path visit
                                (cond ((integerp append) (format "at %d" append)) (append "append") ((eq new 'excl) "new") (t "")))
            (when (or (eq visit t) (stringp visit))
              (set-visited-file-modtime (or (eemacs-remote--modified host path) -1)))
            (when (memq visit '(nil t)) (unless save-silently (message "Wrote %s" (if (fboundp 'eemacs-remote-place-label) (eemacs-remote-place-label file) file)))))
        (eemacs-remote--drop copy)))
    nil))

(defun eemacs-remote--do (file doing &rest request)
  "Change FILE on its host."
  (eemacs-remote--at file
    (prog1 (eemacs--remote-ask host doing file request) (eemacs--remote-forget host path))))
(defun eemacs-remote--path (file) (cddr (eemacs-remote--split (expand-file-name file))))

(defun eemacs-remote--delete (file &optional trash)
  (when (or (file-exists-p file) (file-symlink-p file))
    (eemacs-remote--do file "Removing old name" (if (and trash delete-by-moving-to-trash) "trash" "delete") (eemacs-remote--path file) "file"))
  nil)
(puthash 'delete-file #'eemacs-remote--delete eemacs-remote--ops)
(puthash 'delete-file-internal #'eemacs-remote--delete eemacs-remote--ops)
(eemacs-remote--def move-file-to-trash (file) (eemacs-remote--do file "Moving to the trash" "trash" (eemacs-remote--path file)) nil)
(eemacs-remote--def delete-directory (dir &optional recursive trash)
  (let ((path (directory-file-name (eemacs-remote--path dir))))
    (if (and trash delete-by-moving-to-trash) (eemacs-remote--do dir "Moving to the trash" "trash" path)
      (eemacs-remote--do dir "Removing directory" "delete" path (if recursive "tree" "dir"))))
  nil)
(eemacs-remote--def delete-directory-internal (dir)
  (eemacs-remote--do dir "Removing directory" "delete" (directory-file-name (eemacs-remote--path dir)) "dir") nil)
(eemacs-remote--def make-directory (dir &optional parents)
  (let ((had (file-directory-p dir)))
    (eemacs-remote--do dir "Creating directory" "mkdir" (directory-file-name (eemacs-remote--path dir)) (if parents "1" "0"))
    (and parents had)))
(eemacs-remote--def make-directory-internal (dir)
  (eemacs-remote--do dir "Creating directory" "mkdir" (directory-file-name (eemacs-remote--path dir)) "0") nil)
(eemacs-remote--def set-file-modes (file mode &optional _flag)
  (eemacs-remote--do file "Doing chmod" "chmod" (eemacs-remote--path file) mode) nil)
(eemacs-remote--def set-file-times (file &optional time _flag)
  (eemacs-remote--do file "Setting file times" "utime" (eemacs-remote--path file)
                     (number-to-string (car (time-convert (or time (current-time)) 1000000000))))
  t)

(defun eemacs-remote--may-replace (new ok)
  "NEW is about to be written: OK says whether one there may go (an integer asks)."
  (when (and (not (eq ok t)) (or (file-exists-p new) (file-symlink-p new)))
    (unless (and ok (y-or-n-p (format "File %s already exists; replace it? " (abbreviate-file-name new))))
      (signal 'file-already-exists (list "File already exists" new)))))
(eemacs-remote--def make-symbolic-link (target link &optional ok)
  (eemacs-remote--may-replace link ok)
  (eemacs-remote--do link "Making symbolic link" "link"
                     (if (eemacs-remote-host target) (eemacs-remote--path target) target) (eemacs-remote--path link) "1" "s")
  nil)
(eemacs-remote--def add-name-to-file (file new &optional ok)
  (unless (equal (eemacs-remote-host (expand-file-name file)) (eemacs-remote-host (expand-file-name new)))
    (signal 'file-error (list "Adding new name" "Not on the same computer" file new)))
  (eemacs-remote--may-replace new ok)
  (eemacs-remote--do new "Adding new name" "link" (eemacs-remote--path file) (eemacs-remote--path new) "1" "h")
  nil)
(eemacs-remote--def copy-file (file new &optional ok keep _uid _permissions)
  (let* ((file (expand-file-name file)) (new (expand-file-name new)) (from (eemacs-remote-host file)) (to (eemacs-remote-host new)))
    (eemacs-remote--may-replace new ok)
    (cond ((equal from to) (eemacs-remote--do new "Copying" "copy" (eemacs-remote--path file) (eemacs-remote--path new) "1" (if keep "1" "0")))
          ((not from) (eemacs-remote--at new (eemacs--remote-put host file path "" 0))
                      (set-file-modes new (file-modes file))
                      (when keep (set-file-times new (file-attribute-modification-time (file-attributes file)))))
          (t (let ((copy (file-local-copy file)))
               (unwind-protect
                   (progn (if to (copy-file copy new t) (let ((mode (file-modes file))) (copy-file copy new t) (set-file-modes new mode)))
                          (when keep (set-file-times new (file-attribute-modification-time (file-attributes file)))))
                 (eemacs-remote--drop copy)))))
    nil))
(eemacs-remote--def rename-file (file new &optional ok)
  (let* ((file (expand-file-name file)) (new (expand-file-name new)))
    (eemacs-remote--may-replace new ok)
    (if (equal (eemacs-remote-host file) (eemacs-remote-host new))
        (progn (eemacs-remote--do new "Renaming" "rename" (directory-file-name (eemacs-remote--path file)) (directory-file-name (eemacs-remote--path new)) "1")
               (eemacs-remote--at file (eemacs--remote-forget host path)))
      ;; to another computer: a copy, and then the first goes
      (if (file-directory-p file) (progn (copy-directory file new t t t) (delete-directory file t))
        (copy-file file new t t)
        (delete-file file)))
    nil))

;; (a backup is made there, by the first save: not while there is nobody)
(advice-add 'backup-buffer :before-while
            (lambda (&rest _) (let ((host (and buffer-file-name (eemacs-remote-host buffer-file-name)))) (or (not host) (member host eemacs-remote--tramp) (eq (eemacs--remote-state host) 'up))))
            '((name . eemacs-remote)))
;; What is typed is kept on this computer, not sent there every few seconds;
;; and nobody else's Emacs is told of our locks
(eemacs-remote--def make-auto-save-file-name ()
  (let ((dir (expand-file-name "eemacs-auto-save/" (locate-user-emacs-file ""))))
    (make-directory dir t)
    (concat dir "#" (replace-regexp-in-string "[/|:]" "!" (or buffer-file-name (buffer-name))) "#")))
(dolist (op '(lock-file unlock-file file-locked-p make-lock-file-name)) (puthash op #'ignore eemacs-remote--ops))

(eemacs-remote--def temporary-file-directory () (concat (file-remote-p default-directory) "/tmp/"))
(eemacs-remote--def make-nearby-temp-file (name &optional dir suffix)
  (eemacs-remote--at default-directory
    (let ((r (eemacs--remote-run host "/" (list "/bin/sh" "-c" (format "umask 077; f=$(mktemp %s /tmp/%sXXXXXX) && mv \"$f\" \"$f\"%s 2>/dev/null; printf %%s \"$f\"%s"
                                                                      (if dir "-d" "") (shell-quote-argument (file-name-nondirectory name))
                                                                      (shell-quote-argument (or suffix "")) (shell-quote-argument (or suffix ""))))
                                nil nil)))
      (concat prefix (nth 1 r)))))

;;; ── Programs ────────────────────────────────────────────────────────────

(defun eemacs-remote--env (host)
  "The environment HOST's login shell gives its programs, as (\"NAME=VALUE\"...)."
  (or (gethash host eemacs-remote--envs)
      (puthash host (mapcar (lambda (v) (decode-coding-string v 'utf-8))
                            (or (eemacs--remote-env host) (split-string (nth 1 (eemacs--remote-run host "/" '("env" "-0") nil nil)) "\0" t)))
               eemacs-remote--envs)))
(defun eemacs-remote--extra-env ()
  "What this buffer's programs are given beyond the environment eemacs was started with."
  (let ((all (default-toplevel-value 'process-environment)))
    (delete-dups (seq-remove (lambda (v) (or (member v all) (string-prefix-p "COLORTERM=" v))) process-environment))))
(eemacs-remote--def exec-path ()
  (eemacs-remote--at default-directory
    (append (split-string (string-remove-prefix "PATH=" (or (seq-find (lambda (v) (string-prefix-p "PATH=" v)) (eemacs-remote--env host)) "PATH=/usr/bin:/bin"))
                          ":" t)
            (list path))))

(defun eemacs-remote--find-program (host name)
  "Where HOST has the program NAME, or nil; asked once a minute at most."
  (let* ((key (cons host name)) (had (gethash key eemacs-remote--programs)) (told (eemacs--remote-program host (file-name-nondirectory name)))
         (since (or (gethash host eemacs-remote--since) (puthash host (float-time) eemacs-remote--since))))
    (cond
     ((and had (or (car had) (< (- (float-time) (cdr had)) 60))) (car had))
     ((equal name "/bin/sh") name)
     ((and (stringp told) (or (equal told name) (not (string-search "/" name)))) told)
     ;; it said there is none: asked again when that was long ago, or something was installed since
     ((and (null told) (not (string-search "/" name)) (< (- (float-time) since) 60)) nil)
     (t
      (let ((at (decode-coding-string (car (eemacs--remote-ask host "Searching for program" name (list "which" name))) 'utf-8)))
        (car (puthash key (cons (and (not (string-empty-p at)) at) (float-time)) eemacs-remote--programs)))))))
(advice-add 'executable-find :around
            (lambda (f command &optional remote)
              (let ((host (and remote eemacs-remote-fast (eemacs-remote-host))))
                (if (or (not host) (member host eemacs-remote--tramp)) (funcall f command remote)
                  (and (eq (eemacs--remote-state host) 'up)
                       (eemacs-remote--find-program host (eemacs-remote--bare command))))))
            '((name . eemacs-remote)))
(defun eemacs-remote--bare (name)
  "NAME without its host, if it has one: a program's argument, there."
  (if-let* ((at (eemacs-remote--split name))) (cddr at) name))
(defun eemacs-remote--program (host program)
  "PROGRAM as HOST can run it: this computer's own shell may not be there."
  (let ((program (eemacs-remote--bare program)))
    (if (and (equal program shell-file-name) (not (eemacs-remote--find-program host program))) "/bin/sh" program)))

(defun eemacs-remote--output (dest out err)
  "Put a program's OUT and ERR where `call-process's DEST says."
  (let* ((where (if (consp dest) (car dest) dest)) (errors (if (consp dest) (cadr dest) t))
         (coding (or coding-system-for-read (car default-process-coding-system) 'utf-8))
         (text (concat out (and (eq errors t) err))))
    (when (stringp errors) (let ((coding-system-for-write 'no-conversion)) (write-region err nil errors nil 'silent)))
    (cond ((memq where '(nil 0)))
          ((and (consp where) (eq (car where) :file)) (write-region text nil (cadr where) nil 'silent))
          ((and (consp dest) (eq (car dest) :file)) (write-region text nil (cadr dest) nil 'silent))
          (t (with-current-buffer (if (eq where t) (current-buffer) (get-buffer-create where))
               (let ((inhibit-read-only (or inhibit-read-only (not (eq where t)))))
                 (if enable-multibyte-characters (insert (decode-coding-string text coding)) (insert text))))))))
(eemacs-remote--def process-file (program &optional infile dest _display &rest args)
  (eemacs-remote--at default-directory
    (let* ((input (when infile
                    (with-temp-buffer
                      (set-buffer-multibyte nil)
                      (let ((coding-system-for-read 'no-conversion)) (insert-file-contents-literally infile))
                      (buffer-string))))
           (r (eemacs--remote-run host path (cons (eemacs-remote--program host program) (mapcar #'eemacs-remote--bare args)) input (eemacs-remote--extra-env))))
      (eemacs-remote--output dest (nth 1 r) (nth 2 r))
      (string-to-number (car r)))))
;; (what `process-file' is to `call-process', for text of ours: `call-process-region' has no handler)
(defun eemacs-process-region (text program dest &rest args)
  "Run PROGRAM with ARGS where `default-directory' is, TEXT its input; its exit
code.  DEST as in `call-process'."
  (if-let* ((host (and eemacs-remote-fast (eemacs-remote-host))) ((not (member host eemacs-remote--tramp))))
      (eemacs-remote--at default-directory
        (let ((r (eemacs--remote-run host path (cons program args) (encode-coding-string text (or coding-system-for-write 'utf-8)) (eemacs-remote--extra-env))))
          (eemacs-remote--output dest (nth 1 r) (nth 2 r))
          (string-to-number (car r))))
    (apply #'call-process-region text nil program nil dest nil args)))

(defun eemacs-remote--word (s)
  "S for printf's format, between double quotes, in single ones: every shell a
person may log in to passes it on as it is."
  (replace-regexp-in-string "[^A-Za-z0-9_./=:,@+ -]"
                            (lambda (c) (mapconcat (lambda (b) (format "\\%03o" b)) (encode-coding-string c 'utf-8) ""))
                            s t t))
(defun eemacs-remote--shell-command (dir env argv)
  "The one argument ssh is given to run ARGV in DIR with ENV there."
  (let ((q (lambda (s) (concat "'" (string-replace "'" "'\\''" s) "'"))))
    (format "exec /bin/sh -c 'eval \"$(printf \"%s\")\"'"
            (eemacs-remote--word (concat "cd " (funcall q (if (string-empty-p dir) "." dir)) " && exec env "
                                         (mapconcat (lambda (v) (if (string-search "=" v) (funcall q v) (concat "-u " (funcall q v)))) env " ")
                                         " " (mapconcat q argv " "))))))
(defconst eemacs-remote--own-env
  "\\`\\(?:SSH_\\|XDG_SESSION\\|XDG_RUNTIME\\|XDG_SEAT\\|DBUS_\\|TERM=\\|PWD=\\|OLDPWD=\\|SHLVL=\\|_=\\|MAIL=\\|DISPLAY=\\|WAYLAND\\|LS_COLORS=\\|BASH_FUNC\\)"
  "Variables a session has for itself.")
(eemacs-remote--def make-process (&rest args)
  (eemacs-remote--at default-directory
    (let* ((command (plist-get args :command)) (type (if (plist-member args :connection-type) (plist-get args :connection-type) process-connection-type))
           (type (if (consp type) (car type) type)) (pty (memq type '(pty t)))
           (env (append (seq-remove (lambda (v) (string-match-p eemacs-remote--own-env v)) (eemacs-remote--env host))
                        (eemacs-remote--extra-env) (and pty (list (concat "TERM=" (or (and (boundp 'comint-terminfo-terminal) comint-terminfo-terminal) "dumb"))))))
           (line (eemacs-remote--shell-command path env (cons (eemacs-remote--program host (car command)) (mapcar #'eemacs-remote--bare (cdr command)))))
           (more (copy-sequence args)))
      (setq more (plist-put more :command (append (eemacs-remote--ssh host "-q" (if pty "-tt" "-T")) (list line))))
      (setq more (plist-put more :connection-type (if pty 'pty 'pipe)))
      (setq more (plist-put more :file-handler nil))
      (let* ((there default-directory)
             (p (let ((default-directory temporary-file-directory)) (apply #'make-process more))))
        (process-put p 'remote-command command)
        (process-put p 'eemacs-host host)
        (when-let* ((b (process-buffer p))) (with-current-buffer b (unless (eemacs-remote-host) (setq default-directory there))))
        p))))
(eemacs-remote--def start-file-process (name buffer program &rest args)
  (make-process :name name :buffer buffer :command (and program (cons program args)) :file-handler t))

(eemacs-remote--def shell-command (command &optional output error-buffer)
  (if (string-match "[ \t]*&[ \t]*\\'" command)
      (let* ((buffer (get-buffer-create (or output shell-command-buffer-name-async))) (there default-directory))
        (with-current-buffer buffer
          (when (process-live-p (get-buffer-process buffer)) (setq buffer (generate-new-buffer (buffer-name buffer)))))
        (with-current-buffer buffer
          (let ((inhibit-read-only t)) (erase-buffer))
          (setq default-directory there)
          (let ((p (start-file-process "Shell" buffer "/bin/sh" "-c" (substring command 0 (match-beginning 0)))))
            (setq mode-line-process '(":%s"))
            (shell-command-mode)
            (set-process-sentinel p #'shell-command-sentinel)))
        (display-buffer buffer '(nil (allow-no-window . t))))
    (let* ((here (and output (not (or (bufferp output) (stringp output)))))
           (buffer (if here (current-buffer) (get-buffer-create (or output shell-command-buffer-name)))) (there default-directory) status)
      (with-current-buffer buffer
        (unless here (let ((inhibit-read-only t)) (setq default-directory there) (erase-buffer)))
        (let ((inhibit-read-only t)) (setq status (process-file "/bin/sh" nil (list t (or (null error-buffer) nil)) nil "-c" command))))
      (unless here (if (> (buffer-size buffer) 0) (display-message-or-buffer buffer) (message "(Shell command succeeded with no output)")))
      status)))

;; no notices from there yet: who watches a file asks again, which costs nothing (it is known here)
(eemacs-remote--def file-notify-add-watch (file _flags _callback) (signal 'file-notify-error (list "No file notification for" file)))

;;; ── On ──────────────────────────────────────────────────────────────────

(put 'eemacs-remote-handler 'safe-magic t)
(setq file-name-handler-alist
      (cons (cons eemacs-remote--regexp 'eemacs-remote-handler)
            (seq-remove (lambda (e) (eq (cdr e) 'eemacs-remote-handler)) file-name-handler-alist)))
;; a folder's settings (.dir-locals.el) are as close as any other file there
(setq enable-remote-dir-locals t)
(defvar auto-revert-remote-files) (defvar auto-revert-use-notify)
(defun eemacs-remote--visited ()
  "A file on a host changes on screen when it changes there, as any other: looking costs nothing."
  (when-let* ((host (and buffer-file-name (eemacs-remote-host buffer-file-name))) ((not (member host eemacs-remote--tramp))))
    (setq-local auto-revert-remote-files t auto-revert-use-notify nil)))
(add-hook 'find-file-hook #'eemacs-remote--visited)
;; Where a file stands in git, asked without waiting: nothing on screen needs it at once
(defconst eemacs--vc-ask "git rev-parse HEAD && git --no-optional-locks status --porcelain=v1 -b -z --ignored --untracked-files=all -- \"$1\"")
(defun eemacs--vc-told (b file ok said)
  "git SAID this of FILE, asked with `eemacs--vc-ask'; OK: it knew.  Buffer B shows FILE, unless it has gone."
  (when (buffer-live-p b)
    (with-current-buffer b
      (when (equal buffer-file-name file)
        (let* ((nl (or (string-search "\n" said) 0))
               (parts (split-string (substring said (min (length said) (1+ nl))) "\0" t)) (branch (car parts)) (xy (and (cadr parts) (substring (cadr parts) 0 2))))
          (vc-file-clearprops file)
          (if (or (not ok) (member xy '("??" "!!"))) (progn (vc-file-setprop file 'vc-backend 'none) (setq vc-mode nil))
            (vc-file-setprop file 'vc-backend 'Git)
            (vc-file-setprop file 'vc-working-revision (substring said 0 nl))
            (vc-file-setprop file 'vc-git-symbolic-ref
                             (and (string-match "\\`## \\(?:No commits yet on \\)?\\(.+?\\)\\(?:\\.\\.\\.\\|\\'\\)" (or branch ""))
                                  (not (string-prefix-p "HEAD (" (match-string 1 branch))) (match-string 1 branch)))
            (vc-file-setprop file 'vc-state (cond ((not xy) 'up-to-date) ((string-prefix-p "A" xy) 'added) ((string-search "U" xy) 'conflict) (t 'edited)))
            (vc-mode-line file 'Git))
          (force-mode-line-update))))))
(defun eemacs-remote--vc-refresh ()
  "`vc-refresh-state' for this buffer's file on a host."
  (when-let* ((file buffer-file-name) (host (eemacs-remote-host file)) (path (cddr (eemacs-remote--split file))) (b (current-buffer)))
    (require 'vc-hooks)
    (eemacs-remote--post
     host (list "run" (or (file-name-directory path) "/") "" "0" "/bin/sh" "-c" eemacs--vc-ask "sh" path)
     (lambda (r) (when r (eemacs--vc-told b file (equal (car r) "0") (decode-coding-string (nth 1 r) 'utf-8)))))))
;; After a save the file differs from the last commit: no need to go and ask git
(declare-function vc-mode-line "vc-hooks") (declare-function vc-backend "vc-hooks") (declare-function vc-file-setprop "vc-hooks") (declare-function vc-file-getprop "vc-hooks")
(advice-add 'vc-after-save :around
            (lambda (f &rest args)
              (if (not (eemacs-remote-host buffer-file-name)) (apply f args)
                (when-let* ((backend (vc-file-getprop buffer-file-name 'vc-backend)) ((not (eq backend 'none))))
                  (when (eq (vc-file-getprop buffer-file-name 'vc-state) 'up-to-date) (vc-file-setprop buffer-file-name 'vc-state 'edited))
                  (vc-mode-line buffer-file-name backend))))
            '((name . eemacs-remote)))
;; Opening a file asks for it and for the folders above it, all at once and before anything else does
(advice-add 'find-file-noselect :before
            (lambda (file &rest _)
              (when-let* ((name (and (stringp file) (not (file-name-quoted-p file)) (expand-file-name (substitute-in-file-name file))))
                          (at (save-match-data (eemacs-remote--split name))) ((eq (eemacs--remote-state (cadr at)) 'up)))
                (eemacs--remote-prefetch (cadr at) (cddr at))))
            '((name . eemacs-remote)))

(provide 'eemacs-remote-files)
;;; eemacs-remote-files.el ends here
