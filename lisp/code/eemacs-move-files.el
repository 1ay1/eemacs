;;; eemacs-move-files.el --- a file renamed or moved takes its imports along  -*- lexical-binding: t -*-

;; The language server is asked first (workspace/willRenameFiles, which eglot
;; doesn't speak): it answers with the edits that keep every import of the file
;; true.  Files changed that way are saved, but for those with other unsaved
;; changes; a server that doesn't answer in time costs its edits only.  What no
;; server knows of (an #include, a list of sources, a link in a page) is looked
;; for by name, and said.

(require 'cl-lib)
(require 'seq)
(defvar eglot-confirm-server-edits) (defvar eemacs--unsaved-dir) (defvar eemacs-format-on-save) (defvar eemacs-tidy-on-save)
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

(defun eemacs--move-mentions (old new)
  "What to say of the project's files that still name where OLD was, now that it is NEW; \"\" when none do.
A name that stayed is looked for with its folder's.  Outside git, or when a second isn't enough to look: \"\"."
  (let* ((name (file-name-nondirectory old))
         (said (if (equal name (file-name-nondirectory new))
                   (concat (file-name-nondirectory (directory-file-name (file-name-directory old))) "/" name)
                 name))
         (said (if (file-directory-p new) (concat said "/") said))
         (default-directory (file-name-directory new)) (end (+ (float-time) 1)))
    ;; (a name with no dot or slash in it is a word like any other)
    (if (or (file-remote-p new) (not (string-match-p "[./]" said)) (not (executable-find "git"))) ""
      (with-temp-buffer
        (let ((p (make-process :name "eemacs-mentions" :buffer (current-buffer) :noquery t :connection-type 'pipe :sentinel #'ignore
                               :command (list "git" "grep" "-lIFw" "--untracked" "-e" said "--" ":/"))))
          (while (and (process-live-p p) (< (float-time) end)) (accept-process-output p 0.05))
          (while (accept-process-output p 0))
          (cond ((process-live-p p) (delete-process p) "")
                ((/= 0 (process-exit-status p)) "")
                (t (let ((files (split-string (buffer-string) "\n" t)))
                     (format (if (cdr files) ". %s files still say \"%s\"" ". %s still says \"%s\"")
                             (if (cdr files) (length files) (file-name-nondirectory (car files))) said)))))))))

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
                  ;; (the import, and nothing else of a file nobody is looking at)
                  (with-current-buffer b (let ((save-silently t) (inhibit-message t) (eemacs-format-on-save nil) (eemacs-tidy-on-save nil)) (save-buffer)))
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
  (let* ((asked (and (eemacs--move-servers old) t))
         (changed (if asked (condition-case err (eemacs--move-before old new) (error (eemacs--note-error 'eemacs--move-before err) nil)) 0))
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
     (cond ((null changed) ". Its imports may still say the old name: the language server didn't answer")
           ((zerop changed) "")
           (t (format ", and its imports in %d %s" changed (if (= changed 1) "file" "files"))))
     (eemacs--move-mentions old new))))

(provide 'eemacs-move-files)
;;; eemacs-move-files.el ends here
