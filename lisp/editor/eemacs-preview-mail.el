;;; eemacs-preview-mail.el --- letters, and boxes of them  -*- lexical-binding: t -*-

;;; A saved letter (.eml, .mht) is shown as a page; a box of them (.mbox) as a list
;;; first, and a click opens one.  Attached files open from it, to be read, and can
;;; be saved.  This program reads it itself, in a process of its own
;;; (src/office/mail.cpp), and loads nothing from the web.

(require 'cl-lib)
(require 'subr-x)

(defvar eemacs--viewer-menu) (defvar eemacs--shown-as) (defvar eemacs--preview-acts) (defvar eemacs--bytes-as-text)
(declare-function eemacs--preview-say "eemacs-preview") (declare-function eemacs-viewer-mode "eemacs-preview") (declare-function eemacs--preview-cache "eemacs-preview")
(declare-function eemacs--office-run "eemacs-preview-office") (declare-function eemacs--header-acts "eemacs-preview-office")
(declare-function eemacs--archive-cache "eemacs-preview-archive")

(defconst eemacs--mail-piece 500 "How many letters the list shows at a time, as `--letters' writes them.")
(defvar-local eemacs--mail-count nil "How many letters are in this box; nil when it is one letter.")
(defvar-local eemacs--mail-from 0 "The letter the list starts with.")
(defvar-local eemacs--mail-letter nil "Which letter is shown, from 0; nil is the list of them.")
(defvar-local eemacs--mail-parts nil "The files attached to it: (NAME . PART) each.")

(defvar eemacs-mail-view-mode-map
  (let ((m (make-sparse-keymap)))
    (define-key m "n" #'eemacs-mail-next) (define-key m "p" #'eemacs-mail-previous) (define-key m "l" #'eemacs-mail-list)
    (define-key m "]" #'eemacs-mail-later) (define-key m "[" #'eemacs-mail-earlier)
    (define-key m "s" #'eemacs-mail-save) (define-key m "t" #'eemacs-mail-text)
    m))
(define-derived-mode eemacs-mail-view-mode eemacs-viewer-mode "Mail" "A letter, or a box of them, to read."
  (setq-local eemacs--viewer-menu #'eemacs--mail-menu))

;;; ── Showing it ──────────────────────────────────────────────────────────

(defun eemacs--mail-show ()
  "Show this buffer's letter, or the box and the place in it that it was at."
  (unless (derived-mode-p 'eemacs-mail-view-mode) (eemacs-mail-view-mode))
  (setq eemacs--shown-as 'document)
  (cond (eemacs--mail-letter (eemacs--mail-open eemacs--mail-letter))
        ((string-match-p "\\.mbo?x\\'" (downcase buffer-file-name)) (eemacs--mail-list eemacs--mail-from))
        (t (eemacs--mail-open 0))))
(defun eemacs--mail-say (text)
  "Show TEXT from its top."
  (eemacs--preview-say (current-buffer) text)
  (goto-char (point-min))
  (dolist (w (get-buffer-window-list nil nil t)) (set-window-point w (point-min)) (set-window-start w (point-min)))
  (setq header-line-format (eemacs--mail-line))
  (force-mode-line-update))
(defun eemacs--mail-trouble (why)
  (setq eemacs--mail-parts nil)
  (eemacs--mail-say (format "**This can't be shown.** %s\n" why)))

(defun eemacs--mail-list (from)
  "Show the list of this box's letters, those from FROM on."
  (eemacs--office-run
   (list "--letters" (expand-file-name buffer-file-name) (number-to-string from))
   (lambda (text why)
     (setq eemacs--mail-letter nil eemacs--mail-parts nil eemacs--mail-from from)
     (if (not text) (eemacs--mail-trouble why)
       (let ((end (string-search "\n" text)))
         (setq eemacs--mail-count (string-to-number text)
               eemacs--preview-acts (cl-loop for n from from below (min eemacs--mail-count (+ from eemacs--mail-piece))
                                             collect (let ((n n)) (cons (format "letter-%d" n) (lambda () (eemacs--mail-open n))))))
         (eemacs--mail-say (substring text (1+ end))))))))
(defun eemacs--mail-open (n)
  "Show letter N of this box."
  (eemacs--office-run
   (list "--letter" (expand-file-name buffer-file-name) (number-to-string n) (directory-file-name (eemacs--preview-cache)))
   (lambda (text why)
     (setq eemacs--mail-letter n)
     (if (not text) (eemacs--mail-trouble why)
       (setq eemacs--mail-parts nil)
       (let ((at 0) (top (or (string-search "\n---\n" text) 0)))   ; (what the letter itself says is under that line)
         (while (and (string-match "^- \\[\\(.*\\)\\](eemacs:part-\\([0-9]+\\))" text at) (< (match-beginning 0) top))
           (setq at (match-end 0))
           (push (cons (match-string 1 text) (string-to-number (match-string 2 text))) eemacs--mail-parts)))
       (setq eemacs--mail-parts (mapcar (lambda (p) (cons (replace-regexp-in-string "\\\\\\([[:punct:]]\\)" "\\1" (car p)) (cdr p))) (nreverse eemacs--mail-parts))
             eemacs--preview-acts (mapcar (lambda (p) (cons (format "part-%d" (cdr p)) (lambda () (eemacs--mail-part-open (cdr p))))) eemacs--mail-parts))
       (eemacs--mail-say text)))))

(defun eemacs--mail-line ()
  "The row over a letter: the way back to the others, and what can be done with it."
  (let ((n eemacs--mail-letter) (count eemacs--mail-count) (from eemacs--mail-from))
    `(" " ,@(eemacs--header-acts
             `(,@(when (and n count) `(("All Letters" . eemacs-mail-list) ,@(when (> n 0) '(("Previous" . eemacs-mail-previous))) ,@(when (< (1+ n) count) '(("Next" . eemacs-mail-next)))))
               ,@(when (and (not n) (> from 0)) '(("Earlier" . eemacs-mail-earlier)))
               ,@(when (and (not n) count (< (+ from eemacs--mail-piece) count)) '(("Later" . eemacs-mail-later)))
               ,@(when eemacs--mail-parts '(("Save Attached Files…" . eemacs-mail-save)))
               ("Open as Text" . eemacs-mail-text)))
      ,(cond ((not count) "") (n (format "   letter %d of %d" (1+ n) count)) ((= count 1) "   1 letter") ((<= count eemacs--mail-piece) (format "   %d letters" count))
             (t (format "   letters %d to %d of %d" (1+ from) (min count (+ from eemacs--mail-piece)) count))))))

(defun eemacs-mail-list () "Show the list of this box's letters." (interactive)
  (if eemacs--mail-count (eemacs--mail-list eemacs--mail-from) (user-error "This is one letter")))
(defun eemacs--mail-step (by)
  (let ((n (+ (or eemacs--mail-letter (user-error "Open a letter first")) by)))
    (if (< -1 n (or eemacs--mail-count 1)) (eemacs--mail-open n) (user-error "There is no %s letter" (if (> by 0) "next" "previous")))))
(defun eemacs-mail-next () "Show the letter after this one." (interactive) (eemacs--mail-step 1))
(defun eemacs-mail-previous () "Show the letter before this one." (interactive) (eemacs--mail-step -1))
(defun eemacs--mail-turn (from)
  (if (and (not eemacs--mail-letter) eemacs--mail-count (< -1 from eemacs--mail-count)) (eemacs--mail-list from) (user-error "There are no more letters")))
(defun eemacs-mail-later () "List the letters after these." (interactive) (eemacs--mail-turn (+ eemacs--mail-from eemacs--mail-piece)))
(defun eemacs-mail-earlier () "List the letters before these." (interactive) (eemacs--mail-turn (- eemacs--mail-from eemacs--mail-piece)))

(defun eemacs-mail-text ()
  "Open this file as text."
  (interactive)
  (let ((size (file-attribute-size (file-attributes buffer-file-name))) (file buffer-file-name) (b (current-buffer)) (eemacs--bytes-as-text t))
    (when (or (< size 20000000) (yes-or-no-p (format "This file is %s. Open all of it as text? " (file-size-human-readable size 'si " " "B"))))
      (setq buffer-file-name nil)   ; (it is no longer this buffer's)
      (switch-to-buffer (find-file-noselect file t))
      (kill-buffer b))))

;;; ── Attached files ──────────────────────────────────────────────────────

(defun eemacs--mail-take (part then)
  "Have the attached file PART written to the cache; THEN is called with where it is."
  (eemacs--office-run (list "--letter-part" (expand-file-name buffer-file-name) (number-to-string (or eemacs--mail-letter 0)) (number-to-string part)
                            (format "%s/%d-%d" (eemacs--archive-cache) (or eemacs--mail-letter 0) part))
                      (lambda (file why) (if file (funcall then (string-trim-right file "\n")) (message "That file can't be opened: %s" why)))
                      t))
(defun eemacs--mail-part-open (part)
  "Open the attached file PART, only to be read."
  (let ((w (selected-window)) (b (current-buffer)))
    (eemacs--mail-take part (lambda (file)
                              (when (and (window-live-p w) (eq (window-buffer w) b))
                                (select-window w)
                                (find-file file) (unless buffer-read-only (read-only-mode 1)))))))
(defun eemacs-mail-save (dir)
  "Save the files attached to this letter in DIR; one that is there already is only replaced when you say so."
  (interactive (progn (unless eemacs--mail-parts (user-error "No files are attached to this letter"))
                      (list (read-directory-name (if (cdr eemacs--mail-parts) (format "Save %d files in: " (length eemacs--mail-parts)) (format "Save %s in: " (caar eemacs--mail-parts)))
                                                 (file-name-directory buffer-file-name)))))
  (unless (file-directory-p dir) (make-directory dir t))
  (dolist (p eemacs--mail-parts)
    (eemacs--mail-take (cdr p) (lambda (file)
                                 (let ((to (expand-file-name (file-name-nondirectory file) dir)))
                                   (when (or (not (file-exists-p to)) (yes-or-no-p (format "%s is there already. Replace it? " (abbreviate-file-name to))))
                                     (copy-file file to t) (set-file-modes to #o644)
                                     (message "Saved %s" (abbreviate-file-name to))))))))

(defun eemacs--mail-menu ()
  "What a right click offers."
  `(,@(when (and eemacs--mail-letter eemacs--mail-count) `(("All Letters" ,#'eemacs-mail-list "L") ("Next Letter" ,#'eemacs-mail-next "N") ("Previous Letter" ,#'eemacs-mail-previous "P") nil))
    ,@(when eemacs--mail-parts `(("Save Attached Files…" ,(lambda () (call-interactively #'eemacs-mail-save)) "S")))
    ("Open as Text" ,#'eemacs-mail-text) nil))

(eemacs--only-in 'eemacs-mail-view-mode '(eemacs-mail-list eemacs-mail-next eemacs-mail-previous eemacs-mail-later eemacs-mail-earlier eemacs-mail-text eemacs-mail-save)
                 "This isn't a file of mail")

(provide 'eemacs-preview-mail)
;;; eemacs-preview-mail.el ends here
