;;; eemacs-frame-display.el --- what a window shows that is not its text: overlays, margins, images  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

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
                      (and (boundp 'line-prefix) line-prefix) (point-min) (point-max) (default-value 'eemacs--image-ink) (default-value 'eemacs-show-hidden) major-mode))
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

(defvar eemacs--image-ink nil "The text's colour, what a picture that says none is drawn in.")
(defun eemacs--image-ink ()
  (let ((c (face-attribute 'default :foreground nil t))) (and (stringp c) (color-defined-p c) c)))
(defun eemacs--note-ink (&rest _) (setq eemacs--image-ink (eemacs--image-ink)))
(add-hook 'enable-theme-functions #'eemacs--note-ink)

(defun eemacs--image-hex (color)
  "COLOR as #rrggbb, or nil."
  (when-let* (((stringp color)) (v (color-values color))) (apply #'format "#%02x%02x%02x" (mapcar (lambda (c) (ash c -8)) v))))

(defvar eemacs--image-seen (make-hash-table :test 'eq :weakness 'key)
  "IMAGE -> (INK PLIST . DESCRIPTION): a board of hundreds of squares asks at every frame.")

(defun eemacs--image-symbols (data symbols)
  "XPM source DATA with the colours SYMBOLS ((NAME . COLOR)...) names put in."
  (dolist (s symbols data)
    (when (and (consp s) (stringp (car s)) (stringp (cdr s)))
      ;; ("C": the decoder's word for a colour that goes before the file's own)
      (setq data (replace-regexp-in-string (concat "\\([ \t]\\)s[ \t]+" (regexp-quote (car s)) "\\([ \t\"]\\)")
                                           (concat "\\1C " (or (eemacs--image-hex (cdr s)) (cdr s)) "\\2") data t)))))

(defun eemacs--image-of (val)
  "If display spec VAL shows an image, its description for the frontend:
(KEY TYPE FILE DATA WIDTH HEIGHT MAX-WIDTH MAX-HEIGHT SCALE INK GROUND), KEY
an equal-hash naming the picture.  Lists and vectors of specs are searched."
  (cond ((vectorp val) (cl-some #'eemacs--image-of (append val nil)))
        ((not (consp val)) nil)
        ((eq (car val) 'image)
         (let ((seen (gethash val eemacs--image-seen)))
           (if (and seen (eq (car seen) eemacs--image-ink)
                    ;; (a zoom changes the image where it is)
                    (let ((a (cadr seen)) (b (cdr val)))
                      (while (and a b (eq (car a) (car b))) (setq a (cdr a) b (cdr b)))
                      (not (or a b))))
               (cddr seen)
             (let ((d (eemacs--image-describe val)))
               (puthash val (cons eemacs--image-ink (cons (copy-sequence (cdr val)) d)) eemacs--image-seen)
               d))))
        ((consp (car val)) (cl-some #'eemacs--image-of val))))

(defun eemacs--image-describe (val)
  "`eemacs--image-of' for VAL, an image."
  (let* ((p (cdr val))
         (file (plist-get p :file))
         (file (and (stringp file) (or (ignore-errors (image-search-load-path file)) (expand-file-name file))))
         (data (plist-get p :data))
         (data (if (and (stringp data) (plist-get p :color-symbols)) (eemacs--image-symbols data (plist-get p :color-symbols)) data))
         (ink (eemacs--image-hex (or (plist-get p :foreground) eemacs--image-ink (eemacs--image-ink))))
         (ground (eemacs--image-hex (plist-get p :background)))
         (num (lambda (k) (let ((v (plist-get p k))) (if (numberp v) v (if (consp v) (car v) 0))))))
    (when (or (stringp data) (stringp file))
      ;; (the sizes in a list of their own: a hash looks at a list's first few only, and the colours were
      ;; past them, so an icon kept the colour of the theme it was first drawn in)
      (list (sxhash-equal (list file data (list (plist-get p :width) (plist-get p :height) (plist-get p :max-width) (plist-get p :max-height))
                                (plist-get p :scale) ink ground))
            (symbol-name (or (plist-get p :type) 'nil))
            file (and (stringp data) data)
            (funcall num :width) (funcall num :height) (funcall num :max-width) (funcall num :max-height)
            (let ((s (plist-get p :scale))) (if (numberp s) (float s) 1.0))
            ink ground))))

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
    (let* (out (imgs (eemacs--images-p))   ; a terminal shows an image's text instead
               (from (point-min)) (to (point-max)))
      (save-restriction
        (widen)
        ;; narrowed (an Info node, a mail in a folder, narrow-to-defun): the
        ;; rest of the buffer isn't there
        (when (> from (point-min)) (push (list (point-min) from "" nil) out))
        (when (< to (point-max))
          ;; (the line it ends on stays, empty: the cursor can be there)
          (let ((eol (save-excursion (goto-char to) (line-end-position))))
            (when (< to eol) (push (list to eol "" nil) out))
            (when (< (1+ eol) (point-max)) (push (list (1+ eol) (point-max) "" nil) out)))
          (setq end (min end to)))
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
        ;; what can't be seen, or looks like something else (eemacs-hidden.el)
        (setq out (nconc (eemacs--hidden-shown start end) out))
        ;; display strings
        (let ((p start))
          (while (and p (< p end))
            (let ((d (get-char-property p 'display)))
              (cond
               ((stringp d)
                (let ((q (next-single-char-property-change p 'display nil end)))
                  (unless (invisible-p p)
                    ;; a line shown as another line (Info: a title for its "File: ..." line,
                    ;; newline and all): the newline stays the buffer's own
                    (let* ((own (and (> q p) (eq (char-before q) ?\n) (string-suffix-p "\n" d)))
                           (d (if own (substring d 0 -1) d)))
                      (push (list p (if own (1- q) q) (string-replace "\n" " " (substring-no-properties d))
                                  (and (> (length d) 0) (or (get-text-property 0 'face d) (get-text-property 0 'font-lock-face d))))
                            out)))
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

(provide 'eemacs-frame-display)
;;; eemacs-frame-display.el ends here
