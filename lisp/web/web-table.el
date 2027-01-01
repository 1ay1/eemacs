;;; web-table.el --- tables  -*- lexical-binding: t -*-

;;; Rows and columns, their widths, borders and spans (CSS 2, 17).

(require 'web-layout)

(defun wl--spacing (b) (if (eq (wl-st b border-collapse) 'collapse) 0 (wl--px (wl-st b border-spacing-x) 0)))
(defun wl--table-grid (b)
  "(ROWS COLUMNS CELLS): CELLS as [BOX ROW COL ROWSPAN COLSPAN]."
  (or (plist-get (wb-info b) :grid)
      (let ((r 0) (nc 0) cells rows (taken (make-hash-table :test 'eql)) (groups (append (seq-filter (lambda (k) (eq (wl-st k display) 'table-header-group)) (wb-kids b)) (seq-remove (lambda (k) (memq (wl-st k display) '(table-header-group table-footer-group))) (wb-kids b)) (seq-filter (lambda (k) (eq (wl-st k display) 'table-footer-group)) (wb-kids b)))) (num (lambda (k a) (let ((v (and (wb-node k) (wd-attr (wb-node k) a)))) (if v (max 1 (min 1000 (string-to-number v))) 1)))))
        (cl-flet ((row (k) (push k rows) (let ((c 0)) (dolist (cell (wb-kids k)) (when (eq (wb-kind cell) 'cell) (while (gethash (+ (* r 2000) c) taken) (setq c (1+ c))) (let ((rs (funcall num cell 'rowspan)) (cs (funcall num cell 'colspan))) (dotimes (i rs) (dotimes (j cs) (puthash (+ (* (+ r i) 2000) c j) t taken))) (push (vector cell r c rs cs) cells) (setq c (+ c cs) nc (max nc c)))))) (setq r (1+ r))))
          (dolist (g groups) (pcase (wb-kind g) ('row (row g)) ('row-group (dolist (k (wb-kids g)) (when (eq (wb-kind k) 'row) (row k)))))))
        (let ((g (list (nreverse rows) nc (nreverse cells) b))) (setf (wb-info b) (list :grid g)) g))))
(defun wl--share-width (g widths)
  "How wide the columns of G would be for those that are shares of the whole to have what they need."
  (let ((shares (make-vector (length widths) nil)) (most 0) (sum 0) (rest 0))
    (dolist (c (nth 2 g)) (let ((w (wl-st (aref c 0) width))) (when (and (= 1 (aref c 4)) (eq (car-safe w) '%) (numberp (cdr w))) (aset shares (aref c 2) (max (or (aref shares (aref c 2)) 0) (cdr w))))))
    (dotimes (i (length widths)) (let ((p (aref shares i)) (w (cdr (aref widths i)))) (if (and p (> p 0)) (setq sum (+ sum p) most (max most (/ (* 100.0 w) p))) (setq rest (+ rest w)))))
    (min 100000 (max most (if (and (> rest 0) (> sum 0)) (if (< sum 99.5) (/ (* 100.0 rest) (- 100 sum)) 100000) 0)))))
(defun wl--column-widths (g)
  "What each column needs: a vector of (MIN . MAX)."
  (let ((v (make-vector (nth 1 g) nil)) (sp (wl--spacing (nth 3 g))))
    (dotimes (i (length v)) (aset v i (cons 0 0)))
    (dolist (single '(t nil))
      (dolist (c (nth 2 g)) (when (eq single (= 1 (aref c 4))) (let* ((k (aref c 0)) (i (wl--intrinsic k)) (span (aref c 4)) (from (aref c 2)))
        (if single (let ((x (aref v from))) (aset v from (cons (max (car x) (car i)) (max (cdr x) (cdr i) (car i))))) (let ((lo (- (car i) (* sp (1- span)) (cl-loop for j from from below (+ from span) sum (car (aref v j))))) (hi (- (cdr i) (* sp (1- span)) (cl-loop for j from from below (+ from span) sum (cdr (aref v j)))))) (let* ((sum (cl-loop for j from from below (+ from span) sum (cdr (aref v j)))) (olds (cl-loop for j from from below (+ from span) collect (cdr (aref v j)))))
                                                                                                                       ;; (a wide cell's need, shared as wide as the columns are already)
                                                                                                                       (cl-loop for j from from below (+ from span) for old in olds do (let* ((x (aref v j)) (part (if (> sum 0) (/ (float old) sum) (/ 1.0 span)))) (aset v j (cons (+ (car x) (max 0 (* lo part))) (+ (cdr x) (max 0 (* hi part))))))))))))))
    v))
(defun wl--table (b cw ch)
  ;; what is placed elsewhere takes no part
  (cl-labels ((placed (p) (dolist (k (wb-kids p)) (cond ((wl--absolute-p k) (setf (wb-x k) 0 (wb-y k) 0 (wb-info k) 'static) (wl--note-absolute k)) ((memq (wb-kind k) '(row-group row)) (placed k)))))) (placed b))
  (let* ((g (wl--table-grid b)) (rows (nth 0 g)) (nc (nth 1 g)) (cells (nth 2 g)) (sp (wl--spacing b)) (spy (if (eq (wl-st b border-collapse) 'collapse) 0 (wl--px (wl-st b border-spacing-y) 0))) (x0 (+ (wb-bl b) (wb-pl b))) (y0 (+ (wb-bt b) (wb-pt b))) (room (- cw (* sp (1+ nc)))) (need (wl--column-widths g)) (w (make-vector nc 0)) (fixed (make-vector nc nil)) (y 0) (heights (make-vector (length rows) 0)))
    ;; captions over it
    (dolist (k (wb-kids b)) (when (and (eq (wl-st k display) 'table-caption)) (wl-layout k cw nil) (unless (eq (wl-st k caption-side) 'bottom) (setf (wb-x k) (+ x0 (wb-ml k)) (wb-y k) (+ y0 y (wb-mt k))) (setq y (+ y (wb-h k) (wb-mt k) (wb-mb k))))))
    ;; what the columns are told
    (let ((i 0)) (dolist (k (wb-kids b)) (when (eq (wb-kind k) 'column) (let ((cols (or (and (wb-node k) (seq-filter (lambda (n) (eq (wd-tag n) 'col)) (wd-elements (wb-node k)))) (and (wb-node k) (list (wb-node k)))))) (dolist (c cols) (let* ((st (or (wd-style c) (funcall wl-style-function c nil (wb-style b)))) (v (wc-get st width))) (when (and (< i nc) (not (symbolp v))) (aset fixed i v))) (setq i (+ i (let ((s (wd-attr c 'span))) (if s (max 1 (string-to-number s)) 1)))))))))
    (dolist (c cells) (when (and (= 1 (aref c 4)) (null (aref fixed (aref c 2)))) (let ((v (wl-st (aref c 0) width))) (unless (symbolp v) (aset fixed (aref c 2) v)))))
    (let* ((left room) (soft nil) (auto (eq (wl-st b table-layout) 'auto)))
      (dotimes (i nc) (let* ((f (aref fixed i)) (u (and f (wc-used f room)))) (if u (let ((x (if auto (max (car (aref need i)) u) u))) (aset w i x) (setq left (- left x))) (push i soft))))
      (setq soft (nreverse soft))
      ;; shares give way to what the other columns can't do without
      (when auto
        (let ((over (- (cl-loop for i in soft sum (car (aref need i))) left)) (shares (cl-loop for i below nc when (consp (aref fixed i)) collect i)))
          (when (> over 0)
            (let ((give (cl-loop for i in shares sum (max 0 (- (aref w i) (car (aref need i)))))))
              (when (> give 0) (let ((k (min 1.0 (/ over (float give))))) (dolist (i shares) (let ((d (* k (max 0 (- (aref w i) (car (aref need i))))))) (aset w i (- (aref w i) d)) (setq left (+ left d))))))))))
      (let ((lo (cl-loop for i in soft sum (car (aref need i)))) (hi (cl-loop for i in soft sum (cdr (aref need i)))))
        (cond ((null soft) (when (> (abs left) 0.5) (let ((sum (cl-loop for x across w sum x))) (when (> sum 0) (when (or (> left 0) t) (dotimes (i nc) (aset w i (max (if auto (car (aref need i)) 0) (* (aref w i) (/ (float room) sum))))))))))
              ((not auto) (dolist (i soft) (aset w i (/ (float (max 0 left)) (length soft)))))
              ((>= left hi) (dolist (i soft) (aset w i (+ (cdr (aref need i)) (if (> hi 0) (* (- left hi) (/ (float (cdr (aref need i))) hi)) (/ (float (- left hi)) (length soft)))))))
              ((> left lo) (let ((d (- hi lo))) (dolist (i soft) (let ((n (aref need i))) (aset w i (+ (car n) (if (> d 0) (* (- left lo) (/ (float (- (cdr n) (car n))) d)) 0)))))))
              (t (dolist (i soft) (aset w i (car (aref need i))))))))
    (let ((xs (make-vector (1+ nc) sp)))
      (dotimes (i nc) (aset xs (1+ i) (+ (aref xs i) (aref w i) sp)))
      (setf (wb-w b) (max (wb-w b) (+ (aref xs nc) (wl--ibw b))))
      (dolist (c cells) (let* ((k (aref c 0)) (cwid (- (aref xs (+ (aref c 2) (aref c 4))) (aref xs (aref c 2)) sp))) (wl-layout k cwid nil cwid) (when (numberp (wl-st k height)) (setf (wb-h k) (max (wb-h k) (wl-st k height)))) (when (= 1 (aref c 3)) (aset heights (aref c 1) (max (aref heights (aref c 1)) (wb-h k))))))
      (let ((i 0)) (dolist (r rows) (let ((h (wc-used (wl-st r height) ch))) (when h (aset heights i (max h (aref heights i))))) (setq i (1+ i))))
      (dolist (c cells) (when (> (aref c 3) 1) (let* ((from (aref c 1)) (to (min (length heights) (+ from (aref c 3)))) (have (+ (* spy (1- (- to from))) (cl-loop for j from from below to sum (aref heights j)))) (d (- (wb-h (aref c 0)) have))) (when (and (> d 0) (> to from)) (aset heights (1- to) (+ d (aref heights (1- to))))))))
      (when ch (let ((d (- ch y (* spy (1+ (length rows))) (cl-loop for h across heights sum h)))) (when (and (> d 0) rows) (dotimes (i (length heights)) (aset heights i (+ (aref heights i) (/ (float d) (length heights))))))))
      ;; everything to its place
      (let ((ys (make-vector (1+ (length rows)) (+ y spy))) (i 0) (offs (make-hash-table :test 'eq)))
        (dotimes (j (length rows)) (aset ys (1+ j) (+ (aref ys j) (aref heights j) spy)))
        (dolist (k (wb-kids b)) (setf (wb-fresh k) t) (when (eq (wb-kind k) 'row-group) (let* ((mine (seq-filter (lambda (r) (eq (wb-parent r) k)) rows)) (a (seq-position rows (car mine))) (z (and a (+ a (length mine))))) (if (null a) (setf (wb-h k) 0 (wb-w k) 0) (setf (wb-x k) (+ x0 sp) (wb-y k) (+ y0 (aref ys a)) (wb-w k) (- (aref xs nc) sp sp) (wb-h k) (- (aref ys z) (aref ys a) spy))))))
        (dolist (r rows) (setf (wb-fresh r) t) (let ((p (wb-parent r))) (setf (wb-w r) (- (aref xs nc) sp sp) (wb-h r) (aref heights i)) (if (eq p b) (setf (wb-x r) (+ x0 sp) (wb-y r) (+ y0 (aref ys i))) (setf (wb-x r) 0 (wb-y r) (- (+ y0 (aref ys i)) (wb-y p)))) (puthash i r offs) (setq i (1+ i))))
        (dolist (c cells)
          (let* ((k (aref c 0)) (h (- (aref ys (min (length rows) (+ (aref c 1) (aref c 3)))) (aref ys (aref c 1)) spy)) (d (- h (wb-h k))) (va (wl-st k vertical-align)))
            (when (> d 0.01) (setf (wb-key k) nil (wb-fresh k) t) (let ((shift (pcase va ('middle (/ d 2.0)) ('bottom d) (_ 0)))) (setf (wb-h k) h) (unless (= shift 0) (dolist (x (wb-kids k)) (setf (wb-y x) (+ (wb-y x) shift))) (dolist (f (wb-lines k)) (aset f 1 (+ (aref f 1) shift)) (when (numberp (aref f 6)) (aset f 6 (+ (aref f 6) shift)))) (wl--shift-inlines k shift))))
            (setf (wb-x k) (- (aref xs (aref c 2)) sp) (wb-y k) 0)))
        (setq y (aref ys (length rows)))))
    (dolist (k (wb-kids b)) (when (and (eq (wl-st k display) 'table-caption) (eq (wl-st k caption-side) 'bottom)) (setf (wb-x k) x0 (wb-y k) (+ y0 y)) (setq y (+ y (wb-h k)))))
    y))
(defun wl--shift-inlines (b d) (dolist (k (wb-kids b)) (when (eq (wb-kind k) 'inline) (dolist (f (wb-lines k)) (aset f 1 (+ (aref f 1) d))) (setf (wb-y k) 0) (wl--shift-inline-kids k d))))
(defun wl--shift-inline-kids (b d) (dolist (k (wb-kids b)) (if (eq (wb-kind k) 'inline) (progn (dolist (f (wb-lines k)) (aset f 1 (+ (aref f 1) d))) (wl--shift-inline-kids k d)) (unless (eq (wb-kind k) 'text) (setf (wb-y k) (+ (wb-y k) d))))))

(provide 'web-table)
;;; web-table.el ends here
