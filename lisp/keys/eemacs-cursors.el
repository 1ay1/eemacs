;;; eemacs-cursors.el --- multiple cursors  -*- lexical-binding: t -*-

;;; Multiple cursors (Ctrl+D, Ctrl+Shift+L, Ctrl+Alt+Up/Down, Alt+click)
;;;
;;; Point is the newest cursor (the view follows it, as in Zed); the others
;;; are markers.  After an editing or moving command runs at point, it is
;;; replayed at each other cursor, as multiple-cursors.el does, so the whole
;;; edit is one change: one Ctrl+Z undoes it at every cursor.

(defvar-local eemacs-mc--cursors nil
  "The other cursors: (POINT-MARKER MARK-MARKER-OR-NIL) each.")

(defconst eemacs-mc--each
  '(self-insert-command newline newline-and-indent delete-backward-char delete-char
    backward-delete-char-untabify delete-forward-char forward-char backward-char right-char left-char
    next-line previous-line forward-word backward-word right-word left-word
    move-beginning-of-line move-end-of-line beginning-of-line end-of-line
    kill-word backward-kill-word eemacs-delete-word-left eemacs-delete-word-right kill-line transpose-chars upcase-word downcase-word capitalize-word
    yank eemacs-tab eemacs-backtab indent-for-tab-command
    eemacs-delete-line eemacs-comment eemacs-duplicate-line-down eemacs-duplicate-line-up
    eemacs-newline-below eemacs-newline-above eemacs-selection-start eemacs-selection-end)
  "Commands that run at every cursor (the rest run once, at point).")

(defconst eemacs-mc--motion
  '(forward-char backward-char right-char left-char next-line previous-line forward-word backward-word
    right-word left-word move-beginning-of-line move-end-of-line beginning-of-line end-of-line)
  "Moving without Shift ends a selection, as in every editor.")
(defvar eemacs-mc--each-more nil "Motions by row (lisp/editor/): like `eemacs-mc--motion'.")

(defconst eemacs-mc--replaces-region
  '(self-insert-command newline newline-and-indent yank eemacs-paste
    delete-backward-char delete-char backward-delete-char-untabify delete-forward-char)
  "Commands that replace a selected region (the deletions just delete it).")

(defun eemacs-mc--cursor-at (pos)
  (seq-find (lambda (c) (= (marker-position (car c)) pos)) eemacs-mc--cursors))

(defun eemacs-mc--add (pt &optional mk)
  "Another cursor at PT (selecting from MK), unless one is there already."
  (unless (eemacs-mc--cursor-at pt)
    (push (list (copy-marker pt) (and mk (copy-marker mk))) eemacs-mc--cursors)))

(defun eemacs-mc--add-all (spans)
  "A cursor at each of SPANS, (PT . MK), that hasn't one: looked up, not looked for, as there may be thousands."
  (let ((there (make-hash-table)))
    (dolist (c eemacs-mc--cursors) (puthash (marker-position (car c)) t there))
    (dolist (s spans)
      (unless (gethash (car s) there)
        (puthash (car s) t there)
        (push (list (copy-marker (car s)) (and (cdr s) (copy-marker (cdr s)))) eemacs-mc--cursors)))))

(defun eemacs-mc--keep-point ()
  "Leave a cursor where point is (point is about to move to a new one)."
  (eemacs-mc--add (point) (and (region-active-p) (mark t))))

(defun eemacs-mc-clear ()
  "Back to one cursor."
  (interactive)
  (dolist (c eemacs-mc--cursors)
    (set-marker (car c) nil)
    (when (cadr c) (set-marker (cadr c) nil)))
  (setq eemacs-mc--cursors nil))

(defun eemacs-mc--select-word ()
  (let ((b (bounds-of-thing-at-point 'symbol)))
    (when b (goto-char (cdr b)) (push-mark (car b) t t) t)))

(defun eemacs-mc-next ()
  "Select the word at the cursor; again, add a cursor at its next occurrence."
  (interactive)
  (if (not (use-region-p))
      (eemacs-mc--select-word)
    (let* ((text (buffer-substring-no-properties (region-beginning) (region-end)))
           (case-fold-search nil)
           (name (eemacs--whole-name-p (region-beginning) (region-end)))
           (hit (save-excursion
                  (goto-char (region-end))
                  (or (eemacs--search-occurrence text nil name)
                      (progn (goto-char (point-min)) (eemacs--search-occurrence text nil name))))))
      (if (or (null hit) (= hit (region-end)) (eemacs-mc--cursor-at hit))
          (message "No more matches")
        (eemacs-mc--keep-point)
        (goto-char hit)
        (push-mark (- hit (length text)) t t)))))

(defun eemacs-mc-all ()
  "A cursor at every occurrence of the selection (or of the word at the cursor)."
  (interactive)
  (when (or (use-region-p) (eemacs-mc--select-word))
    (let* ((text (buffer-substring-no-properties (region-beginning) (region-end)))
           (here (region-end))
           (name (eemacs--whole-name-p (region-beginning) (region-end)))
           (case-fold-search nil) spans)
      (save-excursion
        (goto-char (point-min))
        (while (eemacs--search-occurrence text nil name)
          (unless (= (point) here) (push (cons (point) (- (point) (length text))) spans))))
      (eemacs-mc--add-all (nreverse spans))
      (message "%d cursors" (1+ (length eemacs-mc--cursors))))))

(defun eemacs-mc--add-line (n)
  "Keep a cursor here and put point N lines away, in the same column."
  (let ((col (current-column)) (here (point)))
    (deactivate-mark)
    (if (/= 0 (forward-line n))
        (goto-char here)                ; the first or last line: nowhere to go
      (move-to-column col)
      (let ((new (point)))
        (goto-char here)
        (eemacs-mc--keep-point)
        (goto-char new)
        (eemacs-mc-clear-at new)))))

(defun eemacs-mc-clear-at (pos)
  (let ((c (eemacs-mc--cursor-at pos)))
    (when c (setq eemacs-mc--cursors (delq c eemacs-mc--cursors)))))

(defun eemacs-mc-add-above () "Add a cursor on the line above." (interactive) (eemacs-mc--add-line -1))
(defun eemacs-mc-add-below () "Add a cursor on the line below." (interactive) (eemacs-mc--add-line 1))

(defun eemacs-mc-column (id line col to-line to-col)
  "Alt+Shift+drag: a cursor on each line LINE..TO-LINE of window ID, each
selecting what its line has between columns COL and TO-COL.  Columns as
drawn (a tab is as wide as it looks); a line that ends before them gets its
cursor at its end."
  (let ((w (eemacs--window id)))
    (when w
      (select-window w)
      (eemacs-mc-clear)
      (deactivate-mark)
      (let ((n (abs (- to-line line))) (step (if (< to-line line) -1 1)) a b)
        (goto-char (point-min))
        (forward-line line)
        (dotimes (i (1+ n))
          (setq a (progn (move-to-column col) (point))
                b (progn (move-to-column to-col) (point)))
          (when (< i n)   ; the last line's is point itself
            (eemacs-mc--add b (and (/= a b) a))
            (forward-line step)))
        (goto-char b)
        (unless (= a b) (push-mark a t t))))))

(defun eemacs-mc-add-at (id line col)
  "Alt+click: a cursor where window ID was clicked (or remove the one there)."
  (let ((w (eemacs--window id)))
    (when w
      (select-window w)
      (let ((target (save-excursion (goto-char (point-min)) (forward-line line) (eemacs--goto-col col) (point))))
        (cond ((eemacs-mc--cursor-at target) (eemacs-mc-clear-at target))
              ((= target (point)))
              (t (eemacs-mc--keep-point) (deactivate-mark) (goto-char target)))))))

(defun eemacs-mc--run (cmd shifted)
  "Run CMD at this cursor (point and mark already set up)."
  (cond
   ;; (a bracket goes around what is selected; a letter never does, and asking means reading the text from its start)
   ((and mark-active (eq cmd 'self-insert-command) (bound-and-true-p eemacs-beginner)
         (not (and (characterp last-command-event) (memq (char-syntax last-command-event) '(?w ?\s))))
         (run-hook-with-args-until-success 'self-insert-uses-region-functions))
    (call-interactively cmd))
   ((and mark-active (or (memq cmd eemacs-mc--replaces-region) (eq (get cmd 'delete-selection) t)))
    (let ((some (/= (point) (mark))))   ; (one shrunk to nothing is none: Backspace takes a character)
      (delete-region (region-beginning) (region-end))
      (setq mark-active nil)
      (unless (and some (memq cmd '(delete-backward-char delete-char backward-delete-char-untabify delete-forward-char)))
        (call-interactively cmd))))
   ((memq cmd '(next-line previous-line))   ; the goal column is per cursor
    (when shifted (unless mark-active (push-mark nil t t)))
    (let ((col (current-column)))
      (forward-line (if (eq cmd 'next-line) 1 -1))
      (move-to-column col)))
   (t (call-interactively cmd))))

(defun eemacs-mc--each-p (cmd)
  "Does CMD run at every cursor? The list above, and anything that types:
modes' electric keys carry `delete-selection', as self-insert does."
  (or (memq cmd eemacs-mc--each) (memq cmd eemacs-mc--each-more)
      (and (symbolp cmd) (not (eq cmd 'eemacs-paste)) (get cmd 'delete-selection) t)))

;;; A key at thousands of cursors: one pass over the text, not a command at each
(declare-function eemacs--plain-chars "eemacs-frame-state") (defvar eemacs--plain-erasers)

(defun eemacs-mc--make (changes &optional inherit)
  "Make CHANGES, (BEG END . STRING) in the order of the text, as one.  Nil: it can't be done so, and nothing is changed."
  (and (fboundp 'elispp-change-all) (condition-case nil (elispp-change-all changes inherit) (text-read-only nil))))
(defun eemacs-mc--change (spots &optional inherit)
  "Make the changes of SPOTS, ((BEG END . STRING) . CURSOR) each, as one, and put each cursor after what came.
CURSOR nil is point.  Nil: as `eemacs-mc--make'."
  (let ((spots (sort spots (lambda (a b) (< (caar a) (caar b))))) (by 0) here)
    (when (eemacs-mc--make (mapcar #'car spots) inherit)
      (pcase-dolist (`((,beg ,end . ,text) . ,c) spots)
        (setq by (+ by (length text)))
        (if (null c) (setq here (+ beg by))
          (set-marker (car c) (+ beg by))
          (when (cadr c) (set-marker (cadr c) nil) (setcar (cdr c) nil)))
        (setq by (- by (- end beg))))
      (when here (goto-char here))
      t)))

(defun eemacs-mc--at-once (cmd)
  "Do at the other cursors what CMD does, if that is plain: a letter typed, or one taken out.  Nil: each has to run it."
  (let* ((c last-command-event)
         (typed (and (eq cmd 'self-insert-command) (characterp c) (not overwrite-mode) (not current-input-method)
                     (if (< c 128) (string-search (string c) (eemacs--plain-chars)) (eq (char-syntax c) ?w))))
         (ahead (memq cmd '(delete-char delete-forward-char)))
         (back (and (memq cmd eemacs--plain-erasers) (not (bound-and-true-p c-hungry-delete-key))))
         ;; (a tab, or the step Python's goes back, isn't taken out as one character)
         (not-one (if (eq cmd 'python-indent-dedent-line-backspace) '(?\t ?\s) '(?\t)))
         (text (if typed (string c) "")) (deactivate-mark nil))
    (when (and (or typed ahead back) (not current-prefix-arg) (not buffer-read-only))
      (catch 'each
        (eemacs-mc--change
         (mapcar (lambda (at)
                   (let* ((p (marker-position (car at))) (m (if (cadr at) (marker-position (cadr at)) p)))
                     (cond ((or typed (/= p m)))
                           (ahead (setq m (min (1+ p) (point-max))))
                           ((memq (char-before p) not-one) (throw 'each nil))
                           (t (setq m (max (1- p) (point-min)))))
                     `((,(min p m) ,(max p m) . ,text) . ,at)))
                 eemacs-mc--cursors)
         t)))))

;; Copied at many cursors: each one's own, and pasted so at as many
(defvar eemacs-mc--pieces nil "(TEXT . PIECES): what was last copied at many cursors, whole and apart.")
(defun eemacs-mc--spots ()
  "(POINT MARK CURSOR) of every cursor in the order of the text; CURSOR is nil for point; MARK nil when it selects nothing."
  (sort (cons (list (point) (and (use-region-p) (mark)) nil)
              (mapcar (lambda (c) (list (marker-position (car c)) (and (cadr c) (/= (car c) (cadr c)) (marker-position (cadr c))) c)) eemacs-mc--cursors))
        (lambda (a b) (< (car a) (car b)))))
(defun eemacs-mc--copy (cut)
  "Copy (or CUT) what every cursor selects; the lines they are on when none selects anything."
  (let* ((spots (eemacs-mc--spots)) (some (seq-some #'cadr spots))
         (ranges (delete-dups
                  (delq nil (mapcar (lambda (s) (if some (and (cadr s) (cons (min (car s) (cadr s)) (max (car s) (cadr s))))
                                                  (save-excursion (goto-char (car s)) (cons (pos-bol) (min (point-max) (pos-bol 2))))))
                                    spots))))
         (pieces (mapcar (lambda (r) (let ((p (buffer-substring-no-properties (car r) (cdr r)))) (if (or some (string-suffix-p "\n" p)) p (concat p "\n")))) ranges))
         (text (string-join pieces (if some "\n" ""))))
    (setq eemacs--line-kill nil eemacs-mc--pieces (cons text pieces))
    (kill-new text)
    (if (not cut) (setq deactivate-mark nil)
      (unless (eemacs-mc--make (mapcar (lambda (r) `(,(car r) ,(cdr r) . "")) ranges))
        (dolist (r (reverse ranges)) (delete-region (car r) (cdr r))))
      (dolist (c eemacs-mc--cursors) (when (cadr c) (set-marker (cadr c) nil) (setcar (cdr c) nil)))
      (deactivate-mark))))
(defun eemacs-mc--paste (text)
  "TEXT at every cursor; as many lines or pieces as there are cursors: one at each."
  (let* ((spots (eemacs-mc--spots))
         (pieces (if (equal text (car eemacs-mc--pieces)) (cdr eemacs-mc--pieces) (split-string (string-remove-suffix "\n" text) "\n")))
         (apart (and (= (length pieces) (length spots)) pieces)) here
         (each (cl-mapcar #'cons spots (or apart (make-list (length spots) text))))
         (line (lambda (m piece) (and apart (null m) (string-suffix-p "\n" piece)))))   ; (a line goes in as one, above the cursor's)
    (unless (and (not (seq-some (lambda (s) (funcall line (nth 1 (car s)) (cdr s))) each))
                 (eemacs-mc--change (mapcar (pcase-lambda (`((,p ,m ,c) . ,piece)) `((,(min p (or m p)) ,(max p (or m p)) . ,piece) . ,c)) each)))
      (dolist (s (reverse each))
        (pcase-let ((`((,p ,m ,c) . ,piece) s))
          (when m (delete-region (min p m) (max p m)))
          (goto-char (if m (min p m) p))
          (if (funcall line m piece) (save-excursion (forward-line 0) (insert-before-markers piece))
            (insert piece))
          (if (null c) (setq here (copy-marker (point)))
            (set-marker (car c) (point))
            (when (cadr c) (set-marker (cadr c) nil) (setcar (cdr c) nil)))))
      (goto-char here) (set-marker here nil))
    (deactivate-mark)))

(defun eemacs-mc--replay (cmd)
  "Run CMD at each of the other cursors."
  ;; (down the text: what is known of the syntax above a change is still so)
  (setq eemacs-mc--cursors (sort eemacs-mc--cursors #'car-less-than-car))
  (if (or (memq cmd eemacs-mc--motion) (memq cmd eemacs-mc--each-more) (memq cmd '(eemacs-selection-start eemacs-selection-end))
          buffer-read-only (not (nthcdr eemacs--many-changes eemacs-mc--cursors)))
      (eemacs-mc--replay-1 cmd)
    ;; A change for each of thousands: what listens is told once.  Where a parser says what the text means
    ;; (which slash begins a pattern), that is asked first and stays so until they are all made: asked
    ;; again after each, it parses the file for every cursor.
    (let ((means (if (treesit-parser-list) (ignore (syntax-propertize (min (point-max) (1+ (marker-position (car (car (last eemacs-mc--cursors))))))))
                   syntax-propertize-function)))
      (eemacs--at-once (point-min) (point-max)
                       (lambda ()
                         (let ((inhibit-modification-hooks nil) (before-change-functions '(syntax-ppss-flush-cache)) (after-change-functions nil)
                               (syntax-propertize-function means))
                           (eemacs-mc--replay-1 cmd)))))))

(defun eemacs-mc--replay-1 (cmd)
  (let* ((shifted this-command-keys-shift-translated)
         (real-pt (point-marker))
         (real-mk (and (mark t) (copy-marker (mark t))))
         (real-active mark-active))
    (dolist (c eemacs-mc--cursors)
      (goto-char (car c))
      (if (cadr c) (progn (set-marker (mark-marker) (cadr c)) (setq mark-active t))
        (setq mark-active nil))
      (when (and mark-active (or (memq cmd eemacs-mc--motion) (memq cmd eemacs-mc--each-more)) (not shifted)) (setq mark-active nil))
      (condition-case nil
          (let ((deactivate-mark nil) (this-command cmd))
            (eemacs-mc--run cmd shifted))
        (error nil))
      (set-marker (car c) (point))
      (if mark-active
          (setcar (cdr c) (if (cadr c) (set-marker (cadr c) (mark t)) (copy-marker (mark t))))
        (when (cadr c) (set-marker (cadr c) nil))
        (setcar (cdr c) nil)))
    (goto-char real-pt)
    (if real-mk (set-marker (mark-marker) real-mk) (set-marker (mark-marker) nil))
    (setq mark-active real-active)
    (set-marker real-pt nil)
    (when real-mk (set-marker real-mk nil))))

(defun eemacs-mc--post ()
  "After a command: replay it at the other cursors; merge cursors that met."
  (when (and eemacs-mc--cursors (not (minibufferp)))
    (cond
     ((memq this-command '(keyboard-quit undo undo-redo)) nil)
     ((eemacs-mc--each-p this-command)
      (or (eemacs-mc--at-once this-command) (eemacs-mc--replay this-command))
      ;; cursors that ran into each other (or into point) become one
      (let ((seen (make-hash-table)) keep)
        (puthash (point) t seen)
        (dolist (c (reverse eemacs-mc--cursors))
          (let ((p (marker-position (car c))))
            (if (gethash p seen) (set-marker (car c) nil)
              (puthash p t seen) (push c keep))))
        (setq eemacs-mc--cursors keep))))))

(defun eemacs--collapse-on-move ()
  "Plain arrows end a selection (as in every editor), shifted ones extend it."
  (when (and (use-region-p) (or (memq this-command eemacs-mc--motion) (memq this-command eemacs-mc--each-more))
             (not this-command-keys-shift-translated))
    (pcase this-command
      ;; to the selection's own end, not one further from the cursor
      ((or 'right-char 'forward-char) (setq this-command 'eemacs-selection-end))
      ((or 'left-char 'backward-char) (setq this-command 'eemacs-selection-start))
      ;; up from its first line, down from its last
      ((or 'previous-line 'eemacs-row-up) (goto-char (region-beginning)) (deactivate-mark))
      ((or 'next-line 'eemacs-row-down) (goto-char (region-end)) (deactivate-mark))
      (_ (deactivate-mark)))))
(defun eemacs-selection-end () "To the end of the selection, with nothing selected." (interactive)
  (when (use-region-p) (goto-char (region-end))) (deactivate-mark))
(defun eemacs-selection-start () "To the start of the selection, with nothing selected." (interactive)
  (when (use-region-p) (goto-char (region-beginning))) (deactivate-mark))

;; (and so does any other command that moves when Shift isn't held: Emacs's go on
;; selecting when it was not Shift that began it, as after Select All or Select Line)
(advice-add 'handle-shift-selection :before
            (lambda (&rest _)
              (when (and (bound-and-true-p eemacs-beginner) (not (bound-and-true-p eemacs-vim)) mark-active (not this-command-keys-shift-translated))
                (deactivate-mark)))
            '((name . eemacs)))

(provide 'eemacs-cursors)
;;; eemacs-cursors.el ends here
