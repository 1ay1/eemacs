;;; eemacs-preview-bytes.el --- a file that is no text, as its bytes  -*- lexical-binding: t -*-

;;; A program, a disc image, anything nothing else here can show: where, the
;;; bytes, the same as letters.  A piece of it is in the buffer at a time, read by
;;; this program in a process of its own (src/office/bytes.cpp), so its size
;;; doesn't matter.  `eemacs--viewer-noselect' sends such files here.

(require 'cl-lib)
(require 'subr-x)

(defvar eemacs--viewer-menu) (defvar eemacs--self)
(declare-function eemacs--preview-say "eemacs-preview") (declare-function eemacs-viewer-mode "eemacs-preview") (declare-function eemacs--viewer-open "eemacs-preview")
(declare-function eemacs--office-run "eemacs-preview-office") (declare-function eemacs--header-acts "eemacs-preview-office")
(declare-function image-type-from-data "image")

(defconst eemacs--bytes-piece (* 128 1024) "How much of a file is in the buffer at a time.")
(defvar-local eemacs--bytes-from 0 "Where in the file the piece in this buffer starts.")
(defvar-local eemacs--bytes-size 0)
(defvar-local eemacs--bytes-kind "" "What the file is, in a few words.")
(defvar-local eemacs--bytes-sought nil "What was looked for last.")
(defvar-local eemacs--bytes-mark nil "(WHERE . LENGTH) of what was found.")
(defvar eemacs--bytes-as-text nil "Bound to t to open such a file as text all the same.")

(defvar eemacs-bytes-mode-map
  (let ((m (make-sparse-keymap)))
    (define-key m [remap eemacs-find] #'eemacs-bytes-find)
    (define-key m [remap isearch-forward] #'eemacs-bytes-find)
    (define-key m "/" #'eemacs-bytes-find) (define-key m "n" #'eemacs-bytes-next) (define-key m "p" #'eemacs-bytes-previous)
    (define-key m [f3] #'eemacs-bytes-next) (define-key m [S-f3] #'eemacs-bytes-previous)
    (define-key m [remap eemacs-go-to-line] #'eemacs-bytes-go) (define-key m [remap goto-line] #'eemacs-bytes-go)
    (define-key m "j" #'eemacs-bytes-go) (define-key m "t" #'eemacs-bytes-text)
    (define-key m "]" #'eemacs-bytes-later) (define-key m "[" #'eemacs-bytes-earlier)
    m))
(define-derived-mode eemacs-bytes-mode eemacs-viewer-mode "Bytes" "A file as its bytes."
  (setq truncate-lines t)
  (setq-local font-lock-defaults '((("^[0-9a-f]+  " 0 'shadow) ("\\_<00\\_>" 0 'shadow)) t)
              eemacs--viewer-menu #'eemacs--bytes-menu))

;;; ── Which files ─────────────────────────────────────────────────────────

(defconst eemacs--bytes-most (* 2000 1024 1024) "A file larger than this is never read into a buffer whole, text or not.")
(defun eemacs--bytes-free ()
  "How much memory there is for a file, in bytes; nil when this system doesn't say."
  (ignore-errors
    (with-temp-buffer
      (insert-file-contents-literally "/proc/meminfo")
      (and (re-search-forward "^MemAvailable: *\\([0-9]+\\) kB" nil t) (* 1024 (string-to-number (match-string 1)))))))
(defun eemacs--bytes-needed (file size)
  "About how much memory FILE, of SIZE bytes, takes as text, a change made in it: twice its size, or seven times where not all of it is ASCII."
  (let ((plain (with-temp-buffer
                 (set-buffer-multibyte nil)
                 (dolist (part '(0 1 2 3)) (let ((from (* part (/ (max 0 (- size 65536)) 3)))) (insert-file-contents-literally file nil from (min size (+ from 65536)))))
                 (goto-char (point-min)) (not (re-search-forward "[\x80-\xff]" nil t)))))
    (if plain (/ (* size 11) 5) (* size 7))))
(defun eemacs--bytes-too-large-p (file)
  "Is FILE more than can be read into a buffer whole, with the memory that is free?"
  (let* ((file (file-truename file)) (size (or (file-attribute-size (file-attributes file)) 0)))   ; (a link's own size says nothing)
    (and (> size 20000000)
         (or (> size eemacs--bytes-most)
             (when-let* ((free (eemacs--bytes-free))) (ignore-errors (> (eemacs--bytes-needed file size) free)))))))
(defun eemacs--bytes-p (file)
  "Is FILE, one that no row of `eemacs-previews' is for, no text?  `database' when it is one of SQLite's."
  (and (not eemacs--bytes-as-text) (not (find-file-name-handler file 'insert-file-contents)) (file-readable-p file)
       ;; what Emacs shows by its name (a picture, compiled Lisp) is its; but libc.so.6 is no manual page
       (or (eemacs--bytes-too-large-p file) (not (let ((case-fold-search t) (m (assoc-default file auto-mode-alist #'string-match)))
              (memq (if (consp m) (car m) m) '(image-mode elisp-byte-code-mode doc-view-mode doc-view-mode-maybe)))))
       (with-temp-buffer
         (set-buffer-multibyte nil)
         (insert-file-contents-literally file nil 0 8000)
         (goto-char (point-min))
         (cond ((looking-at-p "SQLite format 3\0") 'database)
               ((eemacs--bytes-too-large-p file))
               (t (and (not (looking-at-p "\\(?:\xff\xfe\\|\xfe\xff\\)")) (search-forward "\0" nil t)
                       (not (image-type-from-data (buffer-string)))))))))

;;; ── Showing it ──────────────────────────────────────────────────────────

(defun eemacs--bytes-column (at)
  "Where on its row the byte at AT is, and where its letter."
  (let ((k (% at 16)) (w (if (> eemacs--bytes-size #xffffffff) 14 10))) (cons (+ w (* 3 k) (if (> k 7) 1 0)) (+ w 50 k))))
(defun eemacs--bytes-to (at length)
  "The cursor goes to the byte at AT, one of those in this buffer; LENGTH of them are marked."
  (remove-overlays (point-min) (point-max) 'eemacs-bytes t)
  (let ((from (- at eemacs--bytes-from)))
    (dotimes (i (min length 4096))
      (goto-char (point-min))
      (when (zerop (forward-line (/ (+ from i) 16)))
        (let ((bol (point)) (c (eemacs--bytes-column (+ from i))))
          (when (< (+ bol (cdr c)) (point-max))
            (dolist (o (list (make-overlay (+ bol (car c)) (+ bol (car c) 2)) (make-overlay (+ bol (cdr c)) (+ bol (cdr c) 1))))
              (overlay-put o 'eemacs-bytes t) (overlay-put o 'face 'match))))))
    (goto-char (point-min)) (forward-line (/ from 16)) (forward-char (min (car (eemacs--bytes-column from)) (- (line-end-position) (point))))
    (dolist (w (get-buffer-window-list nil nil t))
      (set-window-point w (point))
      (unless (pos-visible-in-window-p (point) w) (with-selected-window w (recenter))))))
(defun eemacs--bytes-at ()
  "Where in the file the byte at the cursor is."
  (let* ((c (current-column)) (w (car (eemacs--bytes-column 0))) (k (cond ((< c w) 0) ((>= c (+ w 50)) (- c w 50)) (t (/ (- c w (if (> c (+ w 24)) 1 0)) 3)))))
    (+ eemacs--bytes-from (* 16 (1- (line-number-at-pos))) (max 0 (min 15 k)))))

(defun eemacs--bytes-look (at &optional length)
  "Show the piece of the file AT is in, and go there; LENGTH bytes are marked."
  (let* ((half (/ eemacs--bytes-piece 2)) (from (* half (max 0 (1- (/ at half))))) (length (or length 0)))
    (if (and (> (buffer-size) 0) (derived-mode-p 'eemacs-bytes-mode) (> eemacs--bytes-size 0) (<= eemacs--bytes-from at) (< (+ at length) (min eemacs--bytes-size (+ eemacs--bytes-from eemacs--bytes-piece))))
        (eemacs--bytes-to at length)
      (eemacs--office-run
       (list "--bytes" (expand-file-name buffer-file-name) (number-to-string from) (number-to-string eemacs--bytes-piece))
       (lambda (text why)
         (if (not text) (progn (setq header-line-format nil) (eemacs--preview-say (current-buffer) (concat "This file can't be shown.\n\n" why "\n")))
           (let* ((end (string-search "\n" text)) (head (split-string (substring text 0 end) "\t")))
             (setq eemacs--bytes-from from eemacs--bytes-size (string-to-number (car head)) eemacs--bytes-kind (or (cadr head) ""))
             (eemacs--preview-say (current-buffer) (if (= eemacs--bytes-size 0) "This file is empty.\n" (substring text (1+ end))))
             (when (> eemacs--bytes-size 0) (eemacs--bytes-to (min at (1- eemacs--bytes-size)) length))
             (setq header-line-format (eemacs--bytes-line))
             (force-mode-line-update))))))))
(defvar-local eemacs--bytes-why nil "Why a file of text is shown as its bytes.")
(defun eemacs--bytes-line ()
  (let ((more (> eemacs--bytes-size eemacs--bytes-piece)))
    `(" " ,@(eemacs--header-acts `(("Go To…" . eemacs-bytes-go) ("Find…" . eemacs-bytes-find) ("Open as Text" . eemacs-bytes-text)
                                   ,@(when (> eemacs--bytes-from 0) '(("Earlier" . eemacs-bytes-earlier)))
                                   ,@(when (and more (< (+ eemacs--bytes-from eemacs--bytes-piece) eemacs--bytes-size)) '(("Later" . eemacs-bytes-later)))))
      ,(string-replace "%" "%%" (concat "   " (if (equal eemacs--bytes-kind "") "" (concat eemacs--bytes-kind ", ")) (file-size-human-readable eemacs--bytes-size 'si " " "B")
                                        (if more (format ". Shown: from %d%%" (/ (* 100 eemacs--bytes-from) eemacs--bytes-size)) "") (if eemacs--bytes-why (concat ". " eemacs--bytes-why) ""))))))
(defun eemacs--bytes-show ()
  "Show this buffer's file as its bytes, where it was."
  (unless (derived-mode-p 'eemacs-bytes-mode) (eemacs-bytes-mode))
  (let ((at (if (> eemacs--bytes-size 0) (eemacs--bytes-at) 0)))
    (setq eemacs--bytes-size 0
          eemacs--bytes-why (and (eemacs--bytes-too-large-p buffer-file-name)
                                 (if (> (file-attribute-size (file-attributes (file-truename buffer-file-name))) eemacs--bytes-most) "Too large to open as text" "Not enough memory is free to open it as text")))
    (eemacs--bytes-look at)))

;;; ── Going through it ────────────────────────────────────────────────────

(defun eemacs-bytes-go (where)
  "Go to the byte at WHERE: 4096, 0x1000, 50% or end."
  (interactive (list (read-string "Go to (4096, 0x1000, 50% or end): ")))
  (let* ((s (downcase (string-trim where)))
         (at (cond ((equal s "end") (1- eemacs--bytes-size))
                   ((string-match "\\`0x\\([0-9a-f]+\\)\\'" s) (string-to-number (match-string 1 s) 16))
                   ((string-match "\\`\\([0-9.]+\\)%\\'" s) (floor (* 0.01 (string-to-number (match-string 1 s)) eemacs--bytes-size)))
                   ((string-match-p "\\`[0-9]+\\'" s) (string-to-number s))
                   ((string-match-p "\\`[0-9a-f]+\\'" s) (string-to-number s 16)))))
    (cond ((null at) (message "“%s” isn't a place in a file" where))
          ((and (>= at eemacs--bytes-size) (not (string-suffix-p "%" s))) (message "This file ends before that, at %d" eemacs--bytes-size))
          (t (eemacs--bytes-look (max 0 (min at (1- eemacs--bytes-size))) 1)))))
(defun eemacs-bytes-later () "Show the next piece of this file." (interactive)
       (eemacs--bytes-look (min (1- eemacs--bytes-size) (+ eemacs--bytes-from eemacs--bytes-piece))))
(defun eemacs-bytes-earlier () "Show the piece of this file before this one." (interactive)
       (eemacs--bytes-look (max 0 (- eemacs--bytes-from 16))))

(defun eemacs--bytes-seek (from back)
  (let* ((what (or eemacs--bytes-sought (user-error "Nothing was looked for yet"))) (hex (string-match-p "\\`\\(?:0x[0-9a-f]+\\|[0-9a-f][0-9a-f]\\(?:[ ,]+[0-9a-f][0-9a-f]\\)+\\)\\'" (downcase what)))
         (length (if hex (/ (length (replace-regexp-in-string "0x\\|[ ,]" "" (downcase what))) 2) (string-bytes what))))
    (message "Looking for “%s”…" what)
    (eemacs--office-run (list "--find-bytes" (expand-file-name buffer-file-name) what (if hex "hex" "text") (number-to-string from) (if back "back" "on"))
                        (lambda (said why)
                          (cond ((not said) (message "%s" why))
                                ((equal said "") (message (if back "“%s” isn't in this file before here" "“%s” isn't in this file from here on") what))
                                (t (let ((at (string-to-number said))) (eemacs--bytes-look at (max 1 length)) (message "Found at %d (0x%x)" at at))))))))
(defun eemacs-bytes-find (what)
  "Look for WHAT, text or bytes written like 7f 45 4c, from the cursor on."
  (interactive (list (read-string "Find text, or bytes like 7f 45 4c: " eemacs--bytes-sought)))
  (unless (equal what "") (setq eemacs--bytes-sought what) (eemacs--bytes-seek (eemacs--bytes-at) nil)))
(defun eemacs-bytes-next () "Find the same again." (interactive) (eemacs--bytes-seek (1+ (eemacs--bytes-at)) nil))
(defun eemacs-bytes-previous () "Find the same before the cursor." (interactive) (eemacs--bytes-seek (eemacs--bytes-at) t))

;;; ── To text and back ────────────────────────────────────────────────────

(defun eemacs-bytes-text ()
  "Open this file as text."
  (interactive)
  (when (eemacs--bytes-too-large-p buffer-file-name) (user-error "This file is %s: %s" (file-size-human-readable eemacs--bytes-size 'si " " "B") (if (> eemacs--bytes-size eemacs--bytes-most) "too large to open as text" "not enough memory is free to open it as text")))
  (let ((file buffer-file-name) (b (current-buffer)) (eemacs--bytes-as-text t))
    (when (or (< eemacs--bytes-size 20000000) (yes-or-no-p (format "This file is %s. Open all of it as text? " (file-size-human-readable eemacs--bytes-size 'si " " "B"))))
      (setq buffer-file-name nil)   ; (it is no longer this buffer's)
      (switch-to-buffer (find-file-noselect file t))
      (kill-buffer b))))
(defun eemacs-view-bytes ()
  "Show this buffer's file as its bytes."
  (interactive)
  (let ((file (or buffer-file-name (user-error "This isn't a file"))) (b (current-buffer)))
    (cond ((derived-mode-p 'eemacs-bytes-mode))
          ((file-remote-p file) (user-error "Only a file of this computer can be shown as bytes"))
          ((buffer-modified-p) (user-error "Save this file first"))
          (t (setq buffer-file-name nil)
             (switch-to-buffer (eemacs--viewer-open file '(:shows list :view eemacs--bytes-show :opens t)))
             (kill-buffer b)))))
(defun eemacs--bytes-menu ()
  "What a right click offers."
  (let ((call (lambda (f) (lambda () (call-interactively f)))))
    `(("Go To…" ,(funcall call #'eemacs-bytes-go)) ("Find Bytes or Text…" ,(funcall call #'eemacs-bytes-find) "C-f") ("Find Next" ,(funcall call #'eemacs-bytes-next) "F3") nil
      ("Open as Text" ,#'eemacs-bytes-text) nil)))

(eemacs--only-in 'eemacs-bytes-mode '(eemacs-bytes-go eemacs-bytes-later eemacs-bytes-earlier eemacs-bytes-find eemacs-bytes-next eemacs-bytes-previous eemacs-bytes-text)
                 "This file isn't shown as its bytes")

(provide 'eemacs-preview-bytes)
;;; eemacs-preview-bytes.el ends here
