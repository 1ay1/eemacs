;;; eemacs-preview-archive.el --- what is in an archive, as folders  -*- lexical-binding: t -*-

;;; A ZIP, a tar, a disc image: its folders and files as a list.  A click opens a
;;; file, taken out to a folder of eemacs's own and only to be read; Extract Here
;;; and Extract To take out all of it, always to a new folder.  This program reads
;;; the archive itself, in a process of its own (src/office/archive.cpp).

(require 'cl-lib)
(require 'subr-x)

(defvar eemacs--viewer-menu)
(declare-function eemacs--preview-say "eemacs-preview") (declare-function eemacs-viewer-mode "eemacs-preview")
(declare-function eemacs--office-run "eemacs-preview-office")
(declare-function eemacs--header-acts "eemacs-preview-office")

;; one file or folder of it
(cl-defstruct (eemacs--packed (:constructor eemacs--packed-make)) name path kind (size 0) when to inside open sorted)

(defvar-local eemacs--archive nil "The folder that everything in this archive is in.")
(defvar-local eemacs--archive-count 0 "How many files are in it.")
(defvar-local eemacs--archive-note nil "What is wrong with it.")
(defvar-local eemacs--archive-only nil "Show only the files whose names have this in them.")

(defvar eemacs-archive-mode-map
  (let ((m (make-sparse-keymap)))
    (define-key m "/" #'eemacs-archive-find)
    (define-key m "e" #'eemacs-archive-extract-here)
    (define-key m "E" #'eemacs-archive-extract-to)
    (define-key m "\t" #'eemacs-archive-open)
    m))
(define-derived-mode eemacs-archive-mode eemacs-viewer-mode "Archive" "What is in an archive."
  (setq truncate-lines t)
  (setq-local eemacs--viewer-menu #'eemacs--archive-menu))

;;; ── Reading it ──────────────────────────────────────────────────────────

(defun eemacs--archive-read (text)
  "The folder TEXT, what `--archive' writes, describes; and how many files are in it."
  (let* ((root (eemacs--packed-make :name "" :path "" :kind ?d :open t)) (folders (make-hash-table :test 'equal)) (n 0)
         (folder nil))
    (puthash "" root folders)
    (setq folder (lambda (path)
                   (or (gethash path folders)
                       (let* ((slash (string-search "/" (reverse path))) (cut (and slash (- (length path) slash 1)))
                              (d (eemacs--packed-make :name (if cut (substring path (1+ cut)) path) :path path :kind ?d)))
                         (push d (eemacs--packed-inside (funcall folder (if cut (substring path 0 cut) ""))))
                         (puthash path d folders)))))
    (dolist (line (split-string text "\n" t))
      (pcase-let ((`(,kind ,size ,when ,path ,to) (split-string line "\t")))
        (setq kind (aref kind 0) size (string-to-number size))
        (if (eq kind ?d) (setf (eemacs--packed-when (funcall folder path)) when)
          (let* ((name (file-name-nondirectory path)) (cut (- (length path) (length name) 1)) (up (if (> cut 0) (substring path 0 cut) "")))
            (setq n (1+ n))
            (push (eemacs--packed-make :name name :path path :kind kind :size size :when when :to to) (eemacs--packed-inside (funcall folder up)))
            ;; a folder is as large as what is in it
            (while up
              (cl-incf (eemacs--packed-size (funcall folder up)) size)
              (setq up (and (not (equal up "")) (string-remove-suffix "/" (or (file-name-directory up) "")))))))))
    (cons root n)))

(defun eemacs--archive-inside (d)
  "What is in the folder D: folders first, then by name."
  (unless (eemacs--packed-sorted d)
    (setf (eemacs--packed-inside d)
          (sort (eemacs--packed-inside d)
                (lambda (a b)
                  (let ((da (eq (eemacs--packed-kind a) ?d)) (db (eq (eemacs--packed-kind b) ?d)))
                    (if (eq da db) (string-lessp (downcase (eemacs--packed-name a)) (downcase (eemacs--packed-name b))) da))))
          (eemacs--packed-sorted d) t))
  (eemacs--packed-inside d))

(defun eemacs--archive-rows ()
  "The rows to show: (DEPTH . FILE)."
  (let ((out nil) (walk nil) (only eemacs--archive-only))
    (setq walk (lambda (d depth)
                 (dolist (f (eemacs--archive-inside d))
                   (let ((is-d (eq (eemacs--packed-kind f) ?d)))
                     (cond (only (when (and (not is-d) (let ((case-fold-search t)) (string-match-p (regexp-quote only) (eemacs--packed-path f)))) (push (cons 0 f) out))
                                 (when is-d (funcall walk f 0)))
                           (t (push (cons depth f) out)
                              (when (and is-d (eemacs--packed-open f)) (funcall walk f (1+ depth)))))))))
    (funcall walk eemacs--archive 0)
    (nreverse out)))

;;; ── Showing it ──────────────────────────────────────────────────────────

(defun eemacs--archive-size (n) (if (< n 1000) (format "%d B" n) (file-size-human-readable n 'si " " "B")))
(defun eemacs--archive-draw ()
  "Write the list anew; the cursor stays on its row."
  (let* ((inhibit-read-only t) (line (line-number-at-pos)) (rows (eemacs--archive-rows))
         (label (lambda (row) (let* ((f (cdr row)) (kind (eemacs--packed-kind f)))
                                (concat (make-string (* 2 (car row)) ?\s) (if (eq kind ?d) (if (eemacs--packed-open f) "▾ " "▸ ") "  ")
                                        (if eemacs--archive-only (eemacs--packed-path f) (eemacs--packed-name f)) (if (eq kind ?d) "/" "")))))
         (wide 24))
    (dolist (r rows) (setq wide (max wide (min 72 (string-width (funcall label r))))))
    (erase-buffer)
    (when eemacs--archive-note (insert (propertize eemacs--archive-note 'face 'warning) "\n\n"))
    (when eemacs--archive-only
      (insert (format "%d of %d files have “%s” in their names. " (length rows) eemacs--archive-count eemacs--archive-only))
      (insert-text-button "Show All" 'follow-link t 'action (lambda (_) (setq eemacs--archive-only nil) (eemacs--archive-draw)))
      (insert "\n\n"))
    (dolist (r rows)
      (let* ((f (cdr r)) (kind (eemacs--packed-kind f)) (said (funcall label r)) (at (point)))
        (insert said (make-string (max 2 (- (+ wide 2) (string-width said))) ?\s)
                (format "%10s   %s" (if (eq kind ?l) "link" (eemacs--archive-size (eemacs--packed-size f))) (or (eemacs--packed-when f) ""))
                (cond ((eq kind ?l) (concat "   leads to " (or (eemacs--packed-to f) "?"))) ((eq kind ?k) "   locked with a password") (t "")))
        (make-text-button at (point) 'face nil 'mouse-face 'highlight 'follow-link t 'help-echo nil 'action (lambda (_) (eemacs-archive-open)) 'eemacs-packed f)
        (put-text-property at (+ at (length said)) 'face (if (eq kind ?d) 'font-lock-function-name-face 'default))
        (put-text-property (+ at (length said)) (point) 'face 'shadow)
        (insert "\n")))
    (unless rows (unless eemacs--archive-only (insert "This archive is empty.\n")))
    (goto-char (point-min)) (forward-line (1- line))
    (set-buffer-modified-p nil)
    (setq header-line-format
          (cons (format " %s %s, %s    " eemacs--archive-count (if (eql eemacs--archive-count 1) "file" "files") (eemacs--archive-size (eemacs--packed-size eemacs--archive)))
                (eemacs--header-acts '(("Extract Here" . eemacs-archive-extract-here) ("Extract To…" . eemacs-archive-extract-to) ("Find a File…" . eemacs-archive-find)))))
    (force-mode-line-update)))

(defun eemacs--archive-show ()
  "Show what is in this buffer's archive."
  (unless (derived-mode-p 'eemacs-archive-mode) (eemacs-archive-mode))   ; (which file it is, and how it is shown, outlast that)
  (let ((had eemacs--archive))
    (unless had (eemacs--preview-say (current-buffer) "Reading the archive…\n"))
    (eemacs--office-run
     (list "--archive" (expand-file-name buffer-file-name))
     (lambda (text why)
       (if (not text) (progn (setq eemacs--archive nil header-line-format nil) (eemacs--preview-say (current-buffer) (format "This archive can't be shown.\n\n%s\n" why)))
         (let* ((end (string-search "\n" text)) (note (substring text 0 end)) (all (eemacs--archive-read (substring text end))) (d (car all)))
           (setq eemacs--archive d eemacs--archive-count (cdr all) eemacs--archive-note (and (not (equal note "")) note))
           ;; a small one is seen whole; else, down to where there is more than one thing
           (if (< (cdr all) 40) (let (open) (setq open (lambda (d) (setf (eemacs--packed-open d) t) (dolist (f (eemacs--packed-inside d)) (when (eq (eemacs--packed-kind f) ?d) (funcall open f))))) (funcall open d))
             (while (and d (setq d (and (null (cdr (eemacs--packed-inside d))) (car (eemacs--packed-inside d)))) (setf (eemacs--packed-open d) t))))
           (eemacs--archive-draw)))))))

;;; ── Taking files out ────────────────────────────────────────────────────

(defun eemacs--archive-cache ()
  "The folder files opened from this archive, as it is now, are kept in; those not used for a month go."
  (let* ((all (expand-file-name "eemacs/archives/" (or (getenv "XDG_CACHE_HOME") "~/.cache"))) (a (file-attributes buffer-file-name))
         (dir (expand-file-name (concat (md5 (format "%s %s %s" (file-truename buffer-file-name) (format-time-string "%s" (file-attribute-modification-time a)) (file-attribute-size a))) "/" (file-name-nondirectory buffer-file-name)) all)))
    (with-file-modes #o700 (make-directory dir t))
    (set-file-times (file-name-directory dir))
    (unless (get 'eemacs--archive-cache 'swept)
      (put 'eemacs--archive-cache 'swept t)
      (dolist (f (directory-files all t "\\`[0-9a-f]\\{32\\}\\'" t))
        (when (> (float-time (time-subtract nil (file-attribute-modification-time (file-attributes f)))) (* 30 86400)) (ignore-errors (delete-directory f t)))))
    dir))
(defun eemacs--archive-take (f then)
  "Have the file F of this archive taken out to the cache; THEN is called with where it is."
  (pcase (eemacs--packed-kind f)
    (?l (message "%s is only a link, to %s" (eemacs--packed-name f) (eemacs--packed-to f)))
    (?k (message "%s is locked with a password" (eemacs--packed-name f)))
    (_ (let* ((dir (eemacs--archive-cache)) (file (concat dir "/" (eemacs--packed-path f))))
         (if (file-regular-p file) (funcall then file)
           (message "Opening %s…" (eemacs--packed-name f))
           (eemacs--office-run (list "--extract" (expand-file-name buffer-file-name) dir (eemacs--packed-path f))
                               (lambda (said why) (if said (progn (message nil) (funcall then file)) (message "%s can't be opened: %s" (eemacs--packed-name f) why)))))))))
(defun eemacs--archive-at () (get-text-property (line-beginning-position) 'eemacs-packed))
(defun eemacs-archive-open ()
  "Open the file on this line, only to be read; or open or close the folder."
  (interactive)
  (let ((f (eemacs--archive-at)) (w (selected-window)) (b (current-buffer)))
    (cond ((null f) (when-let* ((button (button-at (point)))) (button-activate button)))
          ((eq (eemacs--packed-kind f) ?d) (setf (eemacs--packed-open f) (not (eemacs--packed-open f))) (eemacs--archive-draw))
          (t (eemacs--archive-take f (lambda (file)
                                       (when (and (window-live-p w) (eq (window-buffer w) b)) (select-window w)
                                             (find-file file) (unless buffer-read-only (read-only-mode 1)))))))))
(defun eemacs-archive-find (what)
  "Show only the files of this archive whose names have WHAT in them; all of them when it is empty."
  (interactive (list (read-string "Files with this in their names: " eemacs--archive-only)))
  (setq eemacs--archive-only (and (not (string-blank-p what)) (string-trim what)))
  (goto-char (point-min)) (eemacs--archive-draw))

(defun eemacs--archive-new-folder (dir)
  "Where to put this archive's files in DIR: (FOLDER . SHOWN), a folder that wasn't there before."
  (let* ((top (eemacs--packed-inside eemacs--archive)) (one (and top (null (cdr top)) (eq (eemacs--packed-kind (car top)) ?d) (eemacs--packed-name (car top)))))
    (if (and one (not (file-attributes (concat (file-name-as-directory dir) one)))) (cons dir (concat (file-name-as-directory dir) one))
      (let* ((name (replace-regexp-in-string "\\(?:\\.tar\\)?\\.[^.]*\\'" "" (file-name-nondirectory buffer-file-name))) (n 1) (to nil))
        (when (equal name "") (setq name "Archive"))
        (while (file-attributes (setq to (concat (file-name-as-directory dir) name (if (> n 1) (format " %d" n) "")))) (setq n (1+ n)))
        (make-directory to t)
        (cons to to)))))
(defun eemacs--archive-extract (dir)
  "Take everything out of this archive, to a new folder in DIR."
  (unless eemacs--archive (user-error "There is nothing to extract"))
  (unless (file-writable-p dir) (user-error "Nothing can be written in %s" (abbreviate-file-name dir)))
  (let* ((dir (expand-file-name dir)) (to (eemacs--archive-new-folder dir)))
    (message "Extracting to %s…" (abbreviate-file-name (cdr to)))
    (eemacs--office-run (list "--extract" (expand-file-name buffer-file-name) (directory-file-name (car to)) "")
                        (lambda (said why)
                          (unless said (ignore-errors (delete-directory (cdr to))))   ; (only when nothing is in it)
                          (message "%s" (if said (format "%s. The folder: %s" said (abbreviate-file-name (cdr to))) (format "Not everything was extracted. %s" why))))
                        t)))
(defun eemacs-archive-extract-here ()
  "Take everything out of this archive, to a new folder beside it."
  (interactive)
  (eemacs--archive-extract (file-name-directory buffer-file-name)))
(defun eemacs-archive-extract-to (dir)
  "Take everything out of this archive, to a new folder in DIR."
  (interactive (list (read-directory-name "Extract to: " (file-name-directory buffer-file-name))))
  (unless (file-directory-p dir) (make-directory dir t))
  (eemacs--archive-extract dir))
(defun eemacs--archive-save (f)
  "Ask where to put a copy of F, a file of this archive."
  (eemacs--archive-take f (lambda (file)
                            (let ((to (read-file-name "Save a copy as: " (file-name-directory buffer-file-name) nil nil (eemacs--packed-name f))))
                              (when (file-directory-p to) (setq to (expand-file-name (eemacs--packed-name f) to)))
                              (copy-file file to 1) (set-file-modes to #o644) (message "Saved %s" (abbreviate-file-name to))))))
(defun eemacs--archive-menu ()
  "What a right click on this line offers."
  (let ((f (eemacs--archive-at)))
    `(,@(when f `(("Open" ,#'eemacs-archive-open "RET")
                  ,@(unless (memq (eemacs--packed-kind f) '(?d ?l ?k)) `(("Save a Copy…" ,(lambda () (eemacs--archive-save f)))))
                  ("Copy Name" ,(lambda () (kill-new (eemacs--packed-path f)) (message "Copied"))) nil))
      ("Extract Here" ,#'eemacs-archive-extract-here) ("Extract To…" ,#'eemacs-archive-extract-to) ("Find a File…" ,(lambda () (call-interactively #'eemacs-archive-find))) nil)))

(eemacs--only-in 'eemacs-archive-mode '(eemacs-archive-open eemacs-archive-find eemacs-archive-extract-here eemacs-archive-extract-to) "This isn't an archive")

(provide 'eemacs-preview-archive)
;;; eemacs-preview-archive.el ends here
