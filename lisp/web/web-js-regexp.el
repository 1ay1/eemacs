;;; web-js-regexp.el --- JavaScript's regular expressions  -*- lexical-binding: t -*-

;;; A pattern is read into a tree.  Most are said as well by an Emacs regexp,
;;; which is matched in C++; one that looks ahead or behind, or asks for what
;;; Emacs's can't say, is matched here, by closures that backtrack.

(require 'cl-lib)
(require 'web-js)

(cl-defstruct (wjs-rx (:constructor wjs-rx-make) (:copier nil)) source flags emacs match (groups 0) names fold multi syntax)

(defconst wjs--space '(?\s ?\t ?\n ?\r ?\v ?\f #xa0 #xfeff #x2028 #x2029 #x1680 (#x2000 . #x200a) #x202f #x205f #x3000))
(defconst wjs--word '((?a . ?z) (?A . ?Z) (?0 . ?9) ?_))

(defvar wrx--s) (defvar wrx--i) (defvar wrx--n) (defvar wrx--names) (defvar wrx--unicode)
(defun wrx--error (m) (signal 'web-js-syntax (list (format "Invalid regular expression: /%s/: %s" wrx--s m) 0)))
(defsubst wrx--peek () (and (< wrx--i (length wrx--s)) (aref wrx--s wrx--i)))
(defsubst wrx--at (text) (eq (string-search text wrx--s wrx--i) wrx--i))

(defun wrx--parse (source flags)
  "(TREE GROUPS NAMES) of pattern SOURCE."
  (let ((wrx--s source) (wrx--i 0) (wrx--n 0) (wrx--names nil) (wrx--unicode (string-match-p "[uv]" flags)))
    (let ((r (wrx--alternatives))) (when (< wrx--i (length source)) (wrx--error "Unmatched ')'")) (list r wrx--n (nreverse wrx--names)))))
(defun wrx--alternatives ()
  (let ((all (list (wrx--sequence)))) (while (eq (wrx--peek) ?|) (setq wrx--i (1+ wrx--i)) (push (wrx--sequence) all)) (if (cdr all) (cons 'alt (nreverse all)) (car all))))
(defun wrx--sequence ()
  (let (all c) (while (and (setq c (wrx--peek)) (not (memq c '(?| ?\))))) (push (wrx--quantified) all)) (if (and all (null (cdr all))) (car all) (cons 'seq (nreverse all)))))

(defun wrx--quantified ()
  (let* ((from wrx--n) (a (wrx--atom)) (c (wrx--peek)) q)
    (setq q (pcase c
              (?* (setq wrx--i (1+ wrx--i)) '(0 nil)) (?+ (setq wrx--i (1+ wrx--i)) '(1 nil)) (?? (setq wrx--i (1+ wrx--i)) '(0 1))
              (?{ (when (eq (string-match "{\\([0-9]+\\)\\(?:\\(,\\)\\([0-9]*\\)\\)?}" wrx--s wrx--i) wrx--i)
                    (setq wrx--i (match-end 0))
                    (let ((lo (string-to-number (match-string 1 wrx--s))) (hi (match-string 3 wrx--s))) (list lo (cond ((not (match-beginning 2)) lo) ((string-empty-p hi) nil) (t (string-to-number hi)))))))))
    (if (null q) a
      (let ((lazy (when (eq (wrx--peek) ??) (setq wrx--i (1+ wrx--i)) t))) (list 'rep (car q) (nth 1 q) (not lazy) a (and (> wrx--n from) (cons (1+ from) wrx--n)))))))

(defun wrx--atom ()
  (let ((c (aref wrx--s wrx--i)))
    (setq wrx--i (1+ wrx--i))
    (pcase c
      (?. '(any)) (?^ '(bol)) (?$ '(eol))
      (?\[ (wrx--set))
      (?\( (cond ((wrx--at "?:") (setq wrx--i (+ 2 wrx--i)) (wrx--close (wrx--alternatives)))
                 ((wrx--at "?=") (setq wrx--i (+ 2 wrx--i)) (list 'look t nil (wrx--close (wrx--alternatives))))
                 ((wrx--at "?!") (setq wrx--i (+ 2 wrx--i)) (list 'look t t (wrx--close (wrx--alternatives))))
                 ((wrx--at "?<=") (setq wrx--i (+ 3 wrx--i)) (list 'look nil nil (wrx--close (wrx--alternatives))))
                 ((wrx--at "?<!") (setq wrx--i (+ 3 wrx--i)) (list 'look nil t (wrx--close (wrx--alternatives))))
                 (t (let ((n (setq wrx--n (1+ wrx--n))))
                      (when (wrx--at "?<") (let ((e (or (string-search ">" wrx--s wrx--i) (wrx--error "Invalid group")))) (push (cons (substring wrx--s (+ 2 wrx--i) e) n) wrx--names) (setq wrx--i (1+ e))))
                      (when (wrx--at "?") (wrx--error "Invalid group"))
                      (list 'group n (wrx--close (wrx--alternatives)))))))
      (?\\ (wrx--escape))
      ((or ?* ?+ ??) (wrx--error "Nothing to repeat"))
      (_ (list 'char c)))))
(defun wrx--close (r) (unless (eq (wrx--peek) ?\)) (wrx--error "Unterminated group")) (setq wrx--i (1+ wrx--i)) r)

(defun wrx--class (c)
  "The set \\C stands for, or nil."
  (pcase c (?d (list 'set nil '((?0 . ?9)))) (?D (list 'set t '((?0 . ?9)))) (?w (list 'set nil wjs--word)) (?W (list 'set t wjs--word)) (?s (list 'set nil wjs--space)) (?S (list 'set t wjs--space))))

(defun wrx--escape (&optional in-set)
  "What the \\ before `wrx--i' says: a node."
  (let ((c (or (wrx--peek) (wrx--error "\\ at end of pattern"))))
    (setq wrx--i (1+ wrx--i))
    (or (wrx--class c)
        (pcase c
          (?b (if in-set '(char ?\b) '(wb))) (?B (if in-set '(char ?B) '(nwb)))
          (?n '(char ?\n)) (?r '(char ?\r)) (?t '(char ?\t)) (?v '(char ?\v)) (?f '(char ?\f)) 
          (?c (setq wrx--i (1+ wrx--i)) (list 'char (logand 31 (aref wrx--s (1- wrx--i)))))
          (?x (if (eq (string-match "[0-9a-fA-F]\\{2\\}" wrx--s wrx--i) wrx--i) (progn (setq wrx--i (+ 2 wrx--i)) (list 'char (string-to-number (match-string 0 wrx--s) 16))) '(char ?x)))
          (?u (condition-case nil (let ((r (wjs--escape-u wrx--s wrx--i))) (setq wrx--i (cdr r)) (list 'char (car r))) (web-js-syntax '(char ?u))))
          ((and (or ?p ?P) (guard (eq (wrx--peek) ?{)))
           (let* ((e (or (string-search "}" wrx--s wrx--i) (wrx--error "Invalid property name"))) (name (substring wrx--s (1+ wrx--i) e))) (setq wrx--i (1+ e)) (list 'set (eq c ?P) (list (list 'prop name)))))
          ((and ?k (guard (eq (wrx--peek) ?<))) (let ((e (string-search ">" wrx--s wrx--i))) (prog1 (list 'backref (substring wrx--s (1+ wrx--i) e)) (setq wrx--i (1+ e)))))
          ((guard (and (<= ?1 c ?9) (not in-set)))
           (string-match "[0-9]+" wrx--s (1- wrx--i))
           (setq wrx--i (match-end 0)) (list 'backref (string-to-number (match-string 0 wrx--s))))
          (?0 '(char 0))
          (_ (list 'char c))))))

(defun wrx--set ()
  (let ((neg (when (eq (wrx--peek) ?^) (setq wrx--i (1+ wrx--i)) t)) items c)
    (cl-flet ((one () (let ((c (or (wrx--peek) (wrx--error "Unterminated character class")))) (setq wrx--i (1+ wrx--i)) (if (eq c ?\\) (wrx--escape t) (list 'char c)))))
      (while (not (eq (setq c (or (wrx--peek) (wrx--error "Unterminated character class"))) ?\]))
        (let ((a (one)))
          (if (and (eq (wrx--peek) ?-) (eq (car a) 'char) (< (1+ wrx--i) (length wrx--s)) (not (eq (aref wrx--s (1+ wrx--i)) ?\])))
              (progn (setq wrx--i (1+ wrx--i))
                     (let ((b (one)))
                       (if (eq (car b) 'char) (progn (when (> (nth 1 a) (nth 1 b)) (wrx--error "Range out of order in character class")) (push (cons (nth 1 a) (nth 1 b)) items))
                         (push (nth 1 a) items) (push ?- items) (push (if (nth 1 b) (list 'not (nth 2 b)) (list 'in (nth 2 b))) items))))
            (if (eq (car a) 'char) (push (nth 1 a) items)
              (if (nth 1 a) (push (list 'not (nth 2 a)) items) (setq items (append (reverse (nth 2 a)) items))))))))
    (setq wrx--i (1+ wrx--i))
    (list 'set neg (nreverse items))))

;;; ── As an Emacs regexp ──────────────────────────────────────────────────

(defun wrx--emacs (x flags)
  "Tree X as an Emacs regexp; throws `no' when it can't be one."
  (let ((all (string-search "s" flags)) (multi (string-search "m" flags)))
    (cl-labels ((go (x)
                  (pcase x
                    (`(char ,c) (regexp-quote (string c)))
                    ('(any) (if all "\\(?:.\\|\n\\)" "[^\n\r\u2028\u2029]"))
                    ('(bol) (if multi "^" "\\`")) ('(eol) (if multi "$" "\\'"))
                    (`(set ,neg ,items) (set neg items))
                    (`(seq . ,l) (mapconcat #'go l ""))
                    (`(alt . ,l) (concat "\\(?:" (mapconcat #'go l "\\|") "\\)"))
                    (`(group ,_ ,r) (concat "\\(" (go r) "\\)"))
                    (`(rep ,lo ,hi ,greedy ,r ,groups)
                     (when (and groups (not (and (eq lo 0) (eq hi 1)))) (throw 'no nil))   ; (its groups are forgotten at each turn)
                     (let ((a (if (memq (car r) '(char set any group)) (go r) (concat "\\(?:" (go r) "\\)"))))
                       (when (wrx--empty-p r) (throw 'no nil))
                       (cond ((and (eq lo 0) (null hi)) (concat a (if greedy "*" "*?"))) ((and (eq lo 1) (null hi)) (concat a (if greedy "+" "+?"))) ((and (eq lo 0) (eq hi 1)) (concat a (if greedy "?" "??")))
                             ((or (not greedy) (> (or hi lo) 1000)) (throw 'no nil)) (t (format "%s\\{%d,%s\\}" a lo (or hi ""))))))
                    ('(wb) "\\b") ('(nwb) "\\B")
                    (_ (throw 'no nil))))
                (set (neg items)
                  (cond ((and (null items) neg) "\\(?:.\\|\n\\)") ((null items) (throw 'no nil))
                        ((and (seq-find (lambda (i) (eq (car-safe i) 'not)) items) (not neg)
                              (seq-find (lambda (i) (and (eq (car-safe i) 'not) (cl-every (lambda (y) (member y items)) (nth 1 i)))) items)) "\\(?:.\\|\n\\)")   ; [\s\S]
                        ((seq-find (lambda (i) (memq (car-safe i) '(not in prop))) items) (throw 'no nil))
                        ((and (not neg) (null (cdr items)) (integerp (car items))) (regexp-quote (string (car items))))
                        (t (let (first ranges last)
                             (dolist (i items)
                               (pcase i
                                 (?\] (setq first "]")) (?- (setq last "-"))  (?^ (push "^" ranges))
                                 ((pred integerp) (push (string i) ranges))
                                 (`(,a . ,b) (when (or (memq a '(?\] ?-)) (memq b '(?\] ?-)) (eq a ?^)) (unless (= a b) (throw 'no nil))) (push (string a ?- b) ranges))))
                             (setq ranges (nreverse ranges))
                             (when (and (not neg) (not first) (equal (car ranges) "^")) (setq ranges (append (cdr ranges) (list "^"))) (when (and (null (cdr ranges)) (null last)) (throw 'no nil)))
                             (concat "[" (if neg "^" "") first (apply #'concat ranges) last "]"))))))
      (go x))))
(defun wrx--empty-p (x)
  "Can X match nothing?"
  (pcase x (`(seq . ,l) (cl-every #'wrx--empty-p l)) (`(alt . ,l) (seq-some #'wrx--empty-p l)) (`(group ,_ ,r) (wrx--empty-p r)) (`(rep ,lo ,_ ,_ ,r ,_) (or (eq lo 0) (wrx--empty-p r))) (`(,(or 'char 'any 'set) . ,_) nil) (_ t)))

;;; ── Matched here ────────────────────────────────────────────────────────

(defvar wrx--str) (defvar wrx--caps) (defvar wrx--fold)
(defun wrx--in-set (c items)
  (let (r) (while (and items (not r)) (let ((i (pop items))) (setq r (cond ((integerp i) (= i c)) ((integerp (car i)) (<= (car i) c (cdr i))) ((eq (car i) 'not) (not (wrx--in-set c (nth 1 i)))) ((eq (car i) 'in) (wrx--in-set c (nth 1 i))) (t (wrx--property c (nth 1 i))))))) r))
(defun wrx--property (c name)
  (let ((g (symbol-name (or (get-char-code-property c 'general-category) 'Cn))))
    (pcase (replace-regexp-in-string "\\`\\(?:General_Category\\|gc\\)=" "" name)
      ((or "L" "Letter" "Alphabetic" "Alpha") (eq (aref g 0) ?L)) ((or "Lu" "Uppercase_Letter" "Uppercase") (equal g "Lu")) ((or "Ll" "Lowercase_Letter" "Lowercase") (equal g "Ll"))
      ((or "N" "Number") (eq (aref g 0) ?N)) ((or "P" "Punctuation") (eq (aref g 0) ?P)) ((or "S" "Symbol") (eq (aref g 0) ?S)) ((or "Z" "Separator") (eq (aref g 0) ?Z)) ((or "M" "Mark") (eq (aref g 0) ?M))
      ((or "Emoji" "Emoji_Presentation" "Extended_Pictographic") (or (<= #x1f300 c #x1faff) (<= #x2600 c #x27bf)))
      ((and n (pred (string-prefix-p "Script"))) (let ((s (aref char-script-table c))) (string-equal-ignore-case (symbol-name (or s 'none)) (cadr (split-string n "=")))))
      (n (equal g n)))))
(defsubst wrx--same-char (a b) (or (eq a b) (and wrx--fold (eq (downcase a) (downcase b)))))
(defsubst wrx--word-at (i) (and (>= i 0) (< i (length wrx--str)) (wrx--in-set (aref wrx--str i) wjs--word)))

(defun wrx--compile (x flags names k back)
  "X as a function of a place that calls K with the one after; BACK: it goes backwards."
  (let ((all (string-search "s" flags)) (multi (string-search "m" flags)))
    (cl-labels
        ((one (test) (if back (lambda (i) (and (> i 0) (funcall test (aref wrx--str (1- i))) (funcall k (1- i)))) (lambda (i) (and (< i (length wrx--str)) (funcall test (aref wrx--str i)) (funcall k (1+ i))))))
         (test-of (x) (pcase x
                        (`(char ,c) (lambda (d) (wrx--same-char c d)))
                        ('(any) (if all (lambda (_) t) (lambda (d) (not (memq d '(?\n ?\r #x2028 #x2029))))))
                        (`(set ,neg ,items) (lambda (d) (let ((in (or (wrx--in-set d items) (and wrx--fold (or (wrx--in-set (downcase d) items) (wrx--in-set (upcase d) items)))))) (if neg (not in) in)))))))
      (pcase x
        (`(,(or 'char 'any 'set) . ,_) (one (test-of x)))
        (`(seq . ,l) (dolist (y (if back l (reverse l))) (setq k (wrx--compile y flags names k back))) k)
        (`(alt . ,l) (let ((fs (mapcar (lambda (y) (wrx--compile y flags names k back)) l))) (lambda (i) (seq-some (lambda (f) (funcall f i)) fs))))
        (`(group ,n ,r)
         (let* ((from nil)
                (in (wrx--compile r flags names (lambda (j) (let ((old (aref wrx--caps n)) (start (car from))) (aset wrx--caps n (if back (cons j start) (cons start j))) (let ((s (pop from))) (or (funcall k j) (progn (push s from) (aset wrx--caps n old) nil))))) back)))
           (lambda (i) (push i from) (or (funcall in i) (progn (pop from) nil)))))
        (`(rep ,lo ,hi ,greedy ,r ,groups)
         (let ((test (test-of r)))
           (if test
               (lambda (i)   ; one character over and over: no closures a turn
                 (let ((n 0) (len (length wrx--str)) got)
                   (if greedy
                       (progn (while (and (or (null hi) (< n hi)) (if back (> (- i n) 0) (< (+ i n) len)) (funcall test (aref wrx--str (if back (- i n 1) (+ i n))))) (setq n (1+ n)))
                              (while (and (>= n lo) (not (setq got (funcall k (if back (- i n) (+ i n)))))) (setq n (1- n))) got)
                     (let ((go t))
                       (while go
                         (if (and (>= n lo) (setq got (funcall k (if back (- i n) (+ i n))))) (setq go nil)
                           (if (and (or (null hi) (< n hi)) (if back (> (- i n) 0) (< (+ i n) len)) (funcall test (aref wrx--str (if back (- i n 1) (+ i n))))) (setq n (1+ n)) (setq go nil))))
                       got))))
             (let* ((count 0) (start -1) body
                    (try (lambda (i)
                           (let ((n count) (s start))
                             (cl-flet ((more () (and (or (null hi) (< n hi)) (not (and (= i s) (>= n lo)))
                                                     (let ((saved (and groups (copy-sequence wrx--caps))))
                                                       (when groups (cl-loop for g from (car groups) to (cdr groups) do (aset wrx--caps g nil)))
                                                       (setq count (1+ n) start i)
                                                       (or (funcall body i) (progn (setq count n start s) (when saved (dotimes (g (length saved)) (aset wrx--caps g (aref saved g)))) nil)))))
                                       (done () (and (>= n lo) (progn (setq count 0 start -1) (or (funcall k i) (progn (setq count n start s) nil))))))
                               (if greedy (or (more) (done)) (or (done) (more))))))))
               (setq body (wrx--compile r flags names (lambda (j) (funcall try j)) back))
               (lambda (i) (let ((c count) (s start)) (setq count 0 start -1) (or (funcall try i) (progn (setq count c start s) nil))))))))
        ('(bol) (lambda (i) (and (or (= i 0) (and multi (memq (aref wrx--str (1- i)) '(?\n ?\r)))) (funcall k i))))
        ('(eol) (lambda (i) (and (or (= i (length wrx--str)) (and multi (memq (aref wrx--str i) '(?\n ?\r)))) (funcall k i))))
        ('(wb) (lambda (i) (and (not (eq (and (wrx--word-at (1- i)) t) (and (wrx--word-at i) t))) (funcall k i))))
        ('(nwb) (lambda (i) (and (eq (and (wrx--word-at (1- i)) t) (and (wrx--word-at i) t)) (funcall k i))))
        (`(backref ,n)
         (let ((n (if (stringp n) (or (cdr (assoc n names)) 0) n)))
           (lambda (i) (let ((c (and (< n (length wrx--caps)) (aref wrx--caps n))))
                         (if (null c) (funcall k i)
                           (let* ((s (substring wrx--str (car c) (cdr c))) (m (length s)) (from (if back (- i m) i)))
                             (and (>= from 0) (<= (+ from m) (length wrx--str)) (let ((o (substring wrx--str from (+ from m)))) (if wrx--fold (string= (downcase o) (downcase s)) (string= o s))) (funcall k (if back from (+ i m))))))))))
        (`(look ,ahead ,neg ,r)
         (let ((f (wrx--compile r flags names (lambda (_) t) (not ahead))))
           (if neg (lambda (i) (let ((saved (copy-sequence wrx--caps))) (if (funcall f i) (progn (dotimes (g (length saved)) (aset wrx--caps g (aref saved g))) nil) (funcall k i)))) (lambda (i) (and (funcall f i) (funcall k i))))))
        (_ (error "Regular expression: %S" x))))))

;;; ── The way in ──────────────────────────────────────────────────────────

(defvar wjs--rx-cache (make-hash-table :test 'equal))
(defun wjs-rx-of (source flags)
  (let ((key (cons source flags)))
    (or (gethash key wjs--rx-cache)
        (progn
          (when (or (string-match-p "[^dgimsuyv]" flags) (string-match-p "\\(.\\).*\\1" flags)) (signal 'web-js-syntax (list (format "Invalid flags supplied to RegExp constructor '%s'" flags) 0)))
          (pcase-let* ((`(,tree ,n ,names) (wrx--parse source flags)) (emacs (catch 'no (wrx--emacs tree flags)))
                       (rx (wjs-rx-make :source source :flags flags :groups n :names names :fold (and (string-search "i" flags) t) :syntax (and emacs (string-match-p "\\\\[bB]" source)))))
            (when emacs (condition-case nil (string-match emacs "") (error (setq emacs nil))))
            (if emacs (setf (wjs-rx-emacs rx) emacs)
              (setf (wjs-rx-match rx) (wrx--compile tree flags names (lambda (i) i) nil)))
            (when (> (hash-table-count wjs--rx-cache) 3000) (clrhash wjs--rx-cache))
            (puthash key rx wjs--rx-cache) rx)))))

(defvar wjs--rx-syntax (let ((s (make-syntax-table (standard-syntax-table)))) (map-char-table (lambda (_ _) nil) s) (modify-syntax-entry '(128 . #x3fffff) "." s) (dotimes (c 128) (modify-syntax-entry c (if (or (<= ?a c ?z) (<= ?A c ?Z) (<= ?0 c ?9) (= c ?_)) "w" ".") s)) s))

(defun wjs-rx-exec (rx str start &optional sticky)
  "Match RX in STR from START: a vector of (BEG . END) by group, or nil."
  (let ((n (wjs-rx-groups rx)) (inhibit-changing-match-data nil))
    (if (wjs-rx-emacs rx)
        (save-match-data
          (let* ((case-fold-search (wjs-rx-fold rx))
                 (at (if (wjs-rx-syntax rx) (with-syntax-table wjs--rx-syntax (string-match (wjs-rx-emacs rx) str start)) (string-match (wjs-rx-emacs rx) str start))))
            (when (and at (or (not sticky) (= at start)))
              (let ((v (make-vector (1+ n) nil))) (dotimes (i (1+ n)) (when (match-beginning i) (aset v i (cons (match-beginning i) (match-end i))))) v))))
      (let ((wrx--str str) (wrx--caps (make-vector (1+ n) nil)) (wrx--fold (wjs-rx-fold rx)) (i start) (len (length str)) (max-lisp-eval-depth 30000) e)
        (while (and (<= i len) (not (setq e (funcall (wjs-rx-match rx) i))) (not sticky)) (setq i (1+ i)) (fillarray wrx--caps nil))
        (when e (aset wrx--caps 0 (cons i e)) wrx--caps)))))

(provide 'web-js-regexp)
;;; web-js-regexp.el ends here
