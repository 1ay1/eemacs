;;; web-flex.el --- flex boxes  -*- lexical-binding: t -*-

;;; Items along a line or several, grown and shrunk to fill it (CSS Flexible Box Layout).

(require 'web-layout)

(defun wl--natural-width (k)
  "How wide picture K is by itself, or nil."
  (let ((n (wb-node k)))
    (and n (null (wb-pseudo k))
         (pcase (wd-tag n)
           ('svg (let ((l (and (wd-attr n 'width) (wc-length (wd-attr n 'width))))) (and l (let ((v (wc--resolve l (wl-st k font-size)))) (and (numberp v) v)))))
           ('img (car (funcall wl-image-size-function n nil)))))))
(defun wl--flex (b cw ch)
  (let* ((s (wb-style b)) (dir (wc-get s flex-direction)) (col (memq dir '(column column-reverse))) (rev (memq dir '(row-reverse column-reverse))) (wrap (wc-get s flex-wrap)) (x0 (+ (wb-bl b) (wb-pl b))) (y0 (+ (wb-bt b) (wb-pt b)))
         (gap (wl--px (wc-get s column-gap) cw)) (rgap (wl--px (wc-get s row-gap) (or ch 0))) (mgap (if col rgap gap)) (cgap (if col gap rgap)) (room (if col ch cw)) items lines)
    (dolist (k (wb-kids b)) (if (wl--absolute-p k) (progn (setf (wb-x k) x0 (wb-y k) y0 (wb-info k) 'static) (wl--note-absolute k)) (push k items)))
    (setq items (nreverse items))
    (when (seq-some (lambda (k) (/= 0 (wl--int (wl-st k order)))) items) (setq items (sort items (lambda (p q) (< (wl--int (wl-st p order)) (wl--int (wl-st q order)))))))
    ;; an item: [BOX BASE MIN MAX MARGINS FROZEN SIZE EDGES]: border-box main sizes; EDGES: its padding and border
    (setq items (mapcar
                 (lambda (k)
                   (wl--edges k cw)
                   (let* ((ks (wb-style k)) (basis (wc-get ks flex-basis)) (e (if col (wl--ibh k) (wl--ibw k))) (fix (lambda (v) (if (eq (wc-get ks box-sizing) 'border-box) (max v e) (+ v e)))) (used (and (not (memq basis '(auto content))) (wc-used basis room))) (size (if col (wl--height-of k ch) (wl--width-of k cw)))
                          (content (lambda () (if col (let ((w (wl--cross-width b k cw))) (wl-layout k cw nil w) (wb-h k)) (- (cdr (wl--intrinsic k)) (wb-max k)))))
                          (base (cond (used (funcall fix used)) ((and (not (eq basis 'content)) size)) (t (funcall content))))
                          (lo (let ((v (if col (wc-used (wc-get ks min-height) ch) (wl--size-word k (wc-get ks min-width) cw)))) (cond (v (funcall fix v)) ((or (not (memq (if col (wc-get ks overflow-y) (wc-get ks overflow-x)) '(visible clip))) (and (wb-node k) (null (wb-pseudo k)) (eq (wd-tag (wb-node k)) 'svg))) e) (col (if (or used size) (min base (progn (wl-layout k cw nil (wl--cross-width b k cw)) (wb-h k))) base)) (t (let ((m (- (car (wl--intrinsic k)) (wb-max k))) (own (and size (eq (wb-kind k) 'replaced) (wl--natural-width k)))) (cond (own (min size (+ own e))) (size (min size m)) (t m)))))))
                          (hi (let ((v (if col (wc-used (wc-get ks max-height) ch) (wl--size-word k (wc-get ks max-width) cw)))) (if v (funcall fix v) 1e9))))
                     (vector k base (if (memq (if col (wc-get ks min-height) (wc-get ks min-width)) '(auto nil)) (setq lo (min lo hi)) lo) (max hi lo) (if col (+ (wb-mt k) (wb-mb k)) (+ (wb-ml k) (wb-mr k))) nil (max lo (min hi base)) e)))
                 items))
    ;; lines
    (if (or (eq wrap 'nowrap) (null room)) (setq lines (and items (list items)))
      (let (line (used 0)) (dolist (i items) (let ((w (+ (aref i 6) (aref i 4)))) (when (and line (> (+ used mgap w) (+ room 0.01))) (push (nreverse line) lines) (setq line nil used 0)) (setq used (+ used w (if line mgap 0))) (push i line))) (when line (push (nreverse line) lines)) (setq lines (nreverse lines))))
    (let ((cross 0) (sizes nil) (single (null (cdr lines))) (main 0) (definite (if col cw ch)))
      (dolist (l lines)
        (when room (wl--flexible l (- room (* mgap (1- (length l)))) ))
        ;; each at the size it got; how thick the line is
        (let ((thick 0) (base 0) (under 0))
          (dolist (i l)
            (let* ((k (aref i 0)) (al (wl--align b k)))
              (cond ((not col) (wl-layout k cw ch (aref i 6))) (ch (wl-layout k cw ch (wl--cross-width b k cw) (aref i 6)))
                    (t (wl-layout k cw nil (wl--cross-width b k cw)) (unless (< (abs (- (wb-h k) (aref i 6))) 0.01) (wl-layout k cw nil (wl--cross-width b k cw) (aref i 6)))))
              (let ((c (if col (+ (wb-w k) (wb-ml k) (wb-mr k)) (+ (wb-h k) (wb-mt k) (wb-mb k))))) (if (and (eq al 'baseline) (not col)) (let ((bl (+ (wb-mt k) (or (wb-baseline k) (wb-h k))))) (setq base (max base bl) under (max under (- c bl)))) (setq thick (max thick c))))
              (setq main (max main (+ (- (* mgap (1- (length l)))) 0)))))
          (setq thick (max thick (+ base under))) (push (cons thick base) sizes) (setq cross (+ cross thick))))
      (setq sizes (nreverse sizes) cross (+ cross (* cgap (max 0 (1- (length lines))))))
      (when (and single definite sizes) (setcar (car sizes) (max definite 0)) (setq cross definite))
      (when (and single (not definite) sizes (not col)) (let ((lo (wc-used (wc-get s min-height) nil))) (when lo (let ((m (- lo (if (eq (wc-get s box-sizing) 'border-box) (wl--ibh b) 0)))) (when (> m cross) (setcar (car sizes) m) (setq cross m))))))
      (let* ((free (if (and definite (not single)) (- definite cross) 0)) (ac (wc-get s align-content)) (n (length lines)) (grow (if (and (memq ac '(normal stretch)) (> free 0)) (/ (float free) n) 0)) (spread (wl--distribute ac (if (> grow 0) 0 free) n)) (cpos (car spread)) (longest 0))
        (when (eq wrap 'wrap-reverse) (setq lines (reverse lines) sizes (reverse sizes)))
        (cl-loop
         for l in lines for sz in sizes do
         (let* ((thick (+ (car sz) grow)) (used (+ (cl-loop for i in l sum (+ (aref i 6) (aref i 4))) (* mgap (1- (length l))))) (left (if room (- room used) 0)) (autos (cl-loop for i in l sum (+ (if (eq (if col (wl-st (aref i 0) margin-top) (wl-st (aref i 0) margin-left)) 'auto) 1 0) (if (eq (if col (wl-st (aref i 0) margin-bottom) (wl-st (aref i 0) margin-right)) 'auto) 1 0)))) (auto (if (and (> autos 0) (> left 0)) (/ (float left) autos) 0)) (sp (wl--distribute (if (memq (wc-get s justify-content) '(normal stretch)) 'flex-start (wc-get s justify-content)) (if (> autos 0) 0 left) (length l) rev)) (pos (car sp)))
           (setq longest (max longest used))
           (dolist (i (if rev (reverse l) l))
             (let* ((k (aref i 0)) (ks (wb-style k)) (al (wl--align b k)) (m0 (if col (wb-mt k) (wb-ml k))) (a0 (if (eq (if col (wc-get ks margin-top) (wc-get ks margin-left)) 'auto) auto 0)) (a1 (if (eq (if col (wc-get ks margin-bottom) (wc-get ks margin-right)) 'auto) auto 0)) (c0 (if col (wb-ml k) (wb-mt k))) (c1 (if col (wb-mr k) (wb-mb k))) (ca (eq (if col (wc-get ks margin-left) (wc-get ks margin-top)) 'auto)) (cb (eq (if col (wc-get ks margin-right) (wc-get ks margin-bottom)) 'auto)))
               (when (and (memq al '(stretch normal)) (not ca) (not cb) (let ((v (if col (wc-get ks width) (wc-get ks height)))) (or (eq v 'auto) (and (not col) (null ch) (consp v)))))
                 (let ((want (- thick c0 c1))) (if col (let ((w (wl--limit k want cw))) (unless (= w (wb-w k)) (wl-layout k cw ch w (aref i 6)))) (let ((h (wl--limit-h k want ch))) (unless (< (abs (- h (wb-h k))) 0.01) (wl-layout k cw h (aref i 6) h))))))
               (let* ((size (if col (wb-w k) (wb-h k))) (slack (- thick size c0 c1)) (off (+ c0 (cond ((and ca cb) (/ slack 2.0)) (ca slack) (cb 0) (t (pcase al ((or 'flex-end 'end 'self-end) slack) ('center (/ slack 2.0)) ('baseline (if col 0 (- (cdr sz) (wb-mt k) (or (wb-baseline k) (wb-h k))))) (_ 0)))))) (mp (+ pos a0 m0)))
                 (if col (setf (wb-x k) (+ x0 cpos off) (wb-y k) (+ y0 mp)) (setf (wb-x k) (+ x0 mp) (wb-y k) (+ y0 cpos off)))
                 (when (null (wb-baseline b)) (when (wb-baseline k) (setf (wb-baseline b) (+ (wb-y k) (wb-baseline k)))))
                 (setq pos (+ mp (aref i 6) (- (aref i 4) m0) a1 mgap (cdr sp))))
               (wl--relative k cw ch)))
           (setq cpos (+ cpos thick cgap (cdr spread)))))
        (let ((high (if col (max longest 0) (if definite (max cross 0) cross))))
          (dolist (k (wb-kids b)) (when (wl--absolute-p k) (wl--static-at b k cw (or ch high) col rev)))
          high)))))
(defun wl--static-at (b k w h col rev)
  "K, placed elsewhere, would be aligned in flex box B, W by H, as its only item."
  (let* ((main (let ((j (wl-st b justify-content))) (pcase j ((or 'center 'space-around 'space-evenly) 0.5) ((or 'flex-end 'right) (if rev 0 1)) ('end 1) (_ (if rev 1 0))))) (cross (pcase (wl--align b k) ('center 0.5) ((or 'flex-end 'end 'self-end) 1) (_ 0))))
    (setf (wb-at k) (if (and (= main 0) (= cross 0)) nil (if col (vector cross main w h) (vector main cross w h))))))
(defun wl--int (v) (if (integerp v) v 0))
(defun wl--align (b k) (let ((a (wl-st k align-self))) (if (memq a '(auto normal)) (let ((i (wl-st b align-items))) (if (eq i 'normal) 'stretch i)) a)))
(defun wl--cross-width (b k cw)
  "K's border-box width in column B."
  (or (let ((w (wl--width-of k cw))) (and w (wl--limit k w cw))) (wl--limit k (if (and (memq (wl--align b k) '(stretch normal)) (not (eq (wl-st k margin-left) 'auto)) (not (eq (wl-st k margin-right) 'auto))) (if (eq (wb-kind k) 'replaced) (+ (car (wl--replaced-size k cw nil)) (wl--ibw k)) (- cw (wb-ml k) (wb-mr k))) (wl--shrink k cw)) cw)))
(defun wl--flexible (l room)
  "Share ROOM among a line's items, as they grow and shrink."
  (let* ((sum (cl-loop for i in l sum (+ (aref i 6) (aref i 4)))) (grow (< sum room)) (go t))
    (dolist (i l) (let* ((k (aref i 0)) (f (if grow (wl-st k flex-grow) (wl-st k flex-shrink)))) (aset i 5 (or (= 0 f) (if grow (> (aref i 1) (aref i 6)) (< (aref i 1) (aref i 6))))) (unless (aref i 5) (aset i 6 (aref i 1)))))
    (while (and go (seq-some (lambda (i) (not (aref i 5))) l))
      (let* ((free (- room (cl-loop for i in l sum (+ (aref i 4) (if (aref i 5) (aref i 6) (aref i 1)))))) (total (cl-loop for i in l unless (aref i 5) sum (if grow (wl-st (aref i 0) flex-grow) (* (wl-st (aref i 0) flex-shrink) (- (aref i 1) (aref i 7)))))) (free (if (and grow (< total 1)) (* free total) free)) (over 0))
        (dolist (i l) (unless (aref i 5) (let* ((k (aref i 0)) (v (+ (aref i 1) (if (<= total 0) 0 (* free (/ (float (if grow (wl-st k flex-grow) (* (wl-st k flex-shrink) (- (aref i 1) (aref i 7))))) total))))) (c (max (aref i 2) (min (aref i 3) v)))) (aset i 6 c) (setq over (+ over (- c v))))))
        (if (< (abs over) 0.01) (setq go nil) (dolist (i l) (unless (aref i 5) (when (if (> over 0) (= (aref i 6) (aref i 2)) (= (aref i 6) (aref i 3))) (aset i 5 t)))))))))
(defun wl--distribute (how free n &optional rev)
  "(START . BETWEEN) for N things with FREE left."
  (let ((how (if rev (pcase how ('flex-start 'flex-end) ('flex-end 'flex-start) (h h)) how)))
    (pcase how ((or 'flex-end 'end 'right) (cons free 0)) ('center (cons (/ free 2.0) 0)) ('space-between (if (and (> n 1) (> free 0)) (cons 0 (/ (float free) (1- n))) (cons 0 0))) ('space-around (if (> free 0) (let ((g (/ (float free) n))) (cons (/ g 2) g)) (cons (/ free 2.0) 0))) ('space-evenly (if (> free 0) (let ((g (/ (float free) (1+ n)))) (cons g g)) (cons (/ free 2.0) 0))) (_ (cons 0 0)))))

(provide 'web-flex)
;;; web-flex.el ends here
