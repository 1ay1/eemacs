;;; eemacs-recover.el --- text not saved yet, kept through a crash  -*- lexical-binding: t -*-

;; A beginner's unsaved text (a new file's too) is written beside the settings,
;; in `unsaved/', whenever the keys rest: a crash, a power cut or a killed
;; process costs the last second of it.  The next start puts it back where it
;; was, still unsaved.  Text that was saved, closed or thrown away is forgotten.
;; In Emacs Mode it is Emacs's own auto-save, with its #files#.

(require 'cl-lib)
(require 'seq)

(defvar eemacs-beginner) (defvar eemacs--untitled) (defvar eemacs--preview) (defvar eemacs--shown-as)
(declare-function eemacs--unsaved-p "eemacs-keys-maps")
(declare-function eemacs--hook-safely "eemacs-frame-errors")

(defvar eemacs--unsaved-dir nil "Where unsaved text is kept, or nil (nothing is read or written).")
(defvar eemacs--unsaved-kept nil "What this process wrote: (BUFFER FILE TICK)...")
(defvar eemacs--unsaved-left nil "What a process that is gone left, not yet put back: (FILE . ABOUT)...")
(defvar eemacs--unsaved-count 0)
(defconst eemacs--unsaved-soon 2000000 "Text longer than this waits for a longer rest of the keys.")

(defun eemacs--unsaved-keep-p (b)
  "Is B's text to be kept?  Not what is encrypted when saved, nor what git waits for."
  (and (eemacs--unsaved-p b)
       (not (buffer-local-value 'eemacs--shown-as b))
       (buffer-local-value 'enable-multibyte-characters b)
       (not (and (buffer-file-name b)
                 (string-match-p "\\.\\(?:gpg\\|pgp\\|asc\\|age\\)\\'\\|/\\.git/" (buffer-file-name b))))))

(defun eemacs--unsaved-write (b file)
  "Write B's text to FILE, after a line that says what it is."
  (with-current-buffer b
    (save-restriction
      (widen)
      (let ((about (prin1-to-string (list :file buffer-file-name :name (buffer-name) :dir default-directory :mode major-mode
                                          :point (point) :disk (and buffer-file-name (visited-file-modtime)))))
            (part (concat file ".part"))
            (coding-system-for-write 'utf-8-emacs-unix)
            (write-region-annotate-functions nil) (write-region-post-annotation-function nil)
            (buffer-file-format nil) (create-lockfiles nil) (inhibit-message t))
        (with-file-modes #o600
          (write-region (concat (string-replace "\n" "\\n" about) "\n") nil part nil 'quiet)
          (write-region (point-min) (point-max) part t 'quiet))
        (rename-file part file t)))))

(defun eemacs--unsaved-forget (&optional b)
  "B (or this buffer) has nothing unsaved any more."
  (when-let* ((e (assq (or b (current-buffer)) eemacs--unsaved-kept)))
    (setq eemacs--unsaved-kept (delq e eemacs--unsaved-kept))
    (ignore-errors (delete-file (nth 1 e)))))

(defun eemacs--unsaved-keep (&optional all)
  "Write the unsaved texts that changed since they were written; without ALL, only those that take no time."
  (when (and eemacs--unsaved-dir eemacs-beginner)
    (dolist (e (copy-sequence eemacs--unsaved-kept))
      (unless (and (buffer-live-p (car e)) (eemacs--unsaved-keep-p (car e))) (eemacs--unsaved-forget (car e))))
    (dolist (b (buffer-list))
      (when (and (eemacs--unsaved-keep-p b) (or all (< (buffer-size b) eemacs--unsaved-soon)))
        (let ((e (assq b eemacs--unsaved-kept)) (tick (buffer-chars-modified-tick b)))
          (unless (eql tick (nth 2 e))
            (let ((file (or (nth 1 e) (expand-file-name (format "%d-%d" (emacs-pid) (cl-incf eemacs--unsaved-count)) eemacs--unsaved-dir))))
              (condition-case err
                  (progn (eemacs--unsaved-write b file)
                         (if e (setcar (nthcdr 2 e) tick) (push (list b file tick) eemacs--unsaved-kept)))
                (error (eemacs--note-error 'eemacs--unsaved-keep err))))))))))

(defun eemacs--unsaved-running-p (pid)
  "Is process PID another eemacs, whose text it is?"
  (and (/= pid (emacs-pid))
       (string-match-p "eemacs" (or (alist-get 'comm (ignore-errors (process-attributes pid))) ""))))

(defun eemacs--unsaved-text (file)
  "Insert the text kept in FILE."
  (let ((coding-system-for-read 'utf-8-emacs-unix) (beg (point)))
    (insert (with-temp-buffer
              (insert-file-contents file)
              (forward-line 1)
              (buffer-substring (point) (point-max))))
    (goto-char beg)))

(defun eemacs--unsaved-put (left)
  "Put the text of LEFT, one of `eemacs--unsaved-left', in this buffer; it is this process's from now on."
  (let ((file (expand-file-name (format "%d-%d" (emacs-pid) (cl-incf eemacs--unsaved-count)) eemacs--unsaved-dir))
        (inhibit-read-only t) (at (plist-get (cdr left) :point)))
    (setq eemacs--unsaved-left (delq left eemacs--unsaved-left))
    (rename-file (car left) file t)   ; (another window that starts now can't take it too)
    (push (list (current-buffer) file nil) eemacs--unsaved-kept)
    (undo-boundary)
    (delete-region (point-min) (point-max))
    (eemacs--unsaved-text file)
    (undo-boundary)
    (set-buffer-modified-p t)
    (setq eemacs--preview nil)
    (goto-char (min (point-max) (max (point-min) (if (integerp at) at 1))))))

(defun eemacs--unsaved-untitled (left)
  "A new untitled file with the text of LEFT."
  (let* ((file (plist-get (cdr left) :file)) (dir (plist-get (cdr left) :dir)) (mode (plist-get (cdr left) :mode))
         (b (generate-new-buffer (if file (format "%s (unsaved)" (file-name-nondirectory file)) (or (plist-get (cdr left) :name) "untitled")))))
    (with-current-buffer b
      (when (and (stringp dir) (not (file-remote-p dir)) (file-directory-p dir)) (setq default-directory dir))
      (if (fboundp mode) (ignore-errors (funcall mode)) (text-mode))
      (setq eemacs--untitled t)
      (eemacs--unsaved-put left))
    b))

(defun eemacs--unsaved-visited ()
  "The file just opened had unsaved text when its editor died: here it is."
  (when-let* ((eemacs--unsaved-left) (buffer-file-name)
              (left (seq-find (lambda (l) (equal (plist-get (cdr l) :file) buffer-file-name)) eemacs--unsaved-left)))
    (if (equal (plist-get (cdr left) :disk) (visited-file-modtime))
        (eemacs--unsaved-put left)
      ;; the file is another one by now: neither text is written over the other
      (eemacs--unsaved-untitled left))))

(defun eemacs--unsaved-restore ()
  "Put back what was unsaved when an editor died, and say so."
  (let (back)
    (dolist (left (copy-sequence eemacs--unsaved-left))
      (let ((file (plist-get (cdr left) :file)))
        (ignore-errors
          (cond ((null file) (push (eemacs--unsaved-untitled left) back))
                ((file-remote-p file))   ; when it is opened: its server may not be there
                ((find-buffer-visiting file) (with-current-buffer (find-buffer-visiting file) (eemacs--unsaved-visited) (push (current-buffer) back)))
                (t (let ((inhibit-interaction t)) (push (find-file-noselect file t) back)))))
        ;; its folder is gone, or the file asks something: the text comes all the same
        (when (and (memq left eemacs--unsaved-left) (not (and file (file-remote-p file))))
          (ignore-errors (push (eemacs--unsaved-untitled left) back)))))
    (when back
      (switch-to-buffer (car back))
      (let ((names (mapconcat #'buffer-name (reverse back) ", ")))
        ;; (after what starting up has to say)
        (run-with-timer 0.5 nil (lambda () (message "Brought back unsaved changes in %s" names)))))
    back))

(defvar eemacs--auto-save-timer nil)
(defun eemacs--auto-save-after (seconds)
  "Emacs Mode's text is auto-saved when the keys have rested SECONDS; nil or 0: never."
  (when eemacs--auto-save-timer (cancel-timer eemacs--auto-save-timer))
  (setq eemacs--auto-save-timer
        (and (numberp seconds) (> seconds 0)
             (run-with-idle-timer seconds t (lambda () (when (and (not eemacs-beginner) auto-save-default) (do-auto-save t)))))))

(defun eemacs--unsaved-start (config-dir)
  "At launch: find what was left in CONFIG-DIR, and keep this process's text there."
  (eemacs--auto-save-after auto-save-timeout)
  (add-variable-watcher 'auto-save-timeout (lambda (_ seconds &rest _) (eemacs--auto-save-after seconds)))
  (unless (string-match-p "eemacs-no-config" config-dir)
    (let ((dir (expand-file-name "unsaved/" config-dir)))
      (ignore-errors
        (with-file-modes #o700 (make-directory dir t))
        (setq eemacs--unsaved-dir dir)
        (dolist (f (directory-files dir t "\\`[0-9]+-[0-9]+\\'"))
          (unless (eemacs--unsaved-running-p (string-to-number (file-name-nondirectory f)))
            (when-let* ((about (ignore-errors
                                 (with-temp-buffer
                                   (let ((coding-system-for-read 'utf-8-emacs-unix)) (insert-file-contents f))
                                   (read (current-buffer)))))
                        ((plistp about)))
              (push (cons f about) eemacs--unsaved-left)))))
      (run-with-idle-timer 1 t #'eemacs--unsaved-keep)
      (run-with-idle-timer 10 t #'eemacs--unsaved-keep t)
      (eemacs--unsaved-restore))))

(eemacs--hook-safely 'find-file-hook #'eemacs--unsaved-visited -90)   ; before anything reads the text
(eemacs--hook-safely 'after-save-hook #'eemacs--unsaved-forget)
(eemacs--hook-safely 'kill-buffer-hook #'eemacs--unsaved-forget)
;; logged out, or Ctrl+C in the shell: what nobody was asked about is there the next time
(eemacs--hook-safely 'kill-emacs-hook (defun eemacs--unsaved-leave () (eemacs--unsaved-keep t)))

(provide 'eemacs-recover)
;;; eemacs-recover.el ends here
