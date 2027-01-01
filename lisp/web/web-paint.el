;;; web-paint.el --- a laid-out page as things to draw  -*- lexical-binding: t -*-

;;; The boxes of a page, in the order CSS paints them, become a list of
;;; drawing operations in the page's own coordinates.  What scrolls, sticks or
;;; is fixed is said, not worked out: whoever draws them can then scroll the
;;; page without asking again.  The same walk notes what is where, for the
;;; pointer (`wpg-hit-function') and for selecting text.
;;;
;;; An operation is a vector, its first element what it is:
;;;   0 canvas COLOUR                       1 rect X Y W H COLOUR R1 R2 R3 R4
;;;   2 border X Y W H TOP RIGHT BOTTOM LEFT CT CR CB CL R1 R2 R3 R4
;;;   3 text X BASELINE W TEXT COLOUR SIZE WEIGHT ITALIC FAMILY SPACING
;;;   4 image X Y W H KEY IX IY IW IH REPEAT-X REPEAT-Y R1
;;;   5 gradient X Y W H RADIAL ANGLE R1 R2 R3 R4 (COLOUR AT)...
;;;   6 shadow X Y W H COLOUR DX DY BLUR SPREAD INSET R1 (under what is seen through: around the box only) AROUND
;;;   7 clip X Y W H R1                     8 scroll ID X Y W H CW CH SX SY SEQ
;;;   9 fixed    10 sticky TOP Y LIMIT     11 shift DX DY    12 opacity A
;;;  13 pop (what the last of 7 to 12 began)
;;;  14 svg X Y W H TEXT R1                 15 caret X Y H COLOUR W (the character it is on)
;;;  16 line X Y W THICK COLOUR STYLE
;;;  17 mask X Y W H KEY IX IY IW IH REPEAT-X REPEAT-Y COLOUR: the picture's shape in a colour

(require 'web-page)
(require 'web-input)

(defvar wp-page nil) (defvar wp-out nil) (defvar wp-hits nil) (defvar wp-texts nil) (defvar wp-ntexts 0)
(defvar wp-layer nil "What the box at work is scrolled, moved and cut by: [KIND PARENT ARGS...], nil for the page.")
(defvar wp-quiet nil "Non-nil: noted for the pointer, but not drawn.")
(defvar wp-lines nil "The lines under and through the text here: ((WHAT . COLOUR)...).")
(defvar wp-from nil "The element whose background is the whole page's.")
(defconst wp-found-colour #x80ffc83d "Behind every place that is what one looks for; the one gone to is selected.")
(defconst wp-selection-colour #x663b82f6)

(defsubst wp--emit (op) (unless wp-quiet (push op wp-out)))
(defsubst wp--colour (v s) (cond ((integerp v) v) (t (wc-get s color))))
(defsubst wp--seen-p (c) (and (integerp c) (/= 0 (ash c -24))))
(defsubst wp--node (b) (let ((n (wb-node b))) (while (and n (/= (wd-type n) 1)) (setq n (wd-parent n))) n))
(defmacro wp--in (op layer &rest body)
  "BODY inside what OP begins, which is LAYER to the pointer."
  (declare (indent 2))
  `(progn (wp--emit ,op) (let ((wp-layer ,layer)) ,@body) (wp--emit [13])))

(defun wp--positioned-p (b) (not (eq (wl-st b position) 'static)))
(defun wp--flex-item-p (b) (and (wb-parent b) (memq (wb-kind (wb-parent b)) '(flex grid))))
(defun wp--context-p (b)
  "Does B make a stacking context?"
  (let ((s (wb-style b)))
    (or (and (integerp (wc-get s z-index)) (or (wp--positioned-p b) (wp--flex-item-p b))) (memq (wc-get s position) '(fixed sticky))
        (< (wc-get s opacity) 1) (stringp (wc-get s transform)) (stringp (wc-get s translate)))))
(defun wp--layered-p (b) (and (not (memq (wb-kind b) '(text br))) (or (wp--positioned-p b) (wp--context-p b))))
(defun wp--cuts-p (b)
  "Is what is in B cut at its edges?"
  (and (not (memq (wb-kind b) '(inline text br))) (not (and (eq (wl-st b overflow-x) 'visible) (eq (wl-st b overflow-y) 'visible)))
       (not (and (null (wb-pseudo b)) (memq (wd-tag (wb-node* b)) '(html body))))))
(defun wp--atom-p (b)
  "Is B painted as one thing among the text around it?"
  (or (eq (wb-kind b) 'replaced) (memq (wl-st b display) '(inline-block inline-flex inline-grid inline-table)) (wp--flex-item-p b) (wp--cuts-p b)))

;;; ── The page ────────────────────────────────────────────────────────────

(defun wp-paint (page)
  "What to draw for PAGE, in order; its hits are PAGE's from then on."
  (wpg-flush page)
  (wpg-with page
    (let* ((wp-page page) (wp-out nil) (wp-hits nil) (wp-texts nil) (wp-ntexts 0) (wp-layer nil) (wp-quiet nil) (wp-lines nil) (wp-from nil) (root (wpg-root page)) (max-lisp-eval-depth 40000))
      (when root
        (let* ((body (wpg--body page)) (from (seq-find (lambda (n) (and n (wd-style n) (or (wp--seen-p (wc-get (wd-style n) background-color)) (not (eq (wc-get (wd-style n) background-image) 'none))))) (list (wb-node root) body))) (s (and from (wd-style from))) (all (wpg-extent page)))
          (wp--emit (vector 0 (if (and s (wp--seen-p (wp--colour (wc-get s background-color) s))) (wp--colour (wc-get s background-color) s) (if (and (wb-node root) (wd-style (wb-node root)) (wc-dark-scheme-p (wd-style (wb-node root)))) #xff121212 #xffffffff))))
          (when (and s (not (eq (wc-get s background-image) 'none))) (wp--images s 0 0 (car all) (cdr all) [0 0 0 0]))
          (setq wp-from from))
        (wp--context root))
      (setf (wpg-hits page) (cons wp-hits (vconcat (nreverse wp-texts))))
      (nreverse wp-out))))

(defun wp--collect (b out)
  "Push the boxes in B that are painted out of their turn on the car of OUT."
  (dolist (k (wb-kids b))
    (unless (memq (wb-kind k) '(text br))
      (when (wp--layered-p k) (push k (car out)))
      (unless (wp--context-p k) (wp--collect k out)))))
(defun wp--z (b) (let ((z (wl-st b z-index))) (if (integerp z) z 0)))
(defun wp--context (b)
  "Paint B and all that is in it, as a stacking context."
  (let ((out (list nil)) layers)
    (wp--collect b out)
    (setq layers (sort (nreverse (car out)) (lambda (x y) (< (wp--z x) (wp--z y)))))   ; (stable: the tree's order)
    (wp--one b (lambda () (while (and layers (< (wp--z (car layers)) 0)) (wp--layered (pop layers) b)))
             (lambda () (dolist (k layers) (wp--layered k b))))))
(defun wp--layered (k root)
  "Paint K, in its turn in ROOT, cut by what is between them."
  (if (eq (wb-info k) 'fixed) (wp--in [9] (vector 'fixed nil) (wp--itself k))
    (let ((p (wb-parent k)) (free (eq (wl-st k position) 'absolute)) cuts)
      (while (and p (not (eq p root)))
        (when (wp--positioned-p p) (setq free (eq (wl-st p position) 'absolute)) (when (wp--cuts-p p) (push p cuts)))
        (when (and (not (wp--positioned-p p)) (not free) (wp--cuts-p p)) (push p cuts))
        (setq p (wb-parent p)))
      (cl-labels ((go (l) (if (null l) (wp--itself k) (wp--cut (car l) (lambda () (go (cdr l))))))) (go cuts)))))
(defun wp--itself (k)
  (if (not (eq (wl-st k position) 'sticky)) (if (wp--context-p k) (wp--context k) (wp--one k))
    (pcase (wpg-sticky wp-page k)
      ('nil (wp--context k))
      (`(,top ,y ,room) (wp--in (vector 10 top y room) (vector 'sticky wp-layer top y room) (wp--context k))))))

(defun wp--cut (b f)
  "Call F with what it draws cut to the inside of B, and scrolled in it."
  (let* ((n (and (null (wb-pseudo b)) (wb-node b))) (x (+ (wb-sx b) (wb-bl b))) (y (+ (wb-sy b) (wb-bt b))) (w (- (wb-w b) (wb-bl b) (wb-br b))) (h (- (wb-h b) (wb-bt b) (wb-bb b)))
         (scrolls (and n (or (memq (wl-st b overflow-x) '(auto scroll)) (memq (wl-st b overflow-y) '(auto scroll)) (plist-get (wd-state n) :scroll)) (or (> (wb-sw b) (+ w 0.5)) (> (wb-sh b) (+ h 0.5))))))
    (if scrolls
        (let ((at (wpg-scrolled wp-page n)))
          (wp--in (vector 8 (wp-scroll-id n) x y w h (if (memq (wl-st b overflow-x) '(hidden clip)) w (max w (wb-sw b))) (if (memq (wl-st b overflow-y) '(hidden clip)) h (max h (wb-sh b))) (car at) (cdr at) (or (plist-get (wd-state n) :scroll-seq) 0))
              (vector 'scroll wp-layer x y w h n) (funcall f)))
      ;; one way cut and the other not (overflow-x: clip)
      (let ((x (if (eq (wl-st b overflow-x) 'visible) (- x 1e5) x)) (w (if (eq (wl-st b overflow-x) 'visible) (+ w 2e5) w)) (y (if (eq (wl-st b overflow-y) 'visible) (- y 1e5) y)) (h (if (eq (wl-st b overflow-y) 'visible) (+ h 2e5) h)))
        (wp--in (vector 7 x y w h (max 0 (- (aref (wp--radii b (wb-w b) (wb-h b)) 0) (wb-bl b)))) (vector 'clip wp-layer x y w h) (funcall f))))))
(defvar wp--scroll-ids 0)
(defun wp-scroll-id (n) (or (plist-get (wd-state n) :scroll-id) (progn (setf (wd-state n) (plist-put (wd-state n) :scroll-id (setq wp--scroll-ids (1+ wp--scroll-ids)))) wp--scroll-ids)))

(defun wp--mask (b)
  "The picture whose shape cuts B out, as `wpg--picture' has it, or nil."
  (let ((m (wl-st b mask-image))) (and (stringp m) (string-match "\\`url([ ]*\\(\"[^\"]*\"\\|'[^']*'\\|[^)]*\\))" m) (wpg--picture wp-page (wpg--unquote (string-trim (match-string 1 m)))))))
(defun wp--one (b &optional before after)
  "Paint B whole: itself, what BEFORE paints, what is in it, what AFTER paints."
  (let* ((s (wb-style b)) (inline (eq (wb-kind b) 'inline)) (o (wc-get s opacity)) (m (and (not inline) (wpg--shift b))) (wp-lines (if (memq (wl-st b display) '(inline-block inline-flex inline-grid inline-table)) nil wp-lines)) (wp-quiet (or wp-quiet (<= o 0) (wp--gone-p s))))
    (when (or (wp--positioned-p b) (wl--float-p b)) (unless (eq (wc-get s position) 'relative) (setq wp-lines nil)))
    (cl-flet* ((all ()
                 (if inline (progn (wp--inline b) (when before (funcall before)) (wp--floats b) (wp--inline-texts b) (wp--content b))
                   (wp--decoration b)
                   (let ((in (lambda () (when before (funcall before)) (if (eq (wb-kind b) 'replaced) (wp--replaced b) (let ((wp-lines (wp--own-lines b))) (wp--blocks b) (wp--floats b) (wp--content b))) (when after (funcall after)))))
                     (if (and (wp--cuts-p b) (not (eq (wb-kind b) 'replaced))) (wp--cut b in) (funcall in)))
                   (wp--outline b (wb-sx b) (wb-sy b) (wb-w b) (wb-h b)))
                 (when (and inline after) (funcall after)))
               (moved () (if m (wp--in (vector 11 (car m) (cdr m)) (vector 'shift wp-layer (car m) (cdr m)) (all)) (all))))
      (if (< 0 o 1) (wp--in (vector 12 o) wp-layer (moved)) (moved)))))
(defun wp--gone-p (s) (let ((m (wc-get s transform)) (k (wc-get s scale))) (or (and (stringp m) (string-match-p "scale\\(?:X\\|Y\\|3d\\)?(0[,) ]" m)) (equal k "0"))))
(defun wp--turn-p (k) "Is K painted where it is, neither before nor after its turn?" (not (or (memq (wb-kind k) '(text br)) (wp--layered-p k))))
(defun wp--blocks (b)
  "The grounds and borders of the blocks in B."
  (dolist (k (wb-kids b))
    (when (and (wp--turn-p k) (not (wl--float-p k)))
      (cond ((eq (wb-kind k) 'inline) (wp--blocks k)) ((wp--atom-p k)) (t (wp--decoration k) (wp--blocks k))))))
(defun wp--floats (b)
  (dolist (k (wb-kids b))
    (when (wp--turn-p k) (cond ((wl--float-p k) (wp--one k)) ((and (not (eq (wb-kind k) 'inline)) (wp--atom-p k))) (t (wp--floats k))))))
(defun wp--content (b)
  "The text in B, and what stands among it."
  (when (wb-marker b) (wp--marker b))
  (when (and (not (eq (wb-kind b) 'inline)) (wb-lines b))
    (wp--inlines b)
    (dolist (f (wb-lines b)) (unless (wp--late-p (aref f 5) b) (wp--text f (wb-sx b) (wb-sy b) b))))
  (dolist (k (wb-kids b))
    (when (and (wp--turn-p k) (not (wl--float-p k)))
      (cond ((eq (wb-kind k) 'inline) (wp--content k))
            ((wp--atom-p k) (wp--one k))
            (t (let ((wp-lines (wp--own-lines k))) (wp--content k)))))))
(defun wp--late-p (k b) "Is text box K in an inline box of block B that is painted later?" (let ((p (wb-parent k)) r) (while (and p (not r) (not (eq p b))) (setq r (wp--layered-p p) p (wb-parent p))) r))
(defun wp--inlines (b) (dolist (k (wb-kids b)) (when (and (eq (wb-kind k) 'inline) (wp--turn-p k)) (wp--inline k) (wp--inlines k))))
(defun wp--inline-texts (k)
  "The text of inline box K, painted later than its line."
  (let ((b (wb-parent k)))
    (while (and b (eq (wb-kind b) 'inline)) (setq b (wb-parent b)))
    (when b (wp--inlines k) (dolist (f (wb-lines b)) (when (let ((p (aref f 5))) (while (and p (not (eq p k)) (not (eq p b)) (or (eq (wb-kind p) 'text) (not (wp--layered-p p)))) (setq p (wb-parent p))) (eq p k)) (wp--text f (wb-sx b) (wb-sy b) b))))))

;;; ── Boxes ───────────────────────────────────────────────────────────────

(defun wp--radii (b w h)
  "[R1 R2 R3 R4] of B, clockwise from the top left, never more than fits."
  (let* ((s (wb-style b)) (m (min w h)) (r (vector (wc-get s border-top-left-radius) (wc-get s border-top-right-radius) (wc-get s border-bottom-right-radius) (wc-get s border-bottom-left-radius))))
    (dotimes (i 4) (aset r i (max 0 (or (wc-used (aref r i) m) 0))))
    (let ((k (max (if (> w 0) (/ (max (+ (aref r 0) (aref r 1)) (+ (aref r 2) (aref r 3))) (float w)) 0) (if (> h 0) (/ (max (+ (aref r 0) (aref r 3)) (+ (aref r 1) (aref r 2))) (float h)) 0))))
      (when (> k 1) (dotimes (i 4) (aset r i (/ (aref r i) k)))))
    r))
(defun wp--hidden-p (s) (memq (wc-get s visibility) '(hidden collapse)))
(defun wp--note (x y w h b &optional what)
  (when (and (> w 0) (> h 0) (not (eq (wl-st b pointer-events) 'none)) (not (wp--hidden-p (wb-style b)))) (push (vector x y w h b wp-layer what) wp-hits)))
(defun wp--decoration (b)
  "B's shadow, ground and border."
  (let ((x (wb-sx b)) (y (wb-sy b)) (w (wb-w b)) (h (wb-h b)))
    (wp--note x y w h b)
    (wp--box b x y w h t t)))
(defun wp--inline (b)
  "The ground and border of inline box B, on each of its lines."
  (dolist (f (wb-lines b))
    (let* ((p b) (o (progn (while (and p (eq (wb-kind p) 'inline)) (setq p (wb-parent p))) p)) (x (+ (if o (wb-sx o) 0) (aref f 0))) (y (+ (if o (wb-sy o) 0) (aref f 1))) (w (aref f 2)) (h (aref f 3)))
      (wp--note x y w h b)
      (wp--box b x y w h (car (aref f 6)) (cadr (aref f 6)))
      (wp--outline b x y w h))))
(defun wp--box (b x y w h starts ends)
  (let* ((s (wb-style b)) (n (wb-node b)) (c (wp--colour (wc-get s background-color) s)) (image (wc-get s background-image)) (own (not (and wp-from (eq n wp-from) (null (wb-pseudo b))))) (shadow (wc-get s box-shadow)) (mask (wp--mask b))
         (bt (wb-bt b)) (bb (wb-bb b)) (bl (if starts (wb-bl b) 0)) (br (if ends (wb-br b) 0)) (edges (or (> bt 0) (> bb 0) (> bl 0) (> br 0))))
    (when (and (or edges (stringp shadow) (and own (or (wp--seen-p c) (not (eq image 'none))))) (not (wp--hidden-p s)) (> w 0) (or (> h 0) edges))
      (let ((r (wp--radii b w h)))
        (when (stringp shadow) (wp--shadows shadow s x y w h r nil (not (and own (integerp c) (= 255 (ash c -24))))))
        (when own
          (when (wp--seen-p c) (if mask (wp--masked mask s x y w h c) (wp--emit (vector 1 x y w h c (aref r 0) (aref r 1) (aref r 2) (aref r 3)))))
          (unless (or mask (eq image 'none)) (wp--images s (+ x bl) (+ y bt) (- w bl br) (- h bt bb) r)))
        (when (stringp shadow) (wp--shadows shadow s x y w h r t))
        ;; (a control's own edge is drawn finer than the room it has)
        (when (and edges (memq (wd-tag n) '(button input)) (memq (wc-get s border-top-style) '(outset inset)) (null (wb-pseudo b))) (setq bt (min bt 1) bb (min bb 1) bl (min bl 1) br (min br 1)))
        (when edges
          (wp--emit (vector 2 x y w h bt br bb bl (wp--edge s (wc-get s border-top-color) (wc-get s border-top-style)) (wp--edge s (wc-get s border-right-color) (wc-get s border-right-style)) (wp--edge s (wc-get s border-bottom-color) (wc-get s border-bottom-style)) (wp--edge s (wc-get s border-left-color) (wc-get s border-left-style))
                            (aref r 0) (aref r 1) (aref r 2) (aref r 3))))))))
(defun wp--masked (e s x y w h colour)
  "COLOUR in the shape of picture E."
  (when (and (eq (aref e 0) 'here) (> (aref e 1) 0) (> (aref e 2) 0))
    (let* ((em (wc-get s font-size)) (size (wp--ground-size (format "%s" (wc-get s mask-size)) w h (float (aref e 1)) (float (aref e 2)) em)) (at (wp--ground-place (wc-get s mask-position) (- w (car size)) (- h (cdr size)) em)) (repeat (format "%s" (wc-get s mask-repeat))))
      (wp--emit (vector 17 x y w h (aref e 3) (+ x (car at)) (+ y (cdr at)) (car size) (cdr size) (and (member repeat '("repeat" "repeat-x")) t) (and (member repeat '("repeat" "repeat-y")) t) colour)))))
(defun wp--edge (s c style) (if (memq style '(none hidden)) 0 (wp--colour c s)))
(defun wp--outline (b x y w h)
  (let* ((s (wb-style b)) (o (wc-get s outline-width)) (off (or (wc-used (wc-get s outline-offset) 0) 0)))
    (when (and (numberp o) (> o 0) (not (eq (wc-get s outline-style) 'none)) (not (wp--hidden-p s)))
      (let* ((e (+ o off)) (c (wp--colour (wc-get s outline-color) s)) (r (+ e (aref (wp--radii b w h) 0)))) (wp--emit (vector 2 (- x e) (- y e) (+ w e e) (+ h e e) o o o o c c c c r r r r))))))
(defun wp--shadows (text s x y w h r inset &optional around)
  (dolist (one (reverse (wc--split-commas text)))
    (let* ((parts (wc-split (string-trim one))) (in (member "inset" parts)) (c (wc-get s color)) (n nil))
      (dolist (p parts) (let ((l (and (not (equal p "inset")) (wc-length p)))) (if l (push (or (wc-used (wc--resolve l (wc-get s font-size)) 0) 0) n) (let ((k (wc-color p))) (when (integerp k) (setq c k))))))
      (setq n (nreverse n))
      (when (and (eq (and in t) inset) (nth 1 n) (wp--seen-p c) (seq-some (lambda (v) (/= v 0)) n)) (wp--emit (vector 6 x y w h c (nth 0 n) (nth 1 n) (or (nth 2 n) 0) (or (nth 3 n) 0) (and in t) (aref r 0) around))))))

(defun wp--nth (l i) (if l (nth (% i (length l)) l)))
(defun wp--parts (v) (if (stringp v) (mapcar #'string-trim (wc--split-commas v)) (list (format "%s" v))))
(defun wp--images (s x y w h r)
  "The pictures and gradients on the ground of a box of style S."
  (let* ((images (wp--parts (wc-get s background-image))) (i (length images)) (sizes (wp--parts (wc-get s background-size))) (places (wp--parts (wc-get s background-position))) (repeat (symbol-name (wc-get s background-repeat))) (em (wc-get s font-size)))
    (dolist (image (reverse images))
      (setq i (1- i))
      (cond
       ((string-match "\\`url([ ]*\\(\"[^\"]*\"\\|'[^']*'\\|[^)]*\\))" image)
        (let* ((e (wpg--picture wp-page (wpg--unquote (string-trim (match-string 1 image))))))
          (when (and (eq (aref e 0) 'here) (> (aref e 1) 0) (> (aref e 2) 0))
            (let* ((size (wp--ground-size (wp--nth sizes i) w h (float (aref e 1)) (float (aref e 2)) em)) (at (wp--ground-place (wp--nth places i) (- w (car size)) (- h (cdr size)) em)))
              (when (and (> (car size) 0.1) (> (cdr size) 0.1))
                (wp--emit (vector 4 x y w h (aref e 3) (+ x (car at)) (+ y (cdr at)) (car size) (cdr size) (and (member repeat '("repeat" "repeat-x" "round" "space")) t) (and (member repeat '("repeat" "repeat-y" "round" "space")) t) (aref r 0))))))))
       ((string-search "gradient(" image)
        (let* ((size (wp--ground-size (wp--nth sizes i) w h w h em)) (whole (and (>= (car size) (- w 0.5)) (>= (cdr size) (- h 0.5)))) (at (if whole '(0 . 0) (wp--ground-place (wp--nth places i) (- w (car size)) (- h (cdr size)) em))))
          (wp--gradient image s (+ x (car at)) (+ y (cdr at)) (car size) (cdr size) (if whole r [0 0 0 0]))))))))
(defun wp--ground-size (v w h iw ih em)
  (let* ((p (wc-split v)) (one (lambda (x of) (if (or (null x) (equal x "auto")) nil (wc-used (wc--resolve (wc-length x) em) of)))) (fit (lambda (k) (cons (* k iw) (* k ih)))))
    (pcase (car p) ("cover" (funcall fit (max (/ w iw 1.0) (/ h ih 1.0)))) ("contain" (funcall fit (min (/ w iw 1.0) (/ h ih 1.0))))
           (_ (let ((a (funcall one (nth 0 p) w)) (b (funcall one (nth 1 p) h))) (cons (or a (if b (* iw (/ b ih 1.0)) iw)) (or b (if a (* ih (/ a iw 1.0)) ih))))))))
(defun wp--ground-place (v rw rh em)
  "(X . Y) of what has RW, RH left to move in, placed as V says."
  (let* ((p (wc-split v)) (x nil) (y nil) (one (lambda (s of) (or (wc-used (wc--resolve (wc-length s) em) of) 0))) (last nil))
    (while p
      (let ((s (pop p)))
        (pcase s
          ("left" (setq x 0 last 'x)) ("right" (setq x rw last 'xr)) ("top" (setq y 0 last 'y)) ("bottom" (setq y rh last 'yr)) ("center" (if (or x (member (car p) '("left" "right"))) (setq y (/ rh 2.0)) (setq x (/ rw 2.0))) (setq last nil))
          (_ (pcase last
               ('x (if (and (null p) (null y)) (setq y (funcall one s rh)) (setq x (funcall one s rw)))) ('xr (if (and (null p) (null y)) (setq y (funcall one s rh)) (setq x (- rw (funcall one s rw))))) ('y (setq y (funcall one s rh))) ('yr (setq y (- rh (funcall one s rh))))
               (_ (if x (setq y (funcall one s rh)) (setq x (funcall one s rw)))))
             (setq last nil)))))
    (cons (or x (/ rw 2.0)) (or y (/ rh 2.0)))))
(defun wp--gradient (text s x y w h r)
  (when (string-match "\\([a-z]+\\)-gradient(" text)
    (if (wp--plain-gradient-p text s) (wp--linear text s x y w h r)
      (let ((g (wp--drawn-gradient text s w h))) (when g (wp--emit (vector 14 x y w h g (aref r 0))))))))
(defun wp--plain-gradient-p (text s)
  "Can the window draw gradient TEXT itself?  (Else it is made as a picture.)"
  (and (string-match-p "\\`\\(?:-webkit-\\)?linear-gradient(" text)
       (let ((stops (delq nil (mapcar (lambda (a) (wp--stop a s)) (wc-arguments text)))))
         (or (null (cddr stops)) (cl-every (lambda (c) (= 255 (ash (car c) -24))) stops)))))
(defun wp--angle (v)
  "V as radians, or nil."
  (when (and v (string-match "\\`\\(-?[0-9.]+\\)\\(deg\\|rad\\|turn\\|grad\\)\\'" v)) (let ((n (string-to-number (match-string 1 v)))) (pcase (match-string 2 v) ("deg" (degrees-to-radians n)) ("turn" (* 2 pi n)) ("grad" (/ (* n pi) 200)) (_ n)))))
(defun wp--drawn-gradient (text s w h)
  "Gradient TEXT as `decode_gradient' (gradient.cpp) reads it."
  (string-match "\\`\\(?:-webkit-\\)?\\(repeating-\\)?\\([a-z]+\\)-gradient(" text)
  (let* ((again (match-string 1 text)) (kind (match-string 2 text)) (args (wc-arguments text)) (em (wc-get s font-size)) (first (wc-split (car args))) (head (unless (wp--stop (car args) s) first))
         (at (let ((l (cdr (member "at" head)))) (wp--ground-place (if l (string-join l " ") "50% 50%") w h em))) (cx (car at)) (cy (cdr at)) (a 0.0) (rx 0.0) (ry 0.0) (long 1.0))
    (when head (setq args (cdr args)))
    (pcase kind
      ("linear" (setq a (or (wp--angle (car head)) (if (equal (car head) "to") (let ((dx (cond ((member "left" head) -1) ((member "right" head) 1) (t 0))) (dy (cond ((member "top" head) -1) ((member "bottom" head) 1) (t 0)))) (if (and (/= dx 0) (/= dy 0)) (atan (* dx h) (* -1 dy w)) (atan dx (- dy)))) pi))
                      long (max 0.01 (+ (abs (* w (sin a))) (abs (* h (cos a)))))))
      ("conic" (setq a (or (wp--angle (cadr (member "from" head))) 0.0)))
      (_ (let* ((far (cons (max (abs cx) (abs (- w cx))) (max (abs cy) (abs (- h cy))))) (near (cons (min (abs cx) (abs (- w cx))) (min (abs cy) (abs (- h cy))))) (given (delq nil (mapcar (lambda (p) (wc-length p)) (seq-take-while (lambda (p) (not (equal p "at"))) head)))) (circle (or (member "circle" head) (= 1 (length given)))))
           (cond (given (setq rx (or (wc-used (wc--resolve (car given) em) w) 1) ry (if (cadr given) (or (wc-used (wc--resolve (cadr given) em) h) 1) rx)))
                 (t (let* ((c (if (or (member "closest-side" head) (member "closest-corner" head)) near far)) (corner (not (or (member "closest-side" head) (member "farthest-side" head)))))
                      (if circle (setq rx (if corner (sqrt (+ (* (car c) (car c) 1.0) (* (cdr c) (cdr c)))) (if (eq c near) (min (car c) (cdr c)) (max (car c) (cdr c)))) ry rx)
                        (let ((k (if corner (sqrt 2.0) 1.0))) (setq rx (* k (car c)) ry (* k (cdr c))))))))
           (setq long (max 0.01 rx)))))
    (let ((stops (wp--stops args s (if (equal kind "conic") 'turn long))))
      (when stops (format "gradient %s %d %.2f %.2f %.4f %.3f %.3f %.3f %.3f %s" kind (if again 1 0) w h a cx cy (max 0.01 rx) (max 0.01 ry) (mapconcat (lambda (p) (format "%d %.5f" (car p) (cadr p))) stops " "))))))
(defun wp--stops (args s long)
  "ARGS as ((COLOUR AT)...), AT a share of LONG (`turn': of a whole turn)."
  (let (stops)
    (dolist (a args)
      (let ((c (wp--stop a s)) (angles (and (eq long 'turn) (delq nil (mapcar #'wp--angle (wc-split a))))))
        (when c (dolist (at (or angles (cdr c) '(nil)))
                  (push (list (car c) (cond ((null at) nil) (angles (/ at (* 2 pi))) (t (let ((u (wc-used (wc--resolve at (wc-get s font-size)) (if (eq long 'turn) 1.0 long)))) (and u (/ u (float (if (eq long 'turn) 1.0 long)))))))) stops)))))
    (setq stops (nreverse stops))
    (when stops
      (unless (cadr (car stops)) (setcar (cdr (car stops)) 0.0))
      (let ((l (car (last stops)))) (unless (cadr l) (setcar (cdr l) 1.0)))
      (let ((c stops)) (while (cdr c) (if (cadr (cadr c)) (setq c (cdr c)) (let ((n 1) (e (cdr c)) (from (cadr (car c)))) (while (null (cadr (car e))) (setq e (cdr e) n (1+ n))) (let ((step (/ (- (cadr (car e)) from) (float n))) (k 1)) (setq c (cdr c)) (while (not (eq c e)) (setcar (cdr (car c)) (+ from (* k step))) (setq c (cdr c) k (1+ k))))))))
      (let ((most (cadr (car stops)))) (dolist (p stops) (setq most (max most (cadr p))) (setcar (cdr p) most)))
      stops)))
(defun wp--linear (text s x y w h r)
  (when (string-match "\\([a-z]+\\)-gradient(" text)
    (let* ((radial (equal (match-string 1 text) "radial")) (args (wc-arguments text)) (first (car args)) (angle pi) (em (wc-get s font-size)) stops)
      (cond ((equal (match-string 1 text) "conic") (setq args (seq-drop-while (lambda (a) (string-match-p "\\`\\(?:from\\|at\\) " a)) args)))
            (radial (unless (wp--stop first s) (setq args (cdr args))))
            ((string-match "\\`to \\(.*\\)" first)
             (let* ((to (split-string (match-string 1 first))) (dx (cond ((member "left" to) -1) ((member "right" to) 1) (t 0))) (dy (cond ((member "top" to) -1) ((member "bottom" to) 1) (t 0))))
               (setq args (cdr args) angle (if (and (/= dx 0) (/= dy 0)) (atan (* dx h) (* -1 dy w)) (atan dx (- dy))))))
            ((string-match "\\`\\(-?[0-9.]+\\)\\(deg\\|rad\\|turn\\|grad\\)" first)
             (let ((n (string-to-number (match-string 1 first)))) (setq args (cdr args) angle (pcase (match-string 2 first) ("deg" (degrees-to-radians n)) ("turn" (* 2 pi n)) ("grad" (/ (* n pi) 200)) (_ n)))))
            ((string-match-p "\\`in " first) (setq args (cdr args))))
      (let ((long (if radial (/ (sqrt (+ (* w w 1.0) (* h h))) 2) (+ (abs (* w (sin angle))) (abs (* h (cos angle)))))))
        (dolist (a args) (let ((c (wp--stop a s))) (when c (dolist (at (or (cdr c) '(nil))) (push (list (car c) (and at (let ((u (wc-used (wc--resolve at em) long))) (and u (> long 0) (/ u (float long)))))) stops)))))
        (setq stops (nreverse stops))
        (when stops
          ;; those that don't say where are spread between those that do
          (unless (cadr (car stops)) (setcar (cdr (car stops)) 0.0))
          (let ((l (car (last stops)))) (unless (cadr l) (setcar (cdr l) 1.0)))
          (let ((c stops)) (while (cdr c) (if (cadr (cadr c)) (setq c (cdr c)) (let ((n 1) (e (cdr c)) (from (cadr (car c)))) (while (null (cadr (car e))) (setq e (cdr e) n (1+ n))) (let ((step (/ (- (cadr (car e)) from) (float n))) (k 1)) (setq c (cdr c)) (while (not (eq c e)) (setcar (cdr (car c)) (+ from (* k step))) (setq c (cdr c) k (1+ k))))))))
          (let ((most 0.0)) (dolist (p stops) (setq most (max most (cadr p))) (setcar (cdr p) most)))
          (wp--emit (vconcat (vector 5 x y w h radial angle (aref r 0) (aref r 1) (aref r 2) (aref r 3)) stops)))))))
(defun wp--stop (a s)
  "(COLOUR AT...) of gradient argument A, or nil."
  (let (c at)
    (dolist (p (wc-split a)) (let ((k (and (null c) (wc-color p)))) (cond (k (setq c (wp--colour k s))) (t (let ((l (wc-length p))) (when l (push l at)))))))
    (and c (cons c (nreverse at)))))

;;; ── Text ────────────────────────────────────────────────────────────────

(defun wp--own-lines (b)
  "`wp-lines' with what B's own style adds."
  (let* ((s (wb-style b)) (l (wc-get s text-decoration-line)))
    (if (not (stringp l)) wp-lines
      (let ((c (wp--colour (wc-get s text-decoration-color) s)) (out wp-lines)) (dolist (k '("underline" "line-through" "overline")) (when (string-search k l) (push (list k c (wc-get s text-decoration-style)) out))) out))))
(defun wp--text-lines (k block)
  "The lines of the text of box K in BLOCK."
  (let ((l nil) (p (wb-parent k))) (while (and p (not (eq p block))) (when (eq (wb-kind p) 'inline) (push p l)) (setq p (wb-parent p)))
       (let ((wp-lines wp-lines)) (dolist (p l) (setq wp-lines (wp--own-lines p))) wp-lines)))
(defun wp--text (f x y block)
  "Fragment F of the lines of BLOCK, which is at X Y."
  (when (stringp (aref f 4))
    (let* ((k (aref f 5)) (s (wb-style k)) (text (aref f 4)) (x (+ x (aref f 0))) (w (aref f 2)) (base (+ y (aref f 6))) (top (+ y (aref f 1))) (h (aref f 3)) (i wp-ntexts))
      (unless (wp--hidden-p s)
        (setq wp-ntexts (1+ wp-ntexts))
        (push (vector x top w h text s wp-layer) wp-texts)
        (wp--note x top w h k (list 'text i))
        (wp--marked i text s x top w h)
        (wp--glyphs text s x base w)
        (when (or wp-lines (not (eq (wb-parent k) block)))
          (dolist (l (wp--text-lines k block))
            (let* ((size (wc-get s font-size)) (thick (max 1 (fround (/ size 16.0))))) (wp--emit (vector 16 x (+ base (pcase (car l) ("underline" (* 0.11 size)) ("overline" (* -0.9 size)) (_ (* -0.3 size)))) w thick (nth 1 l) (pcase (nth 2 l) ('dotted 1) ('dashed 2) ('wavy 3) ('double 4) (_ 0)))))))))))
(defun wp--glyphs (text s x base w &optional colour)
  (unless (string-blank-p text)
    (let ((sp (wc-get s letter-spacing)) (shadow (wc-get s text-shadow)))
      (when (stringp shadow)
        (let* ((p (wc-split (car (wc--split-commas shadow)))) (c (seq-some (lambda (q) (let ((k (wc-color q))) (and (integerp k) k))) p)) (n (delq nil (mapcar (lambda (q) (let ((l (wc-length q))) (and l (wc-used (wc--resolve l (wc-get s font-size)) 0)))) p))))
          (when (and c (nth 1 n) (< (or (nth 2 n) 0) 3)) (wp--emit (vector 3 (+ x (nth 0 n)) (+ base (nth 1 n)) w text c (wc-get s font-size) (wc-get s font-weight) (not (eq (wc-get s font-style) 'normal)) (wl-family s) (if (numberp sp) sp 0))))))
      (wp--emit (vector 3 x base w text (or colour (wc-get s color)) (wc-get s font-size) (wc-get s font-weight) (not (eq (wc-get s font-style) 'normal)) (wl-family s) (if (numberp sp) sp 0))))))
(defun wp--marker (b)
  (let* ((s (wb-style b)) (m (wb-marker b)) (f (wc-get s font-size)) (line (wp--first-line b)) (base (if line (car line) (+ (wb-sy b) (wb-bt b) (wb-pt b) (wl--ascent s)))) (x (+ (wb-sx b) (wb-bl b) (wb-pl b))) (c (wc-get s color)))
    (unless (or (wp--hidden-p s) (null m))
      (if (stringp m) (let ((w (wl-text-width m s))) (wp--glyphs m s (- x w (* 0.45 f)) base w))
        (let* ((d (* 0.36 f)) (x (- x d (* 0.55 f))) (y (- base (* 0.3 f) (/ d 2.0))) (r (/ d 2.0)))
          (pcase m ('disc (wp--emit (vector 1 x y d d c r r r r))) ('circle (wp--emit (vector 2 x y d d 1 1 1 1 c c c c r r r r))) (_ (wp--emit (vector 1 x y d d c 0 0 0 0)))))))))
(defun wp--first-line (b)
  "(BASELINE) of the first text in B, on the page."
  (let ((f (seq-find (lambda (f) (stringp (aref f 4))) (wb-lines b)))) (if (and f (not (eq (wb-kind b) 'inline))) (list (+ (wb-sy b) (aref f 6))) (seq-some (lambda (k) (and (not (memq (wb-kind k) '(text br))) (not (wl--absolute-p k)) (wp--first-line k))) (wb-kids b)))))

;;; ── What isn't text ─────────────────────────────────────────────────────

(defun wp--replaced (b)
  (let* ((n (wb-node b)) (s (wb-style b)) (x (+ (wb-sx b) (wb-bl b) (wb-pl b))) (y (+ (wb-sy b) (wb-bt b) (wb-pt b))) (w (- (wb-w b) (wl--ibw b))) (h (- (wb-h b) (wl--ibh b))))
    (unless (or (wp--hidden-p s) (<= w 0) (<= h 0))
      (if (wb-pseudo b) (let ((u (wb-info b))) (when (stringp u) (wp--picture (wpg--picture wp-page (condition-case nil (wdm-url u (wpg-base wp-page)) (error u))) b s x y w h)))
        (pcase (wd-tag n)
          ((or 'img 'video) (let ((e (wpg--picture-of wp-page n))) (if (and e (eq (aref e 0) 'here)) (wp--picture e b s x y w h) (unless (and e (eq (aref e 0) 'coming)) (wp--alt n s x y w h)))))
          ('canvas (let ((k (plist-get (wd-state n) :canvas-key)) (z (wdc-size n))) (when k (wp--picture (vector 'here (car z) (cdr z) k) b s x y w h))))
          ('svg (wp--emit (vector 14 x y w h (wp--svg n s w h) 0)))
          ('input (wp--input b n s x y w h)) ('textarea (wp--area b n s x y w h))
          ('select (let* ((o (wdm--selected n)) (f (wc-get s font-size)) (cy (+ y (/ h 2.0))))
                     (wp--cutting x y w h (lambda () (wp--line-text (if o (string-trim (replace-regexp-in-string "[ \t\n]+" " " (or (wd-attr o 'label) (wd-text-content o)))) "") s x y w h)))
                     (unless (or (eq (wc-get s appearance) 'none) (assq 'multiple (wd-attrs n))) (wp--glyphs "⌄" s (+ x w 5) (+ cy (* 0.22 f)) (* 0.6 f)))))
          ((or 'progress 'meter)
           (let* ((v (string-to-number (or (wd-attr n 'value) "0"))) (most (string-to-number (or (wd-attr n 'max) "1"))) (k (if (> most 0) (max 0 (min 1 (/ v (float most)))) 0)) (r (/ h 2.0))) (wp--emit (vector 1 x y (* w k) h #xff2f7de1 r r r r)))))))))
(defun wp--cutting (x y w h f) (wp--in (vector 7 x y w h 0) (vector 'clip wp-layer x y w h) (funcall f)))
(defun wp--picture (e b s x y w h)
  (when (and e (eq (aref e 0) 'here))
    (let* ((iw (float (max 1 (aref e 1)))) (ih (float (max 1 (aref e 2)))) (fit (wc-get s object-fit)) (k (pcase fit ('contain (min (/ w iw) (/ h ih))) ('cover (max (/ w iw) (/ h ih))) ('none 1.0) ('scale-down (min 1.0 (/ w iw) (/ h ih)))))
           (dw (if k (* k iw) w)) (dh (if k (* k ih) h)) (at (if k (wp--ground-place (let ((p (wc-get s object-position))) (if (stringp p) p "50% 50%")) (- w dw) (- h dh) (wc-get s font-size)) '(0 . 0))) (r (aref (wp--radii b (wb-w b) (wb-h b)) 0)))
      (wp--emit (vector 4 x y w h (aref e 3) (+ x (car at)) (+ y (cdr at)) dw dh nil nil (max 0 (- r (max (wb-bl b) (wb-pl b)))))))))
(defun wp--alt (n s x y w h)
  (let ((alt (or (wd-attr n 'alt) ""))) (unless (string-blank-p alt) (wp--cutting x y w h (lambda () (wp--glyphs alt s x (+ y (wl--ascent s)) (wl-text-width alt s)))))))
(defun wp--hex (c) (format "#%06x" (logand c #xffffff)))
(defun wp--svg (n s w h)
  "The text of <svg> N as it looks here, a picture of its own."
  (let ((key (list (wd-style n) w h (wpg-svg-tick n)))  (had (plist-get (wd-state n) :svg)))
    (if (and had (equal (car had) key)) (cdr had)
      (let ((text (concat "<svg xmlns=\"http://www.w3.org/2000/svg\"" (format " width=\"%s\" height=\"%s\"" w h) (wp--svg-attrs n '(width height xmlns style class) s) (wp--svg-paint n s) ">" (mapconcat (lambda (k) (wp--svg-node k s 0)) (wd-children n) "") "</svg>")))
        (setf (wd-state n) (plist-put (wd-state n) :svg (cons key text))) text))))
(defun wpg-svg-tick (n) (let ((k 0)) (wd-walk n (lambda (x) (setq k (logand #xffffff (+ (* k 31) (sxhash-eq x) (let ((j 0)) (dolist (a (wd-attrs x)) (setq j (logand #xffffff (+ (* j 7) (sxhash-equal (cdr a)))))) j)))))) k))
(defun wp--svg-attrs (n skip s)
  (mapconcat (lambda (a) (if (or (memq (car a) skip) (string-prefix-p "on" (symbol-name (car a)))) "" (format " %s=\"%s\"" (car a) (wh-escape (let ((case-fold-search t)) (replace-regexp-in-string "currentcolor" (wp--hex (wc-get s color)) (format "%s" (or (cdr a) "")) t t)) t)))) (wd-attrs n) ""))
(defun wp--svg-paint (n s)
  "What the sheets say of how N is filled and drawn."
  (let ((one (lambda (attr v) (cond ((or (null v) (eq v 'none)) (if (or (assq attr (wd-attrs n)) (eq attr 'stroke)) "" (format " %s=\"none\"" attr))) ((integerp v) "")
                                    ((stringp v) (let ((c (wc-color v))) (cond ((eq c 'currentcolor) (format " %s=\"%s\"" attr (wp--hex (wc-get s color)))) ((integerp c) (if (= 0 (ash c -24)) (format " %s=\"none\"" attr) (format " %s=\"%s\"" attr (wp--hex c)))) (t ""))))))))
    (concat (funcall one 'fill (wc-get s fill)) (funcall one 'stroke (wc-get s stroke)))))
(defun wp--svg-node (n ps depth)
  (pcase (wd-type n)
    (3 (wh-escape (or (wd-text n) "")))
    (1 (let* ((s (or (wd-style n) (setf (wd-style n) (wpg--style n nil ps)))) (tag (wd-tag n)))
         (cond ((or (> depth 12) (eq (wc-get s display) 'none) (memq tag '(style script title desc metadata))) "")
               ((eq tag 'use)
                (let* ((ref (or (wd-attr n 'href) (wd-attr n 'xlink:href) "")) (to (and (string-prefix-p "#" ref) (wd-by-id (substring ref 1)))))
                  (if (null to) ""
                    (concat (format "<g transform=\"translate(%s %s)\"%s>" (or (wd-attr n 'x) 0) (or (wd-attr n 'y) 0) (wp--svg-paint n s))
                            (if (eq (wd-tag to) 'symbol) (concat "<svg" (wp--svg-attrs to '(id class style) s) ">" (mapconcat (lambda (k) (wp--svg-node k s (1+ depth))) (wd-children to) "") "</svg>") (wp--svg-node to s (1+ depth))) "</g>"))))
               ;; (paint is inherited, so only where it is another than the parent's)
               (t (let ((other (not (and (equal (wc-get s fill) (wc-get ps fill)) (equal (wc-get s stroke) (wc-get ps stroke)) (eql (wc-get s color) (wc-get ps color))))) (paint nil))
                    (setq paint (if other (wp--svg-paint n s) ""))
                    (concat "<" (symbol-name tag) (wp--svg-attrs n (append (and (string-search " fill=" paint) '(fill)) (and (string-search " stroke=" paint) '(stroke)) '(class)) s) paint ">" (mapconcat (lambda (k) (wp--svg-node k s (1+ depth))) (wd-children n) "") "</" (symbol-name tag) ">"))))))
    (_ "")))

;;; ── Controls ────────────────────────────────────────────────────────────

(defun wp--base (s y h) "Where text of style S stands in the middle of a line Y, H." (+ y (/ (- h (wl--ascent s) (wl--descent s)) 2.0) (wl--ascent s)))
(defun wp--line-text (text s x y w h &optional colour align)
  (let ((tw (wl-text-width text s))) (wp--glyphs text s (pcase (or align (wc-get s text-align)) ('center (+ x (/ (- w tw) 2.0))) ((or 'right 'end) (+ x (- w tw))) (_ x)) (wp--base s y h) tw colour)))
(defun wp--field-text (n) "What field N shows for its value." (let ((v (wdm-value n))) (if (equal (wd-attr n 'type) "password") (make-string (length v) ?•) v)))
(defun wp--field-shift (n s w)
  "How far the text of one-line field N is moved, for its caret to be in sight."
  (if (not (eq n wc-focused)) 0
    (let* ((v (wp--field-text n)) (c (min (length v) (or (plist-get (wd-state n) :caret) (length v)))) (at (wl-text-width (substring v 0 c) s)) (all (wl-text-width v s)) (now (or (plist-get (wd-state n) :shift) 0)))
      (setq now (max 0 (min (cond ((< at now) at) ((> (- at now) (- w 2)) (- at (- w 2))) (t now)) (max 0 (- (+ all 2) w)))))
      (setf (wd-state n) (plist-put (wd-state n) :shift now)) now)))
(defun wp--input (b n s x y w h)
  (let ((type (wpg--input-type n)) (c #xff2f7de1))
    (pcase type
      ((or "checkbox" "radio")
       (unless (eq (wc-get s appearance) 'none)
         (let* ((on (wd-checked-p n)) (bx (wb-sx b)) (by (wb-sy b)) (d (min (wb-w b) (wb-h b))) (r (if (equal type "radio") (/ d 2.0) 2.5)) (off (wc--disabled-p n)))
           (wp--emit (vector 1 bx by d d (cond ((and on off) #xffa0a0a0) (on c) (t #xffffffff)) r r r r))
           (unless on (wp--emit (vector 2 bx by d d 1 1 1 1 #xff767676 #xff767676 #xff767676 #xff767676 r r r r)))
           (when on (if (equal type "radio") (let* ((k (* d 0.4)) (e (/ (- d k) 2.0)) (q (/ k 2.0))) (wp--emit (vector 1 (+ bx e) (+ by e) k k #xffffffff q q q q)))
                      (wp--emit (vector 14 bx by d d "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 13 13\"><path d=\"M3 6.8 L5.4 9.2 L10 4\" fill=\"none\" stroke=\"#ffffff\" stroke-width=\"1.8\"/></svg>" 0)))))))
      ((or "submit" "button" "reset") (wp--line-text (wd-control-label n) s x y w h nil 'center))
      ("image" (let ((e (wpg--picture-of wp-page n))) (wp--picture e b s x y w h)))
      ("range" (let* ((num (lambda (a d) (let ((v (wd-attr n a))) (if v (string-to-number v) d)))) (lo (funcall num 'min 0)) (hi (funcall num 'max 100)) (v (string-to-number (or (wdm-value n) "50"))) (k (if (> hi lo) (max 0 (min 1 (/ (- v lo) (float (- hi lo))))) 0)) (cy (+ y (/ h 2.0))) (cx (+ x 7 (* k (- w 14)))))
                 (wp--emit (vector 1 x (- cy 2) w 4 #xffd0d0d0 2 2 2 2)) (wp--emit (vector 1 x (- cy 2) (- cx x) 4 c 2 2 2 2)) (wp--emit (vector 1 (- cx 7) (- cy 7) 14 14 c 7 7 7 7))))
      ("color" (wp--emit (vector 1 x y w h (let ((k (wc-color (or (wdm-value n) "#000")))) (if (integerp k) k #xff000000)) 0 0 0 0)))
      ("file" (wp--line-text "Choose File   No file chosen" s x y w h))
      ("hidden" nil)
      (_ (wp--cutting x y w h
           (lambda ()
             (let* ((v (wp--field-text n)) (hint (wd-attr n 'placeholder)) (x (- x (wp--field-shift n s w))) (th (wl-line-height s)) (ty (+ y (/ (- h th) 2.0))))
               (when (eq n wc-focused) (wp--field-marks n s v x ty th))
               (if (string-empty-p v) (when hint (wp--line-text hint s x y w h (wp--faint s)))
                 (wp--line-text v s x y w h nil (if (eq n wc-focused) 'left nil)))
               (when (eq n wc-focused) (wp--caret s x ty th v (or (plist-get (wd-state n) :caret) (length v)))))))))))
(defun wp--faint (s) (let ((c (wc-get s color))) (logior (ash (/ (* 140 (ash c -24)) 255) 24) (logand c #xffffff))))
(defun wp--caret (s x y h text at)
  "The caret at character AT of TEXT, a line drawn from X."
  (let* ((at (max 0 (min (length text) at))) (on (if (< at (length text)) (substring text at (1+ at)) "n")))
    (wp--emit (vector 15 (+ x (wl-text-width (substring text 0 at) s)) y h (wc-get s color) (wl-text-width on s)))))
(defun wp--field-marks (n s v x y h)
  (let ((e (wpg--ends n))) (when (/= (car e) (cdr e)) (let ((a (wl-text-width (substring v 0 (min (length v) (car e))) s)) (b (wl-text-width (substring v 0 (min (length v) (cdr e))) s))) (wp--emit (vector 1 (+ x a) y (- b a) h wp-selection-colour 0 0 0 0))))))
(defun wp--area-lines (v s w)
  "The lines of textarea text V in W: (START . TEXT)..."
  (let ((from 0) out)
    (dolist (line (split-string v "\n"))
      (let ((start 0) (len (length line)))
        (while (progn
                 (let ((e len))
                   (when (> (wl-text-width (substring line start) s) w)
                     (let ((lo (1+ start)) (hi len)) (while (< lo hi) (let ((m (/ (+ lo hi 1) 2))) (if (<= (wl-text-width (substring line start m) s) w) (setq lo m) (setq hi (1- m))))) (setq e (max (1+ start) lo)))
                     (let ((sp (cl-position ?\s line :start start :end e :from-end t))) (when (and sp (> sp start)) (setq e (1+ sp)))))
                   (push (cons (+ from start) (substring line start e)) out) (setq start e))
                 (< start len))))
      (setq from (+ from (length line) 1)))
    (nreverse out)))
(defun wp--area (b n s x y w h)
  (let* ((v (wdm-value n)) (lh (wl-line-height s)) (hint (wd-attr n 'placeholder)) (lines (wp--area-lines v s w)) (all (* lh (length lines))) (e (wpg--ends n)) (caret (min (length v) (or (plist-get (wd-state n) :caret) (length v)))) (focused (eq n wc-focused)))
    (setf (wb-sh b) (+ all (wb-pt b) (wb-pb b)))
    ;; its caret stays in sight
    (when focused
      (let* ((i (max 0 (1- (length (seq-take-while (lambda (l) (<= (car l) caret)) lines))))) (top (* i lh)) (at (cdr (wpg-scrolled wp-page n))) (to (cond ((< top at) top) ((> (+ top lh) (+ at h)) (- (+ top lh) h)) (t at))))
        (unless (= to at) (setf (wd-state n) (plist-put (plist-put (wd-state n) :scroll (cons 0 (max 0 to))) :scroll-seq (1+ (or (plist-get (wd-state n) :scroll-seq) 0)))))))
    (wp--cut b
      (lambda ()
        (if (string-empty-p v) (when hint (let ((ty y)) (dolist (l (wp--area-lines hint s w)) (wp--line-text (cdr l) s x ty w lh (wp--faint s)) (setq ty (+ ty lh)))))
          (let ((ty y))
            (dolist (l lines)
              (let* ((from (car l)) (text (cdr l)) (to (+ from (length text))))
                (when (and focused (< (car e) (cdr e)) (< (car e) (1+ to)) (> (cdr e) from))
                  (let ((a (wl-text-width (substring text 0 (max 0 (- (car e) from))) s)) (z (wl-text-width (substring text 0 (min (length text) (- (cdr e) from))) s))) (wp--emit (vector 1 (+ x a) ty (max 3 (- z a)) lh wp-selection-colour 0 0 0 0))))
                (wp--line-text text s x ty w lh)
                (setq ty (+ ty lh))))))
        (when focused
          (let* ((i (max 0 (1- (length (seq-take-while (lambda (l) (<= (car l) caret)) lines))))) (l (nth i lines))) (wp--caret s x (+ y (* i lh)) lh (cdr l) (- caret (car l)))))))))

;;; ── The pointer ─────────────────────────────────────────────────────────

(defun wp--map (layer x y seen)
  "Where window point X, Y is in LAYER, or `out' if LAYER doesn't show there.  SEEN: what was worked out."
  (if (null layer) (cons (+ x (wpg-sx wp-page)) (+ y (wpg-sy wp-page)))
    (or (gethash layer seen)
        (puthash layer
                 (if (eq (aref layer 0) 'fixed) (cons x y)
                   (let ((p (wp--map (aref layer 1) x y seen)))
                     (if (eq p 'out) p
                       (pcase (aref layer 0)
                         ((or 'clip 'scroll) (if (and (<= (aref layer 2) (car p) (+ (aref layer 2) (aref layer 4))) (<= (aref layer 3) (cdr p) (+ (aref layer 3) (aref layer 5))))
                                                 (if (eq (aref layer 0) 'clip) p (let ((s (wpg-scrolled wp-page (aref layer 6)))) (cons (+ (car p) (car s)) (+ (cdr p) (cdr s))))) 'out))
                         ('shift (cons (- (car p) (aref layer 2)) (- (cdr p) (aref layer 3))))
                         ('sticky (cons (car p) (- (cdr p) (wp--stuck layer))))))))
                 seen))))
(defun wp--stuck (layer)
  "How far down sticky LAYER is from its place."
  (let ((p (aref layer 1)) (at nil)) (while (and p (not at)) (if (eq (aref p 0) 'scroll) (setq at (+ (aref p 3) (cdr (wpg-scrolled wp-page (aref p 6))))) (if (eq (aref p 0) 'fixed) (setq at 0 p nil) (setq p (aref p 1)))))
       (max 0 (min (aref layer 4) (- (+ (or at (wpg-sy wp-page)) (aref layer 2)) (aref layer 3))))))
(defun wp-hit (page x y)
  "`wpg-hit-function': (NODE . WHAT) under X, Y of PAGE's window."
  (unless (wpg-hits page) (wp-paint page))
  (let ((wp-page page) (seen (make-hash-table :test 'eq)) (l (car (wpg-hits page))) r)
    (while (and l (not r))
      (let* ((h (car l)) (p (wp--map (aref h 5) x y seen)))
        (when (and (consp p) (<= (aref h 0) (car p)) (< (car p) (+ (aref h 0) (aref h 2))) (<= (aref h 1) (cdr p)) (< (cdr p) (+ (aref h 1) (aref h 3)))) (setq r h)))
      (setq l (cdr l)))
    (and r (let ((n (wp--node (aref r 4)))) (and n (cons n (aref r 6)))))))

(defun wp--char-at (text s x)
  "The place in TEXT nearest to X from its start."
  (let ((lo 0) (hi (length text)))
    (while (< lo hi) (let ((m (/ (+ lo hi) 2))) (if (< (/ (+ (wl-text-width (substring text 0 m) s) (wl-text-width (substring text 0 (1+ m)) s)) 2.0) x) (setq lo (1+ m)) (setq hi m))))
    lo))
(defun wp-caret-at (page n x y)
  "`wpg-caret-function': the character of field N at X, Y of PAGE's window."
  (let ((r (wpg-rect page n)) (b (wd-boxes n)) (wp-page page))
    (when r
      (let* ((s (wb-style b)) (v (wp--field-text n)) (px (- (+ x (wpg-sx page)) (nth 0 r) (wb-bl b) (wb-pl b))) (py (- (+ y (wpg-sy page)) (nth 1 r) (wb-bt b) (wb-pt b))) (w (- (wb-w b) (wl--ibw b))))
        (if (eq (wd-tag n) 'textarea)
            (let* ((lines (wp--area-lines v s w)) (i (max 0 (min (1- (length lines)) (floor (+ py (cdr (wpg-scrolled page n))) (wl-line-height s))))) (l (nth i lines))) (+ (car l) (wp--char-at (cdr l) s px)))
          (wp--char-at v s (+ px (wp--field-shift n s w))))))))

;;; ── Selecting ───────────────────────────────────────────────────────────

;;; A page's selection is (ANCHOR . POINT), each (TEXT . CHARACTER): which of the texts on the page, and where in it.

(defun wp--before-p (a b) (or (< (car a) (car b)) (and (= (car a) (car b)) (< (cdr a) (cdr b)))))
(defun wp--selected (page) (let ((s (wpg-selection page))) (and s (if (wp--before-p (cdr s) (car s)) (cons (cdr s) (car s)) s))))
(defun wp--marked (i text s x y w h)
  "Mark what is selected of text I, and what is looked for."
  (let ((sel (wp--selected wp-page)) (found (and (wpg-marks wp-page) (gethash i (wpg-marks wp-page)))))
    ;; (the page may be another by now: then it isn't there)
    (when (and found (equal (aref found 0) text))
      (dolist (m (aref found 1))
        (let ((a (wl-text-width (substring text 0 (car m)) s)) (b (wl-text-width (substring text 0 (cdr m)) s))) (wp--emit (vector 1 (+ x a) y (- b a) h wp-found-colour 0 0 0 0)))))
    (when (and sel (<= (car (car sel)) i (car (cdr sel))))
      (let ((a (if (= i (car (car sel))) (wl-text-width (substring text 0 (min (length text) (cdr (car sel)))) s) 0)) (b (if (= i (car (cdr sel))) (wl-text-width (substring text 0 (min (length text) (cdr (cdr sel)))) s) w)))
        (when (> b a) (wp--emit (vector 1 (+ x a) y (- b a) h wp-selection-colour 0 0 0 0)))))))
(defun wp--text-near (page x y)
  "(TEXT . CHARACTER) nearest to X, Y of PAGE's window."
  (unless (wpg-hits page) (wp-paint page))
  (let ((wp-page page) (seen (make-hash-table :test 'eq)) (texts (cdr (wpg-hits page))) best (d 1e18) (i 0))
    (while (< i (length texts))
      (let* ((e (aref texts i)) (p (wp--map (aref e 6) x y seen)))
        (when (consp p)
          (let* ((dy (max 0 (- (aref e 1) (cdr p)) (- (cdr p) (+ (aref e 1) (aref e 3))))) (dx (max 0 (- (aref e 0) (car p)) (- (car p) (+ (aref e 0) (aref e 2))))) (k (+ (* 1000 dy) dx)))
            (when (< k d) (setq d k best (cons i (wp--char-at (aref e 4) (aref e 5) (- (car p) (aref e 0)))))))))
      (setq i (1+ i)))
    best))
(defun wp-select (page h x y count extend)
  "`wpg-select-function'."
  (let ((at (and (or extend (eq (car-safe (cdr h)) 'text)) (wp--text-near page x y))) (was (wpg-selection page)))
    (setf (wpg-selection page)
          (cond ((null at) (let ((n (wp--text-near page x y))) (and n (cons n n)))) ((and extend was) (cons (car was) at))
                ((= count 1) (cons at at))
                (t (let* ((texts (cdr (wpg-hits page))) (e (aref texts (car at))) (v (aref e 4)))
                     (if (= count 2) (let ((a (wpg--word v (min (length v) (1+ (cdr at))) -1))) (cons (cons (car at) a) (cons (car at) (wpg--word v a 1))))
                       ;; the third time: all of the lines of its block that are next to each other
                       (let ((a (car at)) (b (car at)) (near (lambda (p q) (< (abs (- (aref (aref texts p) 1) (aref (aref texts q) 1))) (* 2.2 (aref e 3)))))) (while (and (> a 0) (funcall near a (1- a))) (setq a (1- a))) (while (and (< (1+ b) (length texts)) (funcall near b (1+ b))) (setq b (1+ b)))
                            (cons (cons a 0) (cons b (length (aref (aref texts b) 4))))))))))
    (when (or was (wpg-selection-p page)) (wpg-repaint page))))
(defun wp-drag (page x y)
  "The pointer moves with the button held: select up to X, Y."
  (or (wpg-drag-field page x y)
      (let ((s (wpg-selection page)) (at (wp--text-near page x y))) (when (and s at (not (equal at (cdr s)))) (setf (wpg-selection page) (cons (car s) at)) (wpg-repaint page) t))))
(defun wp-select-all (page) (unless (wpg-hits page) (wp-paint page)) (let* ((texts (cdr (wpg-hits page))) (n (length texts))) (when (> n 0) (setf (wpg-selection page) (cons '(0 . 0) (cons (1- n) (length (aref (aref texts (1- n)) 4))))) (wpg-repaint page))))
(defun wp-selected-text (page)
  "What is selected on PAGE, or nil."
  (let ((s (wp--selected page)) (texts (cdr (wpg-hits page))) (y nil) (out ""))
    (when (and s (not (equal (car s) (cdr s))))
      (cl-loop for i from (car (car s)) to (min (1- (length texts)) (car (cdr s))) do
               (let* ((e (aref texts i)) (v (aref e 4)) (b (if (= i (car (cdr s))) (min (length v) (cdr (cdr s))) (length v))) (a (if (= i (car (car s))) (min b (cdr (car s))) 0)) (mid (+ (aref e 1) (/ (aref e 3) 2.0))))
                 (when y (setq out (cond ((< (abs (- mid y)) (* 0.6 (aref e 3))) out) ((< (- mid y) (* 1.7 (aref e 3))) (if (string-match-p "[ \n]\\'" out) out (concat out " "))) (t (concat (string-trim-right out) "\n\n")))))
                 (setq y mid out (concat out (substring v a b)))))
      (string-trim out))))

(defun wp-find (page query dir case)
  "Select where QUERY is on PAGE: the place after what is selected (DIR `next'),
the one before it (`previous'), or the first from where that begins (`here',
while it is being typed).  CASE: capitals matter.  (K N . TEXT): it is the
Kth of N and in TEXT, an entry of the page's texts; nil when it is nowhere."
  (unless (wpg-hits page) (wp-paint page))
  (let* ((texts (cdr (wpg-hits page))) (n (length texts)) (case-fold-search (not case)) (starts (make-vector (1+ n) 0)) (parts nil) (at 0) (y nil))
    ;; the page's text as one string, each run's place in it kept; a new line between runs that aren't beside each other
    (dotimes (i n)
      (let* ((e (aref texts i)) (v (aref e 4)) (mid (+ (aref e 1) (/ (aref e 3) 2.0))) (gap (if (and y (>= (abs (- mid y)) (* 0.6 (aref e 3)))) "\n" "")))
        (push gap parts) (setq at (+ at (length gap)))
        (aset starts i at) (push v parts) (setq at (+ at (length v)) y mid)))
    (aset starts n at)
    (let* ((all (apply #'concat (nreverse parts))) (re (replace-regexp-in-string "[ \t]+" "[ \n]+" (regexp-quote query) t t)) (hits nil) (from 0)
           (place (lambda (off) (let ((i 0)) (while (and (< (1+ i) n) (<= (aref starts (1+ i)) off)) (setq i (1+ i))) (cons i (max 0 (min (length (aref (aref texts i) 4)) (- off (aref starts i))))))))
           (sel (wp--selected page)) (top (lambda (off) (aref (aref texts (car (funcall place off))) 1)))
           ;; places go down the page (what floats is drawn, and so listed, before the text it stands in): (HOW FAR DOWN . IN THE STRING)
           (before (lambda (p q) (or (< (car p) (car q)) (and (= (car p) (car q)) (< (cdr p) (cdr q)))))) spots
           ;; nothing is selected: from what is in sight
           (cur (if (and sel (> n 0)) (let ((off (+ (aref starts (min (1- n) (car (car sel)))) (cdr (car sel))))) (cons (funcall top off) off)) (cons (wpg-sy page) -1))))
      (setf (wpg-marks page) nil)
      (when (> n 0)
        (while (and (< from (length all)) (string-match re all from))
          (push (cons (match-beginning 0) (match-end 0)) hits)
          (setq from (max (1+ (match-beginning 0)) (match-end 0))))
        (setq hits (vconcat (nreverse hits)))
        (when (> (length hits) 0) (setf (wpg-marks page) (wp--marks texts starts hits)))
        (setq spots (mapcar (lambda (h) (cons (cons (funcall top (car h)) (car h)) (cdr h))) hits) spots (sort spots (lambda (a b) (funcall before (car a) (car b))))
              hits (vconcat (mapcar (lambda (s) (cons (cdr (car s)) (cdr s))) spots)) spots (vconcat (mapcar #'car spots)))
        (when (> (length hits) 0)
          (let* ((count (length hits))
                 (k (pcase dir
                      ('previous (let ((i (1- count))) (while (and (>= i 0) (not (funcall before (aref spots i) cur))) (setq i (1- i))) (if (< i 0) (1- count) i)))
                      (_ (let ((i 0) (after (if (eq dir 'next) (cons (car cur) (1+ (cdr cur))) cur))) (while (and (< i count) (funcall before (aref spots i) after)) (setq i (1+ i))) (if (= i count) 0 i)))))
                 (h (aref hits k)) (a (funcall place (car h))) (b (funcall place (cdr h))))
            ;; (an end that falls on a run's first letter is the end of the run before it)
            (when (and (= (cdr b) 0) (> (car b) (car a))) (setq b (cons (1- (car b)) (length (aref (aref texts (1- (car b))) 4)))))
            (setf (wpg-selection page) (cons a b))
            (wpg-repaint page)
            (cons (1+ k) (cons count (aref texts (car a))))))))))

(defun wp--marks (texts starts hits)
  "HITS as each of TEXTS has them: I -> [TEXT ((FROM . TO)...)]."
  (let ((h (make-hash-table :test 'eql)) (i 0) (n (length texts)))
    (dotimes (k (min (length hits) 5000))
      (let* ((hit (aref hits k)) (from (car hit)))
        (while (and (< (1+ i) n) (<= (aref starts (1+ i)) from)) (setq i (1+ i)))
        ;; (one may go on in the next)
        (let ((j i))
          (while (and (< j n) (< (aref starts j) (cdr hit)))
            (let* ((v (aref (aref texts j) 4)) (a (max 0 (- from (aref starts j)))) (b (min (length v) (- (cdr hit) (aref starts j)))) (e (or (gethash j h) (puthash j (vector v nil) h))))
              (when (< a b) (aset e 1 (cons (cons a b) (aref e 1)))))
            (setq j (1+ j))))))
    h))

(setq wpg-hit-function #'wp-hit wpg-select-function #'wp-select wpg-caret-function #'wp-caret-at)
(provide 'web-paint)
;;; web-paint.el ends here
