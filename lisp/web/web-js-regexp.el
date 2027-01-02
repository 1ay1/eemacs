;;; web-js-regexp.el --- JavaScript's regular expressions  -*- lexical-binding: t -*-

;;; A pattern is read into a tree (web-regexp-read.el).  Most are said as well by an Emacs regexp,
;;; which is matched in C++ (elispp's looks ahead and behind too); one that
;;; asks for what Emacs's can't say is matched here, by closures that backtrack.

(require 'cl-lib)
(require 'web-js)
(require 'web-regexp-read)

(cl-defstruct (wjs-rx (:constructor wjs-rx-make) (:copier nil)) source flags emacs match (groups 0) names fold multi syntax)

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
