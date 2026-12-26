;;; web-restyle.el --- changing a page without starting over  -*- lexical-binding: t -*-

;;; When something about an element changes, the sheets say what that can
;;; reach (`wc-engine-features'): nothing, the element, what is in it, what
;;; comes after it.  Only that is styled again, and compared with how it was:
;;; the same keeps everything it had; another colour goes into the boxes that
;;; are there; only what changes a size or a place drops its boxes, and those
;;; of what is around it, which `wl-build' then makes anew beside all the rest.

(require 'web-css)
(require 'web-layout)

;;; ── What the sheets look at ─────────────────────────────────────────────

(defsubst wrs-key (kind name) "The feature NAME of KIND: ?# id, ?\\[ attribute, ?: state, ?< tag." (intern (concat (string kind) (if (stringp name) name (symbol-name name)))))
(defun wrs-level (e key) "How far feature KEY reaches by the sheets of E: 0 nowhere, 1 itself, 2 what is in it, 3 what follows too, 4 anywhere." (gethash key (wc-engine-features e) 0))

(defun wrs-index (e parts)
  "Note in engine E what a selector of PARTS looks at."
  (let ((h (wc-engine-features e)))
    (cl-labels ((note (key level) (when (> level (gethash key h 0)) (puthash key level h)))
                (sibling (level) (setf (wc-engine-siblings e) (max (or (wc-engine-siblings e) 1) (if (= level 1) 1 2))))
                (walk (parts level)
                  (while parts
                    (compound (car (car parts)) level)
                    (let ((comb (cdr (car parts)))) (cond ((memq comb '(?+ ?~)) (sibling level) (setq level (max 3 level))) (t (setq level (max 2 level)))))
                    (setq parts (cdr parts))))
                (compound (c level)
                  (dolist (x (aref c 2)) (note x level))
                  (when (aref c 1) (note (wrs-key ?# (aref c 1)) level))
                  (when (and (= level 4) (null (aref c 1)) (null (aref c 2))) (cond ((aref c 0) (note (wrs-key ?< (aref c 0)) 4)) ((not (assq 'attr (aref c 3))) (note '<* 4))))
                  (dolist (x (aref c 3))
                    (pcase (car x)
                      ('attr (note (wrs-key ?\[ (nth 1 x)) level))
                      ((or 'not 'is) (dolist (s (nth 1 x)) (walk (aref s 1) level)))
                      ('host (dolist (s (nth 1 x)) (walk (aref s 1) (max 2 level))))
                      ('has (setf (wc-engine-has e) t) (dolist (s (nth 1 x)) (walk (aref s 1) 4)))
                      ((or 'hover 'active 'focus 'focus-visible 'focus-within) (note (wrs-key ?: (car x)) level) (push (cons c level) (alist-get (car x) (wc-engine-states e))) (when (memq (car x) '(hover active)) (setf (wc-engine-hover e) t)))
                      ((or 'nth 'nth-last) (sibling level) (dolist (s (nth 3 x)) (walk (aref s 1) (max 3 level))))
                      ((or 'first-child 'last-child 'only-child 'first-of-type 'last-of-type 'only-of-type) (sibling level))
                      (_ (note (wrs-key ?: (car x)) level))))))
      (walk parts 1))))

(defun wrs-state-level (e n state)
  "How far it reaches that N comes into STATE (`hover', `focus'...) or leaves it."
  (let ((r 0) (wc-hovered (cons n wc-hovered)) (wc-active (cons n wc-active)) (wc-focused n))
    (dolist (c (alist-get state (wc-engine-states e)))
      (when (and (> (cdr c) r) (wc--match-compound (car c) n)) (setq r (cdr c))))
    r))

;;; ── Old and new ─────────────────────────────────────────────────────────

(defconst wrs--kinds
  (let ((paint '(color background-color background-image background-size background-position background-repeat border-top-color border-right-color border-bottom-color border-left-color
                 border-top-left-radius border-top-right-radius border-bottom-right-radius border-bottom-left-radius opacity visibility cursor box-shadow text-shadow text-decoration-line text-decoration-color text-decoration-style
                 outline-width outline-style outline-color outline-offset pointer-events user-select fill stroke stroke-width mask-image mask-size mask-position mask-repeat accent-color z-index object-fit object-position clip-path filter animation-name animation-iteration-count color-scheme)))
    (vconcat (mapcar (lambda (p) (cond ((memq (car p) '(serial font-cache)) 0) ((eq (car p) 'vars) 'vars) ((memq (car p) '(transform translate scale rotate)) 'move) ((memq (car p) paint) 1) (t 2))) wc--table)))
  "What another value of each property means: 0 nothing, 1 it is painted again, 2 it is laid out again.")
(defconst wrs--inherited (let ((v (make-bool-vector (length wc--table) nil))) (dolist (i wc--inherited) (aset v i t)) v))

(defun wrs--same-vars-p (a b)
  "Are A and B, variables as `wc-get' has them, the same?"
  (while (and a b (not (eq a b)) (let ((x (car a)) (y (car b))) (or (eq x y) (and (= (hash-table-count x) (hash-table-count y)) (catch 'no (maphash (lambda (k v) (unless (equal v (gethash k y 'none)) (throw 'no nil))) x) t)))))
    (setq a (cdr a) b (cdr b)))
  (eq a b))
(defun wrs-diff (a b)
  "How style B differs from A: 1 to be painted again, 2 laid out again, and 4 when what is in it inherits some of it."
  (if (eq a b) 0
    (let ((r 0) (i (length a)))
      (while (> i 0)
        (setq i (1- i))
        (let ((x (aref a i)) (y (aref b i)))
          (unless (or (eq x y) (equal x y))
            (let ((k (aref wrs--kinds i)))
              (pcase k
                (0) ('vars (unless (wrs--same-vars-p x y) (setq r (logior r 5))))
                (_ (setq r (logior r (if (eq k 'move) (if (or (eq x 'none) (eq y 'none)) 2 1) k) (if (aref wrs--inherited i) 4 0))))))))) ; (vars inherit by themselves)
      r)))

;;; ── Boxes that no longer hold ───────────────────────────────────────────

(defun wrs-forget (n)
  "Drop the styles and boxes of N and all that is in it."
  (let ((x n))
    (while x
      (when (eq (wd-type x) 1) (setf (wd-style x) nil (wd-built x) nil) (let ((s (plist-get (wd-state x) :shadow))) (when s (wrs-forget s))))
      (setq x (wd-follow x n)))))
(defun wrs-unbuild (n)
  "The boxes of N, and with them those of all it is in, are to be made again."
  (let ((from nil) (p n))
    (while p
      (when (eq (wd-type p) 1)
        (setf (wd-built p) nil)
        ;; what is N's may be shown in a slot, in the shadow of what it is in
        (let ((s (plist-get (wd-state p) :shadow))) (when (and s from (not (eq from s))) (wd-walk s (lambda (x) (when (eq (wd-type x) 1) (setf (wd-built x) nil)))))))
      (setq from p p (or (wd-parent p) (wd-host p))))))

(defvar wrs-repaint nil "Set when a box has another colour than it was painted in.")
(defun wrs--patch (b old new)
  "Give B, and its element's own text in it, style NEW for OLD."
  (when (eq (wb-style b) old) (setf (wb-style b) new))
  (dolist (k (wb-kids b)) (when (or (null (wb-node k)) (and (eq (wb-kind k) 'text) (eq (wb-style k) old))) (wrs--patch k old new))))
(defun wrs--pseudo-box (b which)
  (catch 'got (dolist (k (wb-kids b)) (cond ((eq (wb-pseudo k) which) (unless (eq (wb-kind k) 'text) (throw 'got k))) ((null (wb-node k)) (let ((r (wrs--pseudo-box k which))) (when r (throw 'got r)))))) nil))
(defun wrs--pseudos (n b style)
  "Style ::before and ::after of N, whose box is B, again; nil when its boxes no longer do."
  (let ((ok t))
    (dolist (which '(before after))
      (let* ((new (and ok (funcall wl-style-function n which style))) (c (and new (wc-get new content))) (shown (and c (not (memq c '(normal none))) (not (eq (wc-get new display) 'none)))) (box (wrs--pseudo-box b which)))
        (cond ((not (eq (and shown t) (and box t))) (setq ok nil))
              (box (let* ((old (wb-style box)) (d (wrs-diff old new))) (cond ((/= 0 (logand d 2)) (setq ok nil)) ((/= d 0) (setq wrs-repaint t) (wrs--patch box old new))))))))
    ok))

(defun wrs--under (n)
  "What N, styled but with its boxes dropped, was built under, as `wd-built' has it; nil when that isn't known."
  (let ((p (wd-parent n)) (r n))
    (while (wd-parent r) (setq r (wd-parent r)))
    ;; (in a shadow tree the sheets depend on where it is shown: no trouble taken)
    (and p (eq (wd-type r) 9) (let ((ps (if (eq (wd-type p) 1) (and (null (plist-get (wd-state p) :shadow)) (wd-style p)) wl--root-style))) (and ps (vector nil ps nil))))))
(defun wrs-restyle (n deep)
  "Style element N again, and what is in it if that comes to look different; DEEP: in any case."
  (let* ((old (wd-style n)) (c (and old (or (wd-built n) (wrs--under n)))))
    (cond
     ((null old))
     ;; not on show, or a tree within the tree: no trouble taken
     ((null c) (wrs-forget n))
     ((or (plist-get (wd-state n) :shadow) (and (eq (wd-tag n) 'slot) (aref c 2))) (wrs-forget n) (wrs-unbuild n))
     (t
      (let* ((wl-scope (aref c 2)) (new (funcall wl-style-function n nil (aref c 1))) (d (wrs-diff old new)) (boxes (aref c 0)))
        (cond
         ((= d 0) (setq new old))
         (t (setf (wd-style n) new)
            (let ((k (wd-first n))) (while k (when (eq (wd-type k) 1) (let ((kc (wd-built k))) (when (and kc (eq (aref kc 1) old)) (aset kc 1 new)))) (setq k (wd-next k))))
            (if (/= 0 (logand d 2)) (wrs-unbuild n)
              (setq wrs-repaint t)
              (dolist (b boxes) (wrs--patch b old new)))))
        (when (and boxes (wd-built n) (not (memq (wb-kind (car boxes)) '(replaced br))) (null (cdr boxes)))
          (unless (wrs--pseudos n (car boxes) new) (wrs-unbuild n)))
        (when (and (wd-ns n) (/= d 0)) (setf (wd-state n) (plist-put (wd-state n) :svg nil)))
        (when (or deep (/= d 0))   ; (a flex box's children are blocks, some say `inherit': they are asked too)
          (if (eq (wd-tag n) 'svg) (wrs-forget-inside n)
            (let ((k (wd-first n))) (while k (when (eq (wd-type k) 1) (wrs-restyle k deep)) (setq k (wd-next k)))))))))))
(defun wrs-forget-inside (n)
  "What is drawn in <svg> N looks different."
  (setf (wd-state n) (plist-put (wd-state n) :svg nil)) (setq wrs-repaint t)
  (let ((x (wd-follow n n))) (while x (when (eq (wd-type x) 1) (setf (wd-style x) nil)) (setq x (wd-follow x n)))))

(provide 'web-restyle)
;;; web-restyle.el ends here
