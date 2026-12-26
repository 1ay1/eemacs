;;; eemacs-snippet.el --- the places a completion leaves to fill in  -*- lexical-binding: t -*-

;;; A language server answers "printf" with `printf(${1:format}, ${2:args})':
;;; text with numbered places to fill in.  This inserts it and selects the
;;; first place; Tab and Shift+Tab go from place to place, typing replaces the
;;; one selected, and Escape, the last Tab or leaving the text ends it.  It is
;;; what yasnippet does for eglot with nothing to install, and it steps aside
;;; where yasnippet is.

(require 'cl-lib)

(defface eemacs-snippet-field '((t :inherit highlight))
  "The places of a snippet still to fill in.")

(defvar-local eemacs-snippet--fields nil "Every place, an overlay each (its `n' the number).")
(defvar-local eemacs-snippet--stops nil "The places Tab stops at, in order: one overlay a number, the last where it ends.")
(defvar-local eemacs-snippet--at 0 "Which of `eemacs-snippet--stops' the cursor is in.")
(defvar-local eemacs-snippet--extent nil "An overlay over the whole snippet.")

(defvar eemacs-snippet-map
  (let ((m (make-sparse-keymap)))
    (define-key m (kbd "TAB") #'eemacs-snippet-next)
    (define-key m (kbd "<tab>") #'eemacs-snippet-next)
    (define-key m (kbd "<backtab>") #'eemacs-snippet-previous)
    (define-key m (kbd "S-<tab>") #'eemacs-snippet-previous)
    (define-key m (kbd "S-TAB") #'eemacs-snippet-previous)
    (define-key m (kbd "C-g") #'eemacs-snippet-quit)
    m)
  "Keys while a snippet has places to fill in.")

(define-minor-mode eemacs-snippet-mode
  "A snippet was inserted and has places to fill in (Tab goes to the next)."
  :keymap eemacs-snippet-map)

(defun eemacs-snippet--variable (name)
  (pcase name
    ("TM_FILENAME" (and buffer-file-name (file-name-nondirectory buffer-file-name)))
    ("TM_FILENAME_BASE" (and buffer-file-name (file-name-base buffer-file-name)))
    ("TM_DIRECTORY" (and buffer-file-name (directory-file-name (file-name-directory buffer-file-name))))
    ("TM_FILEPATH" buffer-file-name)
    ("TM_LINE_NUMBER" (number-to-string (line-number-at-pos)))
    ("CURRENT_YEAR" (format-time-string "%Y"))
    ("CURRENT_MONTH" (format-time-string "%m"))
    ("CURRENT_DATE" (format-time-string "%d"))))

(defun eemacs-snippet--parse (text)
  "TEXT in the language servers' snippet syntax, as (STRING . FIELDS):
what to insert, and its places as (NUMBER BEG END), offsets into STRING."
  (let ((out nil) (fields nil) (open nil) (i 0) (n (length text)) (pos 0))
    (cl-flet ((emit (s) (push s out) (setq pos (+ pos (length s))))
              (at (re) (eq (string-match re text i) i)))
      (while (< i n)
        (let ((c (aref text i)))
          (cond
           ((and (eq c ?\\) (< (1+ i) n) (memq (aref text (1+ i)) '(?$ ?} ?\\)))
            (emit (string (aref text (1+ i)))) (setq i (+ i 2)))
           ((and (eq c ?$) (or (at "\\$\\([0-9]+\\)") (at "\\${\\([0-9]+\\)}")))   ; $1 ${1}
            (setq i (match-end 0))
            (push (list (string-to-number (match-string 1 text)) pos pos) fields))
           ((and (eq c ?$) (at "\\${\\([0-9]+\\):"))                               ; ${1:what it says}
            (setq i (match-end 0))
            (push (cons (string-to-number (match-string 1 text)) pos) open))
           ((and (eq c ?$) (at "\\${\\([0-9]+\\)|\\(\\(?:[^|\\\\]\\|\\\\.\\)*\\)|}"))   ; ${1|one,two|}: the first
            (let ((num (string-to-number (match-string 1 text))) (all (match-string 2 text)))
              (setq i (match-end 0))
              (let ((first (or (car (split-string all ",")) "")))
                (push (list num pos (+ pos (length first))) fields)
                (emit first))))
           ((and (eq c ?$) (at "\\${\\([A-Za-z_][A-Za-z0-9_]*\\):"))               ; ${NAME:otherwise}
            (let ((v (eemacs-snippet--variable (match-string 1 text))))
              (setq i (match-end 0))
              (if (null v) (push (cons nil pos) open)
                (emit v)
                ;; its "otherwise" isn't wanted: skip to the brace that closes it
                (let ((depth 1))
                  (while (and (< i n) (> depth 0))
                    (pcase (aref text i)
                      (?\\ (setq i (1+ i)))
                      (?{ (setq depth (1+ depth)))
                      (?} (setq depth (1- depth))))
                    (setq i (1+ i)))))))
           ((and (eq c ?$) (or (at "\\$\\([A-Za-z_][A-Za-z0-9_]*\\)") (at "\\${\\([A-Za-z_][A-Za-z0-9_]*\\)\\(?:/[^}]*\\)?}")))
            (let ((v (eemacs-snippet--variable (match-string 1 text))))
              (setq i (match-end 0))
              (when v (emit v))))
           ((and (eq c ?}) open)
            (let ((o (pop open)))
              (when (car o) (push (list (car o) (cdr o) pos) fields)))
            (setq i (1+ i)))
           (t (emit (string c)) (setq i (1+ i)))))))
    (cons (apply #'concat (nreverse out)) (nreverse fields))))

(defun eemacs-snippet--indented (parsed indent)
  "PARSED (`eemacs-snippet--parse') with INDENT after each of its newlines."
  (let ((s (car parsed)) (fields (cdr parsed)) (k nil) (w (length indent)))
    (if (or (zerop w) (not (string-search "\n" s))) parsed
      (setq k (length s))
      (while (setq k (and (> k 0) (cl-position ?\n s :end k :from-end t)))
        (setq s (concat (substring s 0 (1+ k)) indent (substring s (1+ k))))
        (dolist (f fields)
          (when (> (nth 1 f) k) (setcar (cdr f) (+ (nth 1 f) w)))
          (when (> (nth 2 f) k) (setcar (cddr f) (+ (nth 2 f) w)))))
      (cons s fields))))

(defun eemacs-snippet--field (n beg end)
  (let ((o (make-overlay beg end nil nil t)))
    (overlay-put o 'n n)
    (overlay-put o 'born-empty (= beg end))
    (when (> n 0) (overlay-put o 'face 'eemacs-snippet-field))
    o))

(defun eemacs-snippet-expand (text &rest _)
  "Insert TEXT, a snippet in the language servers' syntax, at point."
  (when eemacs-snippet-mode (eemacs-snippet-exit))
  (let* ((indent (save-excursion
                   (let ((here (point)))
                     (back-to-indentation)
                     (buffer-substring-no-properties (line-beginning-position) (min here (point))))))
         (parsed (eemacs-snippet--indented (eemacs-snippet--parse text) indent))
         (beg (point))
         (fields (cdr parsed)))
    (insert (car parsed))
    (let ((end (point)))
      (unless (assq 0 fields) (setq fields (append fields (list (list 0 (- end beg) (- end beg))))))
      (if (not (cl-some (lambda (f) (> (car f) 0)) fields))
          (goto-char (+ beg (nth 1 (assq 0 fields))))   ; nothing to fill in: just where the cursor goes
        (setq eemacs-snippet--fields
              (mapcar (lambda (f) (eemacs-snippet--field (car f) (+ beg (nth 1 f)) (+ beg (nth 2 f)))) fields))
        ;; one stop a number: the place that says something, else the first
        (let ((stops nil))
          (dolist (o eemacs-snippet--fields)
            (let ((had (cl-find (overlay-get o 'n) stops :key (lambda (s) (overlay-get s 'n)))))
              (cond ((null had) (push o stops))
                    ((and (overlay-get had 'born-empty) (not (overlay-get o 'born-empty)))
                     (setq stops (cons o (delq had stops)))))))
          (setq eemacs-snippet--stops
                (sort stops (lambda (a b)
                              (let ((x (overlay-get a 'n)) (y (overlay-get b 'n)))
                                (cond ((= x 0) nil) ((= y 0) t) (t (< x y))))))))
        (setq eemacs-snippet--extent (make-overlay beg end nil nil t))
        (eemacs-snippet-mode 1)
        (add-hook 'pre-command-hook #'eemacs-snippet--before nil t)
        (add-hook 'post-command-hook #'eemacs-snippet--after nil t)
        (eemacs-snippet--go 0)))))

(defun eemacs-snippet-exit ()
  "Stop filling in the snippet: what is there stays."
  (interactive)
  (mapc #'delete-overlay eemacs-snippet--fields)
  (when eemacs-snippet--extent (delete-overlay eemacs-snippet--extent))
  (setq eemacs-snippet--fields nil eemacs-snippet--stops nil eemacs-snippet--extent nil eemacs-snippet--at 0)
  (remove-hook 'pre-command-hook #'eemacs-snippet--before t)
  (remove-hook 'post-command-hook #'eemacs-snippet--after t)
  (eemacs-snippet-mode -1))

(defun eemacs-snippet-quit ()
  "Stop filling in the snippet, and quit as C-g does."
  (interactive)
  (eemacs-snippet-exit)
  (keyboard-quit))

(defun eemacs-snippet--go (i)
  "Put the cursor in stop I, what it says selected; past the last, end."
  (let ((o (nth i eemacs-snippet--stops)))
    (cond ((or (null o) (null (overlay-buffer o))) (eemacs-snippet-exit))
          ((= (overlay-get o 'n) 0)
           (deactivate-mark)
           (goto-char (overlay-start o))
           (eemacs-snippet-exit))
          (t
           (setq eemacs-snippet--at i)
           (overlay-put o 'fresh t)
           (goto-char (overlay-end o))
           (if (= (overlay-start o) (overlay-end o)) (deactivate-mark)
             (push-mark (overlay-start o) t t)
             (setq deactivate-mark nil))))))

(defun eemacs-snippet-next ()
  "Go to the snippet's next place to fill in."
  (interactive)
  (eemacs-snippet--mirror)
  (eemacs-snippet--go (1+ eemacs-snippet--at)))

(defun eemacs-snippet-previous ()
  "Go back to the snippet's previous place."
  (interactive)
  (eemacs-snippet--mirror)
  (eemacs-snippet--go (max 0 (1- eemacs-snippet--at))))

(defun eemacs-snippet--before ()
  "Typing into a place replaces what it said, selected or not."
  (ignore-errors
   (let ((o (nth eemacs-snippet--at eemacs-snippet--stops)))
    (when (and o (overlay-buffer o) (overlay-get o 'fresh))
      ;; (also when it is selected: delete-selection-mode leaves a selection to a
      ;; bracket typed over it, which would wrap what the place said: `{Point p}')
      (when (and (eq this-command 'self-insert-command)
                 (<= (overlay-start o) (point) (overlay-end o)))
        (deactivate-mark)
        (delete-region (overlay-start o) (overlay-end o)))
      (unless (memq this-command '(eemacs-snippet-next eemacs-snippet-previous))
        (overlay-put o 'fresh nil))))))

(defun eemacs-snippet--mirror ()
  "Say in every place of the current number what its stop says."
  (let ((o (nth eemacs-snippet--at eemacs-snippet--stops)))
    (when (and o (overlay-buffer o))
      (let ((said (buffer-substring-no-properties (overlay-start o) (overlay-end o)))
            (n (overlay-get o 'n)))
        ;; a place that had nothing and sat where this one grew isn't part of it
        (dolist (f eemacs-snippet--fields)
          (when (and (not (eq f o)) (overlay-buffer f) (overlay-get f 'born-empty) (/= (overlay-get f 'n) n)
                     (<= (overlay-start o) (overlay-start f)) (< (overlay-start f) (overlay-end o))
                     (<= (overlay-end f) (overlay-end o)))
            (move-overlay f (overlay-end o) (overlay-end o))))
        (dolist (f eemacs-snippet--fields)
          (when (and (not (eq f o)) (overlay-buffer f) (= (overlay-get f 'n) n)
                     (not (equal said (buffer-substring-no-properties (overlay-start f) (overlay-end f)))))
            (save-excursion
              (let ((at (overlay-start f)))
                (goto-char at)
                (delete-region at (overlay-end f))
                (insert said)
                (move-overlay f at (point))))))))))

(defun eemacs-snippet--after ()
  (when eemacs-snippet-mode
    (condition-case nil
        (let ((x eemacs-snippet--extent))
          (if (or (null x) (null (overlay-buffer x)) (< (point) (overlay-start x)) (> (point) (overlay-end x)))
              (eemacs-snippet-exit)
            (unless (memq this-command '(undo undo-only undo-redo eemacs-undo eemacs-redo))
              (eemacs-snippet--mirror))))
      (error (ignore-errors (eemacs-snippet-exit))))))

(provide 'eemacs-snippet)
;;; eemacs-snippet.el ends here
