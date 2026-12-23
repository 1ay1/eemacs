;;; eemacs-frontend.el --- what the frontends draw, asked of Lisp  -*- lexical-binding: t -*-

;; The engine calls `eemacs--frame-state' at each redisplay point (Lisp is
;; about to wait for input, or called `redisplay') and draws its answer.
;; It runs on every keystroke, so it stays small and allocation-light: no
;; text is returned here (buffers are mirrored by change events), only
;; which windows show what, where point is, and the echo/minibuffer lines.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--state-errors nil
  "Frame-state parts that signalled, each reported once in *Messages*.")

(defun eemacs--images-p (&rest _)
  "Does the frontend draw images (the GUI: mayag measures and decodes them)?"
  (condition-case nil
      (progn (image-size '(image :type svg :data "<svg xmlns='http://www.w3.org/2000/svg' width='1' height='1'/>")) t)
    (error nil)))
;; GNU asks `display-graphic-p'; here the terminal frame shows images when
;; the GUI draws it, so packages that check first (image-dired, svg-lib,
;; dashboards) insert their pictures
(advice-add 'display-images-p :before-until #'eemacs--images-p)

(defmacro eemacs--part (part &rest body)
  "BODY, or nil if it signals: one broken PART of the frame state (a menu,
the Settings page, a package's display spec) must never cost the whole
picture.  The error is logged once per PART and message."
  (declare (indent 1))
  `(condition-case err (progn ,@body)
     (error (eemacs--state-error ',part err) nil)))

(defun eemacs--state-error (part err)
  (let ((key (cons part (error-message-string err))))
    (unless (member key eemacs--state-errors)
      (push key eemacs--state-errors)
      (message "eemacs: %s failed: %s" part (cdr key)))))

(defvar eemacs--errors nil
  "Errors commands and clicks signalled, newest first, as \"WHERE: TEXT\".
What a user can cause on purpose (`user-error', the end of the buffer, a
read-only buffer, C-g) isn't one.")

(defconst eemacs--refusals
  '(("\\`Attempt to delete minibuffer or sole ordinary window" . "This is the only pane")
    ("\\`Kill ring is empty" . "Nothing to paste yet")
    ("\\`Unknown terminal type" . "eemacs has one window: split it, or open a new workspace")
    ("not under version control" . "This file isn't in version control"))
  "GNU's errors that only say a command has nothing to do here, and how a
beginner reads them.")
(defun eemacs--refusal (err)
  (and (eq (car err) 'error)
       (let ((text (error-message-string err)))
         (cdr (seq-find (lambda (r) (string-match-p (car r) text)) eemacs--refusals)))))

(defun eemacs--note-error (where err)
  (unless (or (eemacs--refusal err)
              (seq-intersection (get (car err) 'error-conditions)
                                '(user-error quit beginning-of-buffer end-of-buffer beginning-of-line end-of-line
                                  buffer-read-only text-read-only mark-inactive file-supersession)))
    (push (format "%s: %s" where (error-message-string err)) eemacs--errors)
    (when (nthcdr 100 eemacs--errors) (setcdr (nthcdr 99 eemacs--errors) nil))))

(defun eemacs--report-error (err)
  "ERR ended something the frame asked for (a click, a menu item): say so
in one line, and log it."
  (eemacs--note-error "click" err)
  (message "%s" (or (and (bound-and-true-p eemacs-beginner) (eemacs--refusal err))
                    (truncate-string-to-width
                     (replace-regexp-in-string "\n" " " (error-message-string err)) 160 nil nil "…"))))

(add-function :before command-error-function
              (lambda (data &rest _) (eemacs--note-error (or this-command "command") data)))

(defvar eemacs--deferred nil "Functions to run once the open prompt is gone, in order.")
(defun eemacs--run-deferred ()
  "Called by the engine, back in the command loop."
  (when (and eemacs--deferred (not (active-minibuffer-window)))
    (funcall (pop eemacs--deferred))))

(defmacro eemacs--leave-prompt (&rest body)
  "Cancel the open prompt, if any, then run BODY.  `abort-minibuffers'
throws, so whatever followed it in a click's handler never ran: with a
prompt open BODY waits until the command loop is back."
  `(if (not (active-minibuffer-window)) (progn ,@body)
     (setq eemacs--deferred (append eemacs--deferred (list (lambda () ,@body))))
     (abort-minibuffers)))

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

(defun eemacs--mode-name ()
  (let ((s (condition-case nil (format-mode-line mode-name 0) (error ""))))
    (cond ((equal s "")
           (capitalize (replace-regexp-in-string "-mode\\'" "" (symbol-name major-mode))))
          ;; cc-mode and c-ts-mode append their minor states ("C++//l", "C/*la"):
          ;; a newcomer sees the language, as Zed shows it
          ((and (bound-and-true-p eemacs-beginner) (string-match "\\`\\([^/]+\\)/" s))
           (match-string 1 s))
          (t s))))

(defconst eemacs--overlay-kinds
  '((isearch . current_match) (lazy-highlight . search) (match . search) (highlight . search)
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
      (dolist (o (overlays-in start end))
        (let ((k (eemacs--overlay-kind (overlay-get o 'face))))
          (when (and k (< (overlay-start o) (overlay-end o))
                     (or (null (overlay-get o 'window)) (eq (overlay-get o 'window) w)))
            (push (list (overlay-start o) (overlay-end o) k) out))))
      out)))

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

(defun eemacs--fontify-window (w)
  "Run `fontification-functions' on window W's unfontified visible text,
as Emacs's redisplay does (jit-lock fontifies on demand).  When all of it
is fontified this is one property scan."
  (with-current-buffer (window-buffer w)
    (when fontification-functions
      (let* ((start (window-start w))
             (end (eemacs--visible-lines-end start (+ 2 (window-body-height w))))
             (p start))
        (save-excursion
          (save-restriction
            (widen)
            (with-demoted-errors "eemacs fontification: %S"
              (while (and p (< p end))
                (setq p (text-property-any p end 'fontified nil))
                (when p
                  (run-hook-with-args 'fontification-functions p)
                  (let ((n (next-single-property-change p 'fontified nil end)))
                    (setq p (if (and n (> n p)) n (1+ p)))))))))))))

(defun eemacs--display-overlays (start end)
  "The overlays between START and END that change what a window shows, each
as (OVERLAY START END INVISIBLE DISPLAY BEFORE AFTER LINE-PREFIX): the
display cache's key for them (flymake's fringe marks, folds, inlay hints)."
  (let (k)
    (dolist (o (overlays-in start end))
      (let ((v (list (overlay-get o 'invisible) (overlay-get o 'display) (overlay-get o 'before-string)
                     (overlay-get o 'after-string) (overlay-get o 'line-prefix))))
        (when (cl-some #'identity v)
          (push (cl-list* o (overlay-start o) (overlay-end o) v) k))))
    k))

(defun eemacs--display-overlays-same (a b)
  "Whether display-overlay keys A and B are the same overlays with the same
values (`eql': a changed string is a new object, so it recomputes)."
  (and (= (length a) (length b))
       (cl-every (lambda (x y) (and (= (length x) (length y)) (cl-every #'eql x y))) a b)))

(defun eemacs--window-display (w)
  "What window W shows differently from its buffer's text, in its visible
part: a list of (BEG END TEXT FACE).  Invisible text (with an ellipsis
when `buffer-invisibility-spec' asks) is (BEG END \"\" or \"...\"),
a `display' string replaces its text, and overlay before/after-strings
are (POS POS STRING).  Display specs that aren't strings (images, space)
leave the text as it is for now."
  (with-current-buffer (window-buffer w)
    (let* ((start (save-excursion (goto-char (window-start w)) (line-beginning-position)))
           (lines (+ 4 (window-body-height w)))
           (end (save-excursion (goto-char start) (forward-line lines) (point)))
           ;; text properties change only with the modified tick; overlays
           ;; don't touch it, so the ones that could matter are keyed too
           (key (list (current-buffer) (buffer-modified-tick) start lines buffer-invisibility-spec
                      (and (boundp 'line-prefix) line-prefix)))
           (ovs (eemacs--display-overlays start end))
           (cached (window-parameter w 'eemacs--display)))
      (if (and (equal (car cached) key) (eemacs--display-overlays-same (cadr cached) ovs))
          (cddr cached)
        (let ((r (eemacs--window-display-1 w start lines end)))
          (set-window-parameter w 'eemacs--display (cons key (cons ovs r)))
          r)))))

(defun eemacs--display-when (cond)
  "Whether a display spec's (when COND . SPEC) holds.  COND sees a graphic
frame exactly when this frontend draws one (the GUI measures and draws
images; the terminal doesn't), as GNU's redisplay would on that frame:
dashboard asks `display-graphic-p' to pick its image or text banner."
  (let ((graphic (eemacs--images-p)))
    (ignore-errors
      (cl-letf (((symbol-function 'display-graphic-p) (lambda (&optional _) graphic)))
        (eval cond t)))))

(defun eemacs--margin-of (val)
  "If display spec VAL puts something in a margin or fringe, (SIDE KIND
PAYLOAD FACE): SIDE `left'/`right', KIND `margin' (PAYLOAD a string) or
`fringe' (PAYLOAD a bitmap symbol).  Handles lists and vectors of specs
and (when COND . SPEC), as redisplay does."
  (cond ((vectorp val) (cl-some #'eemacs--margin-of (append val nil)))
        ((not (consp val)) nil)
        ((eq (car val) 'when)
         (and (eemacs--display-when (cadr val)) (eemacs--margin-of (cddr val))))
        ((memq (car val) '(left-fringe right-fringe))
         (list (if (eq (car val) 'left-fringe) 'left 'right) 'fringe (nth 1 val) (nth 2 val)))
        ((and (consp (car val)) (eq (caar val) 'margin))
         (let ((side (cadr (car val))) (s (cadr val)))
           (and (memq side '(left-margin right-margin)) (stringp s)
                (list (if (eq side 'left-margin) 'left 'right) 'margin (substring-no-properties s)
                      (get-text-property 0 'face s)))))
        ;; a list of specs
        ((consp (car val)) (cl-some #'eemacs--margin-of val))))

(defun eemacs--image-of (val)
  "If display spec VAL shows an image, its description for the frontend:
(KEY TYPE FILE DATA WIDTH HEIGHT MAX-WIDTH MAX-HEIGHT SCALE), KEY an
equal-hash naming the picture.  Lists and vectors of specs are searched."
  (cond ((vectorp val) (cl-some #'eemacs--image-of (append val nil)))
        ((not (consp val)) nil)
        ((eq (car val) 'image)
         (let* ((p (cdr val))
                (file (plist-get p :file))
                (file (and (stringp file) (or (ignore-errors (image-search-load-path file)) (expand-file-name file))))
                (data (plist-get p :data))
                (num (lambda (k) (let ((v (plist-get p k))) (if (numberp v) v (if (consp v) (car v) 0))))))
           (when (or (stringp data) (stringp file))
             (list (sxhash-equal (list file data (plist-get p :width) (plist-get p :height) (plist-get p :max-width)
                                       (plist-get p :max-height) (plist-get p :scale)))
                   (symbol-name (or (plist-get p :type) 'nil))
                   file (and (stringp data) data)
                   (funcall num :width) (funcall num :height) (funcall num :max-width) (funcall num :max-height)
                   (let ((s (plist-get p :scale))) (if (numberp s) (float s) 1.0))))))
        ((consp (car val)) (cl-some #'eemacs--image-of val))))

(defvar eemacs--space-width nil
  "The text area's width in columns for `right'/`center' in pixel specs
(bound per window; nil: the selected window's body width).")

(defun eemacs--pixel-spec (v)
  "A pixel specification (Elisp manual, Pixel Specification) in columns:
N, (N) pixels, `left'/`center'/`right'/`text' and the margin/fringe/
scroll-bar symbols, (+ ...) (- ...) (* ...) of those, (NUM . EXPR) for
NUM times EXPR, and an image spec for its width.  nil if not one."
  (let ((cw (float (max 1 (frame-char-width))))
        (width (or eemacs--space-width (window-body-width))))
    (cond ((numberp v) v)
          ((and (consp v) (numberp (car v)) (null (cdr v))) (/ (car v) cw))
          ((memq v '(left text left-margin left-fringe)) 0)
          ((eq v 'center) (/ width 2.0))
          ((memq v '(right right-margin right-fringe scroll-bar)) width)
          ((and (consp v) (memq (car v) '(+ - *)))
           (let ((args (mapcar #'eemacs--pixel-spec (cdr v))))
             (and (not (memq nil args)) args (apply (car v) args))))
          ;; an image: its width, in columns as `image-size' gives it
          ((and (consp v) (eq (car v) 'image))
           (car-safe (ignore-errors (image-size v))))
          ;; (NUM . EXPR): NUM times EXPR, as in (- center (0.5 . IMAGE))
          ((and (consp v) (numberp (car v)))
           (let ((e (eemacs--pixel-spec (cdr v)))) (and e (* (car v) e))))
          ((and (symbolp v) v (boundp v) (numberp (symbol-value v))) (symbol-value v))
          (t nil))))

(defun eemacs--space-cols (val col)
  "If display spec VAL is a stretch of space, the columns it takes when it
starts at text-area column COL; else nil."
  (cond ((vectorp val) (cl-some (lambda (v) (eemacs--space-cols v col)) (append val nil)))
        ((not (consp val)) nil)
        ((eq (car val) 'when)
         (and (eemacs--display-when (cadr val)) (eemacs--space-cols (cddr val) col)))
        ((eq (car val) 'space)
         (let* ((p (cdr val))
                (wd (eemacs--pixel-spec (plist-get p :width)))
                (al (eemacs--pixel-spec (plist-get p :align-to)))
                (rel (plist-get p :relative-width)))
           (max 0 (round (cond (wd wd)
                               (al (- al col))
                               ((numberp rel) rel)
                               (t 1))))))
        ((consp (car val)) (cl-some (lambda (v) (eemacs--space-cols v col)) val))))

(defun eemacs--space-of (val pos)
  "If display spec VAL is a stretch of space, (space :width N) or
(space :align-to COL), the columns it takes when it starts at POS (its
text then shows as that many spaces); else nil.  :align-to counts from
the text area's left edge, so a line prefix counts."
  (and (consp val)
       (eemacs--space-cols val (+ (save-excursion (goto-char pos) (current-column))
                                  (eemacs--prefix-width pos)))))

(defun eemacs--render-line (s width)
  "Line string S as a text terminal shows it WIDTH columns wide: stretches
of space (`display' (space ...)) become that many spaces with their face,
and a face with :extend at the end fills to the edge."
  (let ((eemacs--space-width width) (out nil) (col 0) (i 0) (n (length s)))
    (while (< i n)
      (let* ((j (or (next-single-property-change i 'display s) n))
             (d (get-text-property i 'display s))
             (sp (and d (eemacs--space-cols d col))))
        (if sp
            (let ((blank (make-string sp ?\s)))
              (set-text-properties 0 sp (let ((pl (copy-sequence (text-properties-at i s))))
                                          (cl-remf pl 'display) pl)
                                   blank)
              (push blank out)
              (setq col (+ col sp)))
          (let ((chunk (substring s i j)))
            (push chunk out)
            (setq col (+ col (string-width chunk)))))
        (setq i j)))
    (let* ((line (apply #'concat (nreverse out)))
           (f (and (> (length line) 0) (get-text-property (1- (length line)) 'face line))))
      (if (and f (< col width)
               (cl-some (lambda (x) (and (symbolp x) (facep x) (face-attribute x :extend nil t)))
                        (if (listp f) f (list f))))
          (concat line (propertize (make-string (- width col) ?\s) 'face f))
        line))))

(defun eemacs--prefix-width (pos)
  "Columns the line prefix of POS's line takes (string prefixes only)."
  (save-excursion
    (goto-char pos)
    (let ((pf (or (get-char-property (line-beginning-position) 'line-prefix)
                  (and (boundp 'line-prefix) line-prefix))))
      (if (stringp pf) (string-width pf) 0))))

(defun eemacs--prefix-text (pfx pos)
  "A `line-prefix' / `wrap-prefix' value as (TEXT FACE), or nil."
  (cond ((and (stringp pfx) (> (length pfx) 0))
         (let ((sp (eemacs--space-of (get-text-property 0 'display pfx) pos)))
           (list (if sp (make-string sp ?\s) (substring-no-properties pfx)) (get-text-property 0 'face pfx))))
        ((consp pfx)
         (let ((sp (eemacs--space-of pfx pos)))
           (and sp (> sp 0) (list (make-string sp ?\s) nil))))))

(defun eemacs--window-display-1 (w start lines end)
  (ignore w)
  (progn
    (let* (out (imgs (eemacs--images-p)))   ; a terminal shows an image's text instead
      (save-restriction
        (widen)
        ;; invisible text: a fold reaches past `end' as far as it goes
        (let ((p start))
          (while (and p (< p end))
            (let ((inv (invisible-p p)))
              (if (not inv)
                  (setq p (next-single-char-property-change p 'invisible nil end))
                (let ((q p))
                  (while (and (< q (point-max)) (invisible-p q))
                    (setq q (next-single-char-property-change q 'invisible)))
                  (push (list p q (if (eq inv t) "" "...") nil) out)
                  ;; a fold of whole lines extends the window's text below
                  (setq end (save-excursion (goto-char q) (forward-line lines) (point)))
                  (setq p q))))))
        ;; line-prefix (org-indent-mode, adaptive prefixes): before each line,
        ;; ahead of the line's own before-strings
        (let ((p start) (dflt (and (boundp 'line-prefix) line-prefix)))
          (while (< p end)
            (unless (invisible-p p)
              (let ((pf (eemacs--prefix-text (or (get-char-property p 'line-prefix) dflt) p)))
                (when pf (push (list p p (car pf) (cadr pf)) out))))
            (setq p (save-excursion (goto-char p) (forward-line 1) (if (eobp) end (point))))))
        ;; display strings
        (let ((p start))
          (while (and p (< p end))
            (let ((d (get-char-property p 'display)))
              (cond
               ((stringp d)
                (let ((q (next-single-char-property-change p 'display nil end)))
                  (unless (invisible-p p)
                    (push (list p q (substring-no-properties d) (get-text-property 0 'face d)) out))
                  (setq p q)))
               ;; an image (insert-image, put-image, svg.el): drawn in place of its text
               ((and d imgs (eemacs--image-of d))
                (let ((q (next-single-char-property-change p 'display nil end)))
                  (unless (invisible-p p)
                    (push (list p q "" nil nil (eemacs--image-of d)) out))
                  (setq p q)))
               ;; a margin or fringe spec on buffer text: shown there instead of the text
               ((and d (eemacs--margin-of d))
                (let ((q (next-single-char-property-change p 'display nil end)))
                  (unless (invisible-p p)
                    (push (list p q "" nil (eemacs--margin-of d)) out))
                  (setq p q)))
               ;; a stretch of space (:width / :align-to): columns of blank
               ((and d (eemacs--space-of d p))
                (let ((q (next-single-char-property-change p 'display nil end)))
                  (unless (invisible-p p)
                    (push (list p q (make-string (eemacs--space-of d p) ?\s) nil) out))
                  (setq p q)))
               (t (setq p (next-single-char-property-change p 'display nil end)))))))
        ;; overlay strings: after-strings of overlays ending at a position come
        ;; before the before-strings of overlays starting there
        (let (ins)
          (dolist (o (overlays-in start end))
            (let ((a (overlay-get o 'after-string)) (b (overlay-get o 'before-string)))
              ;; as redisplay: strings of overlays inside invisible text (a
              ;; collapsed magit section, a fold) aren't shown
              (when (and (stringp a) (> (length a) 0) (<= start (overlay-end o) end)
                         (not (and (< (overlay-end o) (point-max)) (invisible-p (overlay-end o)))))
                (push (list (overlay-end o) 0 a) ins))
              (when (and (stringp b) (> (length b) 0) (<= start (overlay-start o) end)
                         (not (and (< (overlay-start o) (point-max)) (invisible-p (overlay-start o)))))
                (push (list (overlay-start o) 1 b) ins))))
          (setq ins (sort ins (lambda (x y) (if (= (car x) (car y)) (< (cadr x) (cadr y)) (< (car x) (car y))))))
          (dolist (i ins)
            (let* ((s (nth 2 i))
                   (m (eemacs--margin-of (get-text-property 0 'display s)))
                   (img (and (not m) imgs (eemacs--image-of (get-text-property 0 'display s)))))
              ;; flymake / diff-hl / git-gutter: a string shown in a margin or
              ;; fringe, not in the text; an image string (put-image): the image
              (push (cond (m (list (car i) (car i) "" nil m))
                          (img (list (car i) (car i) "" nil nil img))
                          (t (list (car i) (car i) (substring-no-properties (replace-regexp-in-string "\n.*" "" s))
                                   (get-text-property 0 'face s))))
                    out)))))
      (nreverse out))))

(defvar eemacs--stock-mode-line (default-value 'mode-line-format)
  "`mode-line-format' as Emacs ships it, before init.el: while a window's
format is this, the frontends draw their native status bar.")
(defvar eemacs--stock-mode-line-copy (copy-tree eemacs--stock-mode-line)
  "A copy of it: packages edit the shared list in place (evil splices its
state tag in with `setcdr'), which leaves it `eq' but no longer stock.")

(defun eemacs--stock-mode-line-p (ml)
  "Whether ML is the mode line as Emacs ships it, unedited."
  (and (eq ml eemacs--stock-mode-line) (equal ml eemacs--stock-mode-line-copy)))

(defun eemacs--format-lines (w)
  "(MODE-LINE HEADER-LINE TAB-LINE) of window W, each a string as
`format-mode-line' makes it, `none' for a nil format, or nil when the
frontend's own line stands in (the stock mode line, no header line)."
  (with-current-buffer (window-buffer w)
    (let ((ml mode-line-format) (hl header-line-format))
      (list (cond ((null ml) 'none)
                  ((eemacs--stock-mode-line-p ml) nil)
                  (t (with-demoted-errors "mode line: %S" (format-mode-line ml nil w))))
            (and hl (with-demoted-errors "header line: %S" (format-mode-line hl 'header-line w)))
            (and tab-line-format
                 ;; tab-line-mode's own format: the frontend's native tabs stand in
                 (not (equal tab-line-format '(:eval (tab-line-format))))
                 (with-demoted-errors "tab line: %S" (format-mode-line tab-line-format 'tab-line w)))))))

(defun eemacs--window-by-id (id)
  (let (found)
    (maphash (lambda (w i) (when (and (eql i id) (window-live-p w)) (setq found w))) eemacs--window-ids)
    found))

(defun eemacs-format-line-click (id area charpos &optional button)
  "A click on window ID's mode line or header line (AREA `mode-line' or
`header-line') at CHARPOS of its formatted string: run what the string's
`local-map' (or `keymap') binds to [AREA BUTTON], with a mouse event whose
position names the window, the area and the string, as Emacs would."
  (let ((w (eemacs--window-by-id id)) (button (or button 'mouse-1)))
    (when w
      (let* ((s (with-selected-window w
                  (format-mode-line (pcase area ('header-line header-line-format) ('tab-line tab-line-format)
                                      (_ mode-line-format))
                                    (and (memq area '(header-line tab-line)) area) w)))
             (map (and (< charpos (length s))
                       (or (get-text-property charpos 'local-map s) (get-text-property charpos 'keymap s))))
             (down (intern (concat "down-" (symbol-name button))))
             (cmd (and (keymapp map) (or (lookup-key map (vector area button))
                                         ;; tab-line, and many packages, bind the press
                                         (prog1 (lookup-key map (vector area down)) (setq button down)))))
             (posn (list w area '(0 . 0) 0 (cons s charpos) nil '(0 . 0) nil '(0 . 0) '(0 . 0)))
             (ev (list button posn)))
        (when (and cmd (commandp cmd))
          (let ((last-input-event ev) (last-command-event ev))
            (call-interactively cmd nil (vector ev)))
          t)))))

(defun eemacs--child-anchor (left top)
  "The ordinary window whose text area holds the parent-frame cell (LEFT .
TOP), as (WINDOW-ID DX DY): the cell's offset from that text area's
corner.  The frontend lays windows out in pixels its own way, so it places
the child frame relative to that window's text, where Lisp meant it."
  (let (best)
    (dolist (w (window-list nil 'never))
      (let ((e (window-inside-edges w)))
        ;; the popup's top-left cell, or the line above it (popups open below point)
        (when (and (<= (nth 0 e) left) (< left (max (1+ (nth 0 e)) (nth 2 e)))
                   (<= (nth 1 e) (max 0 (1- top))) (< (max 0 (1- top)) (nth 3 e)))
          (setq best (list (eemacs--window-id w) (- left (nth 0 e)) (- top (nth 1 e)))))))
    (or best
        (let ((e (window-inside-edges (frame-first-window))))
          (list (eemacs--window-id (frame-first-window)) (- left (nth 0 e)) (- top (nth 1 e)))))))

(defun eemacs--child-frames ()
  "Visible child frames of the selected frame, drawn over it: a list of
(ID LEFT TOP WIDTH HEIGHT WINDOW BORDER ANCHOR) in the parent's
columns/lines, WINDOW the child's root window (drawn like any window: its
buffer, point, faces), ANCHOR `eemacs--child-anchor'."
  (let ((root (selected-frame)) out)
    (while (frame-parent root) (setq root (frame-parent root)))
    (dolist (f (frame-list))
      (when (and (frame-parent f) (frame-live-p f) (eq (frame-visible-p f) t)
                 (eq (frame-parent f) root))
        (let ((pos (frame-position f)) (w (frame-root-window f)))
          (push (list (eemacs--window-id w) (car pos) (cdr pos) (frame-width f) (frame-height f) w
                      (let ((b (frame-parameter f 'child-frame-border-width))) (if (natnump b) b 1))
                      (with-selected-frame root (eemacs--child-anchor (car pos) (cdr pos))))
                out))))
    (nreverse out)))

(defun eemacs--window-hover (w)
  "Hover regions in window W's visible part: (BEG END MOUSE-FACE HELP) for
text with a `mouse-face' or a string `help-echo' (as char properties, so
overlays count).  MOUSE-FACE is the face value (`highlight' by default);
HELP a string or nil.  Cached like `eemacs--window-display'."
  (with-current-buffer (window-buffer w)
    (let* ((start (window-start w))
           (end (save-excursion (goto-char start) (forward-line (+ 4 (window-body-height w))) (point)))
           (key (list (current-buffer) (buffer-modified-tick) start end))
           (cached (window-parameter w 'eemacs--hover))
           (ovs (overlays-in start end)))
      (if (and (equal (car cached) key)
               (not (cl-some (lambda (o) (or (overlay-get o 'mouse-face) (overlay-get o 'help-echo))) ovs)))
          (cdr cached)
        (let ((p start) out)
          (while (< p end)
            (let* ((mf (get-char-property p 'mouse-face))
                   (he (get-char-property p 'help-echo))
                   (q (min (next-single-char-property-change p 'mouse-face nil end)
                           (next-single-char-property-change p 'help-echo nil end))))
              (when (or mf (stringp he))
                ;; one region per run of the same mouse-face (as redisplay highlights)
                (if (and out (eq (nth 2 (car out)) mf) (equal (nth 3 (car out)) (and (stringp he) he))
                         (= (nth 1 (car out)) p))
                    (setcar (cdr (car out)) q)
                  (push (list p q mf (and (stringp he) (substring-no-properties he))) out)))
              (setq p (if (> q p) q (1+ p)))))
          (setq out (nreverse out))
          (set-window-parameter w 'eemacs--hover (cons key out))
          out)))))

;;; Menus from keymaps.  A menu is a keymap, as Emacs builds them
;;; (`context-menu-map', `easy-menu-define', [menu-bar]); the frontends draw
;;; its items natively and send back the index chosen.

(defvar eemacs--menu nil
  "The open menu: (KEYMAP EVENT ITEMS), ITEMS a vector of (BINDING . DEF).")

(defun eemacs--menu-items (map)
  "MAP's visible items in order: a list of (KIND LABEL KEYS ENABLED CHECK DEF KEY),
KIND `item', `submenu' or `separator'; CHECK nil, `on', `off', `radio-on',
`radio-off'; KEY its event, as a command chosen from a menu finds it in
`last-command-event'."
  (let (out)
    (map-keymap
     (lambda (k b)
       (let (label def props)
         (cond ((and (consp b) (eq (car b) 'menu-item))
                (setq label (nth 1 b) def (nth 2 b) props (nthcdr 3 b))
                (when (and props (not (keywordp (car props)))) (setq props (cdr props))))   ; (menu-item NAME DEF CACHE . PROPS)
               ((and (consp b) (stringp (car b)))
                (setq label (car b) def (cdr b))
                (when (and (consp def) (stringp (car def))) (setq def (cdr def)))))   ; ("NAME" "HELP" . DEF)
         (when (stringp label)
           (let ((visible (if (plist-member props :visible) (ignore-errors (eval (plist-get props :visible) t)) t)))
             (when (and visible
                        ;; eemacs is one frame: it can't open another
                        (not (memq def '(make-frame-command make-frame-on-display make-frame-on-monitor))))
               (if (string-prefix-p "--" label)
                   (push (list 'separator "" "" nil nil nil) out)
                 (let* ((enabled (if (plist-member props :enable) (ignore-errors (eval (plist-get props :enable) t)) t))
                        (button (plist-get props :button))
                        (on (and button (ignore-errors (eval (cdr button) t))))
                        (check (pcase (car-safe button)
                                 (:toggle (if on 'on 'off)) (:radio (if on 'radio-on 'radio-off))))
                        (sub (or (keymapp def) (and (symbolp def) (boundp def) (keymapp (symbol-value def)))))
                        (keys (or (let ((k (plist-get props :keys))) (and (stringp k) k))
                                  (and (symbolp def) (not sub) (commandp def)
                                       (let ((k (if (fboundp 'eemacs-complete--key-for)
                                                    (eemacs-complete--key-for def)
                                                  (where-is-internal def nil t))))
                                         (and k (key-description k))))
                                  "")))
                   (push (list (if sub 'submenu 'item) (substring-no-properties label) keys (and enabled t) check
                               (if (and sub (symbolp def) (not (keymapp def))) (symbol-value def) def) k)
                         out))))))))
     map)
    (nreverse out)))

(defun eemacs-context-menu (id line col)
  "Right-click in window ID at LINE, COL: with `context-menu-mode', open the
menu `context-menu-map' builds for that position (`context-menu-functions'),
for the frontend to draw.  Point moves there first, as mouse-3 does."
  (eemacs-click id line col)
  (let ((w (eemacs--window id)))
    (when (and w (bound-and-true-p context-menu-mode))
      (let* ((pos (with-current-buffer (window-buffer w)
                    (save-excursion (goto-char (point-min)) (forward-line line) (move-to-column col) (point))))
             (ev (list 'mouse-3 (eemacs--posn w pos line col)))
             (map (with-selected-window w (context-menu-map ev))))
        (when (keymapp map)
          (setq eemacs--menu (list map ev (vconcat (eemacs--menu-items map)))))))))

(defun eemacs--menu-state ()
  "(CONTEXT-MENU-MODE ITEMS EXTRAS): ITEMS of the open menu (KIND LABEL KEYS
ENABLED CHECK), or nil; EXTRAS the menu-bar menus Lisp adds beyond Emacs's
stock ones, as (KEY LABEL)."
  (list (and (bound-and-true-p context-menu-mode) t)
        (and eemacs--menu
             (mapcar (lambda (it) (seq-take it 5)) (nth 2 eemacs--menu)))
        (eemacs--menu-bar-extras)))

(defconst eemacs--stock-menu-bar '(file edit options buffer tools help-menu mouse-1)
  "Menu-bar keys the frontends draw themselves (Emacs's stock menus).")
(defvar eemacs--menu-bar-cache nil)

(defconst eemacs--beginner-menu-labels
  '(("Flymake") ("Eglot" . "Code") ("Yasnippet" . "Snippets") ("YASnippet" . "Snippets")
    ("Abbrev") ("Outline") ("Hide/Show") ("Hs"))
  "Beginner mode's names for menus that name Emacs's machinery: nil hides
the menu (flymake's problems are in Go and View already).")

(defun eemacs--menu-bar-extras ()
  "Menu-bar menus beyond the stock ones (a major mode's, a minor mode's,
`easy-menu-define' in init.el), as (KEY LABEL), in menu-bar order, for
the ordinary selected window (the minibuffer's own menus never show).
Cached on the active keymaps: `menu-bar-keymap' is too dear per keystroke."
  (let* ((w (if (minibufferp (window-buffer (selected-window)))
                (or (minibuffer-selected-window) (frame-first-window))
              (selected-window)))
         (all (if (eq w (selected-window)) (eemacs--menu-bar-extras-1)
                (with-selected-window w (eemacs--menu-bar-extras-1)))))
    (if (not (bound-and-true-p eemacs-beginner)) all
      (delq nil (mapcar (lambda (it)
                          (let ((rename (assoc (cadr it) eemacs--beginner-menu-labels)))
                            (cond ((not rename) it)
                                  ((cdr rename) (list (car it) (cdr rename))))))
                        all)))))

(defun eemacs--menu-bar-extras-1 ()
  (let* ((g (lookup-key global-map [menu-bar]))
         (l (and (current-local-map) (lookup-key (current-local-map) [menu-bar])))
         (key (list (current-local-map) (current-minor-mode-maps)
                    (and (keymapp g) (length g)) (and (keymapp l) (length l)))))
    (if (and eemacs--menu-bar-cache (equal (car eemacs--menu-bar-cache) key))
        (cdr eemacs--menu-bar-cache)
      (let (out)
        (map-keymap (lambda (k b)
                      (unless (memq k eemacs--stock-menu-bar)
                        (let ((label (cond ((and (consp b) (eq (car b) 'menu-item)) (nth 1 b))
                                           ((and (consp b) (stringp (car b))) (car b)))))
                          (when (and (stringp label) (not (string-prefix-p "--" label)))
                            (push (list k (substring-no-properties label)) out)))))
                    (menu-bar-keymap))
        (setq out (nreverse out))
        (setq eemacs--menu-bar-cache (cons key out))
        out))))

(defun eemacs-menu-bar-open (key)
  "Open the menu-bar menu KEY (from `menu-bar-keymap') for the frontend."
  (run-hooks 'menu-bar-update-hook)   ; the Buffers menu lists the buffers there are now
  (let ((map (lookup-key (menu-bar-keymap) (vector key))))
    (when (and (symbolp map) (boundp map) (keymapp (symbol-value map))) (setq map (symbol-value map)))
    (setq eemacs--menu (and (keymapp map) (list map nil (vconcat (eemacs--menu-items map)))))))

(defun eemacs-menu-close () (setq eemacs--menu nil))

(defun eemacs-menu-choose (n)
  "Choose item N of the open menu: a submenu opens in its place; a command
runs with the event that opened the menu (`xref-find-definitions-at-mouse'
reads it)."
  (let* ((items (nth 2 eemacs--menu)) (ev (nth 1 eemacs--menu))
         (it (and items (< -1 n (length items)) (aref items n))))
    (cond ((null it) (setq eemacs--menu nil))
          ((not (nth 3 it)) nil)                          ; disabled: stays open
          ((eq (car it) 'submenu)
           (setq eemacs--menu (list (nth 5 it) ev (vconcat (eemacs--menu-items (nth 5 it))))))
          (t
           (setq eemacs--menu nil)
           (let ((def (nth 5 it)) (in (or ev (nth 6 it))))
             (when (commandp def)
               (let ((last-input-event in) (last-command-event in) (this-command def))
                 (call-interactively def nil (and ev (vector ev))))))))))

;;; Settings from Customize.  The Settings page's Packages tab shows one
;;; Customize group's options as Lisp defines them (defcustom :type), and
;;; sets them with `customize-set-variable', so :set functions run.

(defvar eemacs--custom-group nil "The group the Settings page shows (nil: the first offered).")
(defvar eemacs--custom-tick 0 "Bumped whenever the page's content may have changed.")
(defvar eemacs--custom-reported -1 "The tick last sent to the frontend.")
(defvar eemacs--custom-page nil)

(defconst eemacs--custom-common-groups
  '(editing-basics fill indent killing paren-showing whitespace display-line-numbers
    isearch completion eglot flymake eldoc project vc dired tab-line which-key org)
  "Groups the Packages tab offers when they are loaded (after the major mode's).")

(defun eemacs--custom-has-vars (g)
  (cl-some (lambda (m) (and (eq (cadr m) 'custom-variable) (boundp (car m)))) (get g 'custom-group)))

(defun eemacs--custom-groups ()
  "Groups the Packages tab offers, most relevant first: the major mode of the
file being edited, then the modes active in it, then the common ones."
  (let* ((buf (or (seq-find #'buffer-file-name (buffer-list)) (window-buffer (selected-window))))
         (mode (buffer-local-value 'major-mode buf))
         (mg (intern (string-remove-suffix "-mode" (symbol-name mode))))
         (active (seq-filter (lambda (g) (let ((m (intern (format "%s-mode" g))))
                                           (and (boundp m) (buffer-local-value m buf))))
                             eemacs--custom-common-groups)))
    (seq-filter #'eemacs--custom-has-vars
                (delete-dups (append (list mg) active (copy-sequence eemacs--custom-common-groups))))))

(defun eemacs--custom-title (sym)
  "SYM as Customize titles it: dashes to spaces, words capitalized."
  (let ((s (capitalize (replace-regexp-in-string "-" " " (symbol-name sym)))))
    (replace-regexp-in-string " P\\'" "?" s)))

(defun eemacs--custom-choices (type)
  "For a `choice'/`radio' TYPE of constants: ((LABEL . VALUE) ...), else nil."
  (when (memq (car-safe type) '(choice radio))
    (let (out ok)
      (setq ok t)
      (dolist (a (cdr type))
        (cond ((keywordp a))                                     ; a :tag of the choice itself
              ((and (consp a) (memq (car a) '(const function-item variable-item)))
               (let* ((args (cdr a)) tag)
                 (while (keywordp (car args))
                   (when (eq (car args) :tag) (setq tag (cadr args)))
                   (setq args (cddr args)))
                 (push (cons (or tag (format "%s" (car args))) (car args)) out)))
              ((symbolp a) nil)                                  ; a stray keyword's value
              (t (setq ok nil))))
      (and ok out (<= (length out) 6) (nreverse out)))))

(defun eemacs--custom-item (sym)
  "(SYM TITLE DOC KIND OPTIONS VALUE-INDEX VALUE-TEXT CHANGED LISP)."
  (let* ((type (get sym 'custom-type))
         (val (default-value sym))
         (doc (let ((d (ignore-errors (documentation-property sym 'variable-documentation t))))
                (if (stringp d) (car (split-string d "\n")) "")))
         (std (get sym 'standard-value))
         (changed (and std (not (equal val (ignore-errors (eval (car std) t))))))
         (choices (eemacs--custom-choices type))
         (kind (cond ((eq type 'boolean) 'switch) (choices 'choice) (t 'other)))
         (idx (pcase kind
                ('switch (if val 1 0))
                ('choice (or (cl-position val choices :key #'cdr :test #'equal) -1))
                (_ 0))))
    (list sym (eemacs--custom-title sym) doc kind (mapcar #'car choices) idx
          (let ((print-length 4) (print-level 2)) (truncate-string-to-width (format "%S" val) 40 nil nil "…"))
          changed (let ((print-length nil) (print-level nil)) (prin1-to-string (custom-quote val))))))

(defun eemacs--custom-compute ()
  (let* ((groups (eemacs--custom-groups))
         (g (if (memq eemacs--custom-group groups) eemacs--custom-group (car groups)))
         (items nil) (n 0))
    (when g
      (dolist (m (get g 'custom-group))
        (when (and (eq (cadr m) 'custom-variable) (boundp (car m)) (< n 48))
          (push (eemacs--custom-item (car m)) items)
          (setq n (1+ n)))))
    (list (mapcar (lambda (x) (list x (eemacs--custom-title x))) groups) g (nreverse items))))

(defun eemacs--custom-state ()
  "(TICK PAGE-OR-NIL): the page only when it changed since last reported."
  (if (= eemacs--custom-reported eemacs--custom-tick)
      (list eemacs--custom-tick nil)
    (setq eemacs--custom-reported eemacs--custom-tick
          eemacs--custom-page (eemacs--custom-compute))
    (list eemacs--custom-tick eemacs--custom-page)))

(defun eemacs-custom-page (&optional group)
  "Show GROUP's options on the Settings page (nil: recompute the current one)."
  (when group (setq eemacs--custom-group group))
  (setq eemacs--custom-tick (1+ eemacs--custom-tick)))

(defun eemacs-custom-set (sym n)
  "From the Settings page: a switch flips SYM; a choice sets option N."
  (let* ((type (get sym 'custom-type)) (choices (eemacs--custom-choices type)))
    (cond ((eq type 'boolean) (customize-set-variable sym (not (default-value sym))))
          ((and choices (< -1 n (length choices))) (customize-set-variable sym (cdr (nth n choices))))
          (t (customize-variable sym)))
    (eemacs-custom-page)))

;;; The minibuffer as another completion UI draws it (vertico, icomplete,
;;; fido...): the buffer text with its overlay strings composed in, split
;;; into lines, faces kept.  Sent only while such a UI is showing.

(defun eemacs--minibuffer-shown-in (mini)
  "Where the minibuffer MINI's content shows instead of its own window: the
id of a visible child frame's window displaying its buffer (vertico-posframe,
ivy-posframe), `hidden' when its window scrolls it out of sight (`window-vscroll',
the same packages' trick), else nil."
  (let ((b (window-buffer mini)))
    (or (cl-some (lambda (f)
                   (and (frame-parent f) (frame-visible-p f)
                        (let ((w (frame-root-window f)))
                          (and (eq (window-buffer w) b) (eemacs--window-id w)))))
                 (frame-list))
        (and (> (window-vscroll mini) 0) 'hidden))))

(defun eemacs--minibuffer-lines ()
  "nil, or (LINES CURSOR-LINE CURSOR-COL) for the active minibuffer when
overlay strings (a completion UI's candidates) are in it: LINES are
propertized strings, as the window would show them."
  (let ((mini (active-minibuffer-window)))
    (when mini
      (with-current-buffer (window-buffer mini)
        (unless (bound-and-true-p eemacs-complete--active)
          (let ((ins nil))
            (dolist (o (overlays-in (point-min) (1+ (point-max))))
              (let ((a (overlay-get o 'after-string)) (b (overlay-get o 'before-string)))
                (when (and (stringp a) (> (length a) 0)) (push (list (min (overlay-end o) (point-max)) 1 a) ins))
                (when (and (stringp b) (> (length b) 0)) (push (list (max (overlay-start o) (point-min)) 0 b) ins))))
            (when ins
              (setq ins (sort ins (lambda (x y) (if (= (car x) (car y)) (< (cadr x) (cadr y)) (< (car x) (car y))))))
              (let ((parts nil) (p (point-min)) (cursor nil) (len 0))
                (dolist (i ins)
                  (let ((chunk (buffer-substring p (car i))))
                    (push chunk parts) (setq len (+ len (length chunk)))
                    (when (and (not cursor) (<= (point) (car i))) (setq cursor (- len (- (car i) (point)))))
                    (push (nth 2 i) parts) (setq len (+ len (length (nth 2 i))))
                    (setq p (car i))))
                (let ((tail (buffer-substring p (point-max))))
                  (unless cursor (setq cursor (+ len (- (point) p))))
                  (push tail parts))
                (let* ((all (apply #'concat (nreverse parts)))
                       (before (substring all 0 (min cursor (length all))))
                       (cl (cl-count ?\n before))
                       (cc (- (length before) (1+ (or (cl-position ?\n before :from-end t) -1))))
                       (lines (split-string all "\n"))
                       (width (window-body-width mini)))
                  (list (mapcar (lambda (l) (eemacs--render-line l width)) (seq-take lines 30)) cl cc))))))))))

(defun eemacs--frame-state ()
  "(SELECTED LAYOUT WINDOWS BUFFERS MINIBUFFER TABS CLIPBOARD RECENT WORKSPACES ALL-BUFFERS).
SELECTED: the id of the selected ordinary window (the one the minibuffer
was entered from, while it's active).
WINDOWS: (ID BUFFER POINT START MARK-OR-NIL OVERLAYS) per window, in window order.
BUFFERS: (BUFFER NAME FILE MODIFIED READ-ONLY MODE DIAGNOSTICS LSP FONT-LOCK NUMBERS SPECIAL NO-TRAILING CURSOR) per displayed buffer.
MINIBUFFER: nil, or (PROMPT CONTENTS CURSOR COMPLETIONS) while it's active,
COMPLETIONS being `eemacs-complete--state'.
TABS: (NAME MODIFIED) per file buffer, in the order they were opened.
CLIPBOARD: (SEQ . TEXT), the latest kill for the OS clipboard.
RECENT: recent files, newest first (for the start page).
WORKSPACES: (NAME CURRENT) per tab-bar tab.
ALL-BUFFERS: (NAME MODIFIED FILE) per user buffer, most recent first.
POPUP: `eemacs-popup--state' in the selected window.
FIND: `eemacs--find-state' in the selected window."
  (when (> (hash-table-count eemacs--window-ids) 64) (eemacs--forget-dead-windows))
  (let* ((mini (active-minibuffer-window))
         (sel (if (window-minibuffer-p (selected-window))
                  (or (minibuffer-selected-window) (frame-first-window))
                (selected-window)))
         (ws (window-list nil 'no-minibuf (frame-first-window)))
         (children (eemacs--child-frames))
         (bufs nil)
         (wins (mapcar
                (lambda (w)
                  (let ((b (window-buffer w)))
                    (eemacs--fontify-window w)
                    (unless (memq b bufs) (push b bufs))
                    (list (eemacs--window-id w) b (window-point w) (window-start w)
                          (with-current-buffer b
                            (and (region-active-p) (mark t)))
                          (eemacs--part overlays (eemacs--window-overlays w))
                          (eemacs--part display (eemacs--window-display w))
                          (eemacs--part format-lines (eemacs--format-lines w))
                          (eemacs--part hover (eemacs--window-hover w))
                          (window-margins w)
                          (or (window-parameter w 'eemacs--scrolled) 0))))
                ;; child frames' windows are drawn like any window, over the frame
                (append ws (mapcar (lambda (c) (nth 5 c)) children)))))
    (list (eemacs--window-id sel)
          (eemacs--layout (car (window-tree)))
          wins
          (mapcar (lambda (b)
                    (with-current-buffer b
                      (list b (buffer-name) (or buffer-file-name "")
                            ;; "unsaved" is about something that can be saved: a file,
                            ;; or a buffer that says how (not a terminal or a log)
                            (and (buffer-modified-p) (or buffer-file-name write-contents-functions) t)
                            (and buffer-read-only t)
                            (eemacs--mode-name)
                            (and (fboundp 'eemacs--buffer-diagnostics)
                                 (eemacs--part diagnostics (eemacs--buffer-diagnostics)))
                            (and (fboundp 'eglot-managed-p) (eglot-managed-p) t)
                            (and font-lock-mode t)
                            ;; the buffer's own line numbers, when its Lisp chose
                            (and (local-variable-p 'display-line-numbers)
                                 (pcase display-line-numbers
                                   ('nil 'off) ((or 'relative 'visual) 'relative) (_ 'absolute)))
                            ;; an app in a buffer (dashboard, magit, help, a terminal),
                            ;; not text to edit: no line numbers or editing guides
                            (and (derived-mode-p 'special-mode 'term-mode 'vterm-mode 'eat-mode
                                                 'eshell-mode 'comint-mode)
                                 t)
                            ;; its Lisp turned trailing-whitespace marks off for it
                            (and (local-variable-p 'show-trailing-whitespace)
                                 (not show-trailing-whitespace) t)
                            ;; its own cursor (evil's per-state shapes, which-key's none)
                            (and (local-variable-p 'cursor-type)
                                 (let ((ct (if (consp cursor-type) (car cursor-type) cursor-type)))
                                   (pcase ct
                                     ('nil 'none) ((or 'bar) 'bar) ((or 'hbar) 'underline)
                                     (_ 'block)))))))
                  (nreverse bufs))
          (and mini
               (with-current-buffer (window-buffer mini)
                 (list (or (minibuffer-prompt) "")
                       (minibuffer-contents-no-properties)
                       (max 0 (- (point) (minibuffer-prompt-end)))
                       (and (fboundp 'eemacs-complete--state) (eemacs--part completions (eemacs-complete--state)))
                       (eemacs--part minibuffer-lines (eemacs--minibuffer-lines))
                       (eemacs--part minibuffer-shown (eemacs--minibuffer-shown-in mini)))))
          (mapcar (lambda (b) (list (buffer-name b) (and (buffer-modified-p b) t)))
                  (eemacs--file-buffers))
          (cons eemacs--clipboard-seq eemacs--clipboard-out)
          (eemacs--part recent (eemacs--recent))
          ;; workspace tabs (tab-bar): names and which is current
          (eemacs--part workspaces
            (let ((i 0) (cur (or (ignore-errors (tab-bar--current-tab-index)) 0)) out)
              (dolist (tb (funcall tab-bar-tabs-function))
                (push (list (alist-get 'name tb) (= i cur)) out)
                (setq i (1+ i)))
              (nreverse out)))
          ;; every buffer a user would switch to (no hidden " *" ones)
          (let (out)
            (dolist (b (buffer-list))
              (let ((n (buffer-name b)))
                (unless (or (string-prefix-p " " n) (minibufferp b))
                  (push (list n (and (buffer-file-name b) (buffer-modified-p b) t) (or (buffer-file-name b) "")) out))))
            (nreverse out))
          ;; the completion popup, in the selected window's buffer
          (and (fboundp 'eemacs-popup--state)
               (eemacs--part popup (with-current-buffer (window-buffer sel) (eemacs-popup--state))))
          (eemacs--part find (eemacs--find-state sel))
          ;; child frames: (ID LEFT TOP WIDTH HEIGHT BORDER ANCHOR)
          (mapcar (lambda (c) (list (nth 0 c) (nth 1 c) (nth 2 c) (nth 3 c) (nth 4 c) (nth 6 c) (nth 7 c))) children)
          (eemacs--part menus (eemacs--menu-state))
          (or (eemacs--part settings-page (eemacs--custom-state)) (list eemacs--custom-tick nil))
          ;; chrome the frame owns, asked for by a key: (PANEL-TOGGLES FILES-CHANGED)
          (list eemacs--panel-toggles eemacs--files-changed)
          ;; the hover card's documentation: (ID LINE COL TEXT) or nil
          eemacs--hover-doc
          ;; inline blame of the cursor line: (ID LINE TEXT) or nil
          (and (boundp 'eemacs--blame) eemacs--blame)
          ;; signature help: (ID TEXT ACTIVE-BEG ACTIVE-END) or nil
          (and (boundp 'eemacs--signature) eemacs--signature)
          ;; the Beginner profile is on (Zed's keys, plain names)
          (bound-and-true-p eemacs-zed-mode))))

(defvar eemacs--hover-doc nil
  "The documentation `eemacs-hover' found: (WINDOW-ID LINE COL TEXT).")
(defvar eemacs--hover-seq 0)

(defun eemacs-hover (id line col)
  "Find the documentation for what's at LINE (1-based) and COL in window
ID, the way eldoc does at point (`eldoc-documentation-functions': the
language server's hover, Emacs Lisp's docstrings...), without moving point.
The answer is `eemacs--hover-doc' (the frame draws a card from it)."
  (setq eemacs--hover-doc nil)
  (let ((w (eemacs--window-by-id id)) (seq (cl-incf eemacs--hover-seq)))
    (when (window-live-p w)
      (with-current-buffer (window-buffer w)
        (save-excursion
          (goto-char (point-min))
          (forward-line (1- line))
          (move-to-column col)
          (let ((docs nil) (pending 0) (done nil)
                (finish (lambda (docs)
                          (when (and (= seq eemacs--hover-seq) docs)
                            (setq eemacs--hover-doc
                                  (list id line col (mapconcat #'identity (nreverse docs) "\n\n")))))))
            (run-hook-wrapped
             'eldoc-documentation-functions
             (lambda (f)
               (let* ((mine nil)
                      (cb (lambda (s &rest _)
                            (when (and (stringp s) (not (string-empty-p s))) (push (substring-no-properties s) docs))
                            (setq mine t)
                            (when (and (zerop (cl-decf pending)) done) (funcall finish docs)))))
                 (cl-incf pending)
                 (let ((r (condition-case nil (funcall f cb) (error nil))))
                   (cond ((stringp r) (funcall cb r))
                         ((and (not r) (not mine)) (funcall cb nil)))))
               nil))
            (setq done t)
            (when (zerop pending) (funcall finish docs))
            ;; Emacs Lisp's eldoc gives the bare arglist: a card says what the
            ;; function is, as a language server's hover does
            (when (and (derived-mode-p 'emacs-lisp-mode 'lisp-interaction-mode) (= seq eemacs--hover-seq))
              (when-let* ((sym (symbol-at-point)) ((fboundp sym)))
                (let* ((args (help-function-arglist sym t))
                       (sig (format "%s%s" sym (if (listp args) (format " %s" (or args "()")) "")))
                       (doc (ignore-errors (documentation sym t)))
                       (first (and doc (car (split-string doc "\n\n")))))
                  (setq eemacs--hover-doc
                        (list id line col (if first (concat sig "\n\n" (string-trim first)) sig))))))))))))

(defvar eemacs--panel-toggles 0
  "How often `eemacs-toggle-panel' ran: the frontend flips its project
panel when this moves (the panel is the frame's chrome, a Setting).")

(defun eemacs-toggle-panel ()
  "Show or hide the project panel (Zed's Ctrl+B)."
  (interactive)
  (cl-incf eemacs--panel-toggles))

;;; The project panel's file operations (its right-click menu).  Each is a
;;; command that asks in the minibuffer, then tells the frame to rescan.

(defvar eemacs--files-changed 0
  "Bumped when an eemacs command adds, renames or deletes files: the frame's
project panel reads the folder again.")

(defun eemacs--file-buffers-under (path)
  "Buffers visiting PATH or a file under it."
  (let ((p (directory-file-name (expand-file-name path))))
    (seq-filter (lambda (b) (let ((f (buffer-file-name b)))
                              (and f (or (string= f p) (string-prefix-p (file-name-as-directory p) f)))))
                (buffer-list))))

(defun eemacs-panel-new-file (dir)
  "Make a file in DIR (asks its name; a/b/c.txt makes the folders) and open it."
  (interactive (list default-directory))
  (let* ((name (string-trim (read-string "New file name: ")))
         (f (expand-file-name name dir)))
    (cond ((string-empty-p name) (message "No name, no file"))
          ((file-exists-p f) (message "%s already exists" name) (find-file f))
          (t (make-directory (file-name-directory f) t)
             (write-region "" nil f nil 'silent)
             (cl-incf eemacs--files-changed)
             (find-file f)))))

(defun eemacs-panel-new-folder (dir)
  "Make a folder in DIR (asks its name)."
  (interactive (list default-directory))
  (let* ((name (string-trim (read-string "New folder name: ")))
         (d (expand-file-name name dir)))
    (cond ((string-empty-p name) (message "No name, no folder"))
          ((file-exists-p d) (message "%s already exists" name))
          (t (make-directory d t) (cl-incf eemacs--files-changed)
             (message "Made %s" name)))))

(defun eemacs-panel-rename-file (path)
  "Rename PATH (a file or folder); open buffers follow it."
  (interactive (list (or buffer-file-name (user-error "This isn't a file"))))
  (let* ((path (directory-file-name (expand-file-name path)))
         (old (file-name-nondirectory path))
         (name (string-trim (read-string "Rename to: " old)))
         (new (expand-file-name name (file-name-directory path))))
    (cond ((or (string-empty-p name) (string= name old)) nil)
          ((file-exists-p new) (message "%s already exists" name))
          (t (let ((bufs (eemacs--file-buffers-under path)))
               (make-directory (file-name-directory new) t)
               (rename-file path new)
               (dolist (b bufs)
                 (with-current-buffer b
                   (let ((modified (buffer-modified-p)))
                     (set-visited-file-name (concat new (substring buffer-file-name (length path))) t t)
                     (set-buffer-modified-p modified)))))
             (cl-incf eemacs--files-changed)
             (message "Renamed to %s" name)))))

(defcustom eemacs-delete-to-trash t
  "Deleting from the project panel moves to the system trash (undoable)."
  :type 'boolean :group 'eemacs)

(defun eemacs-panel-delete-file (path)
  "Move PATH (a file or folder) to the trash, after asking; its buffers close."
  (interactive (list (or buffer-file-name (user-error "This isn't a file"))))
  (let* ((path (directory-file-name (expand-file-name path)))
         (name (file-name-nondirectory path))
         (delete-by-moving-to-trash eemacs-delete-to-trash))
    (when (y-or-n-p (format (if eemacs-delete-to-trash "Move %s to the trash? " "Delete %s for good? ") name))
      (dolist (b (eemacs--file-buffers-under path))
        (with-current-buffer b (set-buffer-modified-p nil))
        (kill-buffer b))
      (if (file-directory-p path) (delete-directory path t t) (delete-file path t))
      (cl-incf eemacs--files-changed)
      (message (if eemacs-delete-to-trash "Moved %s to the trash" "Deleted %s") name))))

(defun eemacs-panel-reveal-file (path)
  "Show PATH in the system's file manager (Finder on a Mac)."
  (interactive (list (or buffer-file-name default-directory)))
  (let ((path (expand-file-name path)))
    (cond ((eq system-type 'darwin) (call-process "open" nil 0 nil "-R" path))
          ((executable-find "xdg-open")
           (call-process "xdg-open" nil 0 nil (if (file-directory-p path) path (file-name-directory path))))
          (t (message "No file manager to open")))))

(defun eemacs--find-state (w)
  "For a find bar: nil, or (QUERY CURRENT TOTAL FAILING REPLACE).
While isearch runs in W's buffer; REPLACE is the replacement while
query-replace asks at each match (`eemacs--replacing')."
  (with-current-buffer (window-buffer w)
    (cond
     ((bound-and-true-p isearch-mode)
      (list isearch-string (or isearch-lazy-count-current 0) (or isearch-lazy-count-total 0)
            (and (not isearch-success) t) nil))
     (eemacs--replacing
      (list (car eemacs--replacing) 0 0 nil (cdr eemacs--replacing))))))

(defvar eemacs--replacing nil "(FROM . TO) while query-replace asks at each match.")
(defun eemacs--note-replace (orig from to &rest args)
  (let ((eemacs--replacing (cons from to)))
    (apply orig from to args)))
(advice-add 'perform-replace :around #'eemacs--note-replace)

(defun eemacs--window (id)
  "The live window the frontends call ID, or nil."
  (catch 'found
    (maphash (lambda (w i) (when (and (= i id) (window-live-p w)) (throw 'found w)))
             eemacs--window-ids)
    nil))

(defun eemacs--no-focus-p (w)
  "Is W in a child frame that doesn't take focus (posframe, corfu)?"
  (let ((f (window-frame w)))
    (and (frame-parent f) (frame-parameter f 'no-accept-focus))))

(defun eemacs-click (id line col &optional drag)
  "A click in window ID at LINE and COL (0-based): select it, move point.
With DRAG, extend the region from where the press set the mark.  In a
child frame that doesn't accept focus, the press does neither (the
release runs what the click is bound to there)."
  (let ((w (eemacs--window id)))
    (when (and w (not (eemacs--no-focus-p w)))
      (unless (window-minibuffer-p (selected-window)) (select-window w))
      (with-selected-window w
        (let ((target (save-excursion
                        (goto-char (point-min))
                        (forward-line line)
                        (move-to-column col)
                        (point))))
          (if drag
              (progn (unless (region-active-p) (push-mark (point) t t))
                     (goto-char target))
            (deactivate-mark)
            (goto-char target)))))))

(defun eemacs--posn (w pos line col)
  "A mouse position in window W's text at POS, shaped as Emacs makes them."
  (list w pos '(0 . 0) 0 nil pos (cons col line) nil '(0 . 0) '(0 . 0)))

(defun eemacs-click-follow (id line col &optional button)
  "A click released in window ID at LINE and COL: if the text there is a
link (`mouse-on-link-p': buttons, help cross-references, dired, org
links), run what the keymaps at that position bind to the click, as
Emacs does with `mouse-1-click-follows-link' (mouse-1 on a link acts as
mouse-2).  Returns non-nil if something ran."
  (let ((w (eemacs--window id)) (button (or button 'mouse-1)))
    (when w
      ;; a click selects its window (the command may select another one);
      ;; a no-focus child frame's click runs its binding and leaves focus be
      (let ((child (eemacs--no-focus-p w)))
      (unless (or child (window-minibuffer-p (selected-window))) (select-window w))
      (progn
        (let* ((pos (with-current-buffer (window-buffer w)
                      (save-excursion (goto-char (point-min)) (forward-line line) (move-to-column col) (point))))
               (posn (eemacs--posn w pos line col))
               (link (and (eq button 'mouse-1) mouse-1-click-follows-link (mouse-on-link-p posn)))
               (ev (cond ((or (stringp link) (vectorp link))
                          ;; `follow-link' names the event to send instead
                          (let ((k (aref link 0))) (if (symbolp k) (list k posn) k)))
                         (link (list 'mouse-2 posn))
                         (t (list button posn))))
               (cmd (and (consp ev) (key-binding (vector (car ev)) nil nil posn))))
          (when (and cmd (commandp cmd)
                     ;; a plain mouse-1 only moves point (done on press)
                     (or link (not (memq cmd '(mouse-set-point mouse-drag-region ignore)))))
            (let ((last-input-event ev) (last-command-event ev) (this-command cmd))
              (call-interactively cmd nil (vector ev)))
            t)))))))

(defun eemacs-middle-click (id line col)
  "The middle button in window ID: yank there (at point when
`mouse-yank-at-point'), as `mouse-yank-primary' does."
  (unless mouse-yank-at-point (eemacs-click id line col))
  (let ((w (eemacs--window id)))
    (when w (with-selected-window w (yank)))))

(defun eemacs-select-word-or-line (id line col count)
  "A double (COUNT 2: the word) or triple click (the line) in window ID."
  (eemacs-click id line col)
  (let ((w (eemacs--window id)))
    (when w
      (with-selected-window w
        (if (= count 2)
            (let ((b (bounds-of-thing-at-point 'symbol)))
              (when b (push-mark (car b) t t) (goto-char (cdr b))))
          (push-mark (line-beginning-position) t t)
          (forward-line 1))))))

(defun eemacs-scroll-to (id line)
  "The frontend scrolled window ID to show LINE (0-based) at the top.
Point stays where it is when it is still on screen, as with the wheel."
  (let ((w (eemacs--window id)))
    (when w
      (with-selected-window w
        (set-window-start w (save-excursion (goto-char (point-min)) (forward-line line) (point)) t)))))

(defun eemacs--close-buffer (buffer)
  "Kill BUFFER, asking first if that would lose text.  Every window
that showed it gets the tab beside it, the right one first; with no tab
left, a beginner gets the start page.  Returns nil if the user said no."
  (let* ((buffer (get-buffer buffer))
         (tabs (eemacs--file-buffers))
         (i (seq-position tabs buffer))
         (next (and i (or (nth (1+ i) tabs) (and (> i 0) (nth (1- i) tabs)))))
         (windows (get-buffer-window-list buffer nil t)))
    (when (and buffer (kill-buffer buffer))   ; asks (`eemacs--kill-query')
      (dolist (w windows)
        (when (and (window-live-p w) (or next (and i eemacs-beginner)))
          (with-selected-window w
            (if (buffer-live-p next) (switch-to-buffer next t t) (eemacs-show-page "Welcome")))))
      t)))

(defun eemacs-tab-click (id name &optional close)
  "A click on NAME's tab in window ID: show it there; with CLOSE, the
tab's close button."
  (eemacs--leave-prompt
    (let ((w (eemacs--window id)) (b (get-buffer name)))
      (when b
        (if close (eemacs--close-buffer b)
          (when w (select-window w))
          (switch-to-buffer b))))))

(defun eemacs-mode-line-click (id segment)
  "A click on SEGMENT (a symbol) of window ID's mode line, as Emacs's own
mode line does it: the buffer name switches buffers, the mode describes
itself, the branch opens version control, the coding system explains."
  (eemacs--leave-prompt
    (let ((w (eemacs--window id)))
      (when w (select-window w))
      (pcase segment
        ('buffer (call-interactively #'switch-to-buffer))
        ('major_mode (describe-mode))
        ('minor_modes (describe-mode))
        ('vc (if (fboundp 'magit-status) (call-interactively 'magit-status)
               (vc-dir (or (and (project-current) (project-root (project-current))) default-directory))))
        ('encoding (describe-current-coding-system))
        ('position (call-interactively #'goto-line))
        ('problems (call-interactively #'flymake-show-buffer-diagnostics))
        ('state (cond (buffer-read-only (message "%s is read-only" (buffer-name)))
                      ((buffer-modified-p) (eemacs-save))
                      (t (message "All changes saved"))))))))

(defun eemacs-crumb-click (id dir)
  "A click on a folder in window ID's breadcrumb: DIR in Dired; with DIR
nil (the file's own crumb), jump to a definition in it (imenu)."
  (eemacs--leave-prompt
    (let ((w (eemacs--window id)))
      (when w (select-window w))
      (if dir (dired dir)
        (condition-case nil (call-interactively #'imenu)
          (imenu-unavailable (message "Nothing to jump to in %s" (buffer-name))))))))

;;; Pages: buffers the frontend draws as a rendered page (the start page,
;;; Settings).  They are ordinary buffers, so C-x b, C-x k and windows
;;; treat them like any other; the text in them is what a terminal or an
;;; Emacs user's `describe-buffer' sees.

(defconst eemacs--page-text
  '(("Welcome" . "Welcome to eemacs.\n\nOpen a file: C-x C-f    Find in project: C-x p f    Run a command: M-x\n")
    ("Settings" . "eemacs settings.\n\nEvery setting is a Customize variable: M-x customize-group RET eemacs.\n")))

(defun eemacs-show-page (name)
  "Show the page buffer NAME (\"Welcome\", \"Settings\") in the selected window."
  (interactive (list "Welcome"))
  (eemacs--leave-prompt
    (let ((b (get-buffer name)))
      (unless b
        (setq b (get-buffer-create name))
        (with-current-buffer b
          (insert (or (cdr (assoc name eemacs--page-text)) ""))
          (special-mode)
          (set-buffer-modified-p nil)   ; a page, not unsaved work
          (setq buffer-undo-list t)))
      (switch-to-buffer b))))

(defun eemacs-welcome () "The start page." (interactive) (eemacs-show-page "Welcome"))

(defun eemacs--run-startup-hook (hook)
  "Run HOOK as GNU's startup does, but an error in one function is a
message, not a dead startup; nothing in it may ask a question."
  (when (fboundp 'eemacs--guard) (eemacs--guard t))
  (unwind-protect
      (condition-case err (run-hooks hook)
        (error (message "Error in %s (%s): %s" hook (car err) (error-message-string err))))
    (when (fboundp 'eemacs--guard) (eemacs--guard nil))))

(defun eemacs--before-init (args)
  "Before init.el, as GNU's `command-line' leaves things: ARGS (the files
and folders asked for) in `command-line-args', and `after-init-time' nil
until init.el is done (packages test it to tell init time from later)."
  (setq command-line-args (cons "eemacs" args)
        after-init-time nil))

(defun eemacs-open-init-file ()
  "Visit your init file: the one that ran at startup (your GNU Emacs
init.el when eemacs loaded it), else eemacs's own init.el beside custom.el."
  (interactive)
  (when (active-minibuffer-window) (abort-minibuffers))
  (find-file (or (and user-init-file (file-exists-p user-init-file) user-init-file)
                 (and custom-file (expand-file-name "init.el" (file-name-directory custom-file)))
                 (locate-user-emacs-file "init.el"))))

(defun eemacs--gnu-pre-init (init-file)
  "Before a GNU Emacs INIT-FILE (~/.emacs.d/init.el), as GNU's startup does:
`user-emacs-directory' is its directory (where its elpa/ lives),
early-init.el beside it loads, then installed packages activate unless
early-init.el turned `package-enable-at-startup' off."
  (let ((dir (file-name-directory init-file)))
    ;; ~/.emacs and ~/.emacs.el keep ~/.emacs.d/ as GNU does
    (unless (string-match-p "/\\.emacs\\(\\.el\\)?\\'" init-file)
      (setq user-emacs-directory (file-name-as-directory dir)))
    (setq package-user-dir (expand-file-name "elpa" user-emacs-directory))
    (let ((early (expand-file-name "early-init.el" user-emacs-directory)))
      (when (file-readable-p early)
        (setq early-init-file early)
        (with-demoted-errors "early-init.el: %S" (load early nil t t))))
    (when (bound-and-true-p package-enable-at-startup)
      (require 'package)
      (with-demoted-errors "package-activate-all: %S" (package-activate-all)))))

(defun eemacs--after-init ()
  "After init.el, before the command line's files: `after-init-hook'."
  (setq after-init-time (current-time))
  (eemacs--run-startup-hook 'after-init-hook))

(defun eemacs--initial-buffer ()
  "`initial-buffer-choice' as GNU's `command-line-1' reads it: a file, a
function returning a buffer, or t for *scratch*; nil if unset or broken."
  (condition-case err
      (let ((b (cond ((stringp initial-buffer-choice) (find-file-noselect initial-buffer-choice))
                     ((functionp initial-buffer-choice) (funcall initial-buffer-choice))
                     ((eq initial-buffer-choice t) (get-scratch-buffer-create)))))
        (and (buffer-live-p b) b))
    (error (message "initial-buffer-choice: %s" (error-message-string err)) nil)))

(defun eemacs-start (config-dir welcome)
  "At launch: remember recent files in CONFIG-DIR; with WELCOME and no
file open, show the start page (a beginner's first sight; Emacs users
get *scratch*, as Emacs gives them).
Then, as GNU's startup ends: `initial-buffer-choice' (which wins over the
start page), `emacs-startup-hook' and `window-setup-hook' (dashboard and
friends show themselves from there)."
  (require 'recentf)
  (setq recentf-save-file (expand-file-name "recent" config-dir)
        recentf-max-saved-items 30
        recentf-auto-cleanup 'never)
  (let ((inhibit-message t)) (recentf-mode 1))   ; no "Loading .../recent...done"
  ;; a file changed on disk (a git checkout, a formatter, another editor)
  ;; comes back into its unmodified buffer, as every modern editor does
  (setq auto-revert-verbose nil
        global-auto-revert-non-file-buffers nil)
  (global-auto-revert-mode 1)
  (when (fboundp 'eemacs-search-project)
    (global-set-key (kbd "s-F") #'eemacs-search-project))
  (let ((chosen (eemacs--initial-buffer)))
    (cond (chosen (switch-to-buffer chosen))
          ((and welcome (null (eemacs--file-buffers)))
           (eemacs-welcome))))
  (eemacs--run-startup-hook 'emacs-startup-hook)
  (eemacs--run-startup-hook 'window-setup-hook)
  ;; packages init.el asked for: installed now, in another process
  (when (fboundp 'eemacs-install-queued) (eemacs-install-queued))
  ;; a package custom.el/init.el turned on loads with "Loading X...done";
  ;; GNU's startup message covers it, here it just goes (errors stay)
  (let ((cur (current-message)))
    (when (and cur (string-match-p "\\`Loading .*\\(done\\|\\.\\.\\.\\)\\'" cur))
      (message nil))))

(defun eemacs--recent ()
  "Recent files for the start page, newest first (open ones too)."
  (and (bound-and-true-p recentf-mode)
       (let ((n 0) out)
         (dolist (f recentf-list)
           (when (< n 8) (push f out) (setq n (1+ n))))
         (nreverse out))))

(defun eemacs-workspace (op &optional index)
  "A click in the workspace tab bar: OP is `select', `close' or `new'
(INDEX is 0-based), done by `tab-bar', which keeps each tab's windows."
  (eemacs--leave-prompt
    (pcase op
      ('select (tab-bar-select-tab (1+ index)))
      ('close (tab-bar-close-tab (1+ index)))
      ('new (tab-bar-new-tab)))))

(defun eemacs-open-from-panel (file)
  "A click on FILE in the project panel: visit it in the selected window
(the window the minibuffer came from, when one is open)."
  (eemacs--leave-prompt (find-file file)))

(defun eemacs--file-buffers ()
  "Buffers visiting files, in the order they were opened: the tab bar."
  (let (out)
    (dolist (b (buffer-list))
      (when (buffer-file-name b) (push b out)))
    (sort out (lambda (a b) (< (eemacs--buffer-order a) (eemacs--buffer-order b))))))

(defvar eemacs--order (make-hash-table :test 'eq :weakness 'key))
(defvar eemacs--next-order 0)
(defun eemacs--buffer-order (b)
  (or (gethash b eemacs--order)
      (puthash b (setq eemacs--next-order (1+ eemacs--next-order)) eemacs--order)))
(defun eemacs--note-visit () (eemacs--buffer-order (current-buffer)))
;; a new file's tab goes at the end, the way it does in every editor
(add-hook 'find-file-hook #'eemacs--note-visit)

;;; The system clipboard, the way a window-system Emacs has one: a kill
;;; is offered to the frontend (it writes the OS clipboard); text another
;;; app copied is handed to us when the window gains focus, and `yank'
;;; picks it up through `interprogram-paste-function'.

(defvar eemacs--clipboard-out nil "Text killed here, not yet given to the OS.")
(defvar eemacs--clipboard-seq 0 "Bumped on each kill, so the frontend copies it once.")
(defvar eemacs--clipboard-in nil "What another app put on the clipboard, if newer than our kills.")

(defun eemacs--select-text (text)
  (setq eemacs--clipboard-out text
        eemacs--clipboard-seq (1+ eemacs--clipboard-seq)
        eemacs--clipboard-in nil))

(defun eemacs--selection-value ()
  (prog1 eemacs--clipboard-in (setq eemacs--clipboard-in nil)))

(defun eemacs-clipboard-changed (text)
  "The frontend: the OS clipboard holds TEXT (the window gained focus)."
  (unless (or (equal text "") (equal text eemacs--clipboard-out) (equal text (car kill-ring)))
    (setq eemacs--clipboard-in text)))

(setq interprogram-cut-function #'eemacs--select-text
      interprogram-paste-function #'eemacs--selection-value)

(defun eemacs--command-loop ()
  "The top level: read and run commands until `kill-emacs'."
  (while t
    (condition-case nil
        (catch 'top-level (recursive-edit))
      (quit nil))))

;;; Faces.  The GUI is a 24-bit colour display, so `defface' specs and
;;; themes resolve as they would in a graphical Emacs.  The frontends draw
;;; with the realized colours `eemacs--face-state' reports; the engine asks
;;; only after a face changed (load-theme, set-face-attribute ...).

(defun eemacs--colour-display ()
  "Make the engine's frame a 24-bit colour display with a background mode."
  (defalias 'tty-display-color-p (lambda (&optional _) t))
  (defalias 'tty-display-color-cells (lambda (&optional _) 16777216))
  (frame-set-background-mode (selected-frame)))

(defconst eemacs--reported-faces
  '(default region hl-line cursor mode-line mode-line-inactive header-line fringe
    line-number line-number-current-line isearch lazy-highlight show-paren-match
    highlight minibuffer-prompt link error warning success shadow vertical-border
    trailing-whitespace fill-column-indicator
    font-lock-keyword-face font-lock-type-face font-lock-function-name-face
    font-lock-string-face font-lock-number-face font-lock-comment-face
    font-lock-constant-face font-lock-builtin-face font-lock-preprocessor-face
    font-lock-variable-name-face font-lock-property-name-face
    font-lock-operator-face font-lock-punctuation-face font-lock-doc-face)
  "Faces whose colours the frontends draw with.")

(defun eemacs--rgb (colour)
  "COLOUR (a name or #hex) as an integer 0xRRGGBB, or nil if unspecified."
  (and (stringp colour)
       (let ((v (ignore-errors (color-values colour))))
         (and v (logior (ash (ash (nth 0 v) -8) 16) (ash (ash (nth 1 v) -8) 8) (ash (nth 2 v) -8))))))

(defun eemacs--face-state ()
  "(THEME STOCK ((FACE FG BG) ...)): the enabled theme, whether faces are
Emacs's untouched defaults, and each reported face's realized colours."
  (let ((faces nil))
    (dolist (f eemacs--reported-faces)
      (when (facep f)
        (let ((fg (eemacs--rgb (face-attribute f :foreground nil t)))
              (bg (eemacs--rgb (face-attribute f :background nil t))))
          (when (eq (face-attribute f :inverse-video nil t) t)
            (setq fg (prog1 (or bg (eemacs--rgb (face-attribute 'default :background nil t)))
                       (setq bg (or fg (eemacs--rgb (face-attribute 'default :foreground nil t)))))))
          (push (list f fg bg) faces))))
    (list (car custom-enabled-themes)
          (and (null custom-enabled-themes)
               (not (stringp (face-attribute 'default :background nil t))))
          (nreverse faces))))

(defun eemacs--face-style (face)
  "(FG BG BOLD ITALIC UNDERLINE STRIKE) of a `face' property value FACE:
a face, an anonymous face plist, or a list of those (earlier wins), with
:inherit followed, as redisplay merges them.  FG/BG are 0xRRGGBB or nil."
  (let ((fg nil) (bg nil) (bold nil) (italic nil) (ul nil) (st nil) (seen-w nil) (seen-s nil) (seen-u nil) (seen-x nil))
    (cl-labels
        ((attr (f a)
           (cond ((and (symbolp f) (facep f))
                  (let ((v (face-attribute f a nil t))) (if (eq v 'unspecified) nil v)))
                 ((and (consp f) (keywordp (car f)))
                  (let ((v (plist-get f a)))
                    (or (and v (not (eq v 'unspecified)) v)
                        (let ((inh (plist-get f :inherit)))
                          (and inh (attr inh a))))))
                 ((and (consp f) (eq (car f) 'foreground-color)) (and (eq a :foreground) (cdr f)))
                 ((and (consp f) (eq (car f) 'background-color)) (and (eq a :background) (cdr f)))
                 ((consp f) (let (r) (while (and f (not r)) (setq r (attr (car f) a) f (cdr f))) r))))
         (one (f)
           (unless fg (setq fg (eemacs--rgb (attr f :foreground))))
           (unless bg (setq bg (eemacs--rgb (attr f :background))))
           (unless seen-w (let ((w (attr f :weight))) (when w (setq seen-w t bold (memq w '(bold extra-bold ultra-bold semi-bold heavy black))))))
           (unless seen-s (let ((s (attr f :slant))) (when s (setq seen-s t italic (memq s '(italic oblique))))))
           (unless seen-u (let ((u (attr f :underline))) (when u (setq seen-u t ul t))))
           (unless seen-x (let ((x (attr f :strike-through))) (when x (setq seen-x t st t))))))
      (if (and (consp face) (not (keywordp (car face))) (not (memq (car face) '(foreground-color background-color))))
          (dolist (f face) (one f))
        (one face)))
    ;; `default' colours are the text area's own: not a style
    (when (eql fg (eemacs--rgb (face-attribute 'default :foreground nil t))) (setq fg nil))
    (when (eql bg (eemacs--rgb (face-attribute 'default :background nil t))) (setq bg nil))
    (list fg bg (and bold t) (and italic t) ul st)))

(defun eemacs-load-theme (theme)
  "Make THEME the only enabled theme, as the theme picker does."
  (interactive (list (intern (completing-read "Load custom theme: "
                                              (mapcar #'symbol-name (custom-available-themes))))))
  (mapc #'disable-theme custom-enabled-themes)
  (load-theme theme t))

(provide 'eemacs-frontend)
;;; eemacs-frontend.el ends here
