;;; eemacs-move-files.el --- a file renamed or moved takes its imports along  -*- lexical-binding: t -*-

;; The language server is asked first (workspace/willRenameFiles, which eglot
;; doesn't speak): it answers with the edits that keep every import of the file
;; true.  Files changed that way are saved, but for those with other unsaved
;; changes; a server that doesn't answer in time costs its edits only.  C's
;; servers have no answer: its #includes are kept true here.  What is left (a
;; list of sources, a link in a page) is looked for by name, and said.

(require 'cl-lib)
(require 'seq)
(defvar eglot-confirm-server-edits) (defvar eemacs--unsaved-dir) (defvar eemacs-format-on-save) (defvar eemacs-tidy-on-save)
(defvar eemacs--session-root)
(declare-function eglot--servers-by-project "eglot") (declare-function eglot--capabilities "eglot")
(declare-function eglot--project "eglot") (declare-function eglot--apply-workspace-edit "eglot") (declare-function eglot--managed-buffers "eglot")
(declare-function jsonrpc--process "jsonrpc")
(declare-function eglot-path-to-uri "eglot") (declare-function jsonrpc-request "jsonrpc") (declare-function jsonrpc-notify "jsonrpc")

(defconst eemacs--move-wait 5 "Seconds a server has to say what a move changes.")

(defun eemacs--move-wanted-p (server what path)
  "Did SERVER say it wants WHAT (:willRename, :didRename) for PATH?"
  (when-let* ((said (cl-reduce #'plist-get (list :workspace :fileOperations what) :initial-value (eglot--capabilities server))))
    (let ((folder (file-directory-p path)))
      (seq-some (lambda (f)
                  (let* ((p (plist-get f :pattern)) (glob (plist-get p :glob)) (only (plist-get p :matches)))
                    (and (not (equal only (if folder "file" "folder")))
                         (or folder (not (stringp glob)) (eemacs--move-glob-p glob path)))))
                (plist-get said :filters)))))

(defun eemacs--move-glob-p (glob path)
  "Does PATH match GLOB (\"**/*.{ts,js}\")?"
  (let ((at 0) (re "") (depth 0))
    (while (< at (length glob))
      (let ((c (aref glob at)))
        (setq re (concat re (cond ((eq (string-search "**/" glob at) at) (setq at (+ at 2)) "\\(?:.*/\\)?")
                                  ((eq (string-search "**" glob at) at) (setq at (1+ at)) ".*")
                                  ((eq c ?*) "[^/]*") ((eq c ??) "[^/]")
                                  ((eq c ?{) (cl-incf depth) "\\(?:") ((eq c ?}) (cl-decf depth) "\\)")
                                  ((and (eq c ?,) (> depth 0)) "\\|")
                                  (t (regexp-quote (char-to-string c)))))
              at (1+ at))))
    (let ((case-fold-search nil)) (string-match-p (concat "\\`" re "\\'") path))))

(defun eemacs--move-servers (path)
  "The running servers whose project PATH is in."
  (and (featurep 'eglot) (not (file-remote-p path))
       (let (out)
         (maphash (lambda (_ servers)
                    (dolist (s servers)
                      (when (and (jsonrpc-running-p s) (file-in-directory-p path (project-root (eglot--project s)))) (push s out))))
                  eglot--servers-by-project)
         out)))

(defun eemacs--move-files-of (edit)
  "The files the workspace EDIT changes."
  ;; (a server may name files it has nothing to change in)
  (delete-dups
   (mapcar (lambda (u) (eglot-uri-to-path u))
           (append (cl-loop for c across (or (plist-get edit :documentChanges) [])
                            for u = (plist-get (plist-get c :textDocument) :uri) when (and u (> (length (plist-get c :edits)) 0)) collect u)
                   (cl-loop for (k v) on (plist-get edit :changes) by #'cddr when (> (length v) 0) collect (substring (symbol-name k) 1))))))

(defun eemacs--move-save ()
  "Save this buffer: the import, and nothing else of a file nobody is looking at."
  (let ((save-silently t) (inhibit-message t) (eemacs-format-on-save nil) (eemacs-tidy-on-save nil)) (save-buffer)))

(defun eemacs--move-root (path)
  "The folder whose files may speak of PATH: its repository, its project or the folder this window works in; or nil."
  (let ((dir (file-name-directory path)) (here (bound-and-true-p eemacs--session-root)))
    (when-let* ((root (or (locate-dominating-file dir ".git")
                          (when-let* ((p (project-current nil dir))) (project-root p))
                          (and here (file-in-directory-p dir here) here))))
      (file-name-as-directory (expand-file-name root)))))

(defun eemacs--move-grep (root wait &rest args)
  "The files under ROOT that git grep finds by ARGS; `late' if WAIT seconds aren't enough to look."
  (if (not (executable-find "git")) nil
    (with-temp-buffer
      (let* ((default-directory root) (end (+ (float-time) wait)) (coding-system-for-read 'utf-8-unix)
             (p (make-process :name "eemacs-mentions" :buffer (current-buffer) :noquery t :connection-type 'pipe :sentinel #'ignore
                              :command `("git" "grep" ,@(if (file-exists-p (concat root ".git")) '("--untracked") '("--no-index" "--exclude-standard"))
                                         "-lIz" ,@args))))
        (while (and (process-live-p p) (< (float-time) end)) (accept-process-output p 0.05))
        (cond ((process-live-p p) (delete-process p) 'late)
              (t (while (accept-process-output p 0))
                 (and (= 0 (process-exit-status p))
                      (mapcar (lambda (f) (concat root f)) (split-string (buffer-string) "\0" t)))))))))

(defun eemacs--move-quote (text)
  "TEXT as git grep -E looks for it."
  (replace-regexp-in-string "[][.*+?(){}|^$\\]" "\\\\\\&" text))

(defun eemacs--move-mentions (old new)
  "What to say of the project's files that still name where OLD was, now that it is NEW; \"\" when none do.
OLD is looked for by as much of its path as no other file's ends with.  Outside
a project, or when a second isn't enough to look: \"\"."
  (let* ((root (and (not (file-remote-p new)) (eemacs--move-root old))) (end (if (file-directory-p new) "/" ""))
         (parts (and root (nreverse (split-string (file-relative-name old root) "/" t)))) (said (pop parts))
         (others (and root (eemacs--move-grep root 1 "-e" "" "--" (concat ":(glob)**/" said (if (equal end "") "" "/**")))))
         (taken (lambda () (seq-some (lambda (f) (if (equal end "") (string-suffix-p (concat "/" said) f) (string-search (concat "/" said "/") f)))
                                     (and (consp others) others)))))
    (while (and parts (funcall taken)) (setq said (concat (pop parts) "/" said)))
    (let* ((said (concat said end))
           ;; (a name with no dot or slash in it is a word like any other)
           (files (and root (not (funcall taken)) (string-match-p "[./]" said)
                       (if (equal end "") (eemacs--move-grep root 1 "-Fw" "-e" said)
                         ;; (what is in a folder follows its name)
                         (eemacs--move-grep root 1 "-E" "-e" (concat "(^|[^[:alnum:]_])" (eemacs--move-quote said)))))))
      (if (not (consp files)) ""
        (format (if (cdr files) ". %s files still say \"%s\"" ". %s still says \"%s\"")
                (if (cdr files) (length files) (file-name-nondirectory (car files))) said)))))

;;; C's #includes

(defconst eemacs--move-c-files
  '("c" "h" "cc" "cpp" "cxx" "c++" "hh" "hpp" "hxx" "h++" "inc" "inl" "ipp" "tpp" "ixx" "cppm" "m" "mm" "cu" "cuh" "S" "ino")
  "The endings of files that #include others.")
(defconst eemacs--move-include "^[ \t]*#[ \t]*\\(?:include\\|include_next\\|import\\)[ \t]*\\(?:\"\\([^\"\n]+\\)\"\\|<\\([^>\n]+\\)>\\)")

(defun eemacs--move-includes (old new)
  "OLD is about to be called NEW: the #includes of it, and its own, are kept true.
Returns how many files that changed, or nil if there was no time to look."
  (let* ((folder (file-directory-p old)) (under (file-name-as-directory old)) (name (file-name-nondirectory old))
         (elsewhere (not (equal (file-name-directory old) (file-name-directory new))))
         (root (and (not (file-remote-p old)) (or folder (member (file-name-extension old) eemacs--move-c-files)) (eemacs--move-root old)))
         (c-files (mapcar (lambda (e) (concat "*." e)) eemacs--move-c-files))
         (line "^[[:space:]]*#[[:space:]]*(include|include_next|import)[[:space:]]*")
         (who (and root (apply #'eemacs--move-grep root eemacs--move-wait "-E"
                                           "-e" (concat line "[\"<]([^\">]*/)?" (eemacs--move-quote name)
                                                        (if folder "/" "[\">]"))
                                           "--" c-files)))
         ;; what the moved files include of the others
         (own (and root elsewhere
                   (if (not folder) (list old)
                     (let ((l (apply #'eemacs--move-grep root eemacs--move-wait "-E" "-e" (concat line "\"([^\"]*/)?\\.\\./") "--" c-files)))
                       (if (eq l 'late) l (seq-filter (lambda (f) (string-prefix-p under f)) l))))))
         (named (make-hash-table :test 'equal)) (count 0))
    (cl-labels ((moved (f) (cond ((equal f old) new) ((string-prefix-p under f) (concat new (substring f (length old)))) (t f)))
                ;; the one file of the project PATH can be, when it is found by a folder the compiler was told of
                (meant (path)
                  (let* ((name (file-name-nondirectory path))
                         (all (or (gethash name named)
                                  (puthash name (let ((l (eemacs--move-grep root 1 "-e" "" "--" (concat ":(glob,top)**/" name)))) (if (eq l 'late) '(nil nil) (or l '(nil)))) named)))
                         (fit (seq-filter (lambda (f) (and f (string-suffix-p (concat "/" path) f))) all)))
                    (and (not (cdr fit)) (not (equal all '(nil nil))) (car fit))))
                ;; what the file X is to say for PATH, or nil when that stays
                (now (x path quoted)
                  (let ((near (and quoted (expand-file-name path (file-name-directory x)))) (from (file-name-directory (moved x))))
                    (cond
                     ((not (or (member name (split-string path "/")) (not (equal x (moved x))))) nil)
                     ((and near (file-exists-p near))
                      (unless (equal (expand-file-name path from) (moved near)) (file-relative-name (moved near) from)))
                     ((member name (split-string path "/"))
                      (when-let* (((or quoted (string-search "/" path))) ((not (string-search "../" path)))
                                  ;; (<sys/time.h> is the system's, whatever the project has)
                                  ((or quoted (not (file-exists-p (concat "/usr/include/" path)))))
                                  (f (meant path)) (to (moved f)) ((not (equal f to)))
                                  (dir (substring f 0 (- (length path)))) ((not (string-prefix-p under dir))))
                        (cond ((string-prefix-p dir to) (substring to (length dir)))
                              (quoted (file-relative-name to from))))))))
                (edit (x)
                  (let (done (case-fold-search nil))
                    (save-excursion
                      (save-restriction
                        (widen) (goto-char (point-min))
                        (while (re-search-forward eemacs--move-include nil t)
                          (let ((n (if (match-beginning 1) 1 2)))
                            (when-let* ((said (save-match-data (now x (match-string-no-properties n) (= n 1)))))
                              (let ((inhibit-read-only t)) (replace-match said t t nil n)) (setq done t))))))
                    done)))
      (if (or (eq who 'late) (eq own 'late)) nil
        (setq who (append own who))
        ;; (one being written may say what no file does yet)
        (when root
          (dolist (b (buffer-list))
            (when-let* ((f (buffer-file-name b)) ((buffer-modified-p b)) ((string-prefix-p root f)) ((member (file-name-extension f) eemacs--move-c-files)))
              (push f who))))
        (dolist (x (delete-dups who))
          (if-let* ((b (find-buffer-visiting x)))
              (with-current-buffer b
                (let ((clean (not (buffer-modified-p))))
                  (when (edit x) (cl-incf count) (when clean (eemacs--move-save)))))
            (with-temp-buffer
              (let ((coding-system-for-read 'utf-8-unix) (coding-system-for-write 'utf-8-unix))   ; (bytes that aren't, and line ends, stay as they are)
                (insert-file-contents x)
                (when (edit x) (cl-incf count) (write-region nil nil x nil 'silent))))))
        count))))

(defun eemacs--move-one-of-each (servers)
  "SERVERS without a second one of the same program (a language's other mode has
one until it quits): both would make the same edits.  The one with files open stays."
  (seq-uniq (seq-sort-by (lambda (s) (length (eglot--managed-buffers s))) #'> servers)
            (lambda (a b) (equal (process-command (jsonrpc--process a)) (process-command (jsonrpc--process b))))))

(defun eemacs--move-before (old new)
  "OLD is about to be called NEW: the edits that keep its imports true are made.
Returns how many files they changed, or nil if a server couldn't say."
  (let ((count 0) failed (params (list :files (vector (list :oldUri (eglot-path-to-uri old) :newUri (eglot-path-to-uri new))))))
    (dolist (server (eemacs--move-one-of-each (eemacs--move-servers old)))
      (when (eemacs--move-wanted-p server :willRename old)
        (when-let* ((edit (condition-case err (jsonrpc-request server :workspace/willRenameFiles params :timeout eemacs--move-wait)
                            (error (eemacs--note-error 'eemacs--move-before err) (setq failed t) nil)))
                    (files (eemacs--move-files-of edit)))
          (let* ((open (seq-filter #'find-buffer-visiting files))
                 (dirty (seq-filter (lambda (f) (buffer-modified-p (find-buffer-visiting f))) open)))
            (let ((eglot-confirm-server-edits nil) (inhibit-message t))
              (if (eql 3 (car (func-arity 'eglot--apply-workspace-edit)))   ; (Emacs 31 names the server)
                  (funcall #'eglot--apply-workspace-edit server edit nil)
                (funcall #'eglot--apply-workspace-edit edit nil)))
            (dolist (f files)
              (when-let* ((b (find-buffer-visiting f)))
                (unless (member f dirty)
                  (with-current-buffer b (eemacs--move-save))
                  (unless (member f open) (kill-buffer b)))))
            (cl-incf count (length files))))))
    (and (not failed) count)))

(defun eemacs--move-after (old new)
  (dolist (server (eemacs--move-servers new))
    (when (eemacs--move-wanted-p server :didRename new)
      (ignore-errors
        (jsonrpc-notify server :workspace/didRenameFiles
                        (list :files (vector (list :oldUri (eglot-path-to-uri old) :newUri (eglot-path-to-uri new)))))))))

(defun eemacs--move-file (old new)
  "Call the file or folder OLD NEW from now on: open buffers follow it, and so
do the imports of it.  Returns what to add to the message that says so."
  (let* ((old (directory-file-name (expand-file-name old))) (new (directory-file-name (expand-file-name new)))
         (asked (and (eemacs--move-servers old) t))
         (told (if asked (condition-case err (eemacs--move-before old new) (error (eemacs--note-error 'eemacs--move-before err) nil)) 0))
         (included (condition-case err (eemacs--move-includes old new) (error (eemacs--note-error 'eemacs--move-includes err) nil)))
         (bufs (eemacs--file-buffers-under old)))
    (make-directory (file-name-directory new) t)
    (rename-file old new)
    (dolist (b bufs)
      (with-current-buffer b
        (let ((modified (buffer-modified-p)))
          (set-visited-file-name (concat new (substring buffer-file-name (length old))) t t)
          (set-buffer-modified-p modified))))
    (when asked (eemacs--move-after old new))
    (concat
     (let ((changed (+ (or told 0) (or included 0))))
       (if (zerop changed) "" (format ", and its imports in %d %s" changed (if (= changed 1) "file" "files"))))
     (cond ((null told) ". Its imports may still say the old name: the language server didn't answer")
           ((null included) ". Its #includes may still say the old name: they couldn't all be changed")
           (t ""))
     (eemacs--move-mentions old new))))

(provide 'eemacs-move-files)
;;; eemacs-move-files.el ends here
