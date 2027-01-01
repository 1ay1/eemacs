;;; eemacs-replace-project.el --- Replace across the project  -*- lexical-binding: t -*-

;;; ── Replace across the project ──────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defvar eemacs--project-replaced nil "What the last project replace did, to undo it: (FILE BEFORE AFTER) each.")

(defun eemacs--project-matches (from root)
  "(FILE . COUNT) for ROOT's files with FROM in them, as Find in Project matches."
  (let ((default-directory root))
    (mapcar (lambda (l) (string-match ":\\([0-9]+\\)\\'" l)
              (cons (expand-file-name (substring l 0 (match-beginning 0))) (string-to-number (match-string 1 l))))
            (if (executable-find "rg" t)
                (eemacs--process-lines "rg" "--count-matches" "--with-filename" "--smart-case" "--fixed-strings" "--color" "never" "--" from ".")
              (seq-remove (lambda (l) (string-suffix-p ":0" l))
                          (eemacs--process-lines "grep" "-rcF" "-I" "--exclude-dir=.git" "--" from "."))))))
(defun eemacs--process-lines (program &rest args)
  (with-temp-buffer (apply #'process-file program nil '(t nil) nil args) (split-string (buffer-string) "\n" t)))

(defun eemacs-replace-in-project ()
  "Replace some text in every file of the project, after saying how much that is."
  (interactive)
  (let* ((root (eemacs-search--root))
         (word (and (use-region-p) (not (string-match-p "\n" (buffer-substring (region-beginning) (region-end))))
                    (buffer-substring-no-properties (region-beginning) (region-end))))
         (from (minibuffer-with-setup-hook (if word #'eemacs-select-all #'ignore) (read-string "Replace in project: " word))))
    (unless (string-empty-p from)
      (let ((dirty (seq-filter (lambda (b) (and (buffer-file-name b) (buffer-modified-p b) (file-in-directory-p (buffer-file-name b) root))) (buffer-list))))
        (when (and dirty (equal "Save them" (eemacs--choose "Some files have unsaved changes." "Save them" "Leave those files out")))
          (dolist (b dirty) (with-current-buffer b (eemacs-save))) (setq dirty nil))
        (let* ((to (read-string (format "Replace %s with: " from)))
               (skip (mapcar #'buffer-file-name dirty))
               (hits (seq-remove (lambda (h) (member (car h) skip)) (eemacs--project-matches from root)))
               (n (apply #'+ (mapcar #'cdr hits))) (files (length hits))
               (many (format "%d %s in %d %s" n (if (= n 1) "match" "matches") files (if (= files 1) "file" "files"))))
          (cond ((null hits) (message "%s isn't in this project" from))
                (t (pcase (eemacs--choose (format "Replace %s?" many) "Look at them first" "Replace all")
                     ("Look at them first" (eemacs-search-project from))
                     ("Replace all" (eemacs--project-replace from to (mapcar #'car hits) many))))))))))

(defun eemacs--edit-file (f change)
  "Have CHANGE edit the text of file F, open or not, and save it: (F BEFORE AFTER).
Nil when CHANGE says nil: it had nothing to do.  An error when F isn't UTF-8."
  (let ((open (find-buffer-visiting f)))
    (if open
        (with-current-buffer open
          (let ((clean (not (buffer-modified-p))) (before (save-restriction (widen) (buffer-string))) (inhibit-message t))
            (when (save-excursion (save-restriction (widen) (goto-char (point-min)) (funcall change)))
              (when clean (eemacs-save-as-is))   ; (else its owner saves it, with what else was changed)
              (list f before (save-restriction (widen) (buffer-string))))))
      ;; byte for byte: the file's encoding and line ends stay as they are
      (with-temp-buffer
        (set-buffer-multibyte nil)
        (insert-file-contents-literally f)
        (let* ((before (buffer-string)) (text (decode-coding-string before 'utf-8-unix)) after)
          (unless (equal (encode-coding-string text 'utf-8-unix) before) (error "Not UTF-8"))
          (with-temp-buffer
            (insert text)
            (goto-char (point-min))
            (when (funcall change) (setq after (encode-coding-string (buffer-string) 'utf-8-unix))))
          (when after
            (erase-buffer) (insert after)
            (let ((coding-system-for-write 'no-conversion)) (write-region nil nil f nil 'silent))
            (list f before after)))))))

(defun eemacs--project-replace (from to files many)
  (let ((fold (not (let ((case-fold-search nil)) (string-match-p "[[:upper:]]" from)))) done failed)
    (dolist (f files)
      (condition-case nil
          (when-let* ((edit (eemacs--edit-file f (lambda ()
                                                   (let ((case-fold-search fold)) (while (search-forward from nil t) (replace-match to t t)))
                                                   t))))
            (push edit done))
        (error (push f failed))))
    (setq eemacs--project-replaced done)
    (cl-incf eemacs--files-changed)
    (when (eq eemacs--panel 'git) (eemacs-git-refresh))
    (message (if failed "Replaced; %2$d files couldn't be changed" "Replaced %s. Undo Project Replace takes it back") many (length failed))))

(defun eemacs-undo-project-replace ()
  "Take back the last Replace in Project, in the files not changed since."
  (interactive)
  (let ((n 0) (kept 0))
    (pcase-dolist (`(,f ,before ,after) eemacs--project-replaced)
      (let ((open (find-buffer-visiting f)))
        (if open
            (with-current-buffer open
              (if (not (equal-including-properties (substring-no-properties (buffer-string)) (substring-no-properties (string-as-multibyte* after)))) (setq kept (1+ kept))
                (let ((p (point)) (inhibit-message t)) (erase-buffer) (insert (substring-no-properties (string-as-multibyte* before))) (goto-char (min p (point-max))) (eemacs-save-as-is))
                (setq n (1+ n))))
          (with-temp-buffer
            (set-buffer-multibyte nil)
            (insert-file-contents-literally f)
            (if (not (equal (buffer-string) (if (multibyte-string-p after) (encode-coding-string after 'utf-8-unix) after))) (setq kept (1+ kept))
              (erase-buffer) (insert (if (multibyte-string-p before) (encode-coding-string before 'utf-8-unix) before))
              (let ((coding-system-for-write 'no-conversion)) (write-region nil nil f nil 'silent))
              (setq n (1+ n)))))))
    (setq eemacs--project-replaced nil)
    (cl-incf eemacs--files-changed)
    (message (cond ((and (zerop n) (zerop kept)) "No project replace to undo")
                   ((zerop kept) (if (= n 1) "Put back %d file" "Put back %d files"))
                   (t (if (= n 1) "Put back %d file; %d changed since were left alone" "Put back %d files; %d changed since were left alone")))
             n kept)))
(defun string-as-multibyte* (s) (if (multibyte-string-p s) s (decode-coding-string s 'utf-8-unix)))

(provide 'eemacs-replace-project)
;;; eemacs-replace-project.el ends here
