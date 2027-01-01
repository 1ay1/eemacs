;;; web-layout.el --- where everything on a page goes  -*- lexical-binding: t -*-

;;; Styled elements become boxes, boxes get places: block flow with collapsing
;;; margins and floats, lines of text, flexbox, grid, tables, positioned boxes.
;;; A box's place is its border box's, from its parent's border box.

(require 'cl-lib)
(require 'seq)
(require 'web-html)
(require 'web-css)

(cl-defstruct (wb (:type vector) (:constructor wb-new) (:copier nil))
  node style kind kids (x 0) (y 0) (w 0) (h 0)
  (mt 0) (mr 0) (mb 0) (ml 0) (bt 0) (br 0) (bb 0) (bl 0) (pt 0) (pr 0) (pb 0) (pl 0)
  parent lines (after 0) baseline min max text abs (sw 0) (sh 0) info pseudo sx sy marker key (fresh t) reach at)
;; KIND: block, flex, grid, table, row-group, row, cell, inline, text, br, replaced.
;; KEY: [CBW CBH FW FH HEIGHTS OWN HEIGHT AFTER] it was laid out for, when that is all its layout came from, and what came of it;
;; HEIGHTS: whether the height around it had a say.
;; AT: [X Y WIDTH HEIGHT], how a flex box would align what is placed elsewhere: shares of the room it has.
;; FRESH: laid out since it was last placed on the page; REACH: how far what is in it goes from its corner.
;; LINES: fragments [X Y W H TEXT BOX BASELINE WHAT], of a box of lines.

(defvar wl-measure-function (lambda (text _family size weight _italic) (* (length text) size (if (>= weight 600) 0.56 0.52))) "Width of TEXT in a font.")
(defvar wl-image-size-function #'ignore "Called with an <img>...: (WIDTH . HEIGHT) or nil.")
(defvar wl-style-function nil "Called with (NODE PSEUDO PARENT-STYLE): its style or nil.")
(defvar wl-viewport-w 1200) (defvar wl-viewport-h 800)
(defvar wl--fixed nil)

(defmacro wl-st (b prop) `(wc-get (wb-style ,b) ,prop))
(defsubst wl--px (v base) (or (wc-used v (or base 0)) 0))
(defsubst wl--ibw (b) "Border and padding, left and right." (+ (wb-bl b) (wb-pl b) (wb-pr b) (wb-br b)))
(defsubst wl--ibh (b) (+ (wb-bt b) (wb-pt b) (wb-pb b) (wb-bb b)))
;; (a text's style is its element's: it isn't placed itself)
(defsubst wl--absolute-p (b) (and (memq (wl-st b position) '(absolute fixed)) (not (memq (wb-kind b) '(text br)))))
(defsubst wl--float-p (b) (not (or (eq (wl-st b float) 'none) (memq (wb-kind b) '(text br)))))
(defsubst wl--inline-p (b) (or (memq (wb-kind b) '(inline text br)) (memq (wl-st b display) '(inline-block inline-flex inline-grid inline-table)) (and (eq (wb-kind b) 'replaced) (eq (wl-st b display) 'inline))))

;;; ── Text ────────────────────────────────────────────────────────────────

(defvar wl--fonts (make-hash-table :test 'equal) "(FAMILY SIZE WEIGHT STYLE) -> [WIDTHS ASCENT DESCENT GAP FAMILY X-HEIGHT], the font that is it.")
(defvar wl-ascent 0.95 "How far a font goes over its baseline and under it, for a size of 1, when nobody knows better.")
(defvar wl-descent 0.25)
(defvar wl-family-function (lambda (family _weight _italic) family) "What to call the font for a CSS family, weight and slant when it is measured and drawn.")
(defvar wl-metrics-function (lambda (_family _weight _italic) (list wl-ascent wl-descent 0 0.5 0.5)) "(ASCENT DESCENT GAP X-HEIGHT ZERO) of a font for a size of 1.")
(defun wl--face (s)
  "The font of style S, as `wl--fonts' has it."
  (let* ((size (wc-get s font-size)) (weight (wc-get s font-weight)) (style (wc-get s font-style)) (k (list (wc-get s font-family) size weight style)))
    (or (gethash k wl--fonts)
        (puthash k (let* ((italic (not (eq style 'normal))) (family (funcall wl-family-function (car k) weight italic)) (m (funcall wl-metrics-function family weight italic)))
                     (vector (make-hash-table :test 'equal :size 200) (fround (* size 1.0 (nth 0 m))) (fround (* size 1.0 (nth 1 m))) (fround (* size 1.0 (nth 2 m))) family (* size 1.0 (nth 3 m))))
                 wl--fonts))))
(setq wc-font-function (lambda (s what) (let ((italic (not (eq (wc-get s font-style) 'normal)))) (nth (if (eq what 'zero) 4 3) (funcall wl-metrics-function (funcall wl-family-function (wc-get s font-family) (wc-get s font-weight) italic) (wc-get s font-weight) italic)))))
(defun wl--font (s)
  "[WIDTHS ASCENT DESCENT FACE] of style S's text, the space of its line shared out; its own from then on."
  (or (wc-get s font-cache)
      (setf (wc-get s font-cache)
            (let* ((face (wl--face s)) (a (aref face 1)) (d (aref face 2)) (lead (/ (- (let ((l (wc-get s line-height))) (if (eq l 'normal) (+ a d (aref face 3)) (wl--line-height s l))) a d) 2.0)))
              (vector (aref face 0) (+ a lead) (+ d lead) face)))))
(defsubst wl-family (s) (aref (aref (wl--font s) 3) 4))
(defun wl--measured (text s) (funcall wl-measure-function text (wl-family s) (wc-get s font-size) (wc-get s font-weight) (not (eq (wc-get s font-style) 'normal))))
(defun wl-text-width (text s)
  (let* ((h (aref (wl--font s) 0)) (sp (wc-get s letter-spacing)) (w (or (gethash text h) (puthash text (wl--measured text s) h))))
    (when (and (numberp sp) (/= sp 0)) (setq w (+ w (* sp (length text)))))
    (let ((ws (wc-get s word-spacing))) (if (and (numberp ws) (/= ws 0)) (+ w (* ws (cl-count-if (lambda (c) (memq c '(?\s #xa0))) text))) w))))
(defun wl--line-height (s l) (cond ((numberp l) l) ((consp l) (* (wc-get s font-size) (nth 1 l))) (t (wc-get s font-size))))
(defun wl-line-height (s) (let ((l (wc-get s line-height))) (if (eq l 'normal) (let ((f (wl--face s))) (+ (aref f 1) (aref f 2) (aref f 3))) (wl--line-height s l))))
(defsubst wl--ascent (s) "How far style S's font goes over its baseline." (aref (aref (wl--font s) 3) 1))
(defsubst wl--descent (s) (aref (aref (wl--font s) 3) 2))
(defsubst wl--x-height (s) (aref (aref (wl--font s) 3) 5))
(defun wl--transform (text s)
  (pcase (wc-get s text-transform) ('uppercase (upcase text)) ('lowercase (downcase text)) ('capitalize (replace-regexp-in-string "\\(?:\\`\\|[ \n\t(-]\\)[[:lower:]]" #'upcase text t t)) (_ text)))

;;; ── Boxes ───────────────────────────────────────────────────────────────

(defun wl--edges (b cbw)
  "B's margins, borders and padding, percentages of CBW; auto margins are 0 here."
  (let ((s (wb-style b)))
    (setf (wb-mt b) (wl--px (wc-get s margin-top) cbw) (wb-mr b) (wl--px (wc-get s margin-right) cbw) (wb-mb b) (wl--px (wc-get s margin-bottom) cbw) (wb-ml b) (wl--px (wc-get s margin-left) cbw)
          (wb-bt b) (wl--px (wc-get s border-top-width) 0) (wb-br b) (wl--px (wc-get s border-right-width) 0) (wb-bb b) (wl--px (wc-get s border-bottom-width) 0) (wb-bl b) (wl--px (wc-get s border-left-width) 0)
          (wb-pt b) (wl--px (wc-get s padding-top) cbw) (wb-pr b) (wl--px (wc-get s padding-right) cbw) (wb-pb b) (wl--px (wc-get s padding-bottom) cbw) (wb-pl b) (wl--px (wc-get s padding-left) cbw))
    (when (eq (wb-kind b) 'cell) (setf (wb-mt b) 0 (wb-mr b) 0 (wb-mb b) 0 (wb-ml b) 0))))   ; (a cell has none)

(defconst wl--replaced '(img svg video canvas iframe object embed input textarea select progress meter audio))
(defun wl--anonymous (kids style kind)
  "A box of no element around KIDS."
  (let ((s (copy-sequence wc--initial))) (dolist (i wc--inherited) (aset s i (aref style i))) (setf (wc-get s display) kind (wc-get s serial) 0 (wc-get s border-top-width) 0 (wc-get s border-right-width) 0 (wc-get s border-bottom-width) 0 (wc-get s border-left-width) 0 (wc-get s outline-width) 0)
       (let ((b (wb-new :style s :kind (pcase kind ('table-row 'row) ('table-cell 'cell) ('table 'table) ('table-row-group 'row-group) (_ 'block)) :kids kids))) (dolist (k kids) (setf (wb-parent k) b)) b)))

(defvar wl--count-tick 0 "Counts what is done with counters.")
(defun wl-build (n parent-style)
  "Element or text N as a list of boxes: those it had, if nothing has changed in it."
  (pcase (wd-type n)
    (3 (let ((text (wd-text n))) (and text (not (string-empty-p text)) (list (wb-new :node n :style parent-style :kind 'text :text text)))))
    (1 (let ((c (wd-built n)))
         (if (and c (wd-style n) (eq (aref c 1) parent-style) (eq (car (aref c 2)) (car wl-scope)) (or (null (aref c 3)) (equal (car (aref c 3)) wl-counters)))
             (progn
               (when (aref c 3) (let ((now wl-counters) (then (aref c 4))) (while now (setcar (cdr (car now)) (cadr (car then))) (setq now (cdr now) then (cdr then)))))
               (copy-sequence (aref c 0)))
           (let* ((tick wl--count-tick) (before (and wl-counters (copy-tree wl-counters))) (boxes (wl--build n parent-style)) (counted (/= tick wl--count-tick)))
             (setf (wd-built n) (vector (copy-sequence boxes) parent-style wl-scope (and counted (list before)) (and counted (copy-tree wl-counters))))
             boxes))))))
(defun wl--build (n parent-style)
  (let* ((s (or (wd-style n) (setf (wd-style n) (funcall wl-style-function n nil parent-style)))) (d (wc-get s display)))
         (cond ((eq d 'none) nil)
               ((eq d 'contents) (wl--build-kids n s))
               ((eq (wd-tag n) 'br) (list (wb-new :node n :style s :kind 'br)))
               ((or (memq (wd-tag n) wl--replaced)) (list (wb-new :node n :style s :kind 'replaced)))
               (t (let* ((kind (pcase d ((or 'flex 'inline-flex) 'flex) ((or 'grid 'inline-grid) 'grid) ((or 'table 'inline-table) 'table) ((or 'table-row-group 'table-header-group 'table-footer-group) 'row-group) ('table-row 'row) ('table-cell 'cell) ((or 'table-column 'table-column-group) 'column) ((or 'inline 'ruby) 'inline) (_ 'block)))
                         (b (wb-new :node n :style s :kind kind)))
                    (unless (eq kind 'column)
                      (let ((kids (wl--build-kids n s)))
                        (when (and (eq kind 'inline) (seq-some (lambda (k) (not (or (wl--inline-p k) (wl--absolute-p k) (wl--float-p k)))) kids)) (setf (wb-kind b) 'block))   ; (a link around a block)
                        (when (eq d 'list-item) (wl--marker b n s))
                        (setf (wb-kids b) (wl--fix-kids b kids s))
                        (dolist (k (wb-kids b)) (setf (wb-parent k) b))))
                    (list b))))))

(defun wl--pseudo (n which s)
  (let* ((ps (funcall wl-style-function n which s)) (c (and ps (wc-get ps content))))
    (when (and c (not (memq c '(normal none))) (not (eq (wc-get ps display) 'none)))
      (let* ((text (wl--content c n)) (b (wb-new :node n :pseudo which :style ps :kind (pcase (wc-get ps display) ((or 'inline 'contents) 'inline) ((or 'flex 'inline-flex) 'flex) ((or 'grid 'inline-grid) 'grid) ('table 'block) (_ 'block)))))
        (cond ((consp text) (setf (wb-kind b) 'replaced (wb-info b) (cdr text))) ((not (string-empty-p text)) (let ((k (wb-new :node n :pseudo which :style ps :kind 'text :text text))) (setf (wb-kids b) (list k) (wb-parent k) b))))
        (list b)))))
(defvar wl-counters nil "NAME -> a stack of numbers.")
(defun wl--counter-style (n style)
  (pcase style ((or "disc" "circle" "square" "none") "") ("lower-alpha" (wl--alpha n ?a)) ("lower-latin" (wl--alpha n ?a)) ((or "upper-alpha" "upper-latin") (wl--alpha n ?A)) ("lower-roman" (downcase (wl--roman n))) ("upper-roman" (wl--roman n)) ("decimal-leading-zero" (format "%02d" n)) (_ (number-to-string n))))
(defun wl--alpha (n a) (if (<= n 0) (number-to-string n) (let (out) (while (> n 0) (setq n (1- n)) (push (+ a (% n 26)) out) (setq n (/ n 26))) (apply #'string out))))
(defun wl--roman (n) (if (or (<= n 0) (> n 3999)) (number-to-string n) (let ((out "")) (dolist (p '((1000 . "M") (900 . "CM") (500 . "D") (400 . "CD") (100 . "C") (90 . "XC") (50 . "L") (40 . "XL") (10 . "X") (9 . "IX") (5 . "V") (4 . "IV") (1 . "I"))) (while (>= n (car p)) (setq out (concat out (cdr p)) n (- n (car p))))) out)))
(defun wl--content (c n)
  "`content' C as text, or (url . URL)."
  (let ((parts (wc-split c)) out url)
    (while (and parts (not (equal (car parts) "/")))
      (let ((p (pop parts)))
        (cond ((memq (aref p 0) '(?\" ?\')) (push (wl--css-string p) out))
              ((string-prefix-p "attr(" p) (push (or (wd-attr n (intern (car (split-string (car (wc-arguments p)) "[ ,]")))) "") out))
              ((string-prefix-p "counter(" p) (setq wl--count-tick (1+ wl--count-tick)) (let ((a (wc-arguments p))) (push (wl--counter-style (or (car (cdr (assoc (car a) wl-counters))) 0) (or (nth 1 a) "decimal")) out)))
              ((string-prefix-p "counters(" p) (setq wl--count-tick (1+ wl--count-tick)) (let ((a (wc-arguments p))) (push (mapconcat (lambda (x) (wl--counter-style x (or (nth 2 a) "decimal"))) (reverse (cdr (assoc (car a) wl-counters))) (wl--css-string (nth 1 a))) out)))
              ((equal p "open-quote") (push "“" out)) ((equal p "close-quote") (push "”" out)) ((string-prefix-p "url(" p) (setq url p)))))
    (if url (cons 'url url) (apply #'concat (nreverse out)))))
(defun wl--css-string (s) (let ((s (if (and (> (length s) 1) (memq (aref s 0) '(?\" ?\'))) (substring s 1 -1) s))) (replace-regexp-in-string "\\\\\\(?:\\([0-9a-fA-F]\\{1,6\\}\\)[ \t\n]?\\|\\(\n\\)\\|\\(.\\)\\)" (lambda (m) (cond ((match-string 1 m) (let ((c (string-to-number (match-string 1 m) 16))) (if (< 0 c #x110000) (string c) ""))) ((match-string 2 m) "") (t (match-string 3 m)))) s t t)))
(defun wl--count (spec default) "((NAME . N)...) of a counter property." (when (stringp spec) (let ((p (split-string spec "[ \t\n]+" t)) out) (while p (let ((name (pop p))) (push (cons name (if (and p (string-match-p "\\`-?[0-9]+\\'" (car p))) (string-to-number (pop p)) default)) out))) (nreverse out))))

(defvar wl-scope nil "The elements whose shadows what is built is in, inmost first.")
(defun wl--given (slot host)
  "What of HOST's own is shown in SLOT."
  (let ((name (or (wd-attr slot 'name) ""))) (seq-filter (lambda (k) (pcase (wd-type k) (1 (equal name (or (wd-attr k 'slot) ""))) (3 (string-empty-p name)))) (wd-children host))))
(defun wl--build-kids (n s)
  (let ((wl-counters wl-counters) out)
    (dolist (c (wl--count (wc-get s counter-reset) 0)) (setq wl--count-tick (1+ wl--count-tick)) (push (cons (car c) (cons (cdr c) (cdr (assoc (car c) wl-counters)))) wl-counters))
    (dolist (c (wl--count (wc-get s counter-increment) 1)) (setq wl--count-tick (1+ wl--count-tick)) (let ((e (assoc (car c) wl-counters))) (if e (setcar (cdr e) (+ (cadr e) (cdr c))) (push (list (car c) (cdr c)) wl-counters))))
    (setq out (wl--pseudo n 'before s))
    (let ((c (if (and (eq (wd-tag n) 'details) (not (assq 'open (wd-attrs n)))) (seq-find (lambda (x) (eq (wd-tag x) 'summary)) (wd-children n)) nil)))
      (if (eq (wd-tag n) 'details) (dolist (k (if (assq 'open (wd-attrs n)) (wd-children n) (and c (list c)))) (setq out (nconc out (wl-build k s))))
        (let* ((shadow (plist-get (wd-state n) :shadow)) (given (and wl-scope (eq (wd-tag n) 'slot) (wl--given n (car wl-scope)))) (wl-scope (cond (shadow (cons n wl-scope)) (given (cdr wl-scope)) (t wl-scope))) parts)
          (if given (dolist (k given) (push (wl-build k s) parts))
            (let ((k (wd-first (or shadow n)))) (while k (push (wl-build k s) parts) (setq k (wd-next k)))))
          (setq out (nconc out (apply #'nconc (nreverse parts)))))))
    (nconc out (wl--pseudo n 'after s))))

(defun wl--marker (b n s)
  (let ((type (wc-get s list-style-type)))
    (setf (wb-marker b)
          (pcase type
            ('none nil) ((or 'disc 'circle 'square) type)
            (_ (if (memq (and (stringp (symbol-name type)) (aref (symbol-name type) 0)) '(?\" ?\')) (wl--css-string (symbol-name type))
                 (let ((i (or (let ((v (wd-attr n 'value))) (and v (string-to-number v)))
                              (let* ((p (wd-parent n)) (k (if (and p (wd-attr p 'start)) (string-to-number (wd-attr p 'start)) 1)) (c (wd-first p))) (while (and c (not (eq c n))) (when (eq (wd-tag c) 'li) (setq k (if (wd-attr c 'value) (1+ (string-to-number (wd-attr c 'value))) (1+ k)))) (setq c (wd-next c))) k))))
                   (concat (wl--counter-style i (symbol-name type)) "."))))))))

(defun wl--blank-text-p (k) (and (eq (wb-kind k) 'text) (not (memq (wc-get (wb-style k) white-space) '(pre pre-wrap pre-line break-spaces))) (not (string-match-p "[^ \t\n\r\f]" (wb-text k)))))
(defun wl--fix-kids (b kids s)
  "KIDS as box B can hold them: a box of lines or of blocks, a table's rows..."
  (pcase (wb-kind b)
    ((or 'flex 'grid) (wl--wrap-runs (seq-remove #'wl--blank-text-p kids) s))
    ('table (wl--wrap-kind (seq-remove #'wl--blank-text-p kids) '(row-group row column) 'table-row s '(block)))
    ('row-group (wl--wrap-kind (seq-remove #'wl--blank-text-p kids) '(row) 'table-row s))
    ('row (wl--wrap-kind (seq-remove #'wl--blank-text-p kids) '(cell) 'table-cell s))
    ('inline (wl--wrap-stray kids s))
    (_ (let ((kids (wl--wrap-stray kids s)))
         (if (seq-every-p (lambda (k) (or (wl--inline-p k) (wl--absolute-p k) (wl--float-p k))) kids) kids (wl--wrap-runs kids s t))))))
(defun wl--wrap-stray (kids s)
  "Rows and cells outside a table get one."
  (if (not (seq-some (lambda (k) (memq (wb-kind k) '(row cell row-group))) kids)) kids
    (let (out run) (cl-flet ((flush () (when run (let ((l (nreverse run))) (setq run nil) (let ((tb (wl--anonymous nil s 'table))) (setf (wb-kids tb) (wl--wrap-kind l '(row-group row) 'table-row s)) (dolist (k (wb-kids tb)) (setf (wb-parent k) tb)) (push tb out))))))
                     (dolist (k kids) (cond ((memq (wb-kind k) '(row cell row-group)) (push k run)) ((and run (wl--blank-text-p k))) (t (flush) (push k out)))) (flush)) (nreverse out))))
(defun wl--wrap-kind (kids ok as s &optional keep)
  (let (out run)
    (cl-flet ((flush () (when run (let ((l (nreverse run))) (setq run nil) (let ((w (wl--anonymous nil s as))) (setf (wb-kids w) (if (eq as 'table-row) (wl--wrap-kind l '(cell) 'table-cell s) (wl--fix-kids w l s))) (dolist (k (wb-kids w)) (setf (wb-parent k) w)) (push w out))))))
      (dolist (k kids) (if (or (memq (wb-kind k) ok) (wl--absolute-p k) (and keep (eq (wl-st k display) 'table-caption))) (progn (flush) (push k out)) (push k run)))
      (flush))
    (nreverse out)))
(defun wl--wrap-runs (kids s &optional flow)
  "Runs of inline boxes among KIDS in blocks of their own.  FLOW: only where there are blocks too."
  (let (out run)
    (cl-flet ((flush () (when run (let ((l (nreverse run))) (setq run nil) (unless (seq-every-p #'wl--blank-text-p l) (push (wl--anonymous l s 'block) out))))))
      (dolist (k kids)
        (if (if flow (or (wl--inline-p k) (and run (or (wl--absolute-p k) (wl--float-p k)))) (memq (wb-kind k) '(text br inline))) (push k run) (flush) (push k out)))
      (flush))
    (nreverse out)))

;;; ── How wide a box would be ─────────────────────────────────────────────

(defun wl--split-text (text s)
  "TEXT as words for a line: strings, ` ' for a place to break, `newline'."
  (if (fboundp 'eemacs--web-split-text) (eemacs--web-split-text (wl--transform text s) (wc-get s white-space)) (wl--split-text/lisp (wl--transform text s) (wc-get s white-space))))
(defun wl--split-text/lisp (text ws)
  "`wl--split-text' of TEXT under white-space WS, as web_text.cpp does it too."
  (let* ((keep (memq ws '(pre pre-wrap break-spaces))) (lines (memq ws '(pre pre-wrap pre-line break-spaces))) out (i 0) (n (length text)))
    (while (< i n)
      (let ((c (aref text i)))
        (cond
         ((and lines (eq c ?\n)) (push 'newline out) (setq i (1+ i)))
         ((and keep (memq c '(?\s ?\t))) (let ((from i)) (while (and (< i n) (memq (aref text i) '(?\s ?\t))) (setq i (1+ i))) (push (cons 'space (string-replace "\t" "        " (substring text from i))) out)))
         ((memq c '(?\s ?\t ?\n ?\r ?\f)) (while (and (< i n) (memq (aref text i) '(?\s ?\t ?\r ?\f ?\n)) (not (and lines (eq (aref text i) ?\n)))) (setq i (1+ i))) (push 'space out))
         (t (string-match (if lines "[^ \t\n]+" "[^ \t\n\r\f]+") text i)
            (let ((e (match-end 0)) (w (match-string 0 text))) (setq i e)
                 ;; (text that isn't to wrap has no places to break in its words)
                 (if (and (not (memq ws '(nowrap pre))) (string-match-p "[-\u00ad\u200b\u2010\u2013\u2014\u3000-\u9fff\uac00-\ud7a3]" w))
                     (let ((from 0) (k 0) (m (length w)))
                       (while (< k m)
                         (let ((d (aref w k)))
                           (when (or (and (memq d '(?- #x200b #xad #x2010 #x2013 #x2014)) (> k 0) (< (1+ k) m)
                                          ;; (-5 stays whole, 2026-12 needn't)
                                          (or (not (<= ?0 (aref w (1+ k)) ?9)) (string-match-p "[[:alnum:]]" (substring w (1- k) k)))) (and (<= #x3000 d #xd7a3) (< (1+ k) m)))
                             (push (string-replace "\u200b" "" (string-replace "\u00ad" "" (substring w from (1+ k)))) out) (push 'break out) (setq from (1+ k))))
                         (setq k (1+ k)))
                       (when (< from m) (push (substring w from) out)))
                   (push w out)))))))
    (nreverse out)))

(defun wl--intrinsic (b)
  "(MIN . MAX): B's border box at its narrowest and at its widest, margins (`wb-max') added: those that are no shares."
  (or (wb-min b)
      (setf (wb-min b)
            (let ((mt (wb-mt b)) (mr (wb-mr b)) (mb (wb-mb b)) (ml (wb-ml b)) (pt (wb-pt b)) (pr (wb-pr b)) (pb (wb-pb b)) (pl (wb-pl b)))
              (wl--edges b 0)
              (setf (wb-max b) (+ (wb-ml b) (wb-mr b)))
              (prog1
              (let* ((s (wb-style b)) (w (wc-get s width)) (extra (wl--ibw b)) (box (eq (wc-get s box-sizing) 'border-box)) (fix (lambda (v) (if box (max v extra) (+ v extra))))
                     (r (cond ((memq (wb-kind b) '(text br)) (wl--inline-intrinsic (list b)))
                              ((numberp w) (let* ((v (funcall fix w)) (v (if (eq (wb-kind b) 'cell) (max v (+ extra (car (wl--content-intrinsic b)))) v))) (cons v v)))
                              (t (let ((c (wl--content-intrinsic b))) (cons (+ extra (car c)) (+ extra (cdr c)))))))
                     (lo (wc-get s min-width)) (hi (wc-get s max-width)))
                (when (numberp hi) (let ((h (funcall fix hi))) (setq r (cons (min h (car r)) (min h (cdr r)))))) (when (numberp lo) (let ((l (funcall fix lo))) (setq r (cons (max l (car r)) (max l (cdr r))))))
                (when (and (eq (wb-kind b) 'replaced) (consp w)) (setq r (cons 0 (cdr r))))
                (cons (+ (car r) (wb-ml b) (wb-mr b)) (+ (cdr r) (wb-ml b) (wb-mr b))))
                ;; (the shares are whoever is laying it out's)
                (setf (wb-mt b) mt (wb-mr b) mr (wb-mb b) mb (wb-ml b) ml (wb-pt b) pt (wb-pr b) pr (wb-pb b) pb (wb-pl b) pl))))))

(defun wl--content-intrinsic (b)
  (let ((kids (seq-remove #'wl--absolute-p (wb-kids b))) (gap (let ((g (wl-st b column-gap))) (if (numberp g) g 0))))
    (pcase (if (or (eq (wl-st b container-type) 'normal) (eq (wb-kind b) 'replaced)) (wb-kind b) 'contained)
      ('contained '(0 . 0))   ; (what is in it goes by it, not it by that)
      ('replaced (let ((sz (wl--replaced-size b nil nil))) (cons (car sz) (car sz))))
      ('flex (if (memq (wl-st b flex-direction) '(column column-reverse)) (let ((lo 0) (hi 0)) (dolist (k kids) (let ((i (wl--intrinsic k))) (setq lo (max lo (car i)) hi (max hi (cdr i))))) (cons lo hi))
               (let ((lo 0) (hi 0) (wrap (not (eq (wl-st b flex-wrap) 'nowrap))) (n (length kids))) (dolist (k kids) (let ((i (wl--intrinsic k))) (setq lo (if wrap (max lo (car i)) (+ lo (car i))) hi (+ hi (cdr i))))) (cons (if wrap lo (+ lo (* gap (max 0 (1- n))))) (+ hi (* gap (max 0 (1- n))))))))
      ('grid (wl--grid-intrinsic b kids))
      ('table (let* ((g (wl--table-grid b)) (c (wl--column-widths g)) (sp (wl--spacing b)) (e (* (1+ (length c)) sp))) (cons (+ e (cl-loop for x across c sum (car x))) (+ e (max (cl-loop for x across c sum (cdr x)) (wl--share-width g c))))))
      (_ (if (seq-every-p (lambda (k) (or (wl--inline-p k) (wl--float-p k))) kids) (wl--inline-intrinsic kids)
           (let ((lo 0) (hi 0) (fl 0)) (dolist (k kids) (let ((i (wl--intrinsic k))) (setq lo (max lo (car i))) (if (wl--float-p k) (setq fl (+ fl (cdr i)) hi (max hi fl)) (setq fl 0 hi (max hi (cdr i)))))) (cons lo hi)))))))

(defun wl--inline-intrinsic (kids)
  (let ((lo 0) (hi 0) (word 0) (line 0) (space nil) (glue nil) (floats 0))
    (cl-labels ((end-word () (setq lo (max lo word) word 0)) (end-line () (end-word) (setq hi (max hi (+ line floats)) line 0 space nil glue nil))
                (add (w) (when (and space (/= w 0)) (when glue (setq word (+ word space))) (setq line (+ line space) space nil glue nil)) (setq word (+ word w) line (+ line w)))
                (go (k)
                  (pcase (wb-kind k)
                    ('text (let* ((s (wb-style k)) (nowrap (memq (wc-get s white-space) '(nowrap pre))))
                             (dolist (x (wl--split-text (wb-text k) s))
                               (pcase x ('newline (end-line)) ('space (if nowrap (when (> line 0) (setq space (wl-text-width " " s) glue t)) (end-word) (when (> line 0) (setq space (wl-text-width " " s) glue nil)))) ('break (unless nowrap (end-word))) (`(space . ,t*) (add (wl-text-width t* s)) (unless nowrap (end-word))) (_ (add (wl-text-width x s)))))))
                    ('br (end-line))
                    ('inline (wl--edges k 0) (when (wl--absolute-p k) nil) (add (+ (wb-ml k) (wb-bl k) (wb-pl k))) (mapc #'go (wb-kids k)) (add (+ (wb-mr k) (wb-br k) (wb-pr k))))
                    (_ (unless (wl--absolute-p k) (let ((i (wl--intrinsic k))) (setq lo (max lo (car i))) (if (wl--float-p k) (setq floats (+ floats (cdr i))) (end-word) (when space (setq line (+ line space) space nil)) (setq line (+ line (cdr i))))))))))
      (mapc #'go kids) (end-line))
    (cons lo hi)))

;;; ── A box ───────────────────────────────────────────────────────────────

(defun wl--limit (b w cbw) "Border-box width W inside B's min-width and max-width."
  (let* ((s (wb-style b)) (extra (wl--ibw b)) (fix (lambda (v) (if (eq (wc-get s box-sizing) 'border-box) (max v extra) (+ v extra)))) (hi (wl--size-word b (wc-get s max-width) cbw)) (lo (wl--size-word b (wc-get s min-width) cbw)))
    (when hi (setq w (min w (funcall fix hi)))) (when lo (setq w (max w (funcall fix lo)))) (max w extra)))
(defun wl--limit-h (b h cbh)
  (let* ((s (wb-style b)) (extra (wl--ibh b)) (fix (lambda (v) (if (eq (wc-get s box-sizing) 'border-box) (max v extra) (+ v extra)))) (hi (wc-used (wc-get s max-height) cbh)) (lo (wc-used (wc-get s min-height) cbh)))
    (when (or (consp (wc-get s max-height)) (consp (wc-get s min-height))) (setq wl--asks (1+ wl--asks)))
    (when hi (setq h (min h (funcall fix hi)))) (when lo (setq h (max h (funcall fix lo)))) (max h extra)))
(defun wl--size-word (b v cbw)
  "Width V in pixels, a word being what it asks of the content; nil for auto."
  (pcase v ('min-content (- (car (wl--intrinsic b)) (wb-max b) (wl--ibw b))) ('max-content (- (cdr (wl--intrinsic b)) (wb-max b) (wl--ibw b)))
         ('fit-content (let ((i (wl--intrinsic b)) (e (+ (wb-ml b) (wb-mr b)))) (- (min (- (cdr i) (wb-max b)) (max (- (car i) (wb-max b)) (- cbw e))) (wl--ibw b)))) ('stretch (- cbw (wb-ml b) (wb-mr b) (wl--ibw b))) (_ (wc-used v cbw))))
(defun wl--width-of (b cbw)
  "B's border-box width as `width' says, or nil for auto."
  (let* ((s (wb-style b)) (w (wl--size-word b (wc-get s width) cbw))) (and w (if (and (eq (wc-get s box-sizing) 'border-box) (not (symbolp (wc-get s width)))) (max w (wl--ibw b)) (+ w (wl--ibw b))))))
(defun wl--height-of (b cbh)
  (let* ((s (wb-style b)) (h (wc-used (wc-get s height) cbh))) (when (consp (wc-get s height)) (setq wl--asks (1+ wl--asks))) (and h (if (eq (wc-get s box-sizing) 'border-box) (max h (wl--ibh b)) (+ h (wl--ibh b))))))
(defun wl--shrink (b room) "B's border-box width when it is as wide as what is in it." (let ((i (wl--intrinsic b)) (m (+ (wb-ml b) (wb-mr b)))) (min (- (cdr i) (wb-max b)) (max (- (car i) (wb-max b)) (- room m)))))
(defun wl--ratio (b) (let ((r (wl-st b aspect-ratio))) (and (stringp r) (let* ((p (split-string (string-trim (replace-regexp-in-string "auto" "" r)) "/")) (a (string-to-number (car p))) (c (if (nth 1 p) (string-to-number (string-trim (nth 1 p))) 1))) (and (> a 0) (> c 0) (/ (float a) c))))))

(defun wl--bfc-p (b)
  "Does B keep its floats and its children's margins to itself?"
  (let ((s (wb-style b))) (or (not (eq (wb-kind b) 'block)) (not (memq (wc-get s overflow-x) '(visible clip))) (wl--float-p b) (wl--absolute-p b) (memq (wc-get s display) '(inline-block flow-root table-caption)) (not (eq (wc-get s container-type) 'normal)) (let ((p (wb-parent b))) (and p (memq (wb-kind p) '(flex grid)))))))

;;; Floats of a formatting context: a cell holding a list of [LEFT-P X Y W H], and lines ask what room there is.
(defun wl--room (floats y h width)
  "(LEFT . RIGHT): the edges a line at Y, H high, has between FLOATS in WIDTH."
  (let ((l -1e9) (r width)) (dolist (f (car floats)) (when (and (< (aref f 2) (+ y (max h 1))) (> (+ (aref f 2) (aref f 4)) y)) (if (aref f 0) (setq l (max l (+ (aref f 1) (aref f 3)))) (setq r (min r (aref f 1)))))) (cons l r)))
(defun wl--clear (floats which y) (dolist (f (car floats)) (when (or (eq which 'both) (eq which (if (aref f 0) 'left 'right)) (memq which '(inline-start inline-end))) (setq y (max y (+ (aref f 2) (aref f 4)))))) y)
(defun wl--place-float (b floats fx fy y width)
  "Put float B, laid out, at Y or below; FX, FY: where this box's content starts in the context."
  (let* ((left (memq (wl-st b float) '(left inline-start))) (w (+ (wb-w b) (wb-ml b) (wb-mr b))) (h (+ (wb-h b) (wb-mt b) (wb-mb b))) (cy (+ fy y)) go)
    (dolist (f (car floats)) (setq cy (max cy (aref f 2))))   ; (never above one before it)
    (unless (eq (wl-st b clear) 'none) (setq cy (wl--clear floats (wl-st b clear) cy)))
    (setq go t)
    (while go
      (let* ((r (wl--room floats cy h (+ fx width))) (l (max fx (car r))) (e (min (+ fx width) (cdr r))))
        (if (or (<= w (+ 0.01 (- e l))) (and (<= l fx) (>= e (+ fx width))))
            (let ((x (if left l (- e w)))) (push (vector (and left t) x cy w h) (car floats)) (setf (wb-x b) (+ (- x fx) (wb-ml b)) (wb-y b) (+ (- cy fy) (wb-mt b))) (setq go nil))
          (setq cy (let ((n nil)) (dolist (f (car floats)) (let ((e (+ (aref f 2) (aref f 4)))) (when (and (> e cy) (or (null n) (< e n))) (setq n e)))) (or n (1+ cy)))))))))

(defvar wl--asks 0 "Counts the boxes whose height depends on the height around them.")
(defvar wl--notes 0 "Counts the placed boxes handed on to a box further out.")
(defun wl-layout (b cbw cbh &optional fw fh floats fx fy)
  "`wl--layout', unless B is laid out like that already."
  (let* ((k (wb-key b)) (own (or (null floats) (wl--bfc-p b)))
         ;; one of a flow is like that too, where no float reaches it and it has none that reach out
         (quiet (or own (cl-every (lambda (f) (<= (+ (aref f 2) (aref f 4)) (or fy 0))) (car floats)))))
    (cond
     ((and k quiet (eq (aref k 5) (and own t)) (= (aref k 0) cbw) (equal (aref k 2) fw) (equal (aref k 3) fh) (or (not (aref k 4)) (equal (aref k 1) cbh)))
      (wl--edges b cbw)
      (unless (eql (wb-h b) (aref k 6)) (setf (wb-h b) (aref k 6) (wb-fresh b) t)) (setf (wb-after b) (aref k 7)))
     ;; only made taller: what is in it stays
     ((and k own fh (not (wl--button-p b)) (null (aref k 3)) (not (aref k 4)) (eq (wb-kind b) 'block) (= (aref k 0) cbw) (or (equal (aref k 2) fw) (and fw (= fw (wb-w b))))) (wl--edges b cbw) (setf (wb-h b) fh (wb-after b) 0 (wb-fresh b) t))
     (t (let ((asks wl--asks) (notes wl--notes) (before (car floats)))
          (setf (wb-fresh b) t)
          (wl--layout b cbw cbh fw fh floats fx fy)
          (setf (wb-key b) (and quiet (= notes wl--notes) (or own (eq before (car floats))) (vector cbw cbh fw fh (/= asks wl--asks) (and own t) (wb-h b) (wb-after b)))))))))
(defun wl--layout (b cbw cbh fw fh floats fx fy)
  "Lay out box B in a containing block CBW wide and CBH high (nil: not known).
FW, FH: its border box is that big.  FLOATS: those of the context it is in, FX, FY where it is there."
  (wl--edges b cbw)
  (setf (wb-abs b) nil (wb-lines b) nil (wb-baseline b) nil (wb-after b) 0)
  (let* ((s (wb-style b)) (kind (wb-kind b)) (w (or fw (wl--limit b (or (wl--width-of b cbw) (if (memq kind '(replaced)) 0 (- cbw (wb-ml b) (wb-mr b)))) cbw))) (h (or fh (wl--height-of b cbh))) (ratio (and (null h) (wl--ratio b))))
    (if (eq kind 'replaced)
        (let ((sz (wl--replaced-size b cbw cbh fw fh))) (setf (wb-w b) (+ (car sz) (wl--ibw b)) (wb-h b) (+ (cdr sz) (wl--ibh b))))
      (when ratio (setq h (if (eq (wc-get s box-sizing) 'border-box) (/ w ratio) (+ (/ (- w (wl--ibw b)) ratio) (wl--ibh b)))))
      (setf (wb-w b) w)
      (let* ((cw (max 0 (- w (wl--ibw b)))) (h* (and h (wl--limit-h b h cbh))) (ch (and h* (max 0 (- h* (wl--ibh b))))) (own (or (null floats) (wl--bfc-p b))) (fl (if own (list nil) floats)) (ox (if own 0 (+ (or fx 0) (wb-bl b) (wb-pl b)))) (oy (if own 0 (+ (or fy 0) (wb-bt b) (wb-pt b))))
             (got (pcase kind
                    ('flex (wl--flex b cw ch)) ('grid (wl--grid b cw ch)) ('table (wl--table b cw ch))
                    (_ (if (seq-every-p (lambda (k) (or (wl--inline-p k) (wl--absolute-p k) (wl--float-p k))) (wb-kids b)) (wl--lines b cw ch fl ox oy) (wl--blocks b cw ch fl ox oy))))))
        (when own (dolist (f (car fl)) (setq got (max got (+ (aref f 2) (aref f 4))))))
        (when (and (eql got 0) (wb-marker b) (null h*) (not (eq (wc-get s list-style-position) 'inside))) (setq got (wl-line-height s)))
        (setf (wb-sh b) (+ got (wb-pt b) (wb-pb b)))
        (setf (wb-h b) (if fh fh (if (and h* (not (and (or ratio (eq kind 'cell)) (> (+ got (wl--ibh b)) h*)))) h* (wl--limit-h b (+ got (wl--ibh b)) cbh))))
        (when h* (setf (wb-after b) 0))
        ;; what is in a button stands in its middle
        (when (wl--button-p b) (let ((d (/ (- (wb-h b) (wl--ibh b) got) 2.0))) (when (> d 0.01) (wl--shift-content b d))))
        (wl--scroll-extent b)))
    (when (or (not (eq (wc-get s position) 'static)) (not (eq (wc-get s transform) 'none)) (null (wb-parent b)) (wb-abs b)) (wl--place-absolutes b))))

(defun wl--button-p (b) (and (wb-node b) (null (wb-pseudo b)) (eq (wd-tag (wb-node b)) 'button) (eq (wb-kind b) 'block)))
(defun wl--shift-content (b d)
  "Move all that is in B down by D."
  (dolist (x (wb-kids b)) (setf (wb-y x) (+ (wb-y x) d)))
  (dolist (f (wb-lines b)) (aset f 1 (+ (aref f 1) d)) (when (numberp (aref f 6)) (aset f 6 (+ (aref f 6) d))))
  (when (numberp (wb-baseline b)) (setf (wb-baseline b) (+ (wb-baseline b) d)))
  (wl--shift-inlines b d))
(defun wl--scroll-extent (b)
  (unless (and (memq (wl-st b overflow-x) '(visible clip)) (wb-parent b))
    (let ((w (- (wb-w b) (wb-bl b) (wb-br b))) (h (wb-sh b)))
      (dolist (k (wb-kids b)) (unless (wl--absolute-p k) (setq w (max w (+ (- (wb-x k) (wb-bl b)) (wb-w k) (wb-mr k))) h (max h (+ (- (wb-y k) (wb-bt b)) (wb-h k) (wb-mb k) (wb-pb b))))))
      (dolist (f (wb-lines b)) (setq w (max w (+ (aref f 0) (aref f 2)))))
      (setf (wb-sw b) w (wb-sh b) h))))

(defun wl--relative (b cbw cbh)
  "Move relatively placed B."
  (when (memq (wl-st b position) '(relative))
    (let ((l (wc-used (wl-st b left) cbw)) (r (wc-used (wl-st b right) cbw)) (tp (wc-used (wl-st b top) cbh)) (bt (wc-used (wl-st b bottom) cbh)))
      (setf (wb-x b) (+ (wb-x b) (or l (and r (- r)) 0)) (wb-y b) (+ (wb-y b) (or tp (and bt (- bt)) 0))))))

;;; ── Blocks one under another ────────────────────────────────────────────

(defsubst wl--collapse (a b) (+ (max a b 0) (min a b 0)))
(defun wl--nothing-p (b)
  "Has B no height for certain, so that the margins over and under it meet?"
  (and (eq (wb-kind b) 'block) (= 0 (wl--ibh b)) (not (wl--bfc-p b)) (eq (wl-st b height) 'auto) (memq (wl-st b min-height) '(auto 0)) (null (wb-marker b)) (null (wl--ratio b))
       (seq-every-p (lambda (k) (or (wl--absolute-p k) (wl--float-p k) (wl--blank-text-p k) (and (not (wl--inline-p k)) (progn (wl--edges k 0) (wl--nothing-p k))))) (wb-kids b))))
(defun wl--top-margin (b cbw)
  "The margin over B, its first child's in it when nothing is between."
  (wl--edges b cbw)
  (if (or (/= 0 (wb-bt b)) (/= 0 (wb-pt b)) (wl--bfc-p b) (not (eq (wb-kind b) 'block))) (wb-mt b)
    (let ((m (wb-mt b)) (kids (wb-kids b)) (w (max 0 (- cbw (wb-ml b) (wb-mr b)))))
      (while kids
        (let ((k (pop kids)))
          (cond ((or (wl--absolute-p k) (wl--float-p k)))
                ((or (wl--inline-p k) (not (eq (wl-st k clear) 'none))) (setq kids nil))
                (t (setq m (wl--collapse m (wl--top-margin k w)))
                   (if (wl--nothing-p k) (setq m (wl--collapse m (wb-mb k))) (setq kids nil))))))
      m)))

(defun wl--blocks (b cw ch fl ox oy)
  "Lay out B's blocks; the height they take."
  (let* ((x0 (+ (wb-bl b) (wb-pl b))) (y0 (+ (wb-bt b) (wb-pt b))) (y 0) (margin 0) (through (and (= 0 (wb-bt b)) (= 0 (wb-pt b)) (not (wl--bfc-p b)) (wb-parent b))) (first t))
    (dolist (k (wb-kids b))
      (cond
       ((wl--absolute-p k) (setf (wb-x k) x0 (wb-y k) (+ y0 y (max margin 0)) (wb-info k) 'static) (wl--note-absolute k))
       ((wl--float-p k)
        (wl--edges k cw) (let ((w (or (wl--width-of k cw) (wl--shrink k cw)))) (wl-layout k cw ch (wl--limit k w cw)))
        (wl--place-float k fl ox oy (+ y (max margin 0)) cw) (setf (wb-x k) (+ x0 (wb-x k)) (wb-y k) (+ y0 (wb-y k))) (wl--relative k cw ch))
       (t
        (let* ((mt (wl--top-margin k cw)) (top (if (and first through) y (+ y (wl--collapse margin mt)))))
          (unless (eq (wl-st k clear) 'none) (setq top (max top (- (wl--clear fl (wl-st k clear) (+ oy top)) oy))))
          (let* ((bfc (wl--bfc-p k)) (room (if (and bfc (car fl)) (wl--room fl (+ oy top) 1 (+ ox cw)) (cons ox (+ ox cw)))) (l (max 0 (- (car room) ox))) (r (max 0 (- (+ ox cw) (cdr room)))) (avail (- cw l r)) (auto (null (wl--width-of k avail))) (w nil))
            (when (and (eq (wb-kind k) 'table) auto) (setq w (wl--limit k (wl--shrink k avail) avail)))
            (wl-layout k avail ch w nil (if bfc nil fl) (+ ox (wb-ml k)) (+ oy top))
            ;; margins that are auto take the room left
            (let* ((s (wb-style k)) (free (- avail (wb-w k) (if (eq (wc-get s margin-left) 'auto) 0 (wb-ml k)) (if (eq (wc-get s margin-right) 'auto) 0 (wb-mr k)))) (al (eq (wc-get s margin-left) 'auto)) (ar (eq (wc-get s margin-right) 'auto))
                   (x (cond ((and al ar) (max 0 (/ free 2.0))) (al (max 0 free)) ((eq (wl-st b text-align) '-center) (+ (wb-ml k) (max 0 (/ free 2.0)))) (t (wb-ml k)))))
              (setf (wb-x k) (+ x0 l x) (wb-y k) (+ y0 top)))
            (let ((mb (wl--collapse (wb-mb k) (wb-after k))))
              (if (and (= 0 (wb-h k)) (= 0 (wl--ibh k)) (eq (wb-kind k) 'block)) (setq margin (wl--collapse (if (and first through) 0 (wl--collapse margin mt)) mb)) (setq y (+ top (wb-h k)) margin mb first nil)))
            (when (null (wb-baseline b)) (when (wb-baseline k) (setf (wb-baseline b) (+ (wb-y k) (wb-baseline k)))))
            (wl--relative k cw ch))))))
    ;; the last one's margin goes on under this box when nothing is between
    (if (and (= 0 (wb-bb b)) (= 0 (wb-pb b)) (not (wl--bfc-p b)) (null ch) (wb-parent b)) (progn (setf (wb-after b) margin) (max 0 y)) (max 0 (+ y margin)))))
(defsubst wd-tag* (n) (and n (wd-tag n)))

;;; ── Lines ───────────────────────────────────────────────────────────────

(defun wl--items (kids)
  "Inline boxes KIDS as a flat list: (open B) (close B) (word TEXT B) (space TEXT B) (break) (newline B) (box B)."
  (let (out)
    (cl-labels ((go (k)
                  (cond
                   ((or (wl--absolute-p k) (wl--float-p k)) (push (list 'out k) out))
                   (t (pcase (wb-kind k)
                        ('text (dolist (x (wl--split-text (wb-text k) (wb-style k))) (push (pcase x ('newline (list 'newline k)) ('space (list 'space " " k)) ('break '(break)) (`(space . ,s) (list 'keep s k)) (_ (list 'word x k))) out)))
                        ('br (push (list 'newline k) out))
                        ('inline (push (list 'open k) out) (mapc #'go (wb-kids k)) (push (list 'close k) out))
                        (_ (push (list 'box k) out)))))))
      (mapc #'go kids))
    (nreverse out)))

(defvar wl-quirks nil "Non-nil: the page has no doctype, and lines are as high as only their text is.")
(defun wl--strut-style (b)
  "The style whose font every line of B is at least as high as: an inline box around blocks lends its lines none."
  (while (and (or (null (wb-node b)) (wb-pseudo b) (eq (wl-st b display) 'inline)) (wb-parent b) (not (and (wb-pseudo b) (not (eq (wl-st b display) 'inline))))) (setq b (wb-parent b))) (wb-style b))
(defun wl--lines (b cw ch fl ox oy)
  "Lay out B's text and what is in it, as lines; the height they take."
  (let* ((bs (wb-style b)) (x0 (+ (wb-bl b) (wb-pl b))) (y0 (+ (wb-bt b) (wb-pt b))) (y 0) (all nil) (line nil) (x 0) (room (wl--room fl oy 1 (+ ox cw))) (left (max 0 (- (car room) ox))) (right (- (min (+ ox cw) (cdr room)) ox)) (space nil) (opens nil) (start nil) (indent (wl--px (wc-get bs text-indent) cw)) (align (wc-get bs text-align)) (clamp (let ((c (wc-get bs line-clamp))) (and (stringp c) (string-to-number c)))) (n 0) (items (wl--items (wb-kids b))) (last-line nil) (strut (wl-line-height bs)))
    (setq x (+ left indent))
    ;; LINE holds [X WIDTH KIND TEXT BOX ASCENT DESCENT SHIFT], last first
    (cl-labels
        ((metrics (st) (let ((f (wl--font st))) (cons (aref f 1) (aref f 2))))
         (shift-of (k h asc)
           ;; how far under the baseline K's own is; KIND top and bottom wait for the line
           (let* ((v (wl-st k vertical-align)) (ps (wb-style (or (wb-parent k) b))) (pf (wc-get ps font-size)))
             (pcase v ('sub (+ 1 (/ pf 5.0))) ('super (- (+ 1 (/ pf 3.0)))) ('middle (- asc (/ h 2.0) (/ (wl--x-height ps) 2.0))) ('text-top (- asc (wl--ascent ps))) ('text-bottom (- (+ asc (wl--descent ps)) h)) ((pred numberp) (- v)) (`(% . ,p) (- (/ (* p (wl-line-height (wb-style k))) 100.0))) (_ 0))))
         (up (k) ;; the shifts of the inline boxes K is in
           (let ((s 0) (p k)) (while (and p (eq (wb-kind p) 'inline)) (unless (memq (wl-st p vertical-align) '(top bottom)) (setq s (+ s (let ((m (metrics (wb-style p)))) (shift-of p (+ (car m) (cdr m)) (car m)))))) (setq p (wb-parent p))) s))
         (put (w kind text k asc desc shift) (push (vector x w kind text k asc desc shift) line) (setq x (+ x w)))
         (flush-space () (when space (let* ((k (cdr space)) (st (wb-style k)) (m (metrics st))) (put (car space) 'text " " k (car m) (cdr m) (up (wb-parent k)))) (setq space nil)))
         (new-room () (let ((r (wl--room fl (+ oy y) strut (+ ox cw)))) (setq left (max 0 (- (car r) ox)) right (- (min (+ ox cw) (cdr r)) ox))))
         (strip-space ()
           ;; a space at the end of a line takes no room, whatever closes after it
           (let ((l line)) (while (and l (memq (aref (car l) 2) '(open close))) (setq l (cdr l)))
                (when (and l (equal (aref (car l) 3) " ") (not (memq (wl-st (aref (car l) 4) white-space) '(pre pre-wrap break-spaces))))
                  (let ((w (aref (car l) 1)) (gone (car l))) (catch 'done (dolist (p line) (when (eq p gone) (throw 'done nil)) (aset p 0 (- (aref p 0) w)))) (setq line (delq gone line) x (- x w))))))
         (finish (forced)
           ;; the line is full: work out its height, put everything on its baseline
           (strip-space)
           (let* ((m (if wl-quirks '(0 . 0) (metrics (wl--strut-style b)))) (asc (car m)) (desc (cdr m)) (parts (nreverse line)) (tall 0) (some (or (eq forced t) (seq-some (lambda (p) (not (memq (aref p 2) '(open close)))) parts))))
             (setq line nil space nil)
             (if (and (not some) (not (seq-some (lambda (p) (and (memq (aref p 2) '(open close)) (/= 0 (aref p 1)))) parts))) nil
               (unless wl-quirks
                 (cl-flet ((box (k) (unless (memq (wl-st k vertical-align) '(top bottom)) (let ((m (metrics (wb-style k))) (u (up k))) (setq asc (max asc (- (car m) u)) desc (max desc (+ (cdr m) u)))))))
                   (dolist (k start) (box k)) (dolist (p parts) (when (eq (aref p 2) 'open) (box (aref p 4))))))
               (dolist (p parts) (let ((v (and (eq (aref p 2) 'box) (wl-st (aref p 4) vertical-align)))) (if (memq v '(top bottom)) (setq tall (max tall (+ (aref p 5) (aref p 6)))) (unless (memq (aref p 2) '(open close)) (setq asc (max asc (- (aref p 5) (aref p 7))) desc (max desc (+ (aref p 6) (aref p 7))))))))
               (let* ((h (max (+ asc desc) tall)) (used (- x left)) (free (- right x)) (n-spaces 0)
                      (dx (pcase align ((or 'center '-center) (max 0 (/ free 2.0))) ((or 'right 'end) (max 0 free)) (_ 0))) (stretch (and (eq align 'justify) (not forced) (> free 0) (progn (dolist (p parts) (when (equal (aref p 3) " ") (setq n-spaces (1+ n-spaces)))) (> n-spaces 0)) (/ (float free) n-spaces))) (grow 0))
                 (ignore used)
                 (when (and clamp (= (1+ n) clamp) (not last-line)) (setq last-line 'clamp))
                 (when (null (wb-baseline b)) (setf (wb-baseline b) (+ y0 y asc)))
                 ;; the inline boxes open on it get a piece each
                 (dolist (o (reverse start)) (setq parts (cons (vector left 0 'open nil o 0 0 0) parts)))
                 (dolist (p parts)
                   (let* ((k (aref p 4)) (px (+ x0 (aref p 0) dx grow)))
                     (pcase (aref p 2)
                       ('text (let* ((f (wb-style k)) (base (+ y0 y asc (aref p 7)))) (when (and stretch (equal (aref p 3) " ")) (setq grow (+ grow stretch)))
                                     (let ((lst (car all))) (if (and lst (eq (aref lst 7) 'text) (eq (aref lst 5) k) (= (aref lst 6) base) (not stretch) (< (abs (- (+ (aref lst 0) (aref lst 2)) px)) 0.02)) (progn (aset lst 4 (concat (aref lst 4) (aref p 3))) (aset lst 2 (+ (aref lst 2) (aref p 1))))
                                                              (push (vector px (- base (wl--ascent f)) (aref p 1) (+ (wl--ascent f) (wl--descent f)) (aref p 3) k base 'text) all)))))
                       ('box (let ((v (wl-st k vertical-align)) (bh (+ (wb-h k) (wb-mt k) (wb-mb k)))) (setf (wb-x k) (+ px (wb-ml k)) (wb-y k) (+ y0 y (wb-mt k) (pcase v ('top 0) ('bottom (- h bh)) (_ (- (+ asc (aref p 7)) (aref p 5))))))) (wl--relative k cw ch))
                       ('open (setf (wb-info k) (vector (+ px (if (memq k start) 0 (wb-ml k))) (+ y0 y asc (up k)) (not (memq k start)))) (push k opens))
                       ('close (let* ((i (wb-info k)) (f (wb-style k)) (e (+ px (- (aref p 1) (wb-mr k))))) (when (vectorp i) (push (vector (aref i 0) (- (aref i 1) (wl--ascent f) (wb-bt k) (wb-pt k)) (- e (aref i 0)) (+ (wl--ascent f) (wl--descent f) (wl--ibh k)) nil k (list (aref i 2) t) 'inline) (wb-lines k))) (setf (wb-info k) nil) (setq opens (delq k opens)))))))
                 (dolist (k opens) (let ((i (wb-info k)) (f (wb-style k)) (e (+ x0 x dx grow))) (when (and (vectorp i) (> e (aref i 0))) (push (vector (aref i 0) (- (aref i 1) (wl--ascent f) (wb-bt k) (wb-pt k)) (- e (aref i 0)) (+ (wl--ascent f) (wl--descent f) (wl--ibh k)) nil k (list (aref i 2) nil) 'inline) (wb-lines k)))))
                 (setq start opens opens nil)
                 (setq y (+ y h) n (1+ n))))
             (when (eq last-line 'clamp) (setq items nil last-line t))
             (new-room) (setq x left)))
         (fits (w) (or (<= (+ x (if space (car space) 0) w) (+ right 0.01)) (and (null (seq-find (lambda (p) (not (memq (aref p 2) '(open)))) line)) (progn (while (and (car fl) (> w (- right left)) (or (> left 0) (< right cw)) (let ((ny (let (m) (dolist (f (car fl)) (let ((e (- (+ (aref f 2) (aref f 4)) oy))) (when (and (> e y) (or (null m) (< e m))) (setq m e)))) m))) (and ny (progn (setq y ny) (new-room) (setq x left) t))))) t))))
         (word-run ()
           ;; the words from here to where a break may be, as wide as they are together
           (let ((w 0) (l items) (go t)) (while (and l go) (pcase (car l) (`(word ,s ,k) (setq w (+ w (wl-text-width s (wb-style k))))) (`(,(or 'open 'close) ,k) (setq w (+ w (if (eq (car (car l)) 'open) (+ (wb-bl k) (wb-pl k) (wb-ml k)) (+ (wb-br k) (wb-pr k) (wb-mr k))))))
                                                            ;; (a space that may not be broken at is part of it, when something follows)
                                                            ((and `(space ,_ ,k) (guard (and (memq (wl-st k white-space) '(nowrap pre)) (eq 'word (car-safe (cadr l)))))) (setq w (+ w (wl-text-width " " (wb-style k))))) (_ (setq go nil))) (setq l (cdr l))) w)))
      (dolist (i items) (when (eq (car i) 'open) (wl--edges (nth 1 i) cw) (setf (wb-lines (nth 1 i)) nil)))
      (let ((may-break t))
        (while items
          (let ((it (pop items)))
            (pcase it
              (`(open ,k) (let ((w (+ (wb-ml k) (wb-bl k) (wb-pl k)))) (when (and may-break line)
                              (setq items (cons it items)) (unless (fits (word-run)) (finish nil)) (pop items)
                              ;; (what comes is on this line now; a box still sees to itself)
                              (when (eq 'word (car-safe (seq-find (lambda (i) (not (memq (car-safe i) '(open close)))) items))) (setq may-break nil))) (flush-space) (put w 'open nil k 0 0 0)))
              (`(close ,k) (flush-space) (put (+ (wb-mr k) (wb-br k) (wb-pr k)) 'close nil k 0 0 0))
              (`(space ,_ ,k) (when (and line (not space) (let ((p (seq-find (lambda (p) (not (memq (aref p 2) '(open close)))) line))) (and p (not (equal (aref p 3) " "))))) (setq space (cons (wl-text-width " " (wb-style k)) k))) (setq may-break (not (memq (wl-st k white-space) '(nowrap pre)))))
              ('(break) (setq may-break t))
              (`(keep ,s ,k) (let ((m (metrics (wb-style k)))) (put (wl-text-width s (wb-style k)) 'text s k (car m) (cdr m) (up (wb-parent k))) (setq may-break (not (eq (wl-st k white-space) 'pre)))))
              (`(newline ,k) (setq space nil) (finish t) (setq start (delq k start) may-break t))
              (`(word ,s ,k)
               (let* ((st (wb-style k)) (w (wl-text-width s st)) (f (wl--font st)) (ws (wc-get st white-space)))
                 (when may-break (unless (fits (if (and (memq (car-safe (car items)) '(space nil)) (not (memq ws '(nowrap pre)))) w (push it items) (prog1 (word-run) (pop items)))) (finish nil) (fits w)))
                 (flush-space)
                 (if (and (> (+ x w) (+ right 0.01)) (> (length s) 1) (or (memq (wc-get st overflow-wrap) '(break-word anywhere)) (memq (wc-get st word-break) '(break-all break-word))) (not (memq ws '(nowrap pre))))
                     (let ((c (length s)) (r (- right x))) (while (and (> c 1) (> (wl-text-width (substring s 0 c) st) r)) (setq c (if (> c 40) (/ (* c 2) 3) (1- c)))) (put (wl-text-width (substring s 0 c) st) 'text (substring s 0 c) k (aref f 1) (aref f 2) (up (wb-parent k))) (when (< c (length s)) (push (list 'word (substring s c) k) items) (finish nil)))
                   (put w 'text s k (aref f 1) (aref f 2) (up (wb-parent k))))
                 (setq may-break nil)))
              (`(box ,k)
               (wl--lay-inside k cw ch)
               (let* ((w (+ (wb-w k) (wb-ml k) (wb-mr k))) (h (+ (wb-h k) (wb-mt k) (wb-mb k))) (base (if (and (wb-baseline k) (or (memq (wl-st k overflow-x) '(visible clip)) (memq (wb-kind k) '(flex grid table))) ) (+ (wb-mt k) (wb-baseline k)) (if (and (wb-node k) (eq (wd-tag (wb-node k)) 'button)) (- h (wb-mb k) (wb-pb k) (wb-bb k)) h))) (nowrap (memq (wc-get bs white-space) '(nowrap pre))))
                 (unless (or nowrap (fits w)) (finish nil) (fits w)) (flush-space)
                 (put w 'box nil k base (- h base) (+ (shift-of k h base) (up (wb-parent k)))) (setq may-break (not nowrap))))
              (`(out ,k)
               (if (wl--absolute-p k) (progn (setf (wb-x k) (+ x0 (if (eq (wl-st k was-inline) 'none) 0 x)) (wb-y k) (+ y0 y) (wb-info k) 'static) (wl--note-absolute k))
                 (wl--lay-float k cw ch)
                 (let ((was left)) (wl--place-float k fl ox oy (if (and line (> (+ x (wb-w k) (wb-ml k) (wb-mr k)) right)) (+ y strut) y) cw) (setf (wb-x k) (+ x0 (wb-x k)) (wb-y k) (+ y0 (wb-y k))) (new-room)
                      (let ((d (- left was))) (setq x (+ x d)) (dolist (p line) (aset p 0 (+ (aref p 0) d)))))
                 (wl--relative k cw ch))))))
        (when line (finish 'end))))
    (setf (wb-lines b) (nreverse all))
    (when (and (eq (wc-get bs text-overflow) 'ellipsis) (not (eq (wc-get bs overflow-x) 'visible))) (wl--ellipsis b (+ x0 cw)))
    (when (and clamp (eq last-line t)) (wl--clamp-end b))
    y))
(defun wl--clamp-end (b) "B has more lines than it may show." (when (wb-lines b) (let ((f (car (last (wb-lines b))))) (when (stringp (aref f 4)) (aset f 4 (concat (string-trim-right (aref f 4)) "…"))))))
(defun wl--lay-inside (k cw ch)
  "Lay out box K, which stands in a line."
  (wl--edges k cw)
  (if (eq (wb-kind k) 'replaced) (wl-layout k cw ch) (let ((w (or (wl--width-of k cw) (wl--shrink k cw)))) (wl-layout k cw ch (wl--limit k w cw)))))
(defun wl--lay-float (k cw ch) (wl--edges k cw) (let ((w (or (wl--width-of k cw) (wl--shrink k cw)))) (wl-layout k cw ch (wl--limit k w cw))))

(defun wl--ellipsis (b edge)
  "Cut B's lines that go past EDGE, with an ellipsis."
  (let (out)
    (dolist (f (wb-lines b))
      (cond ((<= (+ (aref f 0) (aref f 2)) (+ edge 0.5)) (push f out))
            ((and (stringp (aref f 4)) (< (aref f 0) edge))
             (let* ((s (wb-style (aref f 5))) (dots (wl-text-width "…" s)) (tx (aref f 4)) (n (length tx))) (while (and (> n 0) (> (+ (aref f 0) (wl-text-width (substring tx 0 n) s) dots) edge)) (setq n (1- n))) (aset f 4 (concat (substring tx 0 n) "…")) (aset f 2 (wl-text-width (aref f 4) s)) (push f out)))))
    (setf (wb-lines b) (nreverse out))))

;;; ── Replaced boxes: images, controls ────────────────────────────────────

(defun wl--replaced-size (b cbw cbh &optional fw fh)
  "(WIDTH . HEIGHT) of what is in B: as it is asked for, in its own proportions."
  (let ((s (wb-style b))) (when (or (consp (wc-get s height)) (consp (wc-get s max-height)) (consp (wc-get s min-height))) (setq wl--asks (1+ wl--asks))))
  (let* ((s (wb-style b)) (n (wb-node b)) (border (eq (wc-get s box-sizing) 'border-box)) (w (if fw (- fw (wl--ibw b)) (let ((v (wl--size-word* b (wc-get s width) cbw))) (and v (if border (max 0 (- v (wl--ibw b))) v))))) (h (if fh (- fh (wl--ibh b)) (let ((v (wc-used (wc-get s height) cbh))) (and v (if border (max 0 (- v (wl--ibh b))) v)))))
         (box (and (eq (wd-tag n) 'svg) (null (wb-pseudo b)) (wl--view-box n))) (own (if box (cons nil nil) (or (funcall wl-image-size-function n (wb-pseudo b)) (wl--control-size n s)))) (ratio (or (wl--ratio b) box (and own (or (wb-pseudo b) (memq (wd-tag n) '(img video canvas object embed iframe))) (cdr own) (> (cdr own) 0) (> (car own) 0) (/ (float (car own)) (cdr own))))))
    (cond ((and w h)) (w (setq h (if ratio (/ w ratio) (or (cdr own) 150)))) (h (setq w (if ratio (* h ratio) (or (car own) 300)))) (box (setq w (or cbw 300) h (/ w ratio))) (t (setq w (or (car own) 300) h (or (cdr own) 150))))
    (let* ((sub (lambda (v e) (and v (if border (max 0 (- v e)) v)))) (hi (funcall sub (wc-used (wc-get s max-width) cbw) (wl--ibw b))) (lo (funcall sub (wc-used (wc-get s min-width) cbw) (wl--ibw b))) (hh (funcall sub (wc-used (wc-get s max-height) cbh) (wl--ibh b))) (hl (funcall sub (wc-used (wc-get s min-height) cbh) (wl--ibh b))) (auto-h (and (null fh) (null (wc-used (wc-get s height) cbh)))) (auto-w (and (null fw) (null (wl--size-word* b (wc-get s width) cbw)))))
      (when (and hi (> w hi)) (when (and ratio auto-h) (setq h (/ hi ratio))) (setq w hi)) (when (and hh (> h hh)) (when (and ratio auto-w) (setq w (* hh ratio))) (setq h hh)) (when (and lo (< w lo)) (when (and ratio auto-h) (setq h (/ lo ratio))) (setq w lo)) (when (and hl (< h hl)) (setq h hl)))
    (when (memq (wd-tag n) '(input select textarea)) (setf (wb-baseline b) (if (eq (wd-tag n) 'textarea) nil (+ (wb-bt b) (wb-pt b) (/ h 2.0) (* 0.35 (wc-get s font-size))))))
    (cons w h)))
(defun wl--view-box (n)
  "The proportions of <svg> N by its viewBox, or nil."
  (let ((v (wd-attr n 'viewBox))) (when v (let* ((p (mapcar #'string-to-number (split-string v "[ ,\t\n]+" t))) (w (nth 2 p)) (h (nth 3 p))) (and w h (> w 0) (> h 0) (/ (float w) h))))))
(defun wl--size-word* (b v cbw) (pcase v ((or 'min-content 'max-content 'fit-content) nil) ('stretch (- (or cbw 0) (wl--ibw b))) (_ (wc-used v cbw))))
(defun wl--control-size (n s)
  (let ((f (wc-get s font-size)) (num (lambda (a d) (let ((v (wd-attr n a))) (if (and v (> (string-to-number v) 0)) (string-to-number v) d)))))
    (pcase (wd-tag n)
      ('input (pcase (or (wd-attr n 'type) "text") ((or "checkbox" "radio") (cons 13 13)) ((or "submit" "button" "reset") (cons (wl-text-width (wd-control-label n) s) (wl-line-height s))) ("range" (cons 129 16)) ("color" (cons 40 20)) ("file" (cons 240 (* 1.5 f))) ("image" (cons 60 20)) (_ (cons (* 0.55 f (funcall num 'size 20)) (wl-line-height s)))))
      ('textarea (cons (* 0.6 f (funcall num 'cols 20)) (* (wl-line-height s) (funcall num 'rows 2))))
      ('select (cons (let ((w 20)) (wd-walk n (lambda (x) (when (eq (wd-tag x) 'option) (setq w (max w (wl-text-width (string-trim (wd-text-content x)) s)))))) w) (* (wl-line-height s) (if (assq 'multiple (wd-attrs n)) (funcall num 'size 4) 1))))
      ((or 'progress 'meter) (cons (* 10 f) f)) ('audio (cons 300 (if (assq 'controls (wd-attrs n)) 40 0))) ('img (if (string-empty-p (or (wd-attr n 'alt) "")) (cons 0 0) (cons (wl-text-width (wd-attr n 'alt) s) (wl-line-height s)))) (_ (cons 300 150)))))
(defun wd-control-label (n) (or (if (plist-member (wd-state n) :value) (plist-get (wd-state n) :value) (wd-attr n 'value)) (pcase (wd-attr n 'type) ("submit" "Submit") ("reset" "Reset") (_ ""))))

;;; ── Placed boxes ────────────────────────────────────────────────────────

(defun wl--container (k)
  "The box K, placed by `position: absolute', is placed in: the nearest that is positioned itself, or the root."
  (let ((p (wb-parent k))) (while (and (wb-parent p) (eq (wl-st p position) 'static) (eq (wl-st p transform) 'none)) (setq p (wb-parent p))) p))
(defun wl--note-absolute (k)
  (setq wl--notes (1+ wl--notes))
  (if (eq (wl-st k position) 'fixed) (push k wl--fixed)
    ;; (an inline box isn't laid out itself: the block its lines are in sees to it)
    (let ((p (wl--container k))) (while (and (eq (wb-kind p) 'inline) (wb-parent p)) (setq p (wb-parent p))) (push k (wb-abs p)))))
(defun wl--offset-in (k top)
  "Where K's parent is, from box TOP."
  (let ((x 0) (y 0) (p (wb-parent k))) (while (and p (not (eq p top))) (unless (eq (wb-kind p) 'inline) (setq x (+ x (wb-x p)) y (+ y (wb-y p)))) (setq p (wb-parent p))) (cons x y)))
(defun wl--place-absolutes (b)
  (dolist (k (prog1 (nreverse (wb-abs b)) (setf (wb-abs b) nil)))
    (let ((c (wl--container k)))
      (if (and (eq (wb-kind c) 'inline) (wb-lines c))
          ;; from where the inline box begins to where it ends
          (let ((l 1e9) (tp 1e9) (r -1e9) (e -1e9)) (dolist (f (wb-lines c)) (setq l (min l (aref f 0)) tp (min tp (aref f 1)) r (max r (+ (aref f 0) (aref f 2))) e (max e (+ (aref f 1) (aref f 3)))))
               (wl--place-absolute k b l tp (max 0 (- r l)) (max 0 (- e tp))))
        (wl--place-absolute k b (wb-bl b) (wb-bt b) (- (wb-w b) (wb-bl b) (wb-br b)) (- (if (wb-parent b) (wb-h b) (max (wb-h b) wl-viewport-h)) (wb-bt b) (wb-bb b)))))))
(defun wl--place-absolute (k b px py cw ch)
  "Place K in the padding box PX PY CW CH of box B."
  (wl--edges k cw)
  (let* ((s (wb-style k)) (l (wc-used (wc-get s left) cw)) (r (wc-used (wc-get s right) cw)) (tp (wc-used (wc-get s top) ch)) (bt (wc-used (wc-get s bottom) ch)) (off (wl--offset-in k b)) (sx (+ (car off) (wb-x k))) (sy (+ (cdr off) (wb-y k))) (rep (eq (wb-kind k) 'replaced)) (al (eq (wc-get s margin-left) 'auto)) (ar (eq (wc-get s margin-right) 'auto)) (at (eq (wc-get s margin-top) 'auto)) (ab (eq (wc-get s margin-bottom) 'auto))
         (w (cond (rep nil) ((wl--width-of k cw)) ((and l r) (- cw l r (wb-ml k) (wb-mr k))) (t (wl--shrink k (- cw (or l 0) (or r 0)))))) (h (cond (rep nil) ((wl--height-of k ch)) ((and tp bt) (- ch tp bt (wb-mt k) (wb-mb k))))))
    (wl-layout k cw ch (and w (wl--limit k w cw)) (and h (wl--limit-h k h ch)))
    (let* ((fx (- cw (or l 0) (or r 0) (wb-w k) (if al 0 (wb-ml k)) (if ar 0 (wb-mr k)))) (fy (- ch (or tp 0) (or bt 0) (wb-h k) (if at 0 (wb-mt k)) (if ab 0 (wb-mb k))))
           (x (cond (l (+ px l (if (and r al) (if ar (max 0 (/ fx 2.0)) fx) (wb-ml k)))) (r (- (+ px cw) r (wb-w k) (wb-mr k))) (t (+ sx (wb-ml k) (if (wb-at k) (* (aref (wb-at k) 0) (- (aref (wb-at k) 2) (wb-w k) (wb-ml k) (wb-mr k))) 0))))) (y (cond (tp (+ py tp (if (and bt at) (if ab (/ fy 2.0) fy) (wb-mt k)))) (bt (- (+ py ch) bt (wb-h k) (wb-mb k))) (t (+ sy (wb-mt k) (if (wb-at k) (* (aref (wb-at k) 1) (- (aref (wb-at k) 3) (wb-h k) (wb-mt k) (wb-mb k))) 0))))))
      ;; (one that is fixed is placed in the window itself)
      (setf (wb-info k) nil (wb-x k) (if b (- x (car off)) x) (wb-y k) (if b (- y (cdr off)) y)))))

;;; ── A page ──────────────────────────────────────────────────────────────

(defvar wl--root-style nil "The style around the root, kept while its element's boxes are.")
(defun wl-page (html width height)
  "Lay out the document whose root element is HTML: its box."
  (let* ((wl-viewport-w width) (wl-viewport-h height) (wl--fixed nil) (wl-counters nil) (max-lisp-eval-depth 20000) (root (car (wl-build html (or wl--root-style (setq wl--root-style (wc-root-style)))))))
    (when root
      (wl--edges root width)
      (wl-layout root width height)
      (setf (wb-x root) (wb-ml root) (wb-y root) (wb-mt root))
      (while wl--fixed (dolist (k (nreverse (prog1 wl--fixed (setq wl--fixed nil)))) (wl--place-absolute k nil 0 0 width height) (setf (wb-info k) 'fixed)))   ; (one may hold others)
      root)))

;;; In C++ what is done for every word (src/elisp/web_lines.cpp) is done there;
;;; the functions here stay as NAME/lisp: they are the model, and EEMACS_LAYOUT_LISP
;;; has them do it.
(when (and (fboundp 'eemacs--web-lines) (not (getenv "EEMACS_LAYOUT_LISP")))
  (dolist (p '((wl--lines . eemacs--web-lines) (wl--edges . eemacs--web-edges) (wl-text-width . eemacs--web-text-width)))
    (defalias (intern (concat (symbol-name (car p)) "/lisp")) (symbol-function (car p)))
    (defalias (car p) (symbol-function (cdr p)))))

(provide 'web-layout)
;;; web-layout.el ends here
