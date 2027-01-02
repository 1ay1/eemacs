;;; web-regexp-read.el --- reading a regular expression  -*- lexical-binding: t -*-

;;; A pattern as JavaScript (and every editor) writes it, read into a tree, and
;;; the tree as an Emacs regexp.  The browser's engine has it from here, and so
;;; has the find bar (editor/eemacs-find-pattern.el).

(require 'cl-lib)
(require 'seq)
(define-error 'web-js-syntax "SyntaxError")

(defun wjs--escape-u (s i)
  "The character of \\u at I (past the u): (CHAR . END).  A pair of surrogates is one."
  (if (and (< i (length s)) (eq (aref s i) ?{))
      (let ((e (or (string-search "}" s i) (signal 'web-js-syntax (list "Invalid Unicode escape" i))))) (cons (string-to-number (substring s (1+ i) e) 16) (1+ e)))
    (unless (eq (string-match "[0-9a-fA-F]\\{4\\}" s i) i) (signal 'web-js-syntax (list "Invalid Unicode escape" i)))
    (let ((c (string-to-number (substring s i (+ i 4)) 16)))
      (if (and (<= #xd800 c #xdbff) (eq (string-match "\\\\u\\([dD][c-fC-F][0-9a-fA-F]\\{2\\}\\)" s (+ i 4)) (+ i 4)))
          (cons (+ #x10000 (ash (- c #xd800) 10) (- (string-to-number (match-string 1 s) 16) #xdc00)) (+ i 10))
        (cons c (+ i 4))))))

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
  "Tree X as an Emacs regexp; throws `no' when it can't be one.
Besides JavaScript's FLAGS, \"e\": for finding in a file (eemacs-find-pattern.el),
where a group said again keeps what it was, a letter of any language is one of a
word, and with \"l\" nothing goes over the end of a line that wasn't asked to."
  (let ((all (string-search "s" flags)) (multi (string-search "m" flags)) (editor (string-search "e" flags)) (line (string-search "l" flags)))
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
                     (when (and groups (not editor) (not (and (eq lo 0) (eq hi 1)))) (throw 'no nil))   ; (its groups are forgotten at each turn)
                     (let ((a (if (memq (car r) '(char set any group)) (go r) (concat "\\(?:" (go r) "\\)"))))
                       (when (and (not editor) (wrx--empty-p r)) (throw 'no nil))
                       (cond ((and (eq lo 0) (null hi)) (concat a (if greedy "*" "*?"))) ((and (eq lo 1) (null hi)) (concat a (if greedy "+" "+?"))) ((and (eq lo 0) (eq hi 1)) (concat a (if greedy "?" "??")))
                             ((or (not greedy) (> (or hi lo) 1000)) (throw 'no nil)) (t (format "%s\\{%d,%s\\}" a lo (or hi ""))))))
                    ((and '(wb) (guard editor)) "\\(?:\\(?<=[[:alnum:]_]\\)\\(?![[:alnum:]_]\\)\\|\\(?<![[:alnum:]_]\\)\\(?=[[:alnum:]_]\\)\\)")
                    ((and '(nwb) (guard editor)) "\\(?:\\(?<=[[:alnum:]_]\\)\\(?=[[:alnum:]_]\\)\\|\\(?<![[:alnum:]_]\\)\\(?![[:alnum:]_]\\)\\)")
                    ('(wb) "\\b") ('(nwb) "\\B")
                    ((and `(backref ,n) (guard (and editor (integerp n) (< n 10)))) (format "\\%d" n))
                    ;; (what is behind is found from the nearest place back, here from the left: the same but for what its groups hold)
                    ((and `(look ,ahead ,neg ,r) (guard (or editor ahead (not (wrx--loops-p r)))))
                     (concat (if ahead "\\(?" "\\(?<") (if neg "!" "=") (go r) "\\)"))
                    (_ (throw 'no nil))))
                (set (neg items)
                  (cond ((and editor (seq-find (lambda (i) (eq (car-safe i) 'not)) items))   ; [^\W_]: with what it isn't taken out of it
                         (let ((any (concat "\\(?:" (mapconcat (lambda (i) (if (eq (car-safe i) 'not) (set t (nth 1 i)) (set nil (list i)))) items "\\|") "\\)")))
                           (if neg (concat "\\(?!" any "\\)" (if line "." "\\(?:.\\|\n\\)")) any)))
                        ((and (null items) neg) "\\(?:.\\|\n\\)") ((null items) (throw 'no nil))
                        ((and (seq-find (lambda (i) (eq (car-safe i) 'not)) items) (not neg)
                              (seq-find (lambda (i) (and (eq (car-safe i) 'not) (cl-every (lambda (y) (member y items)) (nth 1 i)))) items)) "\\(?:.\\|\n\\)")   ; [\s\S]
                        ((seq-find (lambda (i) (memq (car-safe i) (if editor '(not in) '(not in prop)))) items) (throw 'no nil))
                        ((and (not neg) (null (cdr items)) (integerp (car items))) (regexp-quote (string (car items))))
                        (t (let (first ranges last)
                             (when (and neg line) (push "\n" ranges))
                             (dolist (i items)
                               (pcase i
                                 ((pred stringp) (push i ranges))
                                 (`(prop ,(and name (guard editor)))
                                  (push (pcase name ((or "L" "Letter" "Alphabetic" "Alpha") "[:alpha:]") ((or "Lu" "Uppercase") "[:upper:]") ((or "Ll" "Lowercase") "[:lower:]")
                                          ((or "N" "Nd" "Number") "0-9") ((or "P" "Punctuation") "[:punct:]") (_ (throw 'no nil)))
                                        ranges))
                                 (?\] (setq first "]")) (?- (setq last "-"))  (?^ (push "^" ranges))
                                 ((pred integerp) (push (string i) ranges))
                                 (`(,a . ,b) (when (or (memq a '(?\] ?-)) (memq b '(?\] ?-)) (eq a ?^)) (unless (= a b) (throw 'no nil))) (push (string a ?- b) ranges))))
                             (setq ranges (nreverse ranges))
                             (when (and (not neg) (not first) (equal (car ranges) "^")) (setq ranges (append (cdr ranges) (list "^"))) (when (and (null (cdr ranges)) (null last)) (throw 'no nil)))
                             (concat "[" (if neg "^" "") first (apply #'concat ranges) last "]"))))))
      (go x))))
(defun wrx--loops-p (x)
  "Is there in X a group, or something any number of times?"
  (pcase x (`(,(or 'seq 'alt) . ,l) (seq-some #'wrx--loops-p l)) (`(rep ,_ ,hi ,_ ,r ,_) (or (null hi) (wrx--loops-p r))) (`(look ,_ ,_ ,r) (wrx--loops-p r)) (`(,(or 'group 'backref) . ,_) t)))
(defun wrx--empty-p (x)
  "Can X match nothing?"
  (pcase x (`(seq . ,l) (cl-every #'wrx--empty-p l)) (`(alt . ,l) (seq-some #'wrx--empty-p l)) (`(group ,_ ,r) (wrx--empty-p r)) (`(rep ,lo ,_ ,_ ,r ,_) (or (eq lo 0) (wrx--empty-p r))) (`(,(or 'char 'any 'set) . ,_) nil) (_ t)))

(provide 'web-regexp-read)
;;; web-regexp-read.el ends here
