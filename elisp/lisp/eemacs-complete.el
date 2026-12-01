;;; eemacs-complete.el --- the minibuffer's candidate list, vertico-style  -*- lexical-binding: t -*-

;; While a minibuffer completes (M-x, C-x C-f, C-x b, any `completing-read'),
;; this keeps a sorted list of the candidates that match what's typed, using
;; Emacs's own `completion-styles', and a selection in it.  The frontends
;; draw the list under the prompt (or in the beginner's palette); the keys
;; are ordinary Lisp bindings in `eemacs-complete-map':
;;
;;   C-n / <down>   next          C-p / <up>     previous
;;   M-< / M->      first / last  <prior> <next> a page
;;   RET            accept the selected candidate (or what's typed, when
;;                  nothing matches or the input is a directory to enter)
;;   M-RET          accept exactly what's typed
;;   TAB            insert the selected candidate (enter a directory)
;;   DEL            in a file prompt after a "/": up one directory
;;
;; It is a global minor mode, on by default; turn it off and the plain Emacs
;; minibuffer (with *Completions*) is back.

(defgroup eemacs-complete nil "The minibuffer's candidate list." :group 'minibuffer)

(defcustom eemacs-complete-count 10
  "How many candidates the list shows at once."
  :type 'integer)

(defvar eemacs-complete--all nil "Every matching candidate, sorted.")
(defvar eemacs-complete--total 0)
(defvar eemacs-complete--index 0 "The selected candidate, or -1: what's typed.")
(defvar eemacs-complete--offset 0 "The first candidate shown.")
(defvar eemacs-complete--input nil "The input the list was computed for.")
(defvar eemacs-complete--base 0 "Length of the input part completion doesn't replace.")
(defvar eemacs-complete--category nil)
(defvar eemacs-complete--active nil "Non-nil in a minibuffer this mode drives.")

(defvar eemacs-beginner nil
  "Non-nil in eemacs's Beginner profile: keys work as in other apps where
that doesn't take an Emacs key away (Escape closes the minibuffer).")

(defun eemacs-complete-escape ()
  "Escape: close the minibuffer for a beginner; a Meta prefix otherwise."
  (interactive)
  (if eemacs-beginner
      (abort-minibuffers)
    (setq unread-command-events (list 27))))

(defvar eemacs-complete-map
  (let ((m (make-sparse-keymap)))
    (define-key m (kbd "<escape>") #'eemacs-complete-escape)
    (define-key m (kbd "C-n") #'eemacs-complete-next)
    (define-key m (kbd "<down>") #'eemacs-complete-next)
    (define-key m (kbd "C-p") #'eemacs-complete-previous)
    (define-key m (kbd "<up>") #'eemacs-complete-previous)
    (define-key m (kbd "M-<") #'eemacs-complete-first)
    (define-key m (kbd "M->") #'eemacs-complete-last)
    (define-key m (kbd "<prior>") #'eemacs-complete-page-up)
    (define-key m (kbd "<next>") #'eemacs-complete-page-down)
    (define-key m (kbd "RET") #'eemacs-complete-exit)
    (define-key m (kbd "<return>") #'eemacs-complete-exit)
    (define-key m (kbd "M-RET") #'eemacs-complete-exit-input)
    (define-key m (kbd "TAB") #'eemacs-complete-insert)
    (define-key m (kbd "<tab>") #'eemacs-complete-insert)
    (define-key m (kbd "DEL") #'eemacs-complete-delete-backward)
    (define-key m (kbd "<backspace>") #'eemacs-complete-delete-backward)
    m)
  "Keys in a minibuffer with a candidate list.")

;;; Computing the list

(defun eemacs-complete--sort (cands input)
  "Shortest first after history order, as vertico does; exact prefix matches lead."
  (let* ((hist (and (not (eq minibuffer-history-variable t))
                    (boundp minibuffer-history-variable)
                    (symbol-value minibuffer-history-variable)))
         (rank (make-hash-table :test 'equal :size 256))
         (i 0))
    (while (and hist (< i 200))         ; recent history first, as vertico does
      (unless (gethash (car hist) rank) (puthash (car hist) i rank))
      (setq hist (cdr hist) i (1+ i)))
    (sort cands
          (lambda (a b)
            (let ((ra (gethash a rank)) (rb (gethash b rank)))
              (cond ((and ra rb) (< ra rb))
                    (ra t)
                    (rb nil)
                    (t (let ((pa (string-prefix-p input a)) (pb (string-prefix-p input b)))
                         (cond ((and pa (not pb)) t)
                               ((and pb (not pa)) nil)
                               ((/= (length a) (length b)) (< (length a) (length b)))
                               (t (string< a b)))))))))))

(defun eemacs-complete--sort-files (cands)
  "Directories first, then files, alphabetically; hidden ones last."
  (sort cands
        (lambda (a b)
          (let ((ha (string-prefix-p "." a)) (hb (string-prefix-p "." b))
                (da (string-suffix-p "/" a)) (db (string-suffix-p "/" b)))
            (cond ((not (eq ha hb)) hb)
                  ((not (eq da db)) da)
                  (t (string-lessp (downcase a) (downcase b))))))))

(defun eemacs-complete--compute ()
  (let* ((input (minibuffer-contents-no-properties))
         (pt (max 0 (- (point) (minibuffer-prompt-end))))
         (md (completion-metadata (substring input 0 (min pt (length input)))
                                  minibuffer-completion-table minibuffer-completion-predicate))
         (cands (condition-case nil
                    (completion-all-completions input minibuffer-completion-table
                                                minibuffer-completion-predicate pt md)
                  (error nil)))
         (last (last cands))
         (base (or (and last (cdr last)) 0)))
    (when last (setcdr last nil))
    (setq eemacs-complete--category (completion-metadata-get md 'category))
    (let ((sorter (completion-metadata-get md 'display-sort-function)))
      (setq cands (cond (sorter (funcall sorter cands))
                        ((eq eemacs-complete--category 'file)
                         (eemacs-complete--sort-files cands))
                        (t (eemacs-complete--sort cands (substring input base))))))
    ;; hidden files and ./ ../ last, as everyone expects
    (when (eq eemacs-complete--category 'file)
      (setq cands (delete "./" (delete "../" cands))))
    (setq eemacs-complete--all (vconcat cands)
          eemacs-complete--total (length cands)
          eemacs-complete--base base
          eemacs-complete--input input
          eemacs-complete--index (if (and (> (length cands) 0)
                                          (not (and minibuffer-completion-confirm
                                                    (equal input "")
                                                    (eq eemacs-complete--category 'file))))
                                     0 -1)
          eemacs-complete--offset 0)))

(defun eemacs-complete--post-command ()
  (when (and eemacs-complete--active
             (not (equal (minibuffer-contents-no-properties) eemacs-complete--input)))
    (eemacs-complete--compute)))

;;; Moving

(defun eemacs-complete--goto (i)
  (let ((n eemacs-complete--total))
    (setq eemacs-complete--index (if (> n 0) (max 0 (min (1- n) i)) -1))
    (when (>= eemacs-complete--index 0)
      (cond ((< eemacs-complete--index eemacs-complete--offset)
             (setq eemacs-complete--offset eemacs-complete--index))
            ((>= eemacs-complete--index (+ eemacs-complete--offset eemacs-complete-count))
             (setq eemacs-complete--offset (1+ (- eemacs-complete--index eemacs-complete-count))))))))

(defun eemacs-complete-next (&optional n)
  "Select the next candidate (wrapping at the end)."
  (interactive "p")
  (let ((i (+ eemacs-complete--index (or n 1))))
    (eemacs-complete--goto (if (>= i eemacs-complete--total) 0 i))))

(defun eemacs-complete-previous (&optional n)
  "Select the previous candidate (wrapping at the start)."
  (interactive "p")
  (let ((i (- eemacs-complete--index (or n 1))))
    (eemacs-complete--goto (if (< i 0) (1- eemacs-complete--total) i))))

(defun eemacs-complete-first () (interactive) (eemacs-complete--goto 0))
(defun eemacs-complete-last () (interactive) (eemacs-complete--goto (1- eemacs-complete--total)))
(defun eemacs-complete-page-down () (interactive)
  (eemacs-complete--goto (+ eemacs-complete--index eemacs-complete-count)))
(defun eemacs-complete-page-up () (interactive)
  (eemacs-complete--goto (- eemacs-complete--index eemacs-complete-count)))

(defun eemacs-complete-select (i)
  "Select candidate I (a click)."
  (eemacs-complete--goto i))

;;; Accepting

(defun eemacs-complete--candidate ()
  "The full input the selected candidate stands for, or nil."
  (when (and (>= eemacs-complete--index 0) (< eemacs-complete--index eemacs-complete--total))
    (concat (substring eemacs-complete--input 0 (min eemacs-complete--base (length eemacs-complete--input)))
            (substring-no-properties (aref eemacs-complete--all eemacs-complete--index)))))

(defun eemacs-complete--replace (s)
  (delete-minibuffer-contents)
  (insert s))

(defun eemacs-complete-insert ()
  "Put the selected candidate in the minibuffer (TAB): enter a directory."
  (interactive)
  (let ((c (eemacs-complete--candidate)))
    (when c (eemacs-complete--replace c))))

(defun eemacs-complete-exit ()
  "Accept the selected candidate; a directory in a file prompt is entered."
  (interactive)
  (let ((c (eemacs-complete--candidate)))
    (cond
     ((and c (eq eemacs-complete--category 'file) (string-suffix-p "/" c)
           (not (equal c (minibuffer-contents-no-properties))))
      (eemacs-complete--replace c))            ; into the directory, keep reading
     (c (eemacs-complete--replace c) (exit-minibuffer))
     (t (eemacs-complete-exit-input)))))

(defun eemacs-complete-exit-input ()
  "Accept exactly what's typed."
  (interactive)
  (if minibuffer-completion-confirm
      (minibuffer-complete-and-exit)
    (exit-minibuffer)))

(defun eemacs-complete-accept (i)
  "Accept candidate I (a double click)."
  (eemacs-complete--goto i)
  (eemacs-complete-exit))

(defun eemacs-complete-delete-backward (n)
  "Delete a character; in a file prompt right after a \"/\", a whole directory."
  (interactive "p")
  (if (and (eq eemacs-complete--category 'file)
           (eq (char-before) ?/)
           (> (point) (1+ (minibuffer-prompt-end))))
      (let ((dir (file-name-directory (directory-file-name (minibuffer-contents-no-properties)))))
        (when dir (eemacs-complete--replace dir)))
    (delete-char (- n))))

;;; Setup

(defun eemacs-complete--setup ()
  (when (and minibuffer-completion-table (not (eq minibuffer-completion-table t))
             eemacs-complete-mode)
    (setq-local eemacs-complete--active t)
    (setq-local eemacs-complete--input nil)
    (use-local-map (make-composed-keymap eemacs-complete-map (current-local-map)))
    (add-hook 'post-command-hook #'eemacs-complete--post-command nil t)
    (eemacs-complete--compute)))

(define-minor-mode eemacs-complete-mode
  "A vertical candidate list in every completing minibuffer."
  :global t :init-value t
  (if eemacs-complete-mode
      (add-hook 'minibuffer-setup-hook #'eemacs-complete--setup)
    (remove-hook 'minibuffer-setup-hook #'eemacs-complete--setup)))
(add-hook 'minibuffer-setup-hook #'eemacs-complete--setup)

;;; What the frontends draw

(defun eemacs-complete--annotate (cand)
  "Marginalia for CAND: a command's key and docstring, a buffer's mode/file."
  (pcase eemacs-complete--category
    ('command
     (let* ((sym (intern-soft cand))
            (key (and sym (where-is-internal sym nil t)))
            (doc (and sym (fboundp sym)
                      (let ((d (ignore-errors (documentation sym t))))
                        (and d (car (split-string d "\n")))))))
       (list (or doc "") (and key (key-description key)))))
    ('buffer
     (let ((b (get-buffer cand)))
       (list (if b (with-current-buffer b
                     (concat (format-mode-line mode-name nil nil b)
                             (if buffer-file-name (concat "  " (abbreviate-file-name buffer-file-name)) "")))
               "")
             nil)))
    (_
     (let ((af (or (plist-get completion-extra-properties :annotation-function)
                   (completion-metadata-get
                    (completion-metadata "" minibuffer-completion-table minibuffer-completion-predicate)
                    'annotation-function))))
       (list (or (and af (ignore-errors (string-trim (or (funcall af cand) "")))) "") nil)))))

(defun eemacs-complete--matches (cand)
  "Indices of CAND's characters that matched (the faces completion put on)."
  (let ((out nil) (i 0) (n (length cand)))
    (while (< i n)
      (let ((f (get-text-property i 'face cand)))
        (when (or (eq f 'completions-common-part)
                  (and (listp f) (memq 'completions-common-part f)))
          (push i out)))
      (setq i (1+ i)))
    (nreverse out)))

(defun eemacs-complete--state ()
  "For the frontends: nil, or (TOTAL INDEX OFFSET CATEGORY ROWS) with ROWS
the shown candidates as (TEXT ANNOTATION KEY MATCHES)."
  (let ((mini (active-minibuffer-window)))
    (when mini
      (with-current-buffer (window-buffer mini)
        (when eemacs-complete--active
          (let ((rows nil)
                (end (min eemacs-complete--total (+ eemacs-complete--offset eemacs-complete-count))))
            (let ((i eemacs-complete--offset))
              (while (< i end)
                (let* ((c (aref eemacs-complete--all i))
                       (ann (eemacs-complete--annotate (substring-no-properties c))))
                  (push (list (substring-no-properties c) (car ann) (cadr ann) (eemacs-complete--matches c)) rows))
                (setq i (1+ i))))
            (list eemacs-complete--total eemacs-complete--index eemacs-complete--offset
                  (and eemacs-complete--category (symbol-name eemacs-complete--category))
                  (nreverse rows))))))))

(provide 'eemacs-complete)
;;; eemacs-complete.el ends here
