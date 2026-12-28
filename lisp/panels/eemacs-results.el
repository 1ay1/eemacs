;;; eemacs-results.el --- many places in many files, edited in one page  -*- lexical-binding: t -*-

;; "Edit Results Together": the lines Find in Project found, each with the
;; lines around it, under the names of their files, in one tab.  What is typed
;; there is typed in the files (at once, in their own buffers: a file open in
;; another tab shows it), Ctrl+S saves all of them, and undo undoes in all.
;;
;; An excerpt is an overlay: `eemacs-from' is where its text is in its file, a
;; pair of markers.  Names, gaps and the ends of excerpts can't be typed over.

(require 'cl-lib)
(require 'seq)
(defvar eemacs--tabbed) (defvar eemacs-auto-eglot) (defvar eemacs-find-page--found) (defvar eemacs-find-page--root) (defvar eemacs-find-page--dir)
(defvar eemacs-find-page--buffer) (defvar eemacs--behind)
(declare-function eemacs--jump-to "eemacs-tabs")

(defcustom eemacs-results-context 2
  "Lines shown above and below each result when they are edited together."
  :type 'integer :group 'eemacs)
(defconst eemacs-results--most 1000 "Most places one page is made of.")
(defconst eemacs-results--buffer "Edit Results")

(defface eemacs-results-file '((t :inherit (bold font-lock-function-name-face) :extend t)) "A file's name in Edit Results." :group 'eemacs)
(defface eemacs-results-gap '((t :inherit shadow)) "What stands between two places in Edit Results." :group 'eemacs)

(defvar eemacs-results--busy nil "Non-nil while one side is following the other.")
(defvar-local eemacs-results--ticks nil "((BUFFER . TICK)...): the files' texts as they are shown.")

(defun eemacs-results--excerpts () (seq-filter (lambda (o) (overlay-get o 'eemacs-from)) (overlays-in (point-min) (point-max))))
(defun eemacs-results--source (o) (marker-buffer (car (overlay-get o 'eemacs-from))))
(defun eemacs-results--sources () (delete-dups (delq nil (mapcar #'eemacs-results--source (eemacs-results--excerpts)))))
(defun eemacs-results--saw (b) "B's text is what is shown." (setf (alist-get b eemacs-results--ticks) (buffer-chars-modified-tick b)))

(defun eemacs-results--text (from)
  "The text at FROM, (BEG . END), in its file's colours."
  (with-current-buffer (marker-buffer (car from))
    (save-excursion
      (save-restriction
        (widen)
        (ignore-errors (font-lock-ensure (car from) (cdr from)))
        (let* ((s (buffer-substring (car from) (cdr from))) (out (substring-no-properties s)) (i 0))
          (while (< i (length s))
            (let ((to (next-single-property-change i 'face s (length s))) (f (get-text-property i 'face s)))
              (when f (put-text-property i to 'face f out))
              (setq i to)))
          out)))))

(defun eemacs-results--fixed (text face &rest props)
  "Insert TEXT, which nobody types over."
  (let ((at (point)))
    (insert (apply #'propertize text 'face face 'read-only t 'rear-nonsticky t 'front-sticky (and (eq face 'eemacs-results-file) '(read-only)) props))
    at))

(defun eemacs-results--ranges (lines)
  "The first and last lines of the excerpts that show LINES: near ones are one."
  (let (out)
    (dolist (l (sort (delete-dups (copy-sequence lines)) #'<))
      (let ((a (max 1 (- l eemacs-results-context))) (b (+ l eemacs-results-context)))
        (if (and out (<= a (1+ (cdar out)))) (setcdr (car out) b) (push (cons a b) out))))
    (nreverse out)))

(defun eemacs-results--put (file ranges name)
  "Insert FILE's RANGES under its NAME."
  (let* ((open (find-buffer-visiting file)) (source (or open (find-file-noselect file))) (first t))
    (unless open (with-current-buffer source (setq eemacs--behind t)))
    (pcase-dolist (`(,a . ,b) ranges)
      (let (from)
        (with-current-buffer source
          (save-excursion
            (save-restriction
              (widen)
              (goto-char (point-min)) (forward-line (1- a))
              (setq from (cons (copy-marker (point)) (progn (forward-line (- b a))
                                                                (when (and (eobp) (bolp) (not (bobp))) (forward-char -1))   ; (what is after the last line's end is no line)
                                                                (copy-marker (line-end-position) t)))))))
        (when (< (car from) (cdr from))
          (if (not first) (eemacs-results--fixed (format "⋯ %d\n" a) 'eemacs-results-gap)
            (unless (bobp) (eemacs-results--fixed "\n" 'default))
            (eemacs-results--fixed (concat name "\n") 'eemacs-results-file 'eemacs-file file))
          (setq first nil)
          (let ((at (point)))
            (insert (eemacs-results--text from))
            ;; (its end moves with what is typed there: made when what follows is already in)
            (let ((end (eemacs-results--fixed "\n" 'default))) (overlay-put (make-overlay at end nil nil t) 'eemacs-from from))))))
    (eemacs-results--saw source)))

(defun eemacs-results--changed (beg end old)
  "The text from BEG to END was OLD letters: so it is in the file."
  (unless eemacs-results--busy
    (when-let* ((o (seq-find (lambda (o) (and (overlay-get o 'eemacs-from) (<= (overlay-start o) beg) (<= end (overlay-end o))))
                             (overlays-in (max (point-min) (1- beg)) (min (point-max) (1+ end)))))
                (from (overlay-get o 'eemacs-from)) (source (marker-buffer (car from))))
      (let ((eemacs-results--busy t) (text (buffer-substring-no-properties beg end)) (at (- beg (overlay-start o)))
            (whole (buffer-substring-no-properties (overlay-start o) (overlay-end o))))
        (with-current-buffer source
          (save-excursion
            (save-restriction
              (widen)
              (if (= (- (cdr from) (car from)) (- (+ (length whole) old) (length text)))
                  (let ((p (+ (car from) at)))
                    ;; (at the excerpt's very start its marker must stay before what is typed)
                    (goto-char p) (delete-region p (+ p old)) (insert text))
                (goto-char (car from)) (delete-region (car from) (cdr from)) (insert whole)))))   ; (they had parted: the page is what counts)
        (eemacs-results--saw source)))))

(defun eemacs-results--follow (&rest _)
  "A file here was changed elsewhere (its own tab, another program): show it as it is."
  (when (and (derived-mode-p 'eemacs-results-mode) (not eemacs-results--busy))
    (let ((eemacs-results--busy t) (inhibit-read-only t))
      (dolist (o (eemacs-results--excerpts))
        (let* ((from (overlay-get o 'eemacs-from)) (source (marker-buffer (car from))))
          (cond ((not (buffer-live-p source)) (delete-overlay o))
                ((not (eql (alist-get source eemacs-results--ticks) (buffer-chars-modified-tick source)))
                 (let ((now (eemacs-results--text from)))
                   (unless (equal (substring-no-properties now) (buffer-substring-no-properties (overlay-start o) (overlay-end o)))
                     (save-excursion
                       (let ((beg (overlay-start o)) (buffer-undo-list t))
                         (goto-char beg) (insert now) (delete-region (point) (overlay-end o)) (move-overlay o beg (+ beg (length now)))))
                     (setq buffer-undo-list nil)))))))   ; (what it undid isn't there any more)
      (dolist (b (eemacs-results--sources)) (eemacs-results--saw b))
      (set-buffer-modified-p (and (seq-some #'buffer-modified-p (eemacs-results--sources)) t)))))

(defvar eemacs-results--timer nil)
(defun eemacs-results--colour ()
  "Idle: what was typed gets its file's colours."
  (when-let* ((b (get-buffer eemacs-results--buffer)) ((get-buffer-window b)))
    (with-current-buffer b
      (let ((eemacs-results--busy t) (w (get-buffer-window b)))
        (with-silent-modifications
          (dolist (o (eemacs-results--excerpts))
            (when (and (< (overlay-start o) (window-end w)) (> (overlay-end o) (window-start w)))
              (let ((s (ignore-errors (eemacs-results--text (overlay-get o 'eemacs-from)))) (i 0) (beg (overlay-start o)))
                (when (and s (= (length s) (- (overlay-end o) beg)))
                  (while (< i (length s))
                    (let ((to (next-single-property-change i 'face s (length s))))
                      (put-text-property (+ beg i) (+ beg to) 'face (get-text-property i 'face s))
                      (setq i to))))))))))))

(defun eemacs-results-save ()
  "Save every file whose text was changed here."
  (interactive)
  (let ((n 0) (save-silently t))
    (dolist (b (eemacs-results--sources))
      (when (buffer-modified-p b) (with-current-buffer b (save-buffer)) (setq n (1+ n))))
    (eemacs-results--follow)   ; (saving may have formatted them)
    (set-buffer-modified-p nil)
    (message (if (zerop n) "Everything is saved" "Saved %d %s") n (if (= n 1) "file" "files"))
    t))

(defun eemacs-results-open ()
  "Open the file this line is of, there."
  (interactive)
  (let* ((o (seq-find (lambda (o) (overlay-get o 'eemacs-from)) (overlays-in (line-beginning-position) (min (point-max) (1+ (line-end-position))))))
         (file (get-text-property (line-beginning-position) 'eemacs-file)))
    (cond (o (let* ((from (overlay-get o 'eemacs-from)) (to (+ (car from) (max 0 (- (point) (overlay-start o))))))
               (switch-to-buffer (marker-buffer (car from)))
               (goto-char (min to (point-max)))))
          (file (find-file file))
          (t (message "Put the cursor on a line of a file")))))

(defun eemacs-results--leave ()
  "The page is closed: files opened for it go too, but one with changes that aren't saved, which gets its tab."
  (dolist (b (eemacs-results--sources))
    (when (buffer-local-value 'eemacs--behind b)
      (with-current-buffer b (setq eemacs--behind nil))
      (unless (buffer-modified-p b) (kill-buffer b)))))

(defvar eemacs-results-mode-map
  (let ((m (make-sparse-keymap)))
    (define-key m (kbd "M-RET") #'eemacs-results-open)
    (define-key m (kbd "M-<return>") #'eemacs-results-open)
    (define-key m (kbd "<f12>") #'eemacs-results-open)
    m))
(define-derived-mode eemacs-results-mode fundamental-mode "Results"
  "Places in many files, edited in one page."
  (setq-local eemacs--tabbed t display-line-numbers nil truncate-lines t)
  (add-hook 'write-contents-functions #'eemacs-results-save nil t)
  (add-hook 'after-change-functions #'eemacs-results--changed nil t)
  (add-hook 'post-command-hook #'eemacs-results--follow nil t)
  (add-hook 'kill-buffer-hook #'eemacs-results--leave nil t)
  (unless eemacs-results--timer (setq eemacs-results--timer (run-with-idle-timer 0.3 t #'eemacs-results--colour))))

(defun eemacs-results-show (places root)
  "Show PLACES, ((FILE LINE...)...), FILE as it is called in ROOT, to be edited in one page."
  (let ((b (get-buffer-create eemacs-results--buffer)) (left eemacs-results--most) (eemacs-auto-eglot nil) (inhibit-message t))
    (with-current-buffer b
      (let ((inhibit-read-only t) (eemacs-results--busy t))
        (setq buffer-undo-list t)
        (remove-overlays)
        (erase-buffer)
        (eemacs-results-mode)
        (setq default-directory root eemacs-results--ticks nil)
        (pcase-dolist (`(,file . ,lines) places)
          (when (> left 0)
            (let ((some (seq-take lines left)))
              (setq left (- left (length some)))
              (condition-case nil (eemacs-results--put (expand-file-name file root) (eemacs-results--ranges some) file)
                (file-error nil))))))   ; (gone since it was found)
      (goto-char (point-min))
      (when-let* ((o (car (sort (eemacs-results--excerpts) (lambda (x y) (< (overlay-start x) (overlay-start y))))))) (goto-char (overlay-start o)))
      (setq buffer-undo-list nil)
      (set-buffer-modified-p nil))
    (switch-to-buffer b)
    (let (inhibit-message)
      (message (if (> left 0) "What you type here is typed in the files. Ctrl+S saves them all"
                 (format "The first %d places: what you type here is typed in the files" eemacs-results--most))))))

(defun eemacs-edit-results ()
  "Edit every place Find in Project found, in one page."
  (interactive)
  (if (not (bound-and-true-p eemacs-find-page--found)) (message "Find something in the project first (Ctrl+Shift+F)")
    (eemacs-results-show (mapcar (lambda (f) (cons (car f) (mapcar #'car (cdr f)))) eemacs-find-page--found)
                         (file-name-as-directory (or eemacs-find-page--dir eemacs-find-page--root)))))

(provide 'eemacs-results)
;;; eemacs-results.el ends here
