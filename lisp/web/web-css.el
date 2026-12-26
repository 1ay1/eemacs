;;; web-css.el --- style sheets, and what each element looks like  -*- lexical-binding: t -*-

;;; A sheet is read into rules, kept by what their last part asks for (an id, a
;;; class, a tag), so an element is tried against few of them.  What wins is an
;;; element's style: a vector, a place a property, lengths in pixels already
;;; but for what depends on the layout: (% . N) or (expr . TREE).
;;;
;;; Elements that match the same rules under the same parent share one style.
;;; Transitions and animations are shown as they end.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)
(require 'web-html)

(eval-and-compile
  (defconst wc--table
    ;; NAME INITIAL TYPE INHERITED
    '((vars nil raw t) (serial nil raw) (font-cache nil raw) (container-type normal kw) (container-name none raw) (was-inline none kw)
      (display inline kw) (position static kw) (float none kw) (clear none kw) (top auto lena) (right auto lena) (bottom auto lena) (left auto lena) (z-index auto int)
      (width auto lena) (height auto lena) (min-width auto lena) (min-height auto lena) (max-width none lena) (max-height none lena) (box-sizing content-box kw)
      (margin-top 0 lena) (margin-right 0 lena) (margin-bottom 0 lena) (margin-left 0 lena) (padding-top 0 len) (padding-right 0 len) (padding-bottom 0 len) (padding-left 0 len)
      (border-top-width 3 bw) (border-right-width 3 bw) (border-bottom-width 3 bw) (border-left-width 3 bw)
      (border-top-style none kw) (border-right-style none kw) (border-bottom-style none kw) (border-left-style none kw)
      (border-top-color currentcolor color) (border-right-color currentcolor color) (border-bottom-color currentcolor color) (border-left-color currentcolor color)
      (border-top-left-radius 0 len) (border-top-right-radius 0 len) (border-bottom-right-radius 0 len) (border-bottom-left-radius 0 len)
      (color #xff000000 color t) (background-color 0 color) (background-image none raw) (background-size auto raw) (background-position "0% 0%" raw) (background-repeat repeat kw)
      (font-size 16 fs t) (font-weight 400 fw t) (font-style normal kw t) (font-family "serif" raw t) (line-height normal lh t) (letter-spacing 0 len t) (word-spacing 0 len t)
      (text-align start kw t) (text-decoration-line none raw) (text-decoration-color currentcolor color) (text-decoration-style solid kw) (text-transform none kw t) (text-indent 0 len t) (white-space normal kw t) (word-break normal kw t)
      (overflow-wrap normal kw t) (vertical-align baseline va) (overflow-x visible kw) (overflow-y visible kw) (visibility visible kw t) (opacity 1 num) (cursor auto kw t) (text-overflow clip kw)
      (list-style-type disc kw t) (list-style-position outside kw t) (list-style-image none raw t)
      (flex-direction row kw) (flex-wrap nowrap kw) (justify-content normal kw) (align-items normal kw) (align-content normal kw) (align-self auto kw) (justify-items normal kw) (justify-self auto kw)
      (flex-grow 0 num) (flex-shrink 1 num) (flex-basis auto lena) (order 0 int) (row-gap normal lena) (column-gap normal lena)
      (grid-template-columns none raw) (grid-template-rows none raw) (grid-template-areas none raw) (grid-auto-flow row raw) (grid-auto-columns auto raw) (grid-auto-rows auto raw)
      (grid-column-start auto raw) (grid-column-end auto raw) (grid-row-start auto raw) (grid-row-end auto raw)
      (table-layout auto kw) (border-collapse separate kw t) (border-spacing-x 0 len t) (border-spacing-y 0 len t) (caption-side top kw t)
      (content normal raw) (pointer-events auto kw t) (transform none raw) (box-shadow none raw) (object-fit fill kw) (object-position "50% 50%" raw) (aspect-ratio auto raw) (user-select auto kw)
      (outline-width 3 bw) (outline-style none kw) (outline-color currentcolor color) (outline-offset 0 len) (line-clamp none raw) (clip auto raw) (clip-path none raw) (content-visibility visible kw)
      (animation-name none raw) (animation-iteration-count "1" raw) (counter-reset none raw) (counter-increment none raw) (color-scheme normal raw t) (columns auto raw) (direction ltr kw t) (quotes auto raw t)
      (fill #xff000000 raw t) (stroke none raw t) (stroke-width "1" raw t) (translate none raw) (scale none raw) (rotate none raw) (appearance auto kw) (resize none kw) (filter none raw) (text-shadow none raw t) (mask-image none raw) (mask-size auto raw) (mask-position "0% 0%" raw) (mask-repeat repeat raw) (accent-color auto raw t)))
  (let ((i -1)) (dolist (p wc--table) (put (car p) 'wc-index (setq i (1+ i))) (put (car p) 'wc-type (nth 2 p)) (put (car p) 'wc-inherited (nth 3 p)))))
(let ((i -1)) (dolist (p wc--table) (put (car p) 'wc-index (setq i (1+ i))) (put (car p) 'wc-type (nth 2 p)) (put (car p) 'wc-inherited (nth 3 p))))
(defmacro wc-get (style prop) "STYLE's PROP." `(aref ,style ,(or (get prop 'wc-index) (error "No CSS property %s" prop))))
(defconst wc--names (vconcat (mapcar #'car wc--table)))
(defconst wc--initial (vconcat (mapcar #'cadr wc--table)))
(defconst wc--types (vconcat (mapcar (lambda (p) (nth 2 p)) wc--table)))
(defconst wc--inherited (let ((i -1)) (delq nil (mapcar (lambda (p) (setq i (1+ i)) (and (nth 3 p) i)) wc--table))))

(defvar wc-width 1200 "The window's size, in CSS pixels.")
(defvar wc-height 800)
(defvar wc-dark nil "Non-nil: the page is told a dark look is wanted.")
(defvar wc-scale 1.0)
(defvar wc-host nil "The element whose shadow the rules at work are of.")
(defvar wc-root-size 16)

;;; ── Values ──────────────────────────────────────────────────────────────

(defun wc-split (s)
  "S's parts, at spaces; a comma and a slash are parts, brackets and strings are kept whole."
  (let ((i 0) (n (length s)) (from nil) (depth 0) out c)
    (cl-flet ((flush (i) (when from (push (substring s from i) out) (setq from nil))))
      (while (< i n)
        (setq c (aref s i))
        (cond ((or (eq c ?\") (eq c ?\')) (unless from (setq from i)) (setq i (1+ i)) (while (and (< i n) (not (eq (aref s i) c))) (when (eq (aref s i) ?\\) (setq i (1+ i))) (setq i (1+ i))))
              ((memq c '(?\( ?\[)) (unless from (setq from i)) (setq depth (1+ depth))) ((memq c '(?\) ?\])) (setq depth (max 0 (1- depth))))
              ((> depth 0))
              ((memq c '(?\s ?\t ?\n ?\r ?\f)) (flush i))
              ((or (eq c ?,) (eq c ?/)) (flush i) (push (string c) out))
              ((null from) (setq from i)))
        (setq i (1+ i)))
      (flush (min i n)))
    (nreverse out)))
(defun wc-commas (parts) "PARTS as lists, split at commas." (let ((l (list nil))) (dolist (p parts) (if (equal p ",") (push nil l) (push p (car l)))) (nreverse (mapcar #'nreverse l))))
(defun wc-arguments (s) "What is in the brackets of function S, split at commas, each a string."
  (let* ((s (string-trim (substring s (1+ (or (string-search "(" s) -1)) (if (string-suffix-p ")" s) -1 nil)))) (i 0) (n (length s)) (from 0) (depth 0) out c)
    (while (< i n) (setq c (aref s i)) (cond ((eq c ?\() (setq depth (1+ depth))) ((eq c ?\)) (setq depth (1- depth))) ((and (eq c ?,) (= depth 0)) (push (string-trim (substring s from i)) out) (setq from (1+ i)))) (setq i (1+ i)))
    (nreverse (cons (string-trim (substring s from)) out))))

(defconst wc--units '(("px" . px) ("em" . em) ("rem" . rem) ("%" . %) ("vw" . vw) ("vh" . vh) ("vmin" . vmin) ("vmax" . vmax) ("pt" . pt) ("ch" . ch) ("ex" . ex) ("cm" . cm) ("mm" . mm) ("in" . in) ("pc" . pc) ("q" . q) ("lh" . lh) ("rlh" . rlh) ("cap" . ex) ("ic" . em)
                      ("dvh" . vh) ("svh" . vh) ("lvh" . vh) ("dvw" . vw) ("svw" . vw) ("lvw" . vw) ("vi" . vw) ("vb" . vh) ("cqw" . cqw) ("cqi" . cqw) ("cqh" . cqh) ("cqb" . cqh) ("cqmin" . cqmin) ("cqmax" . cqmax) ("deg" . deg) ("rad" . rad) ("turn" . turn) ("s" . s) ("ms" . ms) ("fr" . fr) ("dppx" . dppx) ("x" . dppx) ("dpi" . dpi)))
(defun wc-number (s)
  "S as (NUMBER . UNIT), UNIT nil for none, or nil."
  (and (string-match "\\`[-+]?\\(?:[0-9]*\\.\\)?[0-9]+\\(?:e[-+]?[0-9]+\\)?" s)
       (let* ((e (match-end 0)) (n (string-to-number (let ((m (match-string 0 s))) (cond ((string-match "\\`\\([-+]?\\)\\.\\(.*\\)" m) (concat (match-string 1 m) "0." (match-string 2 m))) (t (string-remove-prefix "+" m)))))) (u (substring s e)))
         (if (string-empty-p u) (cons n nil) (let ((x (cdr (assoc (downcase u) wc--units)))) (and x (cons n x)))))))

(defun wc-length (s)
  "S as a length: a number (px), (UNIT . N), (calc . TREE), or nil."
  (let ((n (wc-number s)))
    (cond (n (pcase (cdr n) ((or 'nil 'px) (if (or (cdr n) (= (car n) 0)) (car n) nil)) (u (if (memq u '(deg rad turn s ms fr dppx dpi)) nil (cons u (car n))))))
          ((string-match-p "\\`\\(?:-webkit-\\)?\\(?:calc\\|min\\|max\\|clamp\\|round\\|mod\\|rem\\|abs\\|hypot\\|sqrt\\|pow\\)(" s) (let ((e (wc--math s))) (and e (cons 'calc e))))
          ((string-match-p "\\`env(" s) (let ((a (wc-arguments s))) (if (cdr a) (or (wc-length (nth 1 a)) 0) 0)))
          ((string-match-p "\\`fit-content(" s) (wc-length (car (wc-arguments s)))))))

(defun wc--math (s)
  "The expression S, a calc(), min()...: a tree of (OP A B), numbers and lengths."
  (cond
   ((string-match "\\`\\(?:-webkit-\\)?\\(calc\\|min\\|max\\|clamp\\|round\\|mod\\|rem\\|abs\\|sign\\|hypot\\|sqrt\\|pow\\|exp\\|sin\\|cos\\|tan\\)?(" s)
    (let ((f (match-string 1 s)) (args (wc-arguments s)))
      (pcase f ((or 'nil "calc") (wc--sum (car args))) ("clamp" (list 'max (wc--sum (nth 0 args)) (list 'min (wc--sum (nth 1 args)) (wc--sum (nth 2 args)))))
        ("round" (let ((how (and (member (car args) '("nearest" "up" "down" "to-zero")) (intern (concat "round-" (pop args)))))) (list (or how 'round-nearest) (wc--sum (car args)) (if (cadr args) (wc--sum (cadr args)) '(n 1)))))
        (_ (cons (intern f) (mapcar #'wc--sum args))))))
   (t (let ((n (wc-number s))) (cond (n (if (memq (cdr n) '(nil)) (list 'n (car n)) (if (eq (cdr n) 'px) (car n) (cons (cdr n) (car n))))) ((string-match-p "\\`env(" s) (wc-length s)) ((member s '("pi")) (list 'n float-pi)) ((equal s "infinity") 1e9))))))
(defun wc--sum (s)
  (let* ((parts (wc-split (replace-regexp-in-string "\\([^e(]\\)\\*" "\\1 * " s))) (stack (list (wc--math (car parts)))) (l (cdr parts)))
    ;; products first
    (while l
      (let ((op (pop l)) (b (and l (wc--math (pop l)))))
        (pcase op ("*" (push (list '* (pop stack) b) stack)) ("/" (push (list '/ (pop stack) b) stack)) ("+" (push '+ stack) (push b stack)) ("-" (push '- stack) (push b stack)) (_ (setq l nil)))))
    (setq stack (nreverse stack))
    (let ((r (pop stack))) (while stack (let ((op (pop stack))) (setq r (list op r (pop stack))))) r)))

(defvar wc--font nil "The style whose lengths are worked out, once its font is known.")
(defvar wc-font-function (lambda (_style _what) 0.5) "How wide the 0 of a style's font is (`zero') or how high its x (`x'), for a size of 1.")

;; Containers: an element with `container-type' is what @container and cqi in
;; it go by.  How big it is comes from the layout, and the layout from the
;; styles: they are worked out with what it was, and again when that was wrong
;; (`wpg--settle-containers').
(defvar wc-containers nil "Element -> (WIDTH . HEIGHT) of the inside of each container, as last laid out.")
(defvar wc--node nil "The element whose style is worked out.")
(defvar wc--by-container nil "Set when the style worked out goes by how big a container is.")
(declare-function wc--container-of "web-css")
(defun wc--container-size (width)
  "How wide (or high) the container of the element at work is; the window's when it has none."
  (setq wc--by-container t)
  (let* ((c (and wc--node wc-containers (wc--container-of wc--node nil (not width)))) (size (and c (gethash c wc-containers))))
    (or (if width (car-safe size) (cdr-safe size)) (if width wc-width wc-height))))
(defsubst wc--unit (u n em line)
  (pcase u ('em (* n em)) ('rem (* n wc-root-size)) ('vw (/ (* n wc-width) 100.0)) ('vh (/ (* n wc-height) 100.0)) ('vmin (/ (* n (min wc-width wc-height)) 100.0)) ('vmax (/ (* n (max wc-width wc-height)) 100.0))
         ('pt (/ (* n 4) 3.0)) ('ch (* n em (if wc--font (funcall wc-font-function wc--font 'zero) 0.5))) ('ex (* n em (if wc--font (funcall wc-font-function wc--font 'x) 0.5)))
         ('cqw (/ (* n (wc--container-size t)) 100.0)) ('cqh (/ (* n (wc--container-size nil)) 100.0)) ('cqmin (/ (* n (min (wc--container-size t) (wc--container-size nil))) 100.0)) ('cqmax (/ (* n (max (wc--container-size t) (wc--container-size nil))) 100.0)) ('cm (* n 37.795)) ('mm (* n 3.7795)) ('in (* n 96)) ('pc (* n 16)) ('q (* n 0.945)) ('lh (* n (or line (* 1.2 em)))) ('rlh (* n wc-root-size 1.2)) (_ n)))
(defun wc--fold (e em line)
  "Expression E with its units in pixels: a number, (% . N) or a tree with percentages."
  (cond ((numberp e) e) ((null e) 0)
        ((eq (car e) '%) e) ((eq (car e) 'n) e)
        ((not (consp (cdr e))) (wc--unit (car e) (cdr e) em line))
        (t (let ((args (mapcar (lambda (x) (wc--fold x em line)) (cdr e))))
             (if (seq-some (lambda (a) (and (consp a) (not (eq (car a) 'n)))) args) (cons (car e) args)
               (let ((v (wc--calculate (car e) (mapcar (lambda (a) (if (consp a) (nth 1 a) a)) args)))) (if (cl-every #'consp args) (list 'n v) v)))))))
(defun wc--calculate (op a) (pcase op ('+ (+ (car a) (cadr a))) ('- (- (car a) (cadr a))) ('* (* (car a) (cadr a))) ('/ (if (= 0 (cadr a)) 0 (/ (car a) (float (cadr a))))) ('min (apply #'min a)) ('max (apply #'max a))
    ((or 'round-nearest 'round-up 'round-down 'round-to-zero)
     (let ((x (float (car a))) (by (abs (float (or (cadr a) 1))))) (if (= by 0) x (* by (pcase op ('round-nearest (ffloor (+ (/ x by) 0.5))) ('round-up (fceiling (- (/ x by) 1e-9))) ('round-down (ffloor (+ (/ x by) 1e-9))) (_ (ftruncate (/ x by))))))))
    ('mod (if (= 0 (cadr a)) 0 (mod (float (car a)) (cadr a)))) ('rem (if (= 0 (cadr a)) 0 (- (car a) (* (cadr a) (ftruncate (/ (car a) (float (cadr a)))))))) ('abs (abs (car a))) ('sign (cond ((> (car a) 0) 1) ((< (car a) 0) -1) (t 0)))
    ('hypot (sqrt (apply #'+ (mapcar (lambda (x) (* 1.0 x x)) a)))) ('sqrt (sqrt (max 0 (car a)))) ('pow (expt (float (car a)) (cadr a))) ('exp (exp (car a))) ('sin (sin (car a))) ('cos (cos (car a))) ('tan (tan (car a)))
    (_ 0)))
(defun wc--eval (e base) (cond ((numberp e) e) ((eq (car e) 'n) (nth 1 e)) ((eq (car e) '%) (/ (* (cdr e) base) 100.0)) (t (wc--calculate (car e) (mapcar (lambda (x) (wc--eval x base)) (cdr e))))))

(defun wc--resolve (v em &optional line)
  "Parsed length V for a font of EM pixels: a number, (% . N) or (expr . TREE); a word is itself."
  (if (not (consp v)) v
    (pcase (car v) ('% v) ('calc (let ((r (wc--fold (cdr v) em line))) (cond ((numberp r) r) ((eq (car r) '%) r) ((eq (car r) 'n) (nth 1 r)) (t (cons 'expr r))))) ('expr v) (u (wc--unit u (cdr v) em line)))))
(defsubst wc-used (v base)
  "Length V in pixels, a percentage of BASE; nil when it is a word, or BASE is unknown."
  (cond ((numberp v) v) ((not (consp v)) nil) ((null base) nil) ((eq (car v) '%) (/ (* (cdr v) base) 100.0)) (t (wc--eval (cdr v) base))))

;;; ── Colours ─────────────────────────────────────────────────────────────

(defconst wc--colours
  (let ((h (make-hash-table :test 'equal)) (l (split-string "aliceblue f0f8ff antiquewhite faebd7 aqua 00ffff aquamarine 7fffd4 azure f0ffff beige f5f5dc bisque ffe4c4 black 000000 blanchedalmond ffebcd blue 0000ff blueviolet 8a2be2 brown a52a2a burlywood deb887 cadetblue 5f9ea0 chartreuse 7fff00 chocolate d2691e coral ff7f50 cornflowerblue 6495ed cornsilk fff8dc crimson dc143c cyan 00ffff darkblue 00008b darkcyan 008b8b darkgoldenrod b8860b darkgray a9a9a9 darkgreen 006400 darkgrey a9a9a9 darkkhaki bdb76b darkmagenta 8b008b darkolivegreen 556b2f darkorange ff8c00 darkorchid 9932cc darkred 8b0000 darksalmon e9967a darkseagreen 8fbc8f darkslateblue 483d8b darkslategray 2f4f4f darkslategrey 2f4f4f darkturquoise 00ced1 darkviolet 9400d3 deeppink ff1493 deepskyblue 00bfff dimgray 696969 dimgrey 696969 dodgerblue 1e90ff firebrick b22222 floralwhite fffaf0 forestgreen 228b22 fuchsia ff00ff gainsboro dcdcdc ghostwhite f8f8ff gold ffd700 goldenrod daa520 gray 808080 green 008000 greenyellow adff2f grey 808080 honeydew f0fff0 hotpink ff69b4 indianred cd5c5c indigo 4b0082 ivory fffff0 khaki f0e68c lavender e6e6fa lavenderblush fff0f5 lawngreen 7cfc00 lemonchiffon fffacd lightblue add8e6 lightcoral f08080 lightcyan e0ffff lightgoldenrodyellow fafad2 lightgray d3d3d3 lightgreen 90ee90 lightgrey d3d3d3 lightpink ffb6c1 lightsalmon ffa07a lightseagreen 20b2aa lightskyblue 87cefa lightslategray 778899 lightslategrey 778899 lightsteelblue b0c4de lightyellow ffffe0 lime 00ff00 limegreen 32cd32 linen faf0e6 magenta ff00ff maroon 800000 mediumaquamarine 66cdaa mediumblue 0000cd mediumorchid ba55d3 mediumpurple 9370db mediumseagreen 3cb371 mediumslateblue 7b68ee mediumspringgreen 00fa9a mediumturquoise 48d1cc mediumvioletred c71585 midnightblue 191970 mintcream f5fffa mistyrose ffe4e1 moccasin ffe4b5 navajowhite ffdead navy 000080 oldlace fdf5e6 olive 808000 olivedrab 6b8e23 orange ffa500 orangered ff4500 orchid da70d6 palegoldenrod eee8aa palegreen 98fb98 paleturquoise afeeee palevioletred db7093 papayawhip ffefd5 peachpuff ffdab9 peru cd853f pink ffc0cb plum dda0dd powderblue b0e0e6 purple 800080 rebeccapurple 663399 red ff0000 rosybrown bc8f8f royalblue 4169e1 saddlebrown 8b4513 salmon fa8072 sandybrown f4a460 seagreen 2e8b57 seashell fff5ee sienna a0522d silver c0c0c0 skyblue 87ceeb slateblue 6a5acd slategray 708090 slategrey 708090 snow fffafa springgreen 00ff7f steelblue 4682b4 tan d2b48c teal 008080 thistle d8bfd8 tomato ff6347 turquoise 40e0d0 violet ee82ee wheat f5deb3 white ffffff whitesmoke f5f5f5 yellow ffff00 yellowgreen 9acd32")))
    (while l (puthash (pop l) (logior #xff000000 (string-to-number (pop l) 16)) h))
    (dolist (c '(("transparent" . 0) ("canvas" . #xffffffff) ("canvastext" . #xff000000) ("linktext" . #xff0000ee) ("graytext" . #xff808080) ("buttonface" . #xffefefef) ("buttontext" . #xff000000) ("field" . #xffffffff) ("fieldtext" . #xff000000) ("highlight" . #xffb4d5fe) ("highlighttext" . #xff000000) ("buttonborder" . #xff767676))) (puthash (car c) (cdr c) h))
    h))
(defsubst wc-argb (r g b a) (cl-flet ((c (x) (max 0 (min 255 (round x))))) (logior (ash (c (* 255 a)) 24) (ash (c r) 16) (ash (c g) 8) (c b))))
(defsubst wc-alpha (c) (/ (ash c -24) 255.0))
(defun wc--hue (h s l a)
  (let* ((h (mod h 360)) (c (* s (- 1 (abs (- (* 2 l) 1))))) (x (* c (- 1 (abs (- (- (/ h 60.0) (* 2 (floor (/ h 120.0)))) 1))))) (m (- l (/ c 2.0))) (rgb (nth (floor h 60) (list (list c x 0) (list x c 0) (list 0 c x) (list 0 x c) (list x 0 c) (list c 0 x)))))
    (wc-argb (* 255 (+ m (nth 0 rgb))) (* 255 (+ m (nth 1 rgb))) (* 255 (+ m (nth 2 rgb))) a)))
(defun wc--gamma (x) (* 255 (if (<= x 0.0031308) (* 12.92 x) (- (* 1.055 (expt (float x) (/ 1 2.4))) 0.055))))
(defun wc--oklab (l a b alpha)
  (let* ((x (expt (+ l (* 0.3963377774 a) (* 0.2158037573 b)) 3)) (y (expt (- l (* 0.1055613458 a) (* 0.0638541728 b)) 3)) (z (expt (- l (* 0.0894841775 a) (* 1.2914855480 b)) 3)))
    (wc-argb (wc--gamma (max 0 (+ (* 4.0767416621 x) (* -3.3077115913 y) (* 0.2309699292 z)))) (wc--gamma (max 0 (+ (* -1.2684380046 x) (* 2.6097574011 y) (* -0.3413193965 z)))) (wc--gamma (max 0 (+ (* -0.0041960863 x) (* -0.7034186147 y) (* 1.7076147010 z)))) alpha)))
(defun wc--lab (l a b alpha)
  (let* ((fy (/ (+ l 16) 116.0)) (fx (+ fy (/ a 500.0))) (fz (- fy (/ b 200.0))) (f (lambda (v) (if (> v 0.2069) (expt v 3) (/ (- v 0.13793) 7.787)))) (x (* 0.9643 (funcall f fx))) (y (funcall f fy)) (z (* 0.8251 (funcall f fz))))
    (wc-argb (wc--gamma (max 0 (+ (* 3.1341 x) (* -1.6172 y) (* -0.4907 z)))) (wc--gamma (max 0 (+ (* -0.9785 x) (* 1.9160 y) (* 0.0333 z)))) (wc--gamma (max 0 (+ (* 0.0720 x) (* -0.2290 y) (* 1.4057 z)))) alpha)))
(defun wc-mix (a b p)
  "Colours A and B, P (0 to 1) of A."
  (let* ((q (- 1 p)) (aa (wc-alpha a)) (ab (wc-alpha b)) (al (+ (* p aa) (* q ab))) (ch (lambda (s) (if (= al 0) 0 (/ (+ (* p aa (logand 255 (ash a s))) (* q ab (logand 255 (ash b s)))) al)))))
    (wc-argb (funcall ch -16) (funcall ch -8) (funcall ch 0) al)))

(defun wc-color (s)
  "S as #xAARRGGBB, `currentcolor', or nil."
  (let ((s (downcase s)) (case-fold-search nil))
    (cond
     ((gethash s wc--colours))
     ((equal s "currentcolor") 'currentcolor)
     ((string-match-p "\\`#[0-9a-f]+\\'" s)
      (let ((n (string-to-number (substring s 1) 16)))
        (pcase (length s)
          (7 (logior #xff000000 n)) (4 (let ((r (ash n -8)) (g (logand 15 (ash n -4))) (b (logand 15 n))) (logior #xff000000 (ash (* 17 r) 16) (ash (* 17 g) 8) (* 17 b))))
          (9 (logior (ash (logand n 255) 24) (ash n -8))) (5 (let ((r (ash n -12)) (g (logand 15 (ash n -8))) (b (logand 15 (ash n -4))) (a (logand 15 n))) (logior (ash (* 17 a) 24) (ash (* 17 r) 16) (ash (* 17 g) 8) (* 17 b)))))))
     ((string-match "\\`\\(rgba?\\|hsla?\\|hwb\\|oklch\\|oklab\\|lab\\|lch\\)(" s)
      (let* ((f (match-string 1 s)) (p (seq-remove (lambda (x) (member x '("," "/"))) (wc-split (substring s (match-end 0) (if (string-suffix-p ")" s) -1 nil)))))
             (n (mapcar (lambda (x) (cond ((equal x "none") '(0)) ((string-prefix-p "calc(" x) (let ((v (wc--fold (wc--math x) 16 nil))) (list (if (consp v) (if (consp (cdr v)) (nth 1 v) (cdr v)) v)))) (t (wc-number x)))) p)) (v (lambda (i whole) (let ((x (nth i n))) (cond ((null x) 0) ((eq (cdr x) '%) (/ (* (car x) whole) 100.0)) ((eq (cdr x) 'turn) (* 360 (car x))) ((eq (cdr x) 'rad) (* 57.29578 (car x))) (t (car x))))))
             (a (if (nth 3 n) (min 1.0 (max 0.0 (funcall v 3 1.0))) 1.0)))
        (when (and (nth 0 n) (nth 1 n) (nth 2 n))
          (pcase f
            ((or "rgb" "rgba") (wc-argb (funcall v 0 255) (funcall v 1 255) (funcall v 2 255) a))
            ((or "hsl" "hsla") (wc--hue (funcall v 0 360) (/ (car (nth 1 n)) 100.0) (/ (car (nth 2 n)) 100.0) a))
            ("hwb" (let* ((w (/ (car (nth 1 n)) 100.0)) (b (/ (car (nth 2 n)) 100.0)) (c (wc--hue (funcall v 0 360) 1.0 0.5 1.0)) (k (lambda (s) (* 255 (+ w (* (/ (logand 255 (ash c s)) 255.0) (- 1 w b))))))) (wc-argb (funcall k -16) (funcall k -8) (funcall k 0) a)))
            ("oklab" (wc--oklab (funcall v 0 1.0) (funcall v 1 0.4) (funcall v 2 0.4) a))
            ("oklch" (let ((c (funcall v 1 0.4)) (h (degrees-to-radians (funcall v 2 360)))) (wc--oklab (funcall v 0 1.0) (* c (cos h)) (* c (sin h)) a)))
            ("lab" (wc--lab (funcall v 0 100.0) (funcall v 1 125) (funcall v 2 125) a))
            ("lch" (let ((c (funcall v 1 150)) (h (degrees-to-radians (funcall v 2 360)))) (wc--lab (funcall v 0 100.0) (* c (cos h)) (* c (sin h)) a)))))))
     ((string-prefix-p "color-mix(" s)
      (let* ((a (wc-arguments s)) (one (lambda (x) (let* ((p (wc-split x)) (pc (seq-find (lambda (y) (string-suffix-p "%" y)) p))) (cons (wc-color (or (seq-find (lambda (y) (not (string-suffix-p "%" y))) p) "")) (and pc (/ (string-to-number pc) 100.0)))))) (x (funcall one (nth 1 a))) (y (funcall one (or (nth 2 a) "transparent"))))
        (when (and (integerp (car x)) (integerp (car y))) (wc-mix (car x) (car y) (cond ((cdr x) (cdr x)) ((cdr y) (- 1 (cdr y))) (t 0.5))))))
     ((string-prefix-p "light-dark(" s) (let ((a (wc-arguments s))) (wc-color (or (if wc-dark (nth 1 a) (nth 0 a)) ""))))
     ((string-prefix-p "color(" s) (let* ((p (seq-remove (lambda (x) (equal x "/")) (wc-split (substring s 6 -1)))) (n (mapcar (lambda (x) (let ((v (wc-number x))) (if v (if (eq (cdr v) '%) (/ (car v) 100.0) (car v)) 0))) (cdr p)))) (when (nth 2 n) (wc-argb (* 255 (nth 0 n)) (* 255 (nth 1 n)) (* 255 (nth 2 n)) (or (nth 3 n) 1.0))))))))

;;; ── Declarations ────────────────────────────────────────────────────────

(defvar wc--expansions (make-hash-table :test 'equal :size 4000) "(PROPERTY . TEXT) -> its longhands, parsed: ((INDEX . VALUE)...) or `bad'.")

(defun wc--one (prop v)
  "PROP's value for one part V, or `bad'."
  (let ((low (downcase v)))
    (pcase (get prop 'wc-type)
      ('kw (intern (cond ((equal low "-webkit-center") "-center") ((string-prefix-p "-webkit-" low) (substring low 8)) (t low))))
      ('raw (if (string-match-p "\\`\\(?:none\\|auto\\|normal\\|initial\\)\\'" low) (intern low) v))
      ((or 'len 'lena) (or (wc-length low) (if (and (eq (get prop 'wc-type) 'lena) (string-match-p "\\`\\(?:-webkit-\\|-moz-\\)?\\(?:auto\\|none\\|normal\\|min-content\\|max-content\\|fit-content\\|stretch\\|fill-available\\|available\\|content\\)\\'" low)) (pcase (replace-regexp-in-string "\\`-[a-z]+-" "" low) ((or "fill-available" "available") 'stretch) (x (intern x))) (if (member low '("normal")) 0 'bad))))
      ('bw (pcase low ("thin" 1) ("medium" 3) ("thick" 5) (_ (or (wc-length low) 'bad))))
      ('color (or (wc-color v) 'bad))
      ('num (let ((n (wc-number low))) (if n (if (eq (cdr n) '%) (/ (car n) 100.0) (car n)) (if (string-prefix-p "calc(" low) (let ((r (wc--fold (wc--math low) 16 nil))) (if (consp r) (or (car-safe (cdr r)) 0) r)) 'bad))))
      ('int (let ((n (wc-number low))) (if n (round (car n)) (if (equal low "auto") 'auto (if (string-prefix-p "calc(" low) (let ((r (wc--fold (wc--math low) 16 nil))) (round (if (consp r) (car-safe (cdr r)) r))) 'bad)))))
      ('fs (or (cdr (assoc low '(("xx-small" . 9) ("x-small" . 10) ("small" . 13) ("medium" . 16) ("large" . 18) ("x-large" . 24) ("xx-large" . 32) ("xxx-large" . 48) ("smaller" . (em . 0.8333)) ("larger" . (em . 1.2))))) (wc-length low) 'bad))
      ('fw (pcase low ("normal" 400) ("bold" 700) ("bolder" 'bolder) ("lighter" 'lighter) (_ (let ((n (wc-number low))) (if n (max 1 (min 1000 (round (car n)))) 'bad)))))
      ('lh (if (equal low "normal") 'normal (let ((n (wc-number low))) (if (and n (null (cdr n))) (list 'n (car n)) (or (let ((l (wc-length low))) (if (and (consp l) (eq (car l) 'calc) (eq (car-safe (wc--fold (cdr l) 16 nil)) 'n)) (wc--fold (cdr l) 16 nil) l)) 'bad)))))
      ('va (or (wc-length low) (intern low)))
      (_ v))))

(defun wc--sides (props parts)
  "One to four PARTS for the four PROPS, clockwise from the top."
  (let* ((a (nth 0 parts)) (b (or (nth 1 parts) a)) (c (or (nth 2 parts) a)) (d (or (nth 3 parts) b))) (apply #'append (cl-mapcar #'wc-expand (mapcar #'symbol-name props) (list a b c d)))))
(defconst wc--line-styles '("none" "hidden" "dotted" "dashed" "solid" "double" "groove" "ridge" "inset" "outset"))
(defun wc--line (parts width style color)
  "A border's PARTS: its WIDTH, STYLE and COLOR properties, those left out as they start."
  (let ((w 3) (s 'none) (c 'currentcolor) bad)
    (dolist (p parts) (let ((low (downcase p)) x) (cond ((member low wc--line-styles) (setq s (intern low))) ((not (eq 'bad (setq x (wc--one 'border-top-width low)))) (setq w x)) ((setq x (wc-color p)) (setq c x)) (t (setq bad t)))))
    (if bad 'bad (list (cons (get width 'wc-index) w) (cons (get style 'wc-index) s) (cons (get color 'wc-index) c)))))

(defconst wc--aliases
  '(("-webkit-box-shadow" . "box-shadow") ("-webkit-transform" . "transform") ("word-wrap" . "overflow-wrap") ("grid-gap" . "gap") ("grid-row-gap" . "row-gap") ("grid-column-gap" . "column-gap") ("-webkit-line-clamp" . "line-clamp") ("-webkit-user-select" . "user-select") ("-webkit-appearance" . "appearance") ("-moz-appearance" . "appearance") ("-webkit-box-sizing" . "box-sizing") ("-webkit-border-radius" . "border-radius") ("-webkit-mask-image" . "mask-image") ("-webkit-mask" . "mask") ("-webkit-mask-size" . "mask-size") ("-webkit-mask-position" . "mask-position") ("-webkit-mask-repeat" . "mask-repeat") ("-webkit-clip-path" . "clip-path") ("-webkit-flex" . "flex") ("-webkit-align-items" . "align-items") ("-webkit-justify-content" . "justify-content") ("-webkit-flex-direction" . "flex-direction")
    ("margin-inline-start" . "margin-left") ("margin-inline-end" . "margin-right") ("margin-block-start" . "margin-top") ("margin-block-end" . "margin-bottom") ("padding-inline-start" . "padding-left") ("padding-inline-end" . "padding-right") ("padding-block-start" . "padding-top") ("padding-block-end" . "padding-bottom")
    ("inline-size" . "width") ("block-size" . "height") ("min-inline-size" . "min-width") ("max-inline-size" . "max-width") ("min-block-size" . "min-height") ("max-block-size" . "max-height") ("inset-inline-start" . "left") ("inset-inline-end" . "right") ("inset-block-start" . "top") ("inset-block-end" . "bottom")
    ("border-inline-start" . "border-left") ("border-inline-end" . "border-right") ("border-block-start" . "border-top") ("border-block-end" . "border-bottom") ("border-start-start-radius" . "border-top-left-radius") ("border-start-end-radius" . "border-top-right-radius") ("border-end-start-radius" . "border-bottom-left-radius") ("border-end-end-radius" . "border-bottom-right-radius")
    ("border-inline-start-width" . "border-left-width") ("border-inline-end-width" . "border-right-width") ("border-block-start-width" . "border-top-width") ("border-block-end-width" . "border-bottom-width") ("border-inline-start-color" . "border-left-color") ("border-inline-end-color" . "border-right-color") ("border-inline-start-style" . "border-left-style") ("border-inline-end-style" . "border-right-style")))
(defconst wc--shorthands
  '(("margin" margin-top margin-right margin-bottom margin-left) ("padding" padding-top padding-right padding-bottom padding-left) ("inset" top right bottom left) ("border-width" border-top-width border-right-width border-bottom-width border-left-width) ("border-style" border-top-style border-right-style border-bottom-style border-left-style) ("border-color" border-top-color border-right-color border-bottom-color border-left-color)
    ("border" border-top-width border-right-width border-bottom-width border-left-width border-top-style border-right-style border-bottom-style border-left-style border-top-color border-right-color border-bottom-color border-left-color) ("border-top" border-top-width border-top-style border-top-color) ("border-right" border-right-width border-right-style border-right-color) ("border-bottom" border-bottom-width border-bottom-style border-bottom-color) ("border-left" border-left-width border-left-style border-left-color)
    ("border-radius" border-top-left-radius border-top-right-radius border-bottom-right-radius border-bottom-left-radius) ("container" container-name container-type) ("mask" mask-image mask-size mask-position mask-repeat) ("background" background-color background-image background-size background-position background-repeat) ("font" font-size font-weight font-style font-family line-height) ("text-decoration" text-decoration-line text-decoration-color text-decoration-style) ("list-style" list-style-type list-style-position list-style-image)
    ("flex" flex-grow flex-shrink flex-basis) ("flex-flow" flex-direction flex-wrap) ("gap" row-gap column-gap) ("overflow" overflow-x overflow-y) ("outline" outline-width outline-style outline-color) ("place-items" align-items justify-items) ("place-content" align-content justify-content) ("place-self" align-self justify-self) ("border-spacing" border-spacing-x border-spacing-y)
    ("grid-column" grid-column-start grid-column-end) ("grid-row" grid-row-start grid-row-end) ("grid-area" grid-row-start grid-column-start grid-row-end grid-column-end) ("grid-template" grid-template-columns grid-template-rows grid-template-areas) ("grid" grid-template-columns grid-template-rows grid-template-areas grid-auto-flow grid-auto-columns grid-auto-rows) ("animation" animation-name animation-iteration-count)
    ("margin-inline" margin-left margin-right) ("margin-block" margin-top margin-bottom) ("padding-inline" padding-left padding-right) ("padding-block" padding-top padding-bottom) ("inset-inline" left right) ("inset-block" top bottom) ("border-inline" border-left-width border-left-style border-left-color border-right-width border-right-style border-right-color) ("border-block" border-top-width border-top-style border-top-color border-bottom-width border-bottom-style border-bottom-color)))

(defun wc-expand (prop value)
  "PROP: VALUE as ((INDEX . PARSED)...); nil when it means nothing here."
  (let* ((key (cons prop value)) (r (gethash key wc--expansions)))
    (unless r
      (when (> (hash-table-count wc--expansions) 30000) (clrhash wc--expansions))
      (setq r (or (wc--expand-now (or (cdr (assoc prop wc--aliases)) prop) (string-trim value)) 'bad))
      (when (seq-some (lambda (x) (eq (cdr-safe x) 'bad)) (and (consp r) r)) (setq r 'bad))
      (puthash key r wc--expansions))
    (if (eq r 'bad) nil r)))

(defun wc--expand-now (prop value)
  (let* ((sym (intern-soft prop)) (index (and sym (get sym 'wc-index))) (short (and (not index) (cdr (assoc prop wc--shorthands)))) (wide (cdr (assoc (downcase value) '(("inherit" . wc-inherit) ("initial" . wc-initial) ("unset" . wc-unset) ("revert" . wc-revert) ("revert-layer" . wc-revert))))))
    (cond
     (wide (mapcar (lambda (p) (cons (get p 'wc-index) wide)) (or short (and index (list sym)))))
     ((and index (memq sym '(vars serial font-cache was-inline))) nil)
     (index (list (cons index (pcase sym
                                ((or 'font-family 'content 'grid-template-columns 'grid-template-rows 'grid-template-areas 'transform 'box-shadow 'background-image) (if (string-match-p "\\`none\\'\\|\\`normal\\'" value) (intern value) value))
                                ('background-color (wc--one sym value))
                                ((or 'border-top-left-radius 'border-top-right-radius 'border-bottom-left-radius 'border-bottom-right-radius) (wc--one sym (car (wc-split value))))
                                ((or 'align-items 'align-self 'justify-content 'align-content 'justify-items 'justify-self) (intern (downcase (replace-regexp-in-string "\\`\\(?:safe\\|unsafe\\|first\\|last\\|legacy\\) +" "" value))))
                                ('display (pcase (downcase value) ((or "-webkit-box" "-webkit-flex" "-ms-flexbox" "-moz-box") 'flex) ((or "-webkit-inline-box" "inline flex" "-webkit-inline-flex") 'inline-flex) ("inline grid" 'inline-grid) ((or "block flow-root") 'flow-root) ((or "block flow" "block flex" "block grid") (intern (cadr (split-string value)))) (v (intern v))))
                                (_ (wc--one sym value))))))
     (short
      (let ((parts (wc-split value)))
        (pcase prop
          ((or "margin" "padding" "inset" "border-width" "border-style" "border-color") (when (and parts (<= (length parts) 4)) (wc--sides short parts)))
          ("border-radius" (let* ((at (seq-position parts "/")) (p (if at (seq-take parts at) parts))) (wc--sides short p)))
          ("border" (let ((r (wc--line parts 'border-top-width 'border-top-style 'border-top-color)))
                      (if (eq r 'bad) nil (cl-loop for side in '("top" "right" "bottom" "left") nconc (cl-loop for k in '("width" "style" "color") for v in r collect (cons (get (intern (format "border-%s-%s" side k)) 'wc-index) (cdr v)))))))
          ((or "border-top" "border-right" "border-bottom" "border-left" "outline") (let ((r (apply #'wc--line parts short))) (if (eq r 'bad) nil r)))
          ((or "border-inline" "border-block") (append (wc--expand-now (if (equal prop "border-inline") "border-left" "border-top") value) (wc--expand-now (if (equal prop "border-inline") "border-right" "border-bottom") value)))
          ("background" (wc--background parts))
          ("container" (let ((slash (member "/" parts))) (wc--set (list 'container-name (string-join (seq-take-while (lambda (p) (not (equal p "/"))) parts) " ") 'container-type (if (cadr slash) (intern (downcase (cadr slash))) 'normal)))))
          ("mask" (let ((l (wc--background (seq-remove (lambda (x) (member x '("alpha" "luminance" "match-source" "add" "intersect" "exclude" "subtract"))) parts))))
                    (if (not (consp l)) l
                      (delq nil (mapcar (lambda (c) (let ((to (cdr (assq (aref wc--names (car c)) '((background-image . mask-image) (background-size . mask-size) (background-position . mask-position) (background-repeat . mask-repeat)))))) (and to (cons (get to 'wc-index) (cdr c))))) l)))))
          ("font" (wc--font parts))
          ("text-decoration" (let ((line nil) (c 'currentcolor) (st 'solid)) (dolist (p parts) (let ((low (downcase p)) x) (cond ((member low '("underline" "overline" "line-through" "none")) (push low line)) ((member low '("solid" "double" "dotted" "dashed" "wavy")) (setq st (intern low))) ((setq x (wc-color p)) (setq c x)))))
                               (list (cons (get 'text-decoration-line 'wc-index) (if (or (null line) (equal line '("none"))) 'none (string-join line " "))) (cons (get 'text-decoration-color 'wc-index) c) (cons (get 'text-decoration-style 'wc-index) st))))
          ("list-style" (let ((type 'disc) (pos 'outside) (img 'none)) (dolist (p parts) (let ((low (downcase p))) (cond ((member low '("inside" "outside")) (setq pos (intern low))) ((string-prefix-p "url(" low) (setq img p)) (t (setq type (intern low)))))) (list (cons (get 'list-style-type 'wc-index) type) (cons (get 'list-style-position 'wc-index) pos) (cons (get 'list-style-image 'wc-index) img))))
          ("flex" (pcase (downcase value)
                    ("none" (wc--set '(flex-grow 0 flex-shrink 0 flex-basis auto))) ("auto" (wc--set '(flex-grow 1 flex-shrink 1 flex-basis auto)))
                    (_ (let (nums basis) (dolist (p parts) (let ((n (wc-number p))) (if (and n (null (cdr n)) (< (length nums) 2)) (push (car n) nums) (setq basis (wc--one 'flex-basis p))))) (setq nums (nreverse nums))
                            (wc--set (list 'flex-grow (or (nth 0 nums) 1) 'flex-shrink (or (nth 1 nums) 1) 'flex-basis (or basis (if nums '(% . 0) 'auto))))))))
          ("flex-flow" (let ((d 'row) (w 'nowrap)) (dolist (p parts) (let ((s (intern (downcase p)))) (if (memq s '(nowrap wrap wrap-reverse)) (setq w s) (setq d s)))) (wc--set (list 'flex-direction d 'flex-wrap w))))
          ((or "gap" "overflow" "place-items" "place-content" "place-self" "border-spacing" "margin-inline" "margin-block" "padding-inline" "padding-block" "inset-inline" "inset-block")
           (append (wc-expand (symbol-name (nth 0 short)) (car parts)) (wc-expand (symbol-name (nth 1 short)) (or (nth 1 parts) (car parts)))))
          ((or "grid-column" "grid-row") (let* ((at (string-search "/" value)) (a (string-trim (substring value 0 at))) (b (if at (string-trim (substring value (1+ at))) (if (string-match-p "\\`-?[0-9]\\|span\\|auto" a) "auto" a)))) (wc--set (list (nth 0 short) a (nth 1 short) b))))
          ("grid-area" (let* ((p (mapcar #'string-trim (split-string value "/"))) (name (lambda (x) (if (string-match-p "\\`-?[0-9]\\|span\\|auto" x) "auto" x))) (a (nth 0 p)) (b (or (nth 1 p) (funcall name a))) (c (or (nth 2 p) (funcall name a))) (d (or (nth 3 p) (funcall name b)))) (wc--set (list 'grid-row-start a 'grid-column-start b 'grid-row-end c 'grid-column-end d))))
          ((or "grid-template" "grid") (wc--grid-template value))
          ("animation" (let* ((first (car (wc-commas parts))) (names (seq-remove (lambda (p) (or (wc-number p) (string-match-p "\\`\\(?:linear\\|ease.*\\|step.*\\|cubic-bezier.*\\|normal\\|reverse\\|alternate.*\\|none\\|forwards\\|backwards\\|both\\|running\\|paused\\|infinite\\)\\'" (downcase p)))) first))) (wc--set (list 'animation-name (or (car names) 'none) 'animation-iteration-count (if (member "infinite" first) "infinite" "1")))))
          (_ (when (equal (length parts) 1) (apply #'append (mapcar (lambda (p) (wc-expand (symbol-name p) value)) short))))))))))
(defun wc--set (plist) (let (out) (while plist (push (cons (get (pop plist) 'wc-index) (pop plist)) out)) (nreverse out)))

(defun wc--background (parts)
  (let* ((layers (wc-commas parts)) (color 0) images size pos (repeat 'repeat) (bad nil))
    (dolist (l layers)
      (let (after p here)
        (dolist (x l)
          (let ((low (downcase x)) c)
            (cond ((equal x "/") (setq after t))
                  ((string-match-p "\\`\\(?:url\\|\\(?:-webkit-\\)?\\(?:repeating-\\)?\\(?:linear\\|radial\\|conic\\)-gradient\\|image-set\\|image\\)(" low) (push x images) (setq here t))
                  ((member low '("repeat" "no-repeat" "repeat-x" "repeat-y" "space" "round")) (setq repeat (intern low)))
                  ((member low '("scroll" "fixed" "local" "border-box" "padding-box" "content-box" "text" "none")))
                  ((or (member low '("left" "right" "top" "bottom" "center" "cover" "contain" "auto")) (wc-length low)) (if after (setq size (cons x size)) (push x p)))
                  ((setq c (wc-color x)) (setq color c)) (t (setq bad t)))))
        (when (and p (or here (null pos))) (setq pos (string-join (nreverse p) " ")))))
    (unless bad (wc--set (list 'background-color color 'background-image (if images (string-join (nreverse images) ", ") 'none) 'background-size (if size (string-join (reverse size) " ") 'auto) 'background-position (or pos "0% 0%") 'background-repeat repeat)))))

(defun wc--font (parts)
  (let ((weight 400) (style 'normal) size line (l parts) (go t))
    (while (and l go)
      (let* ((p (pop l)) (low (downcase p)) x)
        (cond ((member low '("normal" "small-caps"))) ((member low '("italic" "oblique")) (setq style 'italic)) ((and (null size) (not (eq 'bad (setq x (wc--one 'font-weight low)))) (or (symbolp x) (>= x 100) ) (not (string-match-p "[a-z%]\\'" (if (string-match-p "bold" low) "" low)))) (setq weight x))
              ((not (eq 'bad (setq x (wc--one 'font-size low)))) (setq size x go nil) (when (equal (car l) "/") (pop l) (setq line (wc--one 'line-height (downcase (pop l)))))))))
    (when (and size l) (wc--set (list 'font-size size 'font-weight weight 'font-style style 'line-height (or line 'normal) 'font-family (replace-regexp-in-string " , " ", " (string-join l " ")))))))

(defun wc--grid-template (value)
  (if (string-match-p "[\"']" value)
      (let ((areas nil) (rows nil) (cols 'none) (v value))
        (when (string-match "/\\([^/\"']*\\)\\'" v) (setq cols (string-trim (match-string 1 v)) v (substring v 0 (match-beginning 0))))
        (dolist (p (wc-split v)) (if (memq (aref p 0) '(?\" ?\')) (progn (push p areas) (push "auto" rows)) (unless (eq (aref p 0) ?\[) (when rows (setcar rows p)))))
        (wc--set (list 'grid-template-areas (string-join (nreverse areas) " ") 'grid-template-rows (string-join (nreverse rows) " ") 'grid-template-columns cols)))
    (let ((p (mapcar #'string-trim (split-string value "/")))) (wc--set (list 'grid-template-rows (if (equal (car p) "none") 'none (car p)) 'grid-template-columns (if (or (null (nth 1 p)) (equal (nth 1 p) "none")) 'none (nth 1 p)) 'grid-template-areas 'none)))))

(defun wc-parse-declarations (s)
  "S (\"a: b; c: d !important\") as ((NAME VALUE IMPORTANT)...)."
  (if (fboundp 'eemacs--css-declarations) (eemacs--css-declarations s) (wc--parse-declarations s)))
(defun wc--parse-declarations (s)
  (let ((i 0) (n (length s)) out)
    (while (< i n)
      (let* ((e (wc--find s i ";")) (part (substring s i e)) (colon (string-search ":" part)))
        (when colon
          (let* ((name (string-trim (substring part 0 colon))) (value (string-trim (substring part (1+ colon)))) (imp (let ((case-fold-search t)) (string-match "[ \t\n]*![ \t\n]*important\\'" value))))
            (when imp (setq value (substring value 0 imp)))
            (unless (or (string-empty-p name) (and (string-empty-p value) (not (string-prefix-p "--" name)))) (push (list (if (string-prefix-p "--" name) name (downcase name)) value (and imp t)) out))))
        (setq i (1+ e))))
    (nreverse out)))

(defun wc--find (s i chars)
  "Where one of CHARS is next in S from I, outside brackets and strings; the end if nowhere."
  (if (fboundp 'eemacs--css-find) (eemacs--css-find s i chars) (wc--find-slowly s i chars)))
(defun wc--find-slowly (s i chars)
  (let ((n (length s)) (depth 0) (go t) c (want (append chars nil)))
    (while (and go (< i n))
      (setq c (aref s i))
      (cond ((and (= depth 0) (memq c want)) (setq go nil))
            ((or (eq c ?\") (eq c ?\')) (setq i (1+ i)) (while (and (< i n) (not (eq (aref s i) c))) (when (eq (aref s i) ?\\) (setq i (1+ i))) (setq i (1+ i))) (setq i (1+ i)))
            ((eq c ?\\) (setq i (+ i 2)))
            ((memq c '(?\( ?\[ ?{)) (setq depth (1+ depth) i (1+ i))) ((memq c '(?\) ?\] ?})) (setq depth (max 0 (1- depth)) i (1+ i)))
            (t (setq i (1+ i)))))
    (min i n)))

;;; ── Selectors ───────────────────────────────────────────────────────────

;;; A selector is [SPECIFICITY PARTS PSEUDO-ELEMENT], PARTS from the last back:
;;; ((COMPOUND . COMBINATOR)...), COMBINATOR what joins it to the one before it
;;; in the text.  A compound is [TAG ID CLASSES TESTS].

(defvar wc--s) (defvar wc--i)
(define-error 'wc-bad-selector "Invalid selector")
(defun wc--ident ()
  (if (not (eq (string-match "\\(?:[-_a-zA-Z0-9\u0080-\U0010ffff]\\|\\\\[0-9a-fA-F]\\{1,6\\} ?\\|\\\\.\\)+" wc--s wc--i) wc--i)) (signal 'wc-bad-selector (list wc--s))
    (setq wc--i (match-end 0))
    (let ((s (match-string 0 wc--s)))
      (if (string-search "\\" s) (replace-regexp-in-string "\\\\\\(?:\\([0-9a-fA-F]\\{1,6\\}\\) ?\\|\\(.\\)\\)" (lambda (m) (if (match-string 1 m) (string (string-to-number (match-string 1 m) 16)) (match-string 2 m))) s t t) s))))
(defsubst wc--here () (and (< wc--i (length wc--s)) (aref wc--s wc--i)))
(defun wc--blank () (let ((from wc--i)) (while (memq (wc--here) '(?\s ?\t ?\n ?\r ?\f)) (setq wc--i (1+ wc--i))) (> wc--i from)))

(defvar wc--selectors (make-hash-table :test 'equal :size 2000))
(defun wc-parse-selectors (s)
  "S as a list of selectors; signals `wc-bad-selector'."
  (let ((r (gethash s wc--selectors)))
    (when (eq r 'bad) (signal 'wc-bad-selector (list s)))
    (or r (progn (when (> (hash-table-count wc--selectors) 20000) (clrhash wc--selectors)) (puthash s 'bad wc--selectors)
                 (puthash s (let ((wc--s s) (wc--i 0)) (prog1 (wc--selector-list) (when (< wc--i (length s)) (signal 'wc-bad-selector (list s))))) wc--selectors)))))
(defun wc--selector-list () (let ((all (list (wc--complex)))) (while (eq (wc--here) ?,) (setq wc--i (1+ wc--i)) (push (wc--complex) all)) (nreverse all)))

(defun wc--complex (&optional relative)
  (wc--blank)
  (let ((spec 0) parts pseudo (comb (and relative ?\s)) (go t))
    (when (memq (wc--here) '(?> ?+ ?~)) (unless relative (signal 'wc-bad-selector (list wc--s))) (setq comb (wc--here) wc--i (1+ wc--i)) (wc--blank))
    (while go
      (let* ((c (wc--compound)) (v (car c)))
        (setq spec (+ spec (nth 1 c))) (when (nth 2 c) (setq pseudo (nth 2 c)))
        (push (cons v comb) parts)
        (let ((blank (wc--blank)) (h (wc--here)))
          (cond ((memq h '(?> ?+ ?~)) (setq comb h wc--i (1+ wc--i)) (when (eq (wc--here) ?|) (setq wc--i (1+ wc--i))) (wc--blank))
                ((or (null h) (memq h '(?, ?\)))) (setq go nil))
                (blank (setq comb ?\s))
                (t (signal 'wc-bad-selector (list wc--s)))))))
    (vector spec parts pseudo)))

(defun wc--compound ()
  "(COMPOUND SPECIFICITY PSEUDO-ELEMENT)."
  (let (tag id classes tests pseudo (spec 0) (from wc--i) (go t))
    (while go
      (let ((c (wc--here)))
        (cond
         ((eq c ?*) (setq wc--i (1+ wc--i)) (when (eq (wc--here) ?|) (setq wc--i (1+ wc--i))))
         ((eq c ?&) (setq wc--i (1+ wc--i)) (push '(scope) tests))
         ((eq c ?#) (setq wc--i (1+ wc--i) id (wc--ident) spec (+ spec 65536)))
         ((eq c ?.) (setq wc--i (1+ wc--i)) (push (intern (wc--ident)) classes) (setq spec (+ spec 256)))
         ((eq c ?\[) (push (wc--attribute) tests) (setq spec (+ spec 256)))
         ((eq c ?:)
          (setq wc--i (1+ wc--i))
          (let* ((element (when (eq (wc--here) ?:) (setq wc--i (1+ wc--i)) t)) (name (downcase (wc--ident))) (arg (when (eq (wc--here) ?\() (setq wc--i (1+ wc--i)) t)))
            (if (or element (member name '("before" "after" "first-line" "first-letter")))
                (progn (when arg (let ((e (wc--find wc--s wc--i ")"))) (setq wc--i (1+ e)))) (setq pseudo (intern name) spec (1+ spec)))
              (let ((x (wc--pseudo name arg))) (push (car x) tests) (setq spec (+ spec (cdr x)))))))
         ((and c (or (<= ?a c ?z) (<= ?A c ?Z) (memq c '(?_ ?- ?\\)) (> c 127)) (= wc--i from)) (setq tag (intern (wc--ident)) spec (1+ spec)) (unless (get tag 'wc-lower) (setq tag (intern (symbol-name tag)))))
         (t (setq go nil)))))
    (when (= from wc--i) (signal 'wc-bad-selector (list wc--s)))
    (list (vector tag id classes (nreverse tests)) spec pseudo)))

(defun wc--attribute ()
  (unless (eq (string-match "\\[[ \t\n]*\\(?:[a-zA-Z*]*|\\)?\\([^] \t\n=~|^$*]+\\)[ \t\n]*\\(?:\\([~|^$*]?=\\)[ \t\n]*\\(?:\"\\([^\"]*\\)\"\\|'\\([^']*\\)'\\|\\([^] \t\n]+\\)\\)[ \t\n]*\\([iIsS]\\)?[ \t\n]*\\)?\\]" wc--s wc--i) wc--i) (signal 'wc-bad-selector (list wc--s)))
  (let ((name (intern (downcase (match-string 1 wc--s)))) (op (match-string 2 wc--s)) (v (or (match-string 3 wc--s) (match-string 4 wc--s) (match-string 5 wc--s))) (fold (match-string 6 wc--s)))
    (setq wc--i (match-end 0))
    (list 'attr name (and op (intern op)) (and v (string-replace "\\" "" v)) (and fold (equal (downcase fold) "i")))))

(defun wc--nth (s)
  "\"2n+1\", \"odd\"... as (A . B)."
  (let ((s (string-replace " " "" (downcase s))))
    (cond ((equal s "odd") '(2 . 1)) ((equal s "even") '(2 . 0)) ((string-match-p "\\`[-+]?[0-9]+\\'" s) (cons 0 (string-to-number s)))
          ((string-match "\\`\\([-+]?[0-9]*\\)n\\([-+][0-9]+\\)?\\'" s) (cons (pcase (match-string 1 s) ((or "" "+") 1) ("-" -1) (x (string-to-number x))) (if (match-string 2 s) (string-to-number (match-string 2 s)) 0)))
          (t (signal 'wc-bad-selector (list s))))))
(defun wc--pseudo (name arg)
  "Pseudo-class NAME as (TEST . SPECIFICITY), past its argument when it has one (ARG)."
  (if (not arg)
      (pcase name
        ((or "hover" "focus" "active" "focus-within" "focus-visible" "root" "first-child" "last-child" "only-child" "first-of-type" "last-of-type" "only-of-type" "empty" "checked" "disabled" "enabled" "link" "any-link" "visited" "target" "required" "optional" "read-only" "read-write" "placeholder-shown" "defined" "scope" "invalid" "valid" "indeterminate" "default" "open" "modal" "popover-open" "fullscreen" "in-range" "out-of-range" "autofill" "user-invalid" "playing")
         (cons (list (intern name)) 256))
        ("host" (cons '(host) 256))
        ((guard (string-prefix-p "-" name)) (cons '(never) 256))
        (_ (signal 'wc-bad-selector (list name))))
    (pcase name
      ((or "not" "is" "where" "matches" "any" "-webkit-any" "has" "host" "host-context")
       (let ((l (list (wc--complex (equal name "has"))))) (while (eq (wc--here) ?,) (setq wc--i (1+ wc--i)) (push (wc--complex (equal name "has")) l)) (wc--blank)
            (unless (eq (wc--here) ?\)) (signal 'wc-bad-selector (list wc--s))) (setq wc--i (1+ wc--i))
            (cons (list (pcase name ("not" 'not) ("has" 'has) ("host" 'host) ("host-context" 'never) (_ 'is)) l) (if (equal name "where") 0 (apply #'max (mapcar (lambda (x) (aref x 0)) l))))))
      (_ (let* ((e (wc--find wc--s wc--i ")")) (text (string-trim (substring wc--s wc--i e))) (of (string-match " of " text)))
           (setq wc--i (1+ e))
           (cons (pcase name
                   ("nth-child" (list 'nth (wc--nth (if of (substring text 0 of) text)) nil (and of (let ((wc--s (substring text (+ 4 of))) (wc--i 0)) (wc--selector-list)))))
                   ("nth-last-child" (list 'nth-last (wc--nth text) nil)) ("nth-of-type" (list 'nth (wc--nth text) t)) ("nth-last-of-type" (list 'nth-last (wc--nth text) t))
                   ("lang" (list 'lang (string-trim text "['\"]" "['\"]"))) ("dir" (if (equal text "rtl") '(never) '(root*))) ("state" '(never)) (_ (signal 'wc-bad-selector (list name))))
                 256))))))

;;; ── Matching ────────────────────────────────────────────────────────────

(defvar wc-hovered nil "The elements the pointer is in, inmost first.")
(defvar wc-active nil "Those being pressed.")
(defvar wc-focused nil)
(defvar wc-target nil)
(defvar wc-scope nil "The element `:scope' is.")
(defvar wc--indexes nil "ELEMENT -> its place among its siblings, for one pass.")

(defsubst wc--prev-element (n) (let ((p (wd-prev n))) (while (and p (not (eq (wd-type p) 1))) (setq p (wd-prev p))) p))
(defsubst wc--next-element (n) (let ((p (wd-next n))) (while (and p (not (eq (wd-type p) 1))) (setq p (wd-next p))) p))
(defun wc--index (n last typed)
  "N's place (from 1) among its siblings, from the end with LAST, of its own tag with TYPED."
  (if (or last typed)
      (let ((i 1) (p n)) (while (setq p (if last (wc--next-element p) (wc--prev-element p))) (when (or (not typed) (eq (wd-tag p) (wd-tag n))) (setq i (1+ i)))) i)
    (or (and wc--indexes (gethash n wc--indexes))
        (let ((c (and (wd-parent n) (wd-first (wd-parent n)))) (i 0) r) (while c (when (eq (wd-type c) 1) (setq i (1+ i)) (when wc--indexes (puthash c i wc--indexes)) (when (eq c n) (setq r i))) (setq c (wd-next c))) (or r 1)))))
(defsubst wc--nth-p (i ab) (let ((a (car ab)) (b (cdr ab))) (if (= a 0) (= i b) (let ((d (- i b))) (and (= 0 (% d a)) (>= (/ d a) 0))))))

(defsubst wc--up (n) (let ((p (wd-parent n))) (if (and wc-host p (eq (wd-type p) 11)) wc-host p)))
(defun wc-match (sel n) "Does selector SEL match element N?" (wc--match-parts (aref sel 1) n))
(defun wc--match-parts (parts n)
  (and (wc--match-compound (car (car parts)) n)
       (let ((comb (cdr (car parts))) (rest (cdr parts)))
         (if (null rest) t
           (pcase comb
             (?\s (let ((p (wc--up n)) r) (while (and p (eq (wd-type p) 1) (not (setq r (wc--match-parts rest p)))) (setq p (and (not (eq p wc-host)) (wc--up p)))) r))
             (?> (let ((p (wc--up n))) (and p (eq (wd-type p) 1) (wc--match-parts rest p))))
             (?+ (let ((p (wc--prev-element n))) (and p (wc--match-parts rest p))))
             (_ (let ((p (wc--prev-element n)) r) (while (and p (not (setq r (wc--match-parts rest p)))) (setq p (wc--prev-element p))) r)))))))
(defun wc--match-compound (c n)
  (and (or (null wc-host) (not (eq n wc-host)) (assq 'host (aref c 3)))
       (or (null (aref c 0)) (eq (aref c 0) (wd-tag n)) (and (null (wd-ns n)) (string-equal-ignore-case (symbol-name (aref c 0)) (symbol-name (wd-tag n)))))
       (or (null (aref c 1)) (equal (aref c 1) (wd-attr n 'id)))
       (or (null (aref c 2)) (let ((have (wd-classes n)) (l (aref c 2))) (and have (progn (while (and l (memq (car l) have)) (setq l (cdr l))) (null l)))))
       (or (null (aref c 3)) (let ((l (aref c 3))) (while (and l (wc--test (car l) n)) (setq l (cdr l))) (null l)))))

(defun wc--disabled-p (n) (or (assq 'disabled (wd-attrs n)) (let ((p (wd-parent n)) r) (while (and p (not r)) (setq r (and (eq (wd-tag p) 'fieldset) (assq 'disabled (wd-attrs p))) p (wd-parent p))) r)))
(defun wd-checked-p (n) (let ((c (plist-member (wd-state n) :checked))) (if c (cadr c) (and (assq 'checked (wd-attrs n)) t))))
(defun wc--test (x n)
  (pcase (car x)
    ('attr (let ((a (assq (nth 1 x) (wd-attrs n))))
             (and a (or (null (nth 2 x))
                        (let ((v (or (cdr a) "")) (w (nth 3 x)))
                          (when (nth 4 x) (setq v (downcase v) w (downcase w)))
                          (pcase (nth 2 x) ('= (string= v w)) ('^= (and (not (string-empty-p w)) (string-prefix-p w v))) ('$= (and (not (string-empty-p w)) (string-suffix-p w v))) ('*= (and (not (string-empty-p w)) (string-search w v))) ('~= (member w (split-string v "[ \t\n]+" t))) ('|= (or (string= v w) (string-prefix-p (concat w "-") v)))))))))
    ('not (not (seq-some (lambda (s) (wc-match s n)) (nth 1 x)))) ('is (seq-some (lambda (s) (wc-match s n)) (nth 1 x)))
    ('has (seq-some (lambda (s) (wc--has s n)) (nth 1 x)))
    ('hover (memq n wc-hovered)) ('active (memq n wc-active)) ((or 'focus 'focus-visible) (eq n wc-focused)) ('focus-within (and wc-focused (wd-contains n wc-focused)))
    ('host (and wc-host (eq n wc-host) (or (null (nth 1 x)) (let ((wc-host nil)) (seq-some (lambda (s) (wc-match s n)) (nth 1 x))))))
    ('root (let ((p (wd-parent n))) (and p (eq (wd-type p) 9)))) ('root* t)
    ('first-child (null (wc--prev-element n))) ('last-child (null (wc--next-element n))) ('only-child (not (or (wc--prev-element n) (wc--next-element n))))
    ('nth (if (nth 3 x) (and (seq-some (lambda (s) (wc-match s n)) (nth 3 x)) (let ((i 1) (p n)) (while (setq p (wc--prev-element p)) (when (seq-some (lambda (s) (wc-match s p)) (nth 3 x)) (setq i (1+ i)))) (wc--nth-p i (nth 1 x)))) (wc--nth-p (wc--index n nil (nth 2 x)) (nth 1 x))))
    ('nth-last (wc--nth-p (wc--index n t (nth 2 x)) (nth 1 x)))
    ('first-of-type (= 1 (wc--index n nil t))) ('last-of-type (= 1 (wc--index n t t))) ('only-of-type (and (= 1 (wc--index n nil t)) (= 1 (wc--index n t t))))
    ('empty (let ((c (wd-first n))) (while (and c (or (eq (wd-type c) 8) (and (eq (wd-type c) 3) (string-empty-p (wd-text c))))) (setq c (wd-next c))) (null c)))
    ('checked (or (wd-checked-p n) (and (eq (wd-tag n) 'option) (assq 'selected (wd-attrs n)))))
    ('disabled (and (memq (wd-tag n) '(button input select textarea option optgroup fieldset)) (wc--disabled-p n))) ('enabled (and (memq (wd-tag n) '(button input select textarea option optgroup fieldset)) (not (wc--disabled-p n))))
    ((or 'link 'any-link) (and (memq (wd-tag n) '(a area)) (assq 'href (wd-attrs n))))
    ('target (eq n wc-target)) ('scope (if wc-scope (eq n wc-scope) (let ((p (wd-parent n))) (and p (eq (wd-type p) 9)))))
    ('required (assq 'required (wd-attrs n))) ('optional (and (memq (wd-tag n) '(input select textarea)) (not (assq 'required (wd-attrs n)))))
    ('placeholder-shown (and (assq 'placeholder (wd-attrs n)) (string-empty-p (or (if (plist-member (wd-state n) :value) (plist-get (wd-state n) :value) (wd-attr n 'value)) ""))))
    ('read-write (and (memq (wd-tag n) '(input textarea)) (not (assq 'readonly (wd-attrs n))))) ('read-only (not (and (memq (wd-tag n) '(input textarea)) (not (assq 'readonly (wd-attrs n))))))
    ('open (assq 'open (wd-attrs n))) ('modal (plist-get (wd-state n) :modal)) ('popover-open (plist-get (wd-state n) :popover))
    ('lang (let ((p n) r) (while (and p (not r)) (setq r (and (eq (wd-type p) 1) (wd-attr p 'lang)) p (wd-parent p))) (and r (string-prefix-p (nth 1 x) r t)))) ('defined t) ('valid t) ('default nil)))
(defun wc--has (sel n)
  "Does N have, relative to it, what SEL says?"
  (let* ((parts (aref sel 1)) (first (car (last parts))) (comb (cdr first)) (wc-scope n) (anchored (append (butlast parts) (list (cons (car first) comb) (cons (vector nil nil nil '((scope))) nil)))))
    (pcase comb
      ((or ?\s ?>) (let ((c (wd-first n)) r) (while (and c (not (setq r (and (eq (wd-type c) 1) (wc--match-parts anchored c))))) (setq c (wd-follow c n))) r))
      (_ (let ((c (wc--next-element n)) r) (while (and c (not r)) (setq r (or (wc--match-parts anchored c) (let ((d (wd-first c)) q) (while (and d (not (setq q (and (eq (wd-type d) 1) (wc--match-parts anchored d))))) (setq d (wd-follow d c))) q)) c (wc--next-element c))) r)))))

(defun wc-select (root selectors &optional all)
  "The first element under ROOT that SELECTORS (a string) match; with ALL, a list of every one."
  (let ((sels (wc-parse-selectors (string-trim selectors))) (wc-scope (if (eq (wd-type root) 1) root nil)) (c (wd-first root)) out)
    (if (and (null (cdr sels)) (eq (wd-type root) 9) wd--ids (null (cdr (aref (car sels) 1))) (let ((v (car (car (aref (car sels) 1))))) (and (aref v 1) (null (aref v 0)) (null (aref v 2)) (null (aref v 3)))))
        (let ((n (wd-by-id (aref (car (car (aref (car sels) 1))) 1)))) (if all (and n (list n)) n))
      (if (and (fboundp 'eemacs--css-select) (not (getenv "EEMACS_CSS_LISP"))) (eemacs--css-select root sels all)
      (while c
        (if (and (eq (wd-type c) 1) (seq-some (lambda (s) (and (null (aref s 2)) (wc-match s c))) sels)) (if all (progn (push c out) (setq c (wd-follow c root))) (setq out c c nil)) (setq c (wd-follow c root))))
      (if all (nreverse out) out)))))

;;; ── Sheets ──────────────────────────────────────────────────────────────

;;; A rule is [SELECTOR DECLARATIONS ORDER LAYER CONDITIONS ID EXPANDED].

(defvar wc--faces nil) (defvar wc--registered nil)
(defvar wc--rules) (defvar wc--order 0) (defvar wc--layers nil "Layer names in order, first the weakest.") (defvar wc--keyframes nil) (defvar wc--imports nil)
(defvar wc--rule-id 0)

(defun wc-parse-sheet (text layers order)
  "Sheet TEXT: (RULES KEYFRAMES IMPORTS LAYERS).  LAYERS are those before it, ORDER its first rule's place."
  (let ((wc--faces nil) (wc--registered nil) (wc--rules nil) (wc--order order) (wc--layers layers) (wc--keyframes nil) (wc--imports nil))
    (wc--block (wc--uncomment text) nil nil nil)
    (list (nreverse wc--rules) wc--keyframes (nreverse wc--imports) wc--layers (nreverse wc--faces) wc--registered)))
(defun wc--uncomment (s)
  (if (not (string-search "/*" s)) s
    (let ((i 0) out at) (while (setq at (string-search "/*" s i)) (push (substring s i at) out) (let ((e (string-search "*/" s (+ at 2)))) (setq i (if e (+ e 2) (length s))) (push " " out))) (push (substring s i) out) (apply #'concat (nreverse out)))))

(defun wc--block (s conditions layer parent)
  "Read the rules in S.  PARENT: the selector text they are nested in; what isn't a rule there is its declarations."
  (let ((i 0) (n (length s)) own)
    (while (progn (while (and (< i n) (memq (aref s i) '(?\s ?\t ?\n ?\r ?\f ?\;))) (setq i (1+ i))) (< i n))
      (let ((c (aref s i)))
        (cond
         ((and (eq c ?<) (eq (string-search "<!--" s i) i)) (setq i (+ i 4))) ((and (eq c ?-) (eq (string-search "-->" s i) i)) (setq i (+ i 3))) ((eq c ?}) (setq i (1+ i)))
         (t (let* ((e (wc--find s i "{;")) (body-p (and (< e n) (eq (aref s e) ?{))) (head (string-trim (substring s i e))))
              (if (not body-p)
                  (progn (setq i (1+ e)) (if (eq c ?@) (wc--statement head conditions layer) (when parent (push head own))))
                (let* ((close (wc--find s (1+ e) "}")) (body (substring s (1+ e) (min close n))))
                  (setq i (1+ close))
                  (if (eq c ?@) (wc--at-rule head body conditions layer parent) (wc--rule head body conditions layer parent)))))))))
    (when own (wc--add parent (string-join (nreverse own) ";") conditions layer))))

(defun wc--statement (head conditions layer)
  (cond ((string-match "\\`@import[ \t\n]+\\(?:url([ \t]*\\)?[\"']?\\([^\"')]+\\)[\"']?[ \t]*)?\\(.*\\)\\'" head) (push (list (match-string 1 head) (string-trim (match-string 2 head)) conditions layer) wc--imports))
        ((string-match "\\`@layer[ \t\n]+\\(.*\\)\\'" head) (dolist (l (split-string (match-string 1 head) "[ \t\n]*,[ \t\n]*" t)) (wc--layer (if layer (concat layer "." l) l))))))
(defun wc--layer (name) (unless (member name wc--layers) (setq wc--layers (append wc--layers (list name)))) name)

(defun wc--at-rule (head body conditions layer parent)
  (string-match "\\`@\\([-a-z]+\\)[ \t\n]*" (downcase head))
  (let ((kind (match-string 1 (downcase head))) (rest (string-trim (substring head (match-end 0)))))
    (pcase kind
      ((or "media" "container") (wc--block body (cons (if (equal kind "media") rest (concat "@container " rest)) conditions) layer parent))
      ("supports" (when (wc--supports-p rest) (wc--block body conditions layer parent)))
      ("layer" (wc--block body conditions (wc--layer (let ((n (if (string-empty-p rest) (format "anon%d" (length wc--layers)) rest))) (if layer (concat layer "." n) n))) parent))
      ((or "keyframes" "-webkit-keyframes") (let ((i 0) (n (length body)) last) (while (< i n) (let* ((e (wc--find body i "{")) (c (wc--find body (min n (1+ e)) "}"))) (when (and (< e n) (string-match-p "\\(?:\\`\\|[ ,]\\)\\(?:to\\|100%\\)" (string-trim (substring body i e)))) (setq last (substring body (1+ e) (min n c)))) (setq i (1+ c)))) (when last (push (cons (string-trim rest "[\"']" "[\"']") (wc-parse-declarations last)) wc--keyframes))))
      ((or "scope" "starting-style") (when (equal kind "scope") (wc--block body conditions layer parent)))
      ("font-face" (push (wc--descriptors body) wc--faces))
      ("property" (let ((d (wc--descriptors body))) (push (cons (intern rest) (cons (cdr (assoc "initial-value" d)) (equal (cdr (assoc "inherits" d)) "true"))) wc--registered)))
      ((or "document" "-moz-document" "page" "counter-style" "font-feature-values" "view-transition" "position-try")))))

(defun wc--descriptors (body)
  "What at-rule BODY says: ((NAME . VALUE)...)."
  (let ((i 0) (n (length body)) out)
    (while (< i n)
      (let* ((e (wc--find body i ";")) (one (substring body i (min e n))) (c (string-search ":" one)))
        (when c (push (cons (downcase (string-trim (substring one 0 c))) (string-trim (substring one (1+ c)))) out))
        (setq i (1+ e))))
    (nreverse out)))
(defun wc--rule (head body conditions layer parent)
  (let ((head (if parent (wc--nest head parent) head)))
    (if (string-search "{" body) (wc--block body conditions layer head) (wc--add head body conditions layer))))
(defun wc--nest (head parent)
  (let ((outer (if (wc--comma-p parent) (concat ":is(" parent ")") parent)))
    (mapconcat (lambda (h) (let ((h (string-trim h))) (if (string-search "&" h) (string-replace "&" outer h) (concat outer " " h)))) (wc--split-commas head) ", ")))
(defun wc--comma-p (s) (< (wc--find s 0 ",") (length s)))
(defun wc--split-commas (s) (let ((i 0) out) (while (<= i (length s)) (let ((e (wc--find s i ","))) (push (substring s i e) out) (setq i (1+ e)))) (nreverse out)))

(defun wc--add (head body conditions layer)
  (let ((decls (and (string-search ":" body) body)))
    (when decls
      (setq wc--order (1+ wc--order))
      (let ((id (setq wc--rule-id (1+ wc--rule-id))) (cell (list nil)))
        (dolist (sel (condition-case nil (wc-parse-selectors head) (wc-bad-selector (and (string-match-p ",.*::?-\\(?:webkit\\|moz\\)" head) nil))))
          (push (vector sel decls wc--order layer conditions id cell) wc--rules))))))

(defun wc--supports-p (s)
  (let ((s (string-trim s)))
    (cond ((string-match "\\`not[ \t\n]*\\((.*)\\)\\'" s) (not (wc--supports-p (match-string 1 s))))
          ((string-prefix-p "selector(" s) (condition-case nil (progn (wc-parse-selectors (substring s 9 -1)) t) (error nil)))
          ((string-match-p "\\`font-" s) nil)
          (t (let* ((e (if (eq (aref* s) ?\() (1+ (wc--find s 1 ")")) (length s))) (rest (string-trim (substring s (min e (length s))))) (in (substring s 1 (max 1 (1- (min e (length s))))))
                    (v (if (string-match-p "\\`[ \t\n]*\\(?:(\\|not\\|selector\\)" in) (wc--supports-p in) (let ((c (string-search ":" in))) (and c (let ((p (downcase (string-trim (substring in 0 c))))) (or (string-prefix-p "--" p) (and (wc-expand p (string-trim (substring in (1+ c)))) t))))))))
               (cond ((string-match "\\`and[ \t\n]*" rest) (and v (wc--supports-p (substring rest (match-end 0))))) ((string-match "\\`or[ \t\n]*" rest) (or v (wc--supports-p (substring rest (match-end 0))))) (t v)))))))
(unless (fboundp 'aref*) (defsubst aref* (s) (if (string-empty-p s) 0 (aref s 0))))

(defun wc-media-p (query)
  "Is media QUERY true now?"
  (seq-some (lambda (q) (wc--media-one (downcase (string-trim q)))) (wc--split-commas query)))
(defun wc--media-one (q)
  (cond
   ((string-empty-p q) t)
   ((string-match "\\`only[ \t\n]+" q) (wc--media-one (substring q (match-end 0))))
   ((string-match "\\`not[ \t\n]+" q) (not (wc--media-one (substring q (match-end 0)))))
   (t (let (parts (i 0) (n (length q)) (r nil) (op nil))
        (while (< i n) (cond ((memq (aref q i) '(?\s ?\t ?\n)) (setq i (1+ i))) ((eq (aref q i) ?\() (let ((e (wc--find q (1+ i) ")"))) (push (substring q i (min n (1+ e))) parts) (setq i (1+ e)))) (t (string-match "[^ \t\n(]+" q i) (push (match-string 0 q) parts) (setq i (match-end 0)))))
        (setq r 'none)
        (dolist (p (nreverse parts))
          (if (member p '("and" "or" "not")) (setq op p)
            (let ((v (if (eq (aref p 0) ?\() (wc--feature (string-trim (substring p 1 -1))) (and (member p '("all" "screen")) t))))
              (setq r (cond ((eq r 'none) (if (equal op "not") (not v) v)) ((equal op "or") (or r v)) ((equal op "not") (and r (not v))) (t (and r v)))))))
        (and (not (eq r 'none)) r)))))
(defun wc--media-length (s) (let ((v (wc-length s))) (if v (let ((r (wc--resolve v 16))) (if (numberp r) r 0)) (let ((n (wc-number s))) (if n (car n) 0)))))
(defun wc--feature (f)
  (cond
   ((string-match-p "\\`(\\|\\`not" f) (wc--media-one f))
   ((string-match "\\`\\([-a-z]+\\)[ \t\n]*:[ \t\n]*\\(.*\\)\\'" f)
    (let ((k (match-string 1 f)) (v (match-string 2 f)))
      (pcase k
        ((or "min-width" "min-inline-size" "min-device-width") (>= wc-width (wc--media-length v))) ((or "max-width" "max-inline-size" "max-device-width") (<= wc-width (wc--media-length v))) ("min-height" (>= wc-height (wc--media-length v))) ("max-height" (<= wc-height (wc--media-length v)))
        ("width" (= wc-width (wc--media-length v))) ("orientation" (equal v (if (>= wc-width wc-height) "landscape" "portrait"))) ("prefers-color-scheme" (equal v (if wc-dark "dark" "light"))) ("prefers-reduced-motion" (equal v "reduce")) ("prefers-contrast" (equal v "no-preference")) ("prefers-reduced-transparency" (equal v "no-preference"))
        ((or "hover" "any-hover") (equal v "hover")) ((or "pointer" "any-pointer") (equal v "fine")) ("forced-colors" (equal v "none")) ("display-mode" (equal v "browser")) ("scripting" (equal v "enabled")) ("update" (equal v "fast")) ("color-gamut" (equal v "srgb")) ("dynamic-range" (equal v "standard"))
        ((or "min-resolution" "-webkit-min-device-pixel-ratio" "min--moz-device-pixel-ratio") (let ((n (wc-number v))) (and n (>= wc-scale (if (eq (cdr n) 'dpi) (/ (car n) 96.0) (car n)))))) ((or "max-resolution" "-webkit-max-device-pixel-ratio") (let ((n (wc-number v))) (and n (<= wc-scale (if (eq (cdr n) 'dpi) (/ (car n) 96.0) (car n))))))
        ("min-aspect-ratio" (let ((p (split-string v "/"))) (>= (/ (float wc-width) wc-height) (/ (float (string-to-number (car p))) (string-to-number (or (nth 1 p) "1")))))) ("max-aspect-ratio" (let ((p (split-string v "/"))) (<= (/ (float wc-width) wc-height) (/ (float (string-to-number (car p))) (string-to-number (or (nth 1 p) "1"))))))
        (_ nil))))
   ((string-match "\\`\\(.*?\\)[ \t]*\\([<>]=?\\)[ \t]*\\(.*?\\)\\(?:[ \t]*\\([<>]=?\\)[ \t]*\\(.*\\)\\)?\\'" f)
    (let* ((val (lambda (x) (pcase x ((or "width" "inline-size") wc-width) ((or "height" "block-size") wc-height) (_ (wc--media-length x))))) (cmp (lambda (a op b) (funcall (intern op) a b))) (a (match-string 1 f)) (o (match-string 2 f)) (b (match-string 3 f)) (o2 (match-string 4 f)) (c (match-string 5 f)))
      (and (funcall cmp (funcall val a) o (funcall val b)) (or (null o2) (funcall cmp (funcall val b) o2 (funcall val c))))))
   (t (member f '("color" "hover" "any-hover" "pointer" "any-pointer" "width" "height" "min-width" "grid*" "scripting")))))

;;; ── The browser's own sheet ─────────────────────────────────────────────

(defconst wc--default-sheet "
html,body,address,blockquote,center,dialog,div,figure,figcaption,footer,form,header,hr,legend,listing,main,p,plaintext,pre,search,xmp,article,aside,h1,h2,h3,h4,h5,h6,hgroup,nav,section,dir,dd,dl,dt,menu,ol,ul,fieldset,details,summary,optgroup,option,frameset{display:block}
head,link,meta,script,style,title,base,template,area,datalist,noembed,noframes,param,rp,source,track,basefont,[hidden]:not([hidden=until-found]){display:none}
body{margin:8px} p,dl,blockquote,figure,ol,ul,menu,dir,pre,listing{margin-top:1em;margin-bottom:1em} blockquote,figure{margin-left:40px;margin-right:40px} dd{margin-left:40px}
ol,ul,menu,dir{padding-left:40px} ul ul,ol ul,ul ol,ol ol{margin-top:0;margin-bottom:0} ul,menu,dir{list-style-type:disc} ol{list-style-type:decimal} ul ul,ol ul{list-style-type:circle} ul ul ul,ol ul ul,ul ol ul,ol ol ul{list-style-type:square}
li{display:list-item} summary{cursor:default} details>:not(summary){} details:not([open])>:not(summary){display:none}
h1{font-size:2em;margin:.67em 0;font-weight:bold} h2{font-size:1.5em;margin:.83em 0;font-weight:bold} h3{font-size:1.17em;margin:1em 0;font-weight:bold} h4{margin:1.33em 0;font-weight:bold} h5{font-size:.83em;margin:1.67em 0;font-weight:bold} h6{font-size:.67em;margin:2.33em 0;font-weight:bold}
b,strong{font-weight:bolder} i,em,cite,var,dfn,address{font-style:italic} code,kbd,samp,tt,pre,listing,xmp,plaintext{font-family:monospace} pre,listing,xmp,plaintext{white-space:pre}
small{font-size:smaller} big{font-size:larger} sub{vertical-align:sub;font-size:smaller} sup{vertical-align:super;font-size:smaller} u,ins{text-decoration:underline} s,strike,del{text-decoration:line-through} mark{background:yellow;color:black} abbr[title]{text-decoration:underline dotted}
a:link{color:#0000ee;text-decoration:underline;cursor:pointer} a:link:active{color:red} center{text-align:-webkit-center} nobr{white-space:nowrap} q::before{content:'\\201c'} q::after{content:'\\201d'}
hr{border:1px inset gray;margin:.5em auto;color:gray;overflow:hidden} img,svg,video,canvas,iframe,object,embed{display:inline-block} video,canvas{object-fit:contain}
table{display:table;border-spacing:2px;border-collapse:separate;box-sizing:border-box;text-indent:0} caption{display:table-caption;text-align:center} colgroup{display:table-column-group} col{display:table-column} thead{display:table-header-group;vertical-align:middle} tbody{display:table-row-group;vertical-align:middle} tfoot{display:table-footer-group;vertical-align:middle} tr{display:table-row;vertical-align:inherit} td,th{display:table-cell;vertical-align:inherit;padding:1px} th{font-weight:bold;text-align:center}
input,textarea,select,button{display:inline-block;font-family:sans-serif;font-size:13.333px;line-height:normal;font-weight:400;font-style:normal;letter-spacing:normal;text-transform:none;text-indent:0;text-align:start;color:#000;margin:0;white-space:normal;box-sizing:border-box}
input,textarea,select{background:#fff;border:2px inset #767676;border-radius:3px;padding:1px 2px;cursor:text} textarea{font-family:monospace;border:1px solid #767676;padding:2px;white-space:pre-wrap;vertical-align:text-bottom;overflow:auto} select{border:1px solid #767676;padding:0 20px 0 4px;cursor:default;white-space:nowrap}
button,input[type=submit],input[type=button],input[type=reset]{background:#efefef;border:2px outset #767676;border-radius:4px;padding:1px 6px;text-align:center;cursor:default;white-space:nowrap} button{white-space:normal} input[type=hidden]{display:none!important} input[type=checkbox],input[type=radio]{width:13px;height:13px;margin:3px 3px 3px 4px;padding:0;cursor:default;border-radius:2px;border:1px solid #767676} input[type=radio]{border-radius:50%;margin:3px 3px 0 5px}
input[type=range]{border:0;background:none;padding:0;width:129px;height:16px} input[type=color]{width:44px;height:23px} input[type=file]{border:0;background:none} input[type=image]{border:0;padding:0;background:none} button:disabled,input:disabled,select:disabled,textarea:disabled{color:#808080;background-color:#f6f6f6;cursor:default} ::placeholder{color:#757575}
fieldset{margin:0 2px;padding:.35em .75em .625em;border:2px groove #c0c0c0;min-width:0} legend{padding:0 2px} label{cursor:default} progress,meter{display:inline-block;width:10em;height:1em;vertical-align:-.2em;background:#ddd;border-radius:.5em;overflow:hidden}
dialog:not([open]){display:none} dialog{position:absolute;left:0;right:0;margin:auto;width:fit-content;height:fit-content;border:2px solid;padding:1em;background:#fff;color:#000} dialog:modal{position:fixed;top:0;bottom:0;max-width:calc(100% - 38px);max-height:calc(100% - 38px);overflow:auto;z-index:2147483647} [popover]:not(:popover-open){display:none} [popover]{position:fixed;inset:0;margin:auto;width:fit-content;height:fit-content;border:2px solid;padding:.25em;background:#fff;color:#000;z-index:2147483647}
ruby{display:inline} rt{display:inline;font-size:50%} noscript{display:none} iframe{border:2px inset;width:300px;height:150px} slot{display:contents} marquee{display:inline-block} optgroup{font-weight:bold} textarea,input:not([type=checkbox]):not([type=radio]){user-select:text}
")

;;; ── The cascade ─────────────────────────────────────────────────────────

(cl-defstruct (wc-engine (:constructor wc-engine-make) (:copier nil))
  sheets                         ; ((RULES . KEYFRAMES)...) in order
  (ids (make-hash-table :test 'equal)) (classes (make-hash-table :test 'eq)) (tags (make-hash-table :test 'eq)) any
  (attrs (make-hash-table :test 'eq))   ; those that begin with [attribute]
  (pseudo-ids (make-hash-table :test 'equal)) (pseudo-classes (make-hash-table :test 'eq)) (pseudo-tags (make-hash-table :test 'eq)) pseudo-any   ; the rules of ::before and its like
  (features (make-hash-table :test 'eq)) states   ; what its rules look at (web-restyle.el)
  faces props   ; its @font-face and @property
  layers keyframes (order 0) (shared (make-hash-table :test 'equal)) conditions siblings has hover serial base
  world)   ; what the styles in `shared' were worked out with, besides their rules

(defvar wc-engine nil "The page's.")
(defun wc-add-sheet (e text &optional media layer)
  "Add sheet TEXT to engine E, in force under MEDIA; its imports, as (URL MEDIA CONDITIONS LAYER)."
  (pcase-let ((`(,rules ,frames ,imports ,layers ,faces ,registered) (wc-parse-sheet text (wc-engine-layers e) (wc-engine-order e))))
    (ignore layer)
    (setf (wc-engine-faces e) (append (wc-engine-faces e) faces))
    (dolist (r registered) (unless (wc-engine-props e) (setf (wc-engine-props e) (make-hash-table :test 'eq))) (puthash (car r) (cdr r) (wc-engine-props e)))
    (when registered (clrhash (wc-engine-shared e)))
    (when (and media (not (member (downcase (string-trim media)) '("" "all")))) (dolist (r rules) (aset r 4 (append (aref r 4) (list media)))))
    (setf (wc-engine-layers e) layers (wc-engine-order e) (+ (wc-engine-order e) (length rules) 1) (wc-engine-sheets e) (append (wc-engine-sheets e) (list (cons rules frames))))
    imports))

(defun wc--needs (parts)
  "The classes some element around one that selector PARTS match must have."
  (let (l) (while (cdr parts) (when (memq (cdr (car parts)) '(?\s ?>)) (let ((c (car (aref (car (cadr parts)) 2)))) (when c (push c l)))) (setq parts (cdr parts))) l))
(defun wc--file (e r c pseudo)
  "Put rule R where elements that compound C may match will look."
  (let (x)
    (cond ((aref c 1) (push r (gethash (aref c 1) (if pseudo (wc-engine-pseudo-ids e) (wc-engine-ids e)))))
          ((aref c 2) (push r (gethash (car (aref c 2)) (if pseudo (wc-engine-pseudo-classes e) (wc-engine-classes e)))))
          ((aref c 0) (push r (gethash (aref c 0) (if pseudo (wc-engine-pseudo-tags e) (wc-engine-tags e)))))
          (pseudo (push r (wc-engine-pseudo-any e)))
          ((assq 'root (aref c 3)) (push r (gethash 'html (wc-engine-tags e))))
          ((setq x (assq 'attr (aref c 3))) (push r (gethash (nth 1 x) (wc-engine-attrs e))))
          ;; :is(a, .b): wherever each of them would be
          ((and (setq x (assq 'is (aref c 3))) (nth 1 x)
                (cl-every (lambda (sel) (let ((c (car (car (aref sel 1))))) (or (aref c 1) (aref c 2) (aref c 0)))) (nth 1 x)))
           (dolist (sel (nth 1 x)) (wc--file e r (car (car (aref sel 1))) nil)))
          (t (push r (wc-engine-any e))))))
(declare-function wrs-index "web-restyle")
(defun wc-build (e)
  "Put the rules of E's sheets that are in force where they are found."
  (clrhash (wc-engine-ids e)) (clrhash (wc-engine-classes e)) (clrhash (wc-engine-tags e))
  (clrhash (wc-engine-features e)) (setf (wc-engine-states e) nil)
  (clrhash (wc-engine-attrs e)) (clrhash (wc-engine-pseudo-ids e)) (clrhash (wc-engine-pseudo-classes e)) (clrhash (wc-engine-pseudo-tags e))
  (setf (wc-engine-any e) nil (wc-engine-pseudo-any e) nil (wc-engine-keyframes e) nil (wc-engine-conditions e) nil (wc-engine-siblings e) nil (wc-engine-has e) nil (wc-engine-hover e) nil)
  (let ((known (make-hash-table :test 'equal)))
    (dolist (s (wc-engine-sheets e))
      (setf (wc-engine-keyframes e) (append (cdr s) (wc-engine-keyframes e)))
      (dolist (r (car s))
        (when (cl-every (lambda (c) (or (string-prefix-p "@container " c) (let ((v (gethash c known 'no))) (if (eq v 'no) (puthash c (and (wc-media-p c) t) known) v)))) (aref r 4))
          (let* ((parts (aref (aref r 0) 1)) (c (car (car parts))))
            (wrs-index e parts)
            (wc--file e (vector (wc--key r (wc-engine-layers e)) (wc--needs parts) r (delq nil (mapcar #'wc--container-condition (aref r 4)))) c (aref (aref r 0) 2))))))   ; (its strength is worked out once)
    (maphash (lambda (k v) (push (cons k v) (wc-engine-conditions e))) known))
  ;; A style that is kept is of its rules (and of its parent's): the same rules give the same again,
  ;; unless what else it is made of is another now.
  (let ((world (list (wc-engine-keyframes e) wc-dark wc-scale wc-width wc-height)))
    (unless (and (equal world (wc-engine-world e)) (< (hash-table-count (wc-engine-shared e)) 40000)) (clrhash (wc-engine-shared e)) (setf (wc-engine-world e) world))))
(defun wc--container-condition (c)
  "Condition C as (NAME . QUERY), if it is about a container."
  (when (string-prefix-p "@container " c)
    (let ((q (string-trim (substring c 11)))) (if (and (string-match "\\`\\([-_a-zA-Z0-9]+\\)[ \t\n]*\\(.*\\)\\'" q) (not (equal (match-string 1 q) "not")) (not (eq ?\( (and (< (match-end 1) (length q)) (aref q (match-end 1)))))) (cons (match-string 1 q) (match-string 2 q)) (cons nil q)))))
(defun wc--container-of (n name &optional high)
  "The nearest element around N that is a container (called NAME; HIGH: whose height counts too)."
  (let ((p (or (wd-parent n) (wd-host n))) r)
    (while (and p (not r))
      (when (and (eq (wd-type p) 1) (wd-style p))
        (let ((type (wc-get (wd-style p) container-type)))
          (when (and (memq type (if high '(size) '(size inline-size))) (or (null name) (let ((names (wc-get (wd-style p) container-name))) (and (stringp names) (member name (split-string names)))))) (setq r p))))
      (setq p (or (wd-parent p) (wd-host p))))
    r))
(defun wc--contained-p (n conditions)
  "Is N in containers such as CONDITIONS want?"
  (cl-every (lambda (c)
              (let* ((box (wc--container-of n (car c))) (size (and box wc-containers (gethash box wc-containers))))
                (setq wc--by-container t)
                (and box (if (cdr c) (let ((wc-width (or (car-safe size) wc-width)) (wc-height (or (cdr-safe size) wc-height))) (and (not (string-match-p "\\_<\\(?:style\\|scroll-state\\)(" (cdr c))) (wc-media-p (cdr c)))) t))))
            conditions))
(defun wc-conditions-changed-p (e) (seq-some (lambda (c) (not (eq (cdr c) (and (wc-media-p (car c)) t)))) (wc-engine-conditions e)))

(defun wc--key (r layers)
  "Rule R's strength: its layer, its specificity, its place."
  (+ (ash (let ((l (aref r 3))) (cond ((eq l 'ua) 0) ((null l) 1023) (t (+ 2 (or (seq-position layers l) 0))))) 50) (ash (min #xffffff (aref (aref r 0) 0)) 26) (aref r 2)))

(defvar wc--above nil "While a page is laid out: [PARENT TABLE], the classes of PARENT and all around it.")
(defun wc--above (n)
  "The classes of what is around N, in a table; nil when that can't be kept."
  (when wc--above
    (let ((p (wd-parent n)))
      (unless (eq p (aref wc--above 0))
        (aset wc--above 0 p)
        (let ((h (aref wc--above 1))) (clrhash h)
             (while p (when (eq (wd-type p) 1) (dolist (c (wd-classes p)) (puthash c t h))) (setq p (or (wd-parent p) (wd-host p))))))
      (aref wc--above 1))))
(defun wc--matched (e n pseudo)
  "The rules that match N (for its PSEUDO element), weakest first."
  (let ((above (wc--above n)) out)
    (cl-flet ((try (l)
                (while l
                  (let* ((k (car l)) (s (aref (aref k 2) 0)) (needs (aref k 1)))
                    (when above (while (and needs (gethash (car needs) above)) (setq needs (cdr needs))))
                    (when (and (or (null above) (null needs)) (eq (aref s 2) pseudo) (wc--match-parts (aref s 1) n) (or (null (aref k 3)) (wc--contained-p n (aref k 3))) (not (memq k out))) (push k out)))
                  (setq l (cdr l)))))
      (let ((id (wd-attr n 'id))) (when id (try (gethash id (if pseudo (wc-engine-pseudo-ids e) (wc-engine-ids e))))))
      (let ((classes (if pseudo (wc-engine-pseudo-classes e) (wc-engine-classes e)))) (dolist (c (wd-classes n)) (try (gethash c classes))))
      (try (gethash (wd-tag n) (if pseudo (wc-engine-pseudo-tags e) (wc-engine-tags e))))
      (unless pseudo (let ((attrs (wc-engine-attrs e))) (dolist (a (wd-attrs n)) (let ((l (gethash (car a) attrs))) (when l (try l))))))
      (try (if pseudo (wc-engine-pseudo-any e) (wc-engine-any e))))
    (if (null (cdr out)) (and out (list (aref (car out) 2)))
      (mapcar (lambda (k) (aref k 2)) (sort out (lambda (a b) (< (aref a 0) (aref b 0))))))))

(defun wc--expanded (r)
  "Rule R's declarations as (IMPORTANT INDEX . VALUE), (IMPORTANT var NAME TEXT) for what uses variables, (IMPORTANT custom NAME TEXT)."
  (let ((cell (aref r 6)))
    (or (car cell) (setcar cell (wc-expand-all (let ((d (aref r 1))) (if (stringp d) (wc-parse-declarations d) d)))))))
(defun wc-expand-all (decls)
  (or (mapcan (lambda (d) (let ((name (nth 0 d)) (v (nth 1 d)) (imp (nth 2 d)))
                            (cond ((string-prefix-p "--" name) (list (list imp 'custom (intern name) v))) ((string-match-p "\\bvar(" v) (list (list imp 'var name v))) (t (mapcar (lambda (x) (cons imp x)) (wc-expand name v)))))) decls)
      (list '(nil))))

(defvar wc--props nil "Registered variables (@property), of the page at work: NAME -> (INITIAL . INHERITED).")
(defun wc--var (vars name)
  (let ((p (and wc--props (gethash name wc--props))))
    (cond ((null p) (wc--var* vars name)) ((cdr p) (or (wc--var* vars name) (car p)))
          (t (let ((v (and vars (gethash name (car vars) 'none)))) (if (memq v '(nil none)) (car p) v))))))
(defun wc--var* (vars name) (let (r) (while (and vars (eq (setq r (gethash name (car vars) 'none)) 'none)) (setq vars (cdr vars))) (if (or (null vars) (eq r 'none)) nil r)))
(defun wc-substitute (text vars depth)
  "TEXT with its var()s put in, or nil."
  (if (not (string-search "var(" text)) text
    (if (> depth 24) nil
      (let ((i 0) out at (ok t))
        (while (and ok (setq at (string-match "\\bvar(" text i)))
          (push (substring text i at) out)
          (let* ((e (wc--find text (+ at 4) ")")) (in (substring text (+ at 4) e)) (c (wc--find in 0 ",")) (name (intern (string-trim (substring in 0 c)))) (v (wc--var vars name)) (v (or (and v (not (equal v "initial")) (wc-substitute v vars (1+ depth))) (and (< c (length in)) (wc-substitute (string-trim (substring in (1+ c))) vars (1+ depth))))))
            (if v (push v out) (setq ok nil))
            (setq i (min (length text) (1+ e)))))
        (and ok (progn (push (substring text i) out) (apply #'concat (nreverse out))))))))

(defvar wc--serial 0)
(defun wc-root-style () (let ((s (copy-sequence wc--initial))) (setf (wc-get s serial) (setq wc--serial (1+ wc--serial))) (when wc-dark nil) s))

(defvar wc-shadow-function #'ignore "Called with an element that has a shadow root: the engine of that root's sheets.")
(defun wc-compute (e n parent &optional pseudo)
  "N's style (or its PSEUDO element's: nil when it has none) under style PARENT."
  (let* ((wc--node n) (wc--by-container nil) (s (wc--compute e n parent pseudo)))
    (when (and s (null pseudo) (not (eq (wc-get s container-type) 'normal)) wc-containers) (unless (gethash n wc-containers) (puthash n t wc-containers)))
    s))
(defun wc--compute (e n parent pseudo)
  (let* ((rules (nconc (and (plist-get (wd-state n) :shadow) (let ((h (funcall wc-shadow-function n)) (wc-host n)) (and h (wc--matched h n pseudo)))) (wc--matched e n pseudo))) (hints (and (null pseudo) (or (null (wd-ns n)) (eq (wd-tag n) 'svg)) (wc--hints n))) (inline (and (null pseudo) (wd-attr n 'style))) (key (and (not hints) (not inline) (cons (wc-get parent serial) (mapcar (lambda (r) (aref r 5)) rules)))) (had (and key (gethash key (wc-engine-shared e)))))
    (cond (had had) ((and pseudo (null rules)) nil)
          (t (let ((s (wc--cascade e (append (let (l) (dolist (r rules) (when (eq (aref r 3) 'ua) (push (wc--expanded r) l))) (nreverse l)) (and hints (list hints)) (let (l) (dolist (r rules) (unless (eq (aref r 3) 'ua) (push (wc--expanded r) l))) (nreverse l)) (and inline (list (wc--inline n inline)))) parent)))
               (when (and (null (wd-ns n)) (eq (wd-tag n) 'html) (null pseudo)) (setq wc-root-size (wc-get s font-size)))
               (when (and (null pseudo) (memq (wd-tag n) '(html a button input select textarea))) (wc--dark-defaults s n))
               (when (and key (not wc--by-container)) (puthash key s (wc-engine-shared e))) s)))))
(defun wc-dark-scheme-p (s)
  "Is style S one of a page (or a part of one) that is dark by itself?"
  (let ((v (wc-get s color-scheme))) (and (stringp v) (string-match-p "dark" v) (or wc-dark (not (string-match-p "light" v))))))
(defun wc--dark-defaults (s n)
  "What nobody has given a colour gets one that goes with a dark page, where S is of one."
  (when (wc-dark-scheme-p s)
    (pcase (wd-tag n)
      ('html (when (eql (wc-get s color) #xff000000) (setf (wc-get s color) #xffffffff)))
      ('a (when (eql (wc-get s color) #xff0000ee) (setf (wc-get s color) #xff9e9eff)))
      (_ (when (memql (wc-get s background-color) '(#xffffffff #xffefefef))
           (setf (wc-get s background-color) (if (eql (wc-get s background-color) #xffffffff) #xff3b3b3b #xff6b6b6b)) (when (eql (wc-get s color) #xff000000) (setf (wc-get s color) #xffffffff)))))))
(defun wc--inline (n text)
  (let ((c (plist-get (wd-state n) :inline))) (if (and c (equal (car c) text)) (cdr c) (let ((v (wc-expand-all (wc-parse-declarations text)))) (setf (wd-state n) (plist-put (wd-state n) :inline (cons text v))) v))))

(defun wc--cascade (e blocks parent)
  "The style declarations BLOCKS (weakest first) give under PARENT."
  (let* ((s (copy-sequence wc--initial)) (vars (wc-get parent vars)) set later table)
    (dolist (i wc--inherited) (aset s i (aref parent i)))
    ;; variables first: everything else may use them
    (dolist (imp '(nil t))
      (dolist (b (if imp (reverse blocks) blocks))   ; (an important one of a weaker layer wins)
        (dolist (d b) (when (and (eq (nth 1 d) 'custom) (eq (and (car d) t) imp)) (unless table (setq table (make-hash-table :test 'eq :size 16))) (unless (and imp (gethash (nth 2 d) table) (member (nth 2 d) later)) (when imp (push (nth 2 d) later)) (puthash (nth 2 d) (nth 3 d) table))))))
    ;; (what isn't inherited is looked for in an element's own table: it has one)
    (when (and wc--props (null table)) (setq table (make-hash-table :test 'eq :size 1)))
    (when table (maphash (lambda (k v) (when (equal v "inherit") (puthash k (wc--var vars k) table))) table) (setq vars (cons table vars)))
    (setf (wc-get s vars) vars)
    (cl-flet ((put (i v) (push i set)
                (aset s i (pcase v ('wc-inherit (aref parent i)) ('wc-initial (aref wc--initial i)) ((or 'wc-unset 'wc-revert) (if (memq i wc--inherited) (aref parent i) (aref wc--initial i))) (_ v)))))
      (dolist (imp '(nil t))
        (dolist (b blocks)
          (dolist (d b)
            (when (and (eq (and (car d) t) imp) (cdr d))
              (pcase (nth 1 d)
                ('custom) ('var (let ((v (wc-substitute (nth 3 d) vars 0))) (when v (dolist (x (wc-expand (nth 2 d) v)) (put (car x) (cdr x))))))
                (i (put i (cddr d))))))))
      ;; an animation that ends, as it ends
      (let ((a (wc-get s animation-name))) (when (and (stringp a) (not (equal (wc-get s animation-iteration-count) "infinite"))) (let ((k (assoc (car (split-string a "[ ,]")) (wc-engine-keyframes e)))) (when k (dolist (d (wc-expand-all (cdr k))) (when (cdr d) (pcase (nth 1 d) ('custom) ('var (let ((v (wc-substitute (nth 3 d) vars 0))) (when v (dolist (x (wc-expand (nth 2 d) v)) (put (car x) (cdr x)))))) (i (put i (cddr d)))))))))))
    (wc--finish s set parent)
    (setf (wc-get s serial) (setq wc--serial (1+ wc--serial)))
    s))

(defun wc--finish (s set parent)
  "Work out S's values for places SET: pixels, the parent's sizes, what one property makes of another."
  (let* ((wc--font parent) (pem (wc-get parent font-size)) (fs (wc-get s font-size)) (em (cond ((numberp fs) fs) ((eq (car-safe fs) '%) (/ (* pem (cdr fs)) 100.0)) (t (let ((r (wc--resolve fs pem))) (if (numberp r) r (or (wc-used r pem) pem)))))))
    ;; a font that is just `monospace' is smaller, as browsers have it: 13 for 16
    (let ((mono (equal (wc-get s font-family) "monospace")) (was (equal (wc-get parent font-family) "monospace")))
      (unless (or (eq mono was) (and (numberp fs) (memq (get 'font-size 'wc-index) set))) (setq em (if mono (* em 0.8125) (/ em 0.8125)))))
    (setf (wc-get s font-size) em)
    (let ((w (wc-get s font-weight))) (when (symbolp w) (let ((p (wc-get parent font-weight))) (setf (wc-get s font-weight) (if (eq w 'bolder) (cond ((< p 400) 400) ((< p 600) 700) (t 900)) (cond ((< p 600) 100) ((< p 800) 400) (t 700)))))))
    (setq wc--font s)
    (let ((l (wc-get s line-height))) (when (and (consp l) (not (eq (car l) 'n))) (setf (wc-get s line-height) (if (eq (car l) '%) (/ (* em (cdr l)) 100.0) (let ((r (wc--resolve l em))) (if (numberp r) r (or (wc-used r em) 'normal)))))))
    (dolist (i set)
      (when (memq (aref wc--types i) '(len lena bw va)) (let ((v (aref s i))) (when (and (consp v) (not (memq (car v) '(% expr)))) (aset s i (wc--resolve v em (let ((l (wc-get s line-height))) (cond ((numberp l) l) ((consp l) (* em (nth 1 l))))))))))
      )
    (cl-macrolet ((none (style width) `(when (memq (wc-get s ,style) '(none hidden)) (setf (wc-get s ,width) 0))))
      (none border-top-style border-top-width) (none border-right-style border-right-width) (none border-bottom-style border-bottom-width) (none border-left-style border-left-width) (none outline-style outline-width))
    (when (and (eq (wc-get s display) 'table) (eq (wc-get s text-align) '-center)) (setf (wc-get s text-align) 'start))   ; (<center> centres a table, not what is in it)
    (when (eq (wc-get s color) 'currentcolor) (setf (wc-get s color) (wc-get parent color)))
    (let ((o (wc-get s overflow-x)) (p (wc-get s overflow-y))) (when (and (eq o 'visible) (not (memq p '(visible clip)))) (setf (wc-get s overflow-x) 'auto)) (when (and (eq p 'visible) (not (memq o '(visible clip)))) (setf (wc-get s overflow-y) 'auto)))
    ;; what floats or is taken out is a block
    (when (or (not (eq (wc-get s float) 'none)) (memq (wc-get s position) '(absolute fixed)) (memq (wc-get parent display) '(flex inline-flex grid inline-grid)))
      (setf (wc-get s was-inline) (if (memq (wc-get s display) '(inline inline-block inline-flex inline-grid inline-table)) t 'none))   ; (it is still placed as if in a line)
      (setf (wc-get s display) (pcase (wc-get s display) ((or 'inline 'inline-block 'table-row-group 'table-column 'table-column-group 'table-header-group 'table-footer-group 'table-row 'table-cell 'table-caption 'ruby) 'block) ('inline-flex 'flex) ('inline-grid 'grid) ('inline-table 'table) (d d))))))

(defun wc--hints (n)
  "What N's old attributes (bgcolor, width, align...) say, as `wc--expanded' has it."
  (when (or (wd-attrs n) (memq (wd-tag n) '(td th)))
    (let ((tag (wd-tag n)) out)
      (cl-flet ((put (p v) (dolist (x (wc-expand p v)) (push (cons nil x) out))) (size (v) (cond ((string-match "\\`[ ]*\\([0-9.]+\\)\\(%\\|[er]?em\\|ex\\|v[wh]\\|pt\\)" v) (concat (match-string 1 v) (match-string 2 v))) ((string-match "\\`[ ]*\\([0-9.]+\\)" v) (concat (match-string 1 v) "px")) (t ""))) (colour (v) (if (string-match-p "\\`[0-9a-fA-F]\\{6\\}\\'" v) (concat "#" v) v)))
        (dolist (a (wd-attrs n))
          (let ((v (or (cdr a) "")))
            (pcase (car a)
              ('width (when (memq tag '(table td th col img video canvas iframe object embed hr input svg)) (put "width" (size v)))) ('height (when (memq tag '(table td th tr img video canvas iframe object embed input svg)) (put "height" (size v))))
              ('bgcolor (put "background-color" (colour v))) ('background (when (memq tag '(body table td th)) (put "background-image" (format "url(%s)" v)))) ('text (when (eq tag 'body) (put "color" (colour v))))
              ('align (pcase tag ((or 'img 'iframe 'object) (pcase (downcase v) ((or "left" "right") (put "float" (downcase v))) (x (put "vertical-align" x)))) ('table (pcase (downcase v) ((or "left" "right") (put "float" (downcase v))) ("center" (put "margin-left" "auto") (put "margin-right" "auto")))) (_ (put "text-align" (pcase (downcase v) ((or "center" "middle") "-webkit-center") (x x))))))
              ('valign (put "vertical-align" (downcase v))) ('nowrap (put "white-space" "nowrap")) ('hspace (put "margin-left" (size v)) (put "margin-right" (size v))) ('vspace (put "margin-top" (size v)) (put "margin-bottom" (size v)))
              ('border (cond ((eq tag 'table) (let ((w (size v))) (unless (member w '("0px" "")) (put "border" (concat w " outset gray"))))) ((memq tag '(img object)) (put "border" (concat (size v) " solid")))))
              ('cellspacing (when (eq tag 'table) (put "border-spacing" (size v)))) ('color (when (eq tag 'font) (put "color" (colour v)))) ('face (when (eq tag 'font) (put "font-family" v)))
              ('size (cond ((eq tag 'font) (let* ((k (string-to-number v)) (k (if (string-match-p "\\`[-+]" v) (+ 3 k) k))) (put "font-size" (aref ["10px" "10px" "13px" "16px" "18px" "24px" "32px" "48px"] (max 1 (min 7 k)))))) ((eq tag 'hr) (put "height" (size v))))) ('noshade nil)
              ('type (when (memq tag '(ol li ul)) (put "list-style-type" (pcase v ("a" "lower-alpha") ("A" "upper-alpha") ("i" "lower-roman") ("I" "upper-roman") ("1" "decimal") (x (downcase x))))))
              ('dir (when (member (downcase v) '("rtl" "ltr")) (put "direction" (downcase v)))))))
        (when (memq tag '(td th)) (let ((p (wd-parent n))) (while (and p (not (eq (wd-tag p) 'table))) (setq p (wd-parent p))) (when p (let ((c (wd-attr p 'cellpadding)) (b (wd-attr p 'border))) (when c (put "padding" (size c))) (when (and b (not (member b '("0" "")))) (put "border" "1px inset gray")))))))
      out)))

(defconst wc--ua-rules (mapcar (lambda (r) (aset r 3 'ua) r) (car (wc-parse-sheet wc--default-sheet nil 0))))
(defun wc-new-engine () (let ((e (wc-engine-make))) (setf (wc-engine-sheets e) (list (cons wc--ua-rules nil)) (wc-engine-order e) 1000) e))

;;; Which rules match an element is asked of css_match.cpp where that is
;;; there; the functions here stay as NAME/lisp, and wc--test/lisp is what it
;;; asks for the tests that are rare.  (EEMACS_CSS_LISP=1: these, to compare.)
(when (and (fboundp 'eemacs--css-matched) (not (getenv "EEMACS_CSS_LISP")))
  (dolist (p '((wc--test . eemacs--css-test) (wc--match-compound . eemacs--css-match-compound) (wc--match-parts . eemacs--css-match-parts) (wc--matched . eemacs--css-matched)))
    (defalias (intern (concat (symbol-name (car p)) "/lisp")) (symbol-function (car p)))
    (defalias (car p) (symbol-function (cdr p)))))

(provide 'web-css)
;;; web-css.el ends here
