;;; eemacs-frame-windows.el --- windows by number, their layout, overlays, and following point  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--window-ids (make-hash-table :test 'eq)
  "Window object -> the small integer id the frontends know it by.")
(defvar eemacs--next-window-id 0)

;; The frontends keep the view themselves (pixels, the wheel) and follow
;; point. When a command sets the view (C-v, C-l, `set-window-start'), its
;; window's count goes up, and they show Lisp's window-start.
(defvar eemacs--scroll-count 0)
(defun eemacs--note-scroll (&optional w)
  (set-window-parameter w 'eemacs--scrolled (cl-incf eemacs--scroll-count)))
(dolist (f '(scroll-up scroll-down recenter))
  (advice-add f :after (lambda (&rest _) (eemacs--note-scroll)) '((name . eemacs-scrolled))))
(advice-add 'set-window-start :after
            (lambda (w _pos &optional noforce) (unless noforce (eemacs--note-scroll w)))
            '((name . eemacs-scrolled)))

;; The frontends follow point when it moves.  Going to the line the cursor is
;; already on, with the view wheeled away from it, moves nothing: the view
;; is brought back all the same.
(defun eemacs--show-point (&rest _)
  (let ((w (selected-window)))
    (when (and (eq (window-buffer w) (current-buffer))
               (eql (point) (window-parameter w 'eemacs--seen-point))
               (or (< (point) (window-start w))
                   (>= (point) (eemacs--visible-lines-end (window-start w) (max 1 (window-body-height w))))))
      (recenter))))
(advice-add 'goto-line :after #'eemacs--show-point '((name . eemacs-show-point)))

;; Go to Line takes "12", and "12:5" for its fifth column; anything else is told what a line is
;; (Emacs's prompt: "Please enter a number.")
(defvar eemacs--goto-col nil "The column the line just asked for came with, or nil.")
(defun eemacs--goto-line-read (f &rest args)
  (if (not (bound-and-true-p eemacs-beginner)) (apply f args)
    (let ((s (string-trim (read-string "Goto line: "))))
      (setq eemacs--goto-col nil)
      (cond ((string-match "\\`\\([0-9]+\\)\\(?:[:,. ]+\\([0-9]+\\)\\)?\\'" s)
             (when (match-string 2 s) (setq eemacs--goto-col (string-to-number (match-string 2 s))))
             (list (max 1 (string-to-number (match-string 1 s)))))
            ((string-empty-p s) (user-error "No line given"))
            (t (user-error "A line is a number: 12, or 12:5 for its fifth column"))))))
(advice-add 'goto-line-read-args :around #'eemacs--goto-line-read '((name . eemacs-line-col)))
(advice-add 'goto-line :after
            (lambda (&rest _)
              (when eemacs--goto-col
                (move-to-column (max 0 (1- eemacs--goto-col)))
                (setq eemacs--goto-col nil)))
            '((name . eemacs-line-col)))

(defun eemacs--window-id (w)
  (or (gethash w eemacs--window-ids)
      (puthash w (setq eemacs--next-window-id (1+ eemacs--next-window-id))
               eemacs--window-ids)))

(defun eemacs--forget-dead-windows ()
  (let (dead)
    (maphash (lambda (w _) (unless (window-live-p w) (push w dead))) eemacs--window-ids)
    (dolist (w dead) (remhash w eemacs--window-ids))))

(defun eemacs--layout (tree)
  "`window-tree' TREE as (window ID COLS LINES) / (side-by-side (COLS . LINES)
KIDS...) / (stacked (COLS . LINES) KIDS...): sizes are total columns and
lines, which the frontend keeps the proportions of."
  (if (windowp tree)
      (list 'window (eemacs--window-id tree) (window-total-width tree) (window-total-height tree))
    (let ((e (cadr tree)))
      (cons (if (car tree) 'stacked 'side-by-side)
            (cons (cons (- (nth 2 e) (nth 0 e)) (- (nth 3 e) (nth 1 e)))
                  (mapcar #'eemacs--layout (cddr tree)))))))

;; What the world calls a language or a kind of file, where Emacs has a name of its own for it.
(defconst eemacs--plain-mode-names
  '(("HTML+" . "HTML") ("nXML" . "XML") ("Shell-script" . "Shell Script") ("Elisp" . "Emacs Lisp") ("ObjC" . "Objective-C")
    ("F90" . "Fortran") ("GNUmakefile" . "Makefile") ("BSDmakefile" . "Makefile") ("ReST" . "reStructuredText") ("Bat" . "Batch")
    ("sed" . "Sed") ("Assembler" . "Assembly") ("Visual Basic .NET" . "Visual Basic")))
(defconst eemacs--plain-file-names
  '(("csv" . "CSV") ("tsv" . "TSV") ("psv" . "Table") ("log" . "Log") ("ini" . "INI") ("env" . "Environment") ("svg" . "SVG") ("toml" . "TOML")
    ("properties" . "Properties") ("desktop" . "Desktop Entry"))
  "By a file's ending, where the mode says less than that does.")
(defun eemacs--plain-mode-name (s)
  "S, a mode's name, as a newcomer knows it."
  (or (and (or (member s '("Fundamental" "Plain Text" "nXML")) (string-prefix-p "Conf[" s))
           (cdr (assoc (downcase (or (and buffer-file-name (file-name-extension buffer-file-name)) "")) eemacs--plain-file-names)))
      (cdr (assoc s eemacs--plain-mode-names))
      (and (string-prefix-p "Conf[" s) "Configuration")
      (and (string-prefix-p "SQL[" s) "SQL")
      s))
(defun eemacs--mode-name ()
  (let ((s (eemacs--mode-name-1))) (if (bound-and-true-p eemacs-beginner) (eemacs--plain-mode-name s) s)))
(defun eemacs--mode-name-1 ()
  (let ((s (condition-case nil (format-mode-line mode-name 0) (error ""))))
    (cond ((equal s "")
           (capitalize (replace-regexp-in-string "-mode\\'" "" (symbol-name major-mode))))
          ;; cc-mode and c-ts-mode append their minor states ("C++//l", "C/*la"):
          ;; a newcomer sees the language, as Zed shows it
          ((and (bound-and-true-p eemacs-beginner) (string-match "\\`\\([^/]+\\)/" s))
           (match-string 1 s))
          ;; image-mode's "Image[png]"
          ((and (bound-and-true-p eemacs-beginner) (string-match "\\`Image\\[\\([[:alnum:]]+\\)\\]\\'" s))
           (concat (upcase (match-string 1 s)) " image"))
          (t s))))

(defconst eemacs--overlay-kinds
  '((isearch . current_match) (query-replace . current_match) (lazy-highlight . search) (match . search) (highlight . search)
    (eglot-highlight-symbol-face . occurrence)   ; the other uses of the name under the cursor
    (eemacs-find-scope . scope)                  ; the lines a find-and-replace is kept to
    (eemacs-snippet-field . occurrence)          ; a completion's places still to fill in
    ;; what the language server tags: nothing uses it / it is deprecated
    (eglot-diagnostic-tag-unnecessary-face . unused) (eglot-diagnostic-tag-deprecated-face . deprecated)
    (show-paren-match . paren) (show-paren-match-expression . paren) (show-paren-mismatch . error)
    (compilation-error . error) (compilation-warning . warning))
  "Faces whose overlays the frontends draw, and as what (flymake's
problems travel as diagnostics instead).")

(defun eemacs--overlay-kind (face)
  (cond ((symbolp face) (cdr (assq face eemacs--overlay-kinds)))
        ((consp face) (let (k) (while (and face (not k))
                                 (setq k (and (symbolp (car-safe face)) (cdr (assq (car face) eemacs--overlay-kinds)))
                                       face (cdr-safe face)))
                           k))))

(defun eemacs--name-char-p (c) (and c (memq (char-syntax c) '(?w ?_)) t))
(defun eemacs--whole-name-p (b e)
  "Is B..E a whole name: a name's letters, and none before or after it?"
  (and (< b e) (not (eemacs--name-char-p (char-before b))) (not (eemacs--name-char-p (char-after e)))
       (save-excursion (goto-char b) (skip-syntax-forward "w_" e) (= (point) e))))
(defun eemacs--search-occurrence (text bound name)
  "`search-forward' for TEXT up to BOUND; with NAME, only where it is a whole
name.  What is selected when it is a whole name (a double click, Ctrl+D):
its other uses, never the same letters inside a longer name (\"int\" in
\"point\").  What is marked as an occurrence is what Ctrl+D goes to."
  (let (hit)
    (while (and (not hit) (search-forward text bound t))
      (when (or (not name) (eemacs--whole-name-p (match-beginning 0) (match-end 0))) (setq hit (point))))
    hit))

(defvar eemacs--find-marks nil "(KEY . OVERLAYS): `eemacs--find-marks' as last made, and from what.")
(defun eemacs--find-marks (start end)
  "(BEG END search) for the matches of the running search outside START..END.
Every match in the buffer, for the scroll bar and the minimap: those in
the window are overlays already.  From what isearch counted (\"3 of 127\"),
so it costs no search of its own; of very many, a sample."
  (when (and (bound-and-true-p isearch-mode) (bound-and-true-p isearch-lazy-count)
             (hash-table-p (bound-and-true-p isearch-lazy-count-hash))
             (< 0 (hash-table-count isearch-lazy-count-hash)))
    (let* ((n (hash-table-count isearch-lazy-count-hash))
           (key (list isearch-string n start end (current-buffer) (buffer-chars-modified-tick))))
      (unless (equal key (car eemacs--find-marks))
        (let ((fwd (bound-and-true-p isearch-lazy-highlight-forward))
              (len (if (eemacs--find-pattern-p) 1 (max 1 (length isearch-string))))
              (step (max 1 (/ n 3000))) (i 0) (lo (point-min)) (hi (point-max)) out)
          (maphash (lambda (p _)
                     (when (and (= 0 (% (setq i (1+ i)) step)) (or (< p start) (> p end)))
                       ;; counted at the match's end going forward, at its start going back
                       (let ((b (max lo (if fwd (- p len) p))))
                         (when (< b hi) (push (list b (min hi (+ b len)) 'search) out)))))
                   isearch-lazy-count-hash)
          (setq eemacs--find-marks (cons key out))))
      (cdr eemacs--find-marks))))

(defun eemacs--face-extends-p (face)
  "Does FACE, as a `face' property has it, go on past the end of a line?"
  (seq-some (lambda (f) (and f (symbolp f) (facep f) (eq (face-attribute f :extend nil t) t))) (if (and (consp face) (not (keywordp (car face)))) face (list face))))
(defun eemacs--window-overlays (w)
  "(START END KIND) for overlays the frontends draw in window W's visible part,
and the other cursors of multiple-cursor editing (and their selections)."
  (with-current-buffer (window-buffer w)
    (let* ((start (window-start w))
           (end (save-excursion (goto-char start) (forward-line (+ 10 (window-body-height w))) (point)))
           out)
      (when (and (boundp 'eemacs-mc--cursors) eemacs-mc--cursors)
        (dolist (c eemacs-mc--cursors)
          (let ((p (marker-position (car c))) (m (and (cadr c) (marker-position (cadr c)))))
            (when (and p (<= start p end))
              (push (list p p 'cursor) out)
              (when (and m (/= m p)) (push (list (min p m) (max p m) 'region) out))))))
      ;; the other places what is selected appears, as Zed marks them
      (when (and (bound-and-true-p eemacs-beginner) (eq w (selected-window)) (region-active-p))
        (let ((b (region-beginning)) (e (region-end)))
          (when (and (< 1 (- e b) 200) (not (save-excursion (goto-char b) (search-forward "\n" e t))))
            (let ((text (buffer-substring-no-properties b e)) (case-fold-search nil) (n 0)
                  (name (eemacs--whole-name-p b e)))
              (unless (string-match-p "\\`[ \t]*\\'" text)
                (save-excursion
                  (goto-char start)
                  (while (and (< n 300) (eemacs--search-occurrence text end name))
                    (unless (= (match-beginning 0) b) (push (list (match-beginning 0) (match-end 0) 'occurrence) out))
                    (setq n (1+ n)))))))))
      (when (bound-and-true-p eemacs--typing)   ; what the server tagged when typing began
        (dolist (h (eemacs--held-problems))
          (when (nth 3 h) (push (list (overlay-start (car h)) (overlay-end (car h)) (nth 3 h)) out))))
      ;; a line whose end has a face that extends (a diff's, a block's in Org): its colour goes on to the window's edge
      (save-excursion
        (goto-char start)
        (while (and (< (point) end) (progn (end-of-line) (not (eobp))))
          (when-let* ((f (get-text-property (point) 'face)) ((eemacs--face-extends-p f)))
            (push (list (point) (1+ (point)) 'face f) out))
          (forward-line 1)))
      (dolist (o (overlays-in start end))
        (let* ((f (overlay-get o 'face)) (k (eemacs--overlay-kind f)))
          ;; any other: the frontend draws the ones whose face has a background
          (when (and f (not k) (not (memq f '(hl-line region eemacs-hl-line)))
                     (< (overlay-start o) (overlay-end o)) (or (null (overlay-get o 'window)) (eq (overlay-get o 'window) w))
                     (not (invisible-p (overlay-get o 'invisible))))
            (push (list (overlay-start o) (overlay-end o) 'face f) out))
          (when (and k
                     ;; (while typing: neither what it tags now, nor the uses of a name half typed)
                     (not (and (bound-and-true-p eemacs--typing) (memq k '(unused deprecated occurrence))
                               (or (overlay-get o 'flymake-diagnostic) (overlay-get o 'eglot--overlay)))) (< (overlay-start o) (overlay-end o))
                     (or (null (overlay-get o 'window)) (eq (overlay-get o 'window) w)))
            (push (list (overlay-start o) (overlay-end o) k) out))))
      (if (eq w (selected-window)) (nconc out (eemacs--find-marks start end)) out))))

(defcustom eemacs-bracket-colors nil
  "Give each level of nested brackets its own colour, so a bracket and the
one that closes it match (Settings, Editor).  The frontend colours them;
Lisp says how deep in brackets a window's first line begins."
  :type 'boolean :group 'eemacs)

(defun eemacs--bracket-depth (w)
  "How deep in brackets window W's first line begins, as the syntax table
counts it; nil where brackets are not coloured by level (not code, or a
file too big to read down to there at a key)."
  (and eemacs-bracket-colors
       (with-current-buffer (window-buffer w)
         (and (derived-mode-p 'prog-mode) (< (buffer-size) 4000000)
              (save-excursion (max 0 (car (syntax-ppss (window-start w)))))))))

(defun eemacs--visible-lines-end (start n)
  "Where N shown lines from START end: invisible lines (a fold, a
collapsed magit section) take no row, as on screen."
  (save-excursion
    (goto-char start)
    (while (and (> n 0) (not (eobp)))
      (forward-line 1)
      ;; skip whole invisible lines
      (while (and (not (eobp)) (invisible-p (point)))
        (goto-char (next-single-char-property-change (point) 'invisible))
        (unless (bolp) (forward-line 1)))
      (setq n (1- n)))
    (point)))

;; what a window system says.  At 0 isearch took the frame for a slow terminal
;; and split off a one-line window for every match that wasn't on screen.
(setq baud-rate 19200)

(defun eemacs--follow-point (w)
  "Bring window W's start to point when a command moved point off screen, as
redisplay would.  The frontends scroll by themselves and tell; until they
do, Lisp would go on colouring the lines that were on screen before."
  (with-current-buffer (window-buffer w)
    (let ((p (window-point w)) (seen (window-parameter w 'eemacs--seen-point)))
      (unless (eql p seen)   ; the wheel moves the view away from point: leave that
        (set-window-parameter w 'eemacs--seen-point p)
        (let ((h (max 1 (window-body-height w))) (start (window-start w)))
          (when (or (< p start) (>= p (eemacs--visible-lines-end start h)))
            (set-window-start w (save-excursion
                                  (goto-char p)
                                  (forward-line (- (/ h 2)))
                                  (point))
                              t)))))))

(provide 'eemacs-frame-windows)
;;; eemacs-frame-windows.el ends here
