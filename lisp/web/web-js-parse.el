;;; web-js-parse.el --- JavaScript's text as a tree  -*- lexical-binding: t -*-

;;; ECMAScript, scripts and modules, into lists: (binary + A B), (call F ARGS),
;;; (if TEST THEN ELSE)...  web-js-compile.el makes Lisp of them.
;;;
;;; One token is read at a time, so what a `/' or a `}' is (a division or a
;;; regular expression, a block's end or a template's) is known by who asks.
;;; What could be an arrow function's parameters is read as an expression and
;;; turned into patterns when the `=>' comes: nothing is ever read twice.

(require 'cl-lib)
(require 'seq)
(when (fboundp 'eemacs--seq-install) (eemacs--seq-install))   ; seq.el's searches without a throw each

(define-error 'web-js-syntax "SyntaxError")

(defvar wjs--s "" "The text.")
(defvar wjs--n 0 "Its length.")
(defvar wjs--pos 0 "Where the token after this one starts to be looked for.")
(defvar wjs--tk nil "This token's kind: id, num, bigint, str, tmpl, punc, priv or eof.")
(defvar wjs--tv nil "Its value: a symbol for id and punc.")
(defvar wjs--ts 0 "Where it starts.")
(defvar wjs--nl nil "Non-nil if a line ended before it.")
(defvar wjs--esc nil "Non-nil if it is a name written with escapes: never a keyword.")
(defvar wjs--last 0 "Where the token before it ended.")
(defvar wjs--noin nil "Non-nil in a `for' head: `in' isn't an operator.")
(defvar wjs--gen nil)
(defvar wjs--async nil)
(defvar wjs--arrow nil "The arrow function just read: nothing can be applied to it.")

(defun wjs--error (fmt &rest args)
  (signal 'web-js-syntax (list (apply #'format fmt args) wjs--ts)))

;;; ── Tokens ──────────────────────────────────────────────────────────────

(defconst wjs--single
  (let ((v (make-vector 128 nil))) (dolist (c '(?\( ?\) ?{ ?} ?\[ ?\] ?\; ?, ?~ ?: ?@) v) (aset v c (intern (string c)))))
  "The characters that are a token whatever follows.")
(defconst wjs--puncs
  (let ((h (make-hash-table :test 'equal)))
    (dolist (p '(">>>=" "..." "===" "!==" "**=" "<<=" ">>=" ">>>" "&&=" "||=" "??=" "=>" "==" "!=" "<=" ">=" "&&" "||" "??" "?." "++" "--"
                 "+=" "-=" "*=" "/=" "%=" "&=" "|=" "^=" "<<" ">>" "**" "+" "-" "*" "/" "%" "&" "|" "^" "!" "<" ">" "=" "?" ".") h)
      (puthash p (intern p) h))))

(defsubst wjs--name-char-p (c)
  (or (and (>= c ?a) (<= c ?z)) (and (>= c ?A) (<= c ?Z)) (and (>= c ?0) (<= c ?9)) (eq c ?_) (eq c ?$)
      (and (> c 127) (not (memq c '(#x2028 #x2029 #xa0 #xfeff #x3000))) (or (memq c '(#x200c #x200d)) (memq (get-char-code-property c 'general-category) '(Lu Ll Lt Lm Lo Nl Mn Mc Nd Pc))))))

(defun wjs--skip ()
  "Past white space and comments."
  (let ((s wjs--s) (n wjs--n) (i wjs--pos) (go t) c)
    (while (and go (< i n))
      (setq c (aref s i))
      (cond
       ((or (eq c ?\s) (eq c ?\t)) (setq i (1+ i)))
       ((or (eq c ?\n) (eq c ?\r) (eq c #x2028) (eq c #x2029)) (setq i (1+ i) wjs--nl t))
       ((and (eq c ?/) (< (1+ i) n) (eq (aref s (1+ i)) ?/)) (setq i (or (string-search "\n" s i) n)))
       ((and (eq c ?/) (< (1+ i) n) (eq (aref s (1+ i)) ?*))
        (let ((e (or (string-search "*/" s (+ i 2)) (wjs--error "A comment isn't closed"))))
          (when (let ((l (string-search "\n" s i))) (and l (< l e))) (setq wjs--nl t))
          (setq i (+ e 2))))
       ((and (eq c ?<) (< (+ i 3) n) (eq (aref s (1+ i)) ?!) (eq (aref s (+ i 2)) ?-) (eq (aref s (+ i 3)) ?-)) (setq i (or (string-search "\n" s i) n)))
       ((and (eq c ?-) wjs--nl (< (+ i 2) n) (eq (aref s (1+ i)) ?-) (eq (aref s (+ i 2)) ?>)) (setq i (or (string-search "\n" s i) n)))
       ((and (eq c ?#) (= i 0) (< 1 n) (eq (aref s 1) ?!)) (setq i (or (string-search "\n" s i) n)))
       ((memq c '(?\v ?\f #xa0 #xfeff #x3000)) (setq i (1+ i)))
       ((and (> c #x1fff) (eq (get-char-code-property c 'general-category) 'Zs)) (setq i (1+ i)))
       (t (setq go nil))))
    (setq wjs--pos i)))

(defun wjs--next ()
  "Read the next token."
  (setq wjs--last wjs--pos wjs--nl nil wjs--esc nil)
  (wjs--skip)
  (setq wjs--ts wjs--pos)
  (if (>= wjs--pos wjs--n) (setq wjs--tk 'eof wjs--tv nil)
    (let* ((s wjs--s) (i wjs--pos) (c (aref s i)) one)
      (cond
       ((and (< c 128) (setq one (aref wjs--single c))) (setq wjs--tk 'punc wjs--tv one wjs--pos (1+ i)))
       ((or (and (>= c ?0) (<= c ?9)) (and (eq c ?.) (< (1+ i) wjs--n) (<= ?0 (aref s (1+ i)) ?9))) (wjs--number))
       ((or (eq c ?\") (eq c ?\')) (wjs--string c))
       ((eq c ?`) (setq wjs--tk 'tmpl wjs--tv nil wjs--pos (1+ i)))
       ((or (eq c ?\\) (wjs--name-char-p c)) (setq wjs--tk 'id wjs--tv (wjs--name)))
       ((eq c ?#) (setq wjs--pos (1+ i) wjs--tv (wjs--name) wjs--tk 'priv))
       (t (let ((l (min 4 (- wjs--n i))) p)
            (while (and (> l 0) (not (setq p (gethash (substring s i (+ i l)) wjs--puncs)))) (setq l (1- l)))
            (unless p (wjs--error "Unexpected character %c" c))
            ;; a?.5:1 is a condition
            (when (and (eq p '\?.) (< (+ i 2) wjs--n) (<= ?0 (aref s (+ i 2)) ?9)) (setq p '\? l 1))
            (setq wjs--tk 'punc wjs--tv p wjs--pos (+ i l))))))))

(defun wjs--name ()
  "The name at `wjs--pos', as a symbol."
  (let ((s wjs--s) (n wjs--n) (i wjs--pos) (from wjs--pos) (parts nil))
    (while (and (< i n)
                (let ((c (aref s i)))
                  (cond ((wjs--name-char-p c) (setq i (1+ i)))
                        ((and (eq c ?\\) (< (1+ i) n) (eq (aref s (1+ i)) ?u))
                         (push (substring s from i) parts)
                         (let ((r (wjs--escape-u s (+ i 2)))) (push (string (car r)) parts) (setq i (cdr r) from i wjs--esc t)))))))
    (when (and (= i wjs--pos)) (wjs--error "A name was expected"))
    (setq wjs--pos i)
    (intern (if parts (apply #'concat (nreverse (cons (substring s from i) parts))) (substring s from i)))))

(defun wjs--escape-u (s i)
  "The character of \\u at I (past the u): (CHAR . END).  A pair of surrogates is one."
  (if (and (< i (length s)) (eq (aref s i) ?{))
      (let ((e (or (string-search "}" s i) (wjs--error "Invalid Unicode escape")))) (cons (string-to-number (substring s (1+ i) e) 16) (1+ e)))
    (unless (eq (string-match "[0-9a-fA-F]\\{4\\}" s i) i) (wjs--error "Invalid Unicode escape"))
    (let ((c (string-to-number (substring s i (+ i 4)) 16)))
      (if (and (<= #xd800 c #xdbff) (eq (string-match "\\\\u\\([dD][c-fC-F][0-9a-fA-F]\\{2\\}\\)" s (+ i 4)) (+ i 4)))
          (cons (+ #x10000 (ash (- c #xd800) 10) (- (string-to-number (match-string 1 s) 16) #xdc00)) (+ i 10))
        (cons c (+ i 4))))))

(defun wjs-integral (x)
  "Number X as JavaScript's numbers are kept: whole ones as integers (but -0.0)."
  (if (and (floatp x) (= x (ftruncate x)) (< (abs x) 9007199254740992.0) (not (and (= x 0.0) (< (copysign 1.0 x) 0)))) (truncate x) x))

(defun wjs--number ()
  (let ((s wjs--s) (i wjs--pos) (case-fold-search nil))
    (cond
     ((and (eq (aref s i) ?0) (< (1+ i) (length s)) (memq (aref s (1+ i)) '(?x ?X ?b ?B ?o ?O)) (eq (string-match "0[xX]\\([0-9a-fA-F_]+\\)\\|0[bB]\\([01_]+\\)\\|0[oO]\\([0-7_]+\\)" s i) i))
      (let* ((e (match-end 0))
             (v (cond ((match-string 1 s) (string-to-number (string-replace "_" "" (match-string 1 s)) 16))
                      ((match-string 2 s) (string-to-number (string-replace "_" "" (match-string 2 s)) 2))
                      (t (string-to-number (string-replace "_" "" (match-string 3 s)) 8)))))
        (setq wjs--pos e)
        (if (and (< e wjs--n) (eq (aref s e) ?n)) (setq wjs--pos (1+ e) wjs--tk 'bigint wjs--tv v)
          (setq wjs--tk 'num wjs--tv (if (> v 9007199254740992) (float v) v)))))
     (t
      (string-match "\\([0-9][0-9_]*\\)?\\(\\.[0-9_]*\\)?\\([eE][-+]?[0-9]+\\)?" s i)
      (let ((e (match-end 0)) (whole (not (or (match-beginning 2) (match-beginning 3)))) (text (string-replace "_" "" (match-string 0 s))))
        (setq wjs--pos e)
        (if (and whole (< e wjs--n) (eq (aref s e) ?n)) (setq wjs--pos (1+ e) wjs--tk 'bigint wjs--tv (string-to-number text))
          (setq wjs--tk 'num
                wjs--tv (cond ((and whole (> (length text) 1) (string-match-p "\\`0[0-7]+\\'" text)) (string-to-number text 8))
                              ((and whole (< (length text) 16)) (string-to-number text))
                              (whole (wjs-integral (float (string-to-number text))))
                              (t (wjs-integral (float (string-to-number (if (string-suffix-p "." text) (concat text "0") (string-replace ".e" ".0e" (downcase text))))))))))))) 
    (when (and (< wjs--pos wjs--n) (wjs--name-char-p (aref s wjs--pos))) (wjs--error "Invalid number"))))

(defun wjs--string (q)
  (let* ((s wjs--s) (n wjs--n) (from (1+ wjs--pos)) (i from) (plain t) c)
    (while (and (< i n) (not (eq (setq c (aref s i)) q)))
      (cond ((eq c ?\\) (setq plain nil i (+ i 2)))
            ((eq c ?\n) (wjs--error "A string isn't closed"))
            (t (setq i (1+ i)))))
    (when (>= i n) (wjs--error "A string isn't closed"))
    (setq wjs--pos (1+ i) wjs--tk 'str wjs--tv (let ((v (substring s from i))) (if plain v (wjs--unescape v))))))

(defun wjs--unescape (s)
  "S with its backslashes meant."
  (let ((i 0) (n (length s)) (from 0) out b)
    (while (and (< i n) (setq b (string-search "\\" s i)))
      (push (substring s from b) out)
      (let ((c (if (< (1+ b) n) (aref s (1+ b)) ?\\)))
        (setq i (+ b 2))
        (pcase c
          (?n (push "\n" out)) (?t (push "\t" out)) (?r (push "\r" out)) (?b (push "\b" out)) (?f (push "\f" out)) (?v (push "\v" out))
          (?u (let ((r (wjs--escape-u s i))) (push (string (car r)) out) (setq i (cdr r))))
          (?x (push (string (string-to-number (substring s i (+ i 2)) 16)) out) (setq i (+ i 2)))
          (?\r (when (and (< i n) (eq (aref s i) ?\n)) (setq i (1+ i))))
          ((or ?\n #x2028 #x2029))
          ((guard (<= ?0 c ?7))
           (string-match "[0-3][0-7]\\{0,2\\}\\|[0-7]\\{1,2\\}" s (1- i))
           (push (string (string-to-number (match-string 0 s) 8)) out) (setq i (match-end 0)))
          (_ (push (string c) out)))
        (setq from (min i n))))
    (push (substring s from) out)
    (apply #'concat (nreverse out))))

;;; ── Asking about the token ──────────────────────────────────────────────

(defsubst wjs--p (sym) "Is this token the punctuator SYM?" (and (eq wjs--tv sym) (eq wjs--tk 'punc)))
(defsubst wjs--w (sym) "Is it the word SYM?" (and (eq wjs--tv sym) (eq wjs--tk 'id) (not wjs--esc)))
(defun wjs--eat (sym) (when (wjs--p sym) (wjs--next) t))
(defun wjs--eat-w (sym) (when (wjs--w sym) (wjs--next) t))
(defun wjs--need (sym)
  (if (wjs--p sym) (wjs--next)
    (if (eq wjs--tk 'eof) (wjs--error "Unexpected end of input") (wjs--error "Unexpected token %s, %s was expected" (or wjs--tv wjs--tk) sym))))
(defun wjs--peek ()
  "The token after this one: (KIND VALUE NEWLINE-BEFORE)."
  (let ((wjs--pos wjs--pos) (wjs--tk nil) (wjs--tv nil) (wjs--ts 0) (wjs--nl nil) (wjs--esc nil) (wjs--last 0))
    (condition-case nil (progn (wjs--next) (list wjs--tk wjs--tv wjs--nl)) (web-js-syntax (list 'punc nil nil)))))
(defun wjs--semicolon ()
  "A statement's end: written, or there where a line, a block or the text ends."
  (cond ((wjs--p '\;) (wjs--next))
        ((or wjs--nl (eq wjs--tk 'eof) (wjs--p '})))
        (t (wjs--error "Unexpected %s" (or wjs--tv wjs--tk)))))

(defconst wjs--reserved
  (let ((h (make-hash-table :test 'eq)))
    (dolist (w '(break case catch class const continue debugger default delete do else enum export extends false finally for function if import in
                 instanceof new null return super switch this throw true try typeof var void while with) h)
      (puthash w t h))))

(defun wjs--ident ()
  "A name being bound or used."
  (unless (and (eq wjs--tk 'id) (or wjs--esc (not (gethash wjs--tv wjs--reserved)))) (wjs--error "Unexpected %s, a name was expected" (or wjs--tv wjs--tk)))
  (prog1 wjs--tv (wjs--next)))

;;; ── Expressions ─────────────────────────────────────────────────────────

(defun wjs--expression ()
  (let ((e (wjs--assign)))
    (if (not (wjs--p '\,)) e
      (let ((all (list e))) (while (wjs--eat '\,) (push (wjs--assign) all)) (cons 'seq (nreverse all))))))

(defconst wjs--assign-ops '(= += -= *= /= %= **= <<= >>= >>>= &= |= ^= &&= ||= \?\?=))

(defun wjs--assign ()
  (cond
   ((and wjs--gen (wjs--w 'yield)) (wjs--yield))
   (t
    (setq wjs--arrow nil)
    (let ((left (wjs--conditional)))
      (if (and (eq wjs--tk 'punc) (memq wjs--tv wjs--assign-ops) (not (and wjs--arrow (eq left wjs--arrow))))
          (let ((op wjs--tv))
            (setq left (if (eq op '=) (wjs--pattern left)
                         (if (memq (car-safe left) '(id member private)) left (wjs--error "Invalid left-hand side in assignment"))))
            (wjs--next)
            (list 'assign op left (wjs--assign)))
        left)))))

(defun wjs--yield ()
  (wjs--next)
  (cond ((and (not wjs--nl) (wjs--eat '*)) (list 'yield (wjs--assign) t))
        ((or wjs--nl (eq wjs--tk 'eof) (and (eq wjs--tk 'punc) (memq wjs--tv '(\) \] } \, \; :))) (wjs--w 'in) (wjs--w 'of)) (list 'yield nil nil))
        (t (list 'yield (wjs--assign) nil))))

(defun wjs--conditional ()
  (let ((c (wjs--binary 0)))
    (if (or (not (wjs--p '\?)) (and wjs--arrow (eq c wjs--arrow))) c
      (wjs--next)
      (let ((a (let ((wjs--noin nil)) (wjs--assign)))) (wjs--need ':) (list 'cond c a (wjs--assign))))))

(defun wjs--precedence ()
  (cond ((eq wjs--tk 'punc)
         (pcase wjs--tv ('\?\? 1) ('|| 2) ('&& 3) ('| 4) ('^ 5) ('& 6) ((or '== '!= '=== '!==) 7) ((or '< '> '<= '>=) 8) ((or '<< '>> '>>>) 9)
                ((or '+ '-) 10) ((or '* '/ '%) 11) ('** 12)))
        ((wjs--w 'instanceof) 8)
        ((and (wjs--w 'in) (not wjs--noin)) 8)))

(defun wjs--binary (min)
  (let ((left (if (eq wjs--tk 'priv)   ; #x in obj
                  (let ((n wjs--tv)) (wjs--next) (unless (wjs--w 'in) (wjs--error "Unexpected private name")) (list 'privname n))
                (wjs--unary)))
        p)
    (while (and (not (and wjs--arrow (eq left wjs--arrow))) (setq p (wjs--precedence)) (> p min))
      (let ((op wjs--tv))
        (wjs--next)
        (let ((right (wjs--binary (if (eq op '**) (1- p) p))))
          (setq left (cond ((memq op '(&& || \?\?)) (list 'logical op left right))
                           ((eq (car left) 'privname) (list 'hasprivate (nth 1 left) right))
                           (t (list 'binary op left right)))))))
    left))

(defun wjs--unary ()
  (cond
   ((and (eq wjs--tk 'punc) (memq wjs--tv '(! ~ + - ++ --)))
    (let ((op wjs--tv))
      (wjs--next)
      (let ((e (wjs--unary)))
        (cond ((memq op '(++ --)) (list 'update op t e))
              ((and (eq op '-) (eq (car e) 'num) (not (eql (nth 1 e) 0))) (list 'num (- (nth 1 e))))
              (t (list 'unary op e))))))
   ((and (eq wjs--tk 'id) (not wjs--esc) (memq wjs--tv '(typeof void delete)))
    (let ((op wjs--tv)) (wjs--next) (list 'unary op (wjs--unary))))
   ((and wjs--async (wjs--w 'await)) (wjs--next) (list 'await (wjs--unary)))
   (t
    (let ((e (wjs--postfix (wjs--primary) t)))
      (if (and (eq wjs--tk 'punc) (memq wjs--tv '(++ --)) (not wjs--nl) (memq (car e) '(id member private)))
          (let ((op wjs--tv)) (wjs--next) (list 'update op nil e))
        e)))))

(defun wjs--arguments ()
  "(A, ...B), past the bracket that opens it."
  (let ((wjs--noin nil) args)
    (while (not (wjs--p '\)))
      (push (if (wjs--eat '...) (list 'spread (wjs--assign)) (wjs--assign)) args)
      (unless (wjs--p '\)) (wjs--need '\,)))
    (wjs--next)
    (setq wjs--arrow nil)
    (nreverse args)))

(defun wjs--postfix (e calls)
  "What is applied to E: its members, and with CALLS calls of it."
  (if (and wjs--arrow (eq e wjs--arrow)) e
    (let ((go t) chain)
      (while go
        (cond
         ((eq wjs--tk 'tmpl) (setq e (cons 'tagged (cons e (cdr (wjs--template))))))
         ((not (eq wjs--tk 'punc)) (setq go nil))
         ((eq wjs--tv '\.)
          (wjs--next)
          (setq e (if (eq wjs--tk 'priv) (list 'private e wjs--tv nil)
                    (unless (eq wjs--tk 'id) (wjs--error "Unexpected %s after `.'" (or wjs--tv wjs--tk)))
                    (list 'member e (list 'str (symbol-name wjs--tv)) nil)))
          (wjs--next))
         ((eq wjs--tv '\[)
          (wjs--next)
          (let ((k (let ((wjs--noin nil)) (wjs--expression)))) (wjs--need '\]) (setq wjs--arrow nil e (list 'member e k nil))))
         ((and calls (eq wjs--tv '\()) (wjs--next) (setq e (list 'call e (wjs--arguments) nil)))
         ((and calls (eq wjs--tv '\?.))
          (setq chain t)
          (wjs--next)
          (cond ((wjs--p '\() (wjs--next) (setq e (list 'call e (wjs--arguments) t)))
                ((wjs--p '\[) (wjs--next) (let ((k (let ((wjs--noin nil)) (wjs--expression)))) (wjs--need '\]) (setq e (list 'member e k t))))
                ((eq wjs--tk 'priv) (setq e (list 'private e wjs--tv t)) (wjs--next))
                (t (unless (eq wjs--tk 'id) (wjs--error "Unexpected token after `?.'"))
                   (setq e (list 'member e (list 'str (symbol-name wjs--tv)) t)) (wjs--next))))
         (t (setq go nil))))
      (if chain (list 'chain e) e))))

(defun wjs--template ()
  "The template whose ` was this token: (tmpl COOKED RAW EXPRESSIONS)."
  (let ((s wjs--s) (n wjs--n) cooked raw exprs (go t))
    (while go
      (let* ((from wjs--pos) (i from) (end nil))
        (while (not end)
          (when (>= i n) (wjs--error "A template isn't closed"))
          (let ((c (aref s i)))
            (cond ((eq c ?\\) (setq i (+ i 2)))
                  ((eq c ?`) (setq end 'close))
                  ((and (eq c ?$) (< (1+ i) n) (eq (aref s (1+ i)) ?{)) (setq end 'expr))
                  (t (setq i (1+ i))))))
        (let ((r (string-replace "\r\n" "\n" (substring s from i))))
          (push r raw)
          (push (if (string-search "\\" r) (condition-case nil (wjs--unescape r) (error nil)) r) cooked))
        (if (eq end 'close) (setq wjs--pos (1+ i) go nil)
          (setq wjs--pos (+ i 2))
          (wjs--next)
          (push (let ((wjs--noin nil)) (wjs--expression)) exprs)
          (unless (wjs--p '}) (wjs--error "A template's ${ isn't closed")))))   ; (its text goes on right after)
    (wjs--next)
    (setq wjs--arrow nil)
    (list 'tmpl (nreverse cooked) (nreverse raw) (nreverse exprs))))

(defun wjs--regexp ()
  "The regular expression that starts at this token."
  (let* ((s wjs--s) (n wjs--n) (from (1+ wjs--ts)) (i from) class c)
    (while (progn (when (>= i n) (wjs--error "A regular expression isn't closed"))
                  (setq c (aref s i))
                  (or class (not (eq c ?/))))
      (cond ((eq c ?\\) (setq i (1+ i))) ((eq c ?\[) (setq class t)) ((eq c ?\]) (setq class nil)) ((eq c ?\n) (wjs--error "A regular expression isn't closed")))
      (setq i (1+ i)))
    (let ((e (1+ i)))
      (while (and (< e n) (wjs--name-char-p (aref s e))) (setq e (1+ e)))
      (setq wjs--pos e)
      (wjs--next)
      (list 'regex (substring s from i) (substring s (1+ i) e)))))

(defun wjs--primary ()
  (pcase wjs--tk
    ('num (prog1 (list 'num wjs--tv) (wjs--next)))
    ('str (prog1 (list 'str wjs--tv) (wjs--next)))
    ('bigint (prog1 (list 'bigint wjs--tv) (wjs--next)))
    ('tmpl (wjs--template))
    ('punc
     (pcase wjs--tv
       ('\( (wjs--paren nil))
       ('\[ (wjs--array))
       ('{ (wjs--object))
       ((or '/ '/=) (wjs--regexp))
       ('@ (while (wjs--eat '@) (wjs--postfix (wjs--primary) t)) (wjs--class))
       (_ (wjs--error "Unexpected token %s" wjs--tv))))
    ('id
     (if (and (not wjs--esc) (gethash wjs--tv wjs--reserved))
         (pcase wjs--tv
           ('function (wjs--function nil))
           ('this (wjs--next) (list 'this))
           ('null (wjs--next) (list 'null))
           ('true (wjs--next) (list 'true))
           ('false (wjs--next) (list 'false))
           ('class (wjs--class))
           ('new (wjs--new))
           ('super (wjs--next) (list 'super))
           ('import (wjs--next)
                    (if (wjs--eat '\.) (progn (wjs--next) (list 'importmeta))
                      (wjs--need '\() (list 'importcall (car (wjs--arguments)))))
           (_ (wjs--error "Unexpected word %s" wjs--tv)))
       (let ((name wjs--tv) (start wjs--ts))
         (if (and (eq name 'async) (not wjs--esc))
             (let ((after (wjs--peek)))
               (cond ((nth 2 after) (wjs--next) (wjs--after-name name start))
                     ((equal (seq-take after 2) '(id function)) (wjs--next) (wjs--function t start))
                     ((and (eq (car after) 'id) (not (gethash (nth 1 after) wjs--reserved)))   ; async x => ...
                      (wjs--next)
                      (let ((p (list 'id (wjs--ident)))) (if (wjs--p '=>) (wjs--arrow-function (list p) t start) (wjs--error "Unexpected name"))))
                     ((equal (seq-take after 2) '(punc \()) (wjs--next) (wjs--paren start))
                     (t (wjs--next) (wjs--after-name name start))))
           (wjs--next)
           (wjs--after-name name start)))))
    ('eof (wjs--error "Unexpected end of input"))
    (_ (wjs--error "Unexpected %s" wjs--tk))))

(defun wjs--after-name (name start)
  (if (and (wjs--p '=>) (not wjs--nl)) (wjs--arrow-function (list (list 'id name)) nil start) (list 'id name)))

(defun wjs--paren (async)
  "( ... ): an expression in brackets, or an arrow function's parameters.
ASYNC, where the word `async' before it started: a call of it, or its arrow function."
  (let ((start (or async wjs--ts)) (wjs--noin nil) items rest trailing)
    (wjs--next)
    (while (not (wjs--p '\)))
      (setq trailing nil)
      (if (wjs--eat '...) (push (list 'spread (wjs--assign)) items) (push (wjs--assign) items))
      (when (eq (car-safe (car items)) 'spread) (setq rest t))
      (unless (wjs--p '\)) (wjs--need '\,) (setq trailing t)))
    (wjs--next)
    (setq items (nreverse items) wjs--arrow nil)
    (cond ((and (wjs--p '=>) (not wjs--nl))
           (wjs--arrow-function (mapcar (lambda (e) (if (eq (car e) 'spread) (list 'prest (wjs--pattern (nth 1 e))) (wjs--pattern e))) items) (and async t) start))
          (async (list 'call '(id async) items nil))
          ((or (null items) rest trailing) (wjs--error "Unexpected token )"))
          ((cdr items) (cons 'seq items))
          (t (car items)))))

(defun wjs--arrow-function (params async start)
  (wjs--next)   ; =>
  (let* ((wjs--async async) (wjs--gen nil)
         (body (if (wjs--p '{) (let ((wjs--noin nil)) (wjs--body)) (list (list 'return (wjs--assign))))))
    (setq wjs--arrow (list 'func nil params body (list :arrow t :async async :beg start :end wjs--last)))))

(defun wjs--body ()
  "{ statements }: a function's."
  (wjs--need '{)
  (let (all) (while (not (wjs--p '})) (push (wjs--statement) all)) (wjs--next) (nreverse all)))

(defun wjs--params ()
  (wjs--need '\()
  (let (all)
    (while (not (wjs--p '\)))
      (push (if (wjs--eat '...) (list 'prest (wjs--binding)) (wjs--binding-default)) all)
      (unless (wjs--p '\)) (wjs--need '\,)))
    (wjs--next)
    (nreverse all)))

(defun wjs--function (async &optional start declared)
  "A function at the word `function'."
  (let ((start (or start wjs--ts)) (gen nil) name)
    (wjs--next)
    (setq gen (wjs--eat '*))
    (when (eq wjs--tk 'id) (setq name wjs--tv) (wjs--next))
    (when (and declared (null name) (not (eq declared 'default))) (wjs--error "A function's name was expected"))
    (wjs--function-rest name async gen start nil)))

(defun wjs--function-rest (name async gen start props)
  (let* ((wjs--async async) (wjs--gen gen) (wjs--noin nil) (params (wjs--params)) (body (wjs--body)))
    (setq wjs--arrow nil)
    (list 'func name params body (append props (list :async async :gen gen :beg start :end wjs--last)))))

(defun wjs--array ()
  (wjs--next)
  (let ((wjs--noin nil) all)
    (while (not (wjs--p '\]))
      (if (wjs--p '\,) (progn (wjs--next) (push nil all))
        (push (if (wjs--eat '...) (list 'spread (wjs--assign)) (wjs--assign)) all)
        (unless (wjs--p '\]) (wjs--need '\,))))
    (wjs--next)
    (setq wjs--arrow nil)
    (list 'array (nreverse all))))

(defun wjs--key ()
  "A property's name: (str NAME), or what is computed for it."
  (pcase wjs--tk
    ('id (prog1 (list 'str (symbol-name wjs--tv)) (wjs--next)))
    ('str (prog1 (list 'str wjs--tv) (wjs--next)))
    ((or 'num 'bigint) (prog1 (list 'num wjs--tv) (wjs--next)))
    ('priv (prog1 (list 'privname wjs--tv) (wjs--next)))
    (_ (wjs--need '\[) (let ((e (let ((wjs--noin nil)) (wjs--assign)))) (wjs--need '\]) (setq wjs--arrow nil) (list 'computed e)))))

(defun wjs--key-next-p ()
  "Does a property's name follow this word (so that it was `get', `static'...)?"
  (let ((a (wjs--peek))) (or (memq (car a) '(id str num bigint priv)) (equal (seq-take a 2) '(punc \[)))))

(defun wjs--object ()
  (wjs--next)
  (let ((wjs--noin nil) all)
    (while (not (wjs--p '}))
      (push (wjs--property) all)
      (unless (wjs--p '}) (wjs--need '\,)))
    (wjs--next)
    (setq wjs--arrow nil)
    (list 'object (nreverse all))))

(defun wjs--property ()
  (let ((start wjs--ts) async gen)
    (cond
     ((wjs--eat '...) (list 'spread (wjs--assign)))
     ((and (or (wjs--w 'get) (wjs--w 'set)) (wjs--key-next-p))
      (let ((kind wjs--tv)) (wjs--next) (let ((k (wjs--key))) (list kind k (wjs--function-rest nil nil nil start '(:method t))))))
     (t
      (when (and (wjs--w 'async) (let ((a (wjs--peek))) (and (not (nth 2 a)) (or (wjs--key-next-p) (equal (seq-take a 2) '(punc *))))))
        (wjs--next) (setq async t))
      (when (wjs--eat '*) (setq gen t))
      (let* ((name (and (eq wjs--tk 'id) wjs--tv)) (key (wjs--key)))
        (cond ((or async gen (wjs--p '\()) (list 'prop key (wjs--function-rest nil async gen start '(:method t))))
              ((wjs--eat ':) (list 'prop key (wjs--assign)))
              ((and name (wjs--p '=)) (wjs--next) (list 'cover name (wjs--assign)))
              (name (list 'prop key (list 'id name)))
              (t (wjs--error "Unexpected token %s in an object" (or wjs--tv wjs--tk)))))))))

(defun wjs--new ()
  (wjs--next)
  (if (wjs--eat '\.) (progn (wjs--next) (list 'newtarget))
    (let ((f (wjs--postfix (if (wjs--w 'new) (wjs--new) (wjs--primary)) nil)))
      (list 'new f (if (wjs--eat '\() (wjs--arguments) nil)))))

(defun wjs--class (&optional declared)
  "A class: (class NAME SUPER MEMBERS SOURCE), a member (KIND STATIC KEY VALUE)."
  (let ((start wjs--ts) name super all)
    (wjs--next)
    (when (and (eq wjs--tk 'id) (not (wjs--w 'extends))) (setq name (wjs--ident)))
    (when (and declared (null name) (not (eq declared 'default))) (wjs--error "A class's name was expected"))
    (when (wjs--eat-w 'extends) (setq super (wjs--postfix (wjs--primary) t)))
    (wjs--need '{)
    (while (not (wjs--p '}))
      (unless (wjs--eat '\;) (push (wjs--member) all)))
    (wjs--next)
    (setq wjs--arrow nil)
    (list 'class name super (nreverse all) (cons start wjs--last))))

(defun wjs--member ()
  (while (wjs--eat '@) (wjs--postfix (wjs--primary) t))
  (let ((start wjs--ts) static async gen kind)
    (when (and (wjs--w 'static) (or (wjs--key-next-p) (member (seq-take (wjs--peek) 2) '((punc {) (punc *))))) (wjs--next) (setq static t))
    (if (and static (wjs--p '{)) (list 'block t nil (list 'func nil nil (let ((wjs--async nil) (wjs--gen nil)) (wjs--body)) '(:method t)))
      (when (and (or (wjs--w 'get) (wjs--w 'set)) (wjs--key-next-p)) (setq kind wjs--tv) (wjs--next))
      (when (and (null kind) (wjs--w 'async) (let ((a (wjs--peek))) (and (not (nth 2 a)) (or (wjs--key-next-p) (equal (seq-take a 2) '(punc *)))))) (wjs--next) (setq async t))
      (when (wjs--eat '*) (setq gen t))
      (let ((key (wjs--key)))
        (if (wjs--p '\() (list (or kind 'method) static key (wjs--function-rest nil async gen start '(:method t)))
          (prog1 (list 'field static key (and (wjs--eat '=) (let ((wjs--async nil) (wjs--gen nil)) (wjs--assign)))) (wjs--semicolon)))))))

;;; ── Patterns ────────────────────────────────────────────────────────────

(defun wjs--pattern (e)
  "Expression E as what is assigned to."
  (pcase e
    (`(,(or 'id 'member 'private 'parr 'pobj 'pdef) . ,_) e)
    (`(assign = ,to ,default) (list 'pdef to default))
    (`(array ,all) (list 'parr (mapcar (lambda (x) (cond ((null x) nil) ((eq (car x) 'spread) (list 'prest (wjs--pattern (nth 1 x)))) (t (wjs--pattern x)))) all)))
    (`(object ,all)
     (let (props rest)
       (dolist (p all)
         (pcase p
           (`(prop ,k ,v) (push (list k (wjs--pattern v)) props))
           (`(cover ,name ,default) (push (list (list 'str (symbol-name name)) (list 'pdef (list 'id name) default)) props))
           (`(spread ,x) (setq rest (wjs--pattern x)))
           (_ (wjs--error "Invalid destructuring target"))))
       (list 'pobj (nreverse props) rest)))
    (_ (wjs--error "Invalid left-hand side in assignment"))))

(defun wjs--binding ()
  "What a declaration or a parameter binds."
  (cond ((wjs--p '\[) (wjs--pattern (wjs--array)))
        ((wjs--p '{) (wjs--pattern (wjs--object)))
        (t (list 'id (wjs--ident)))))
(defun wjs--binding-default ()
  (let ((b (wjs--binding))) (if (wjs--eat '=) (list 'pdef b (let ((wjs--noin nil)) (wjs--assign))) b)))

;;; ── Statements ──────────────────────────────────────────────────────────

(defun wjs--declarations (kind)
  "KIND's declarations, past the word: (var KIND ((PATTERN INIT)...))."
  (let (all)
    (while (progn (let ((b (wjs--binding))) (push (list b (and (wjs--eat '=) (wjs--assign))) all)) (wjs--eat '\,)))
    (list 'var kind (nreverse all))))

(defun wjs--let-p ()
  "Is this word `let' and does it declare?"
  (and (wjs--w 'let) (let ((a (wjs--peek))) (or (and (eq (car a) 'id) (not (memq (nth 1 a) '(in instanceof)))) (member (seq-take a 2) '((punc \[) (punc {)))))))

(defun wjs--condition () (wjs--need '\() (prog1 (wjs--expression) (wjs--need '\))))

(defun wjs--statement ()
  (setq wjs--arrow nil)
  (cond
   ((eq wjs--tk 'punc)
    (pcase wjs--tv
      ('{ (cons 'block (wjs--body)))
      ('\; (wjs--next) (list 'empty))
      ('@ (while (wjs--eat '@) (wjs--postfix (wjs--primary) t)) (wjs--statement))
      (_ (wjs--expression-statement))))
   ((or (not (eq wjs--tk 'id)) wjs--esc) (wjs--expression-statement))
   (t
    (pcase wjs--tv
      ((or 'var 'const) (let ((k wjs--tv)) (wjs--next) (prog1 (wjs--declarations k) (wjs--semicolon))))
      ((and 'let (guard (wjs--let-p))) (wjs--next) (prog1 (wjs--declarations 'let) (wjs--semicolon)))
      ('function (list 'fdecl (wjs--function nil nil t)))
      ((and 'async (guard (let ((a (wjs--peek))) (and (not (nth 2 a)) (equal (seq-take a 2) '(id function))))))
       (let ((start wjs--ts)) (wjs--next) (list 'fdecl (wjs--function t start t))))
      ('class (list 'cdecl (wjs--class t)))
      ('if (wjs--next)
           (let* ((c (wjs--condition)) (a (wjs--statement))) (list 'if c a (and (wjs--eat-w 'else) (wjs--statement)))))
      ('for (wjs--for))
      ('while (wjs--next) (let ((c (wjs--condition))) (list 'while c (wjs--statement))))
      ('do (wjs--next) (let ((b (wjs--statement))) (unless (wjs--eat-w 'while) (wjs--error "`while' was expected")) (prog1 (list 'dowhile b (wjs--condition)) (wjs--eat '\;))))
      ('return (wjs--next) (prog1 (list 'return (and (not (or wjs--nl (wjs--p '\;) (wjs--p '}) (eq wjs--tk 'eof))) (wjs--expression))) (wjs--semicolon)))
      ((or 'break 'continue)
       (let ((k wjs--tv)) (wjs--next) (prog1 (list k (and (not wjs--nl) (eq wjs--tk 'id) (wjs--ident))) (wjs--semicolon))))
      ('throw (wjs--next) (prog1 (list 'throw (wjs--expression)) (wjs--semicolon)))
      ('try (wjs--next)
            (let ((b (cons 'block (wjs--body))) param handler final)
              (when (wjs--eat-w 'catch)
                (when (wjs--eat '\() (setq param (wjs--binding)) (wjs--need '\)))
                (setq handler (cons 'block (wjs--body))))
              (when (wjs--eat-w 'finally) (setq final (cons 'block (wjs--body))))
              (unless (or handler final) (wjs--error "`catch' or `finally' was expected"))
              (list 'try b param handler final)))
      ('switch (wjs--next)
               (let ((e (wjs--condition)) cases)
                 (wjs--need '{)
                 (while (not (wjs--p '}))
                   (let ((test (if (wjs--eat-w 'default) 'default (unless (wjs--eat-w 'case) (wjs--error "`case' was expected")) (wjs--expression))) body)
                     (wjs--need ':)
                     (while (not (or (wjs--p '}) (wjs--w 'case) (wjs--w 'default))) (push (wjs--statement) body))
                     (push (cons test (nreverse body)) cases)))
                 (wjs--next)
                 (list 'switch e (nreverse cases))))
      ('debugger (wjs--next) (wjs--semicolon) (list 'empty))
      ('with (let ((name (intern (format "%%with%09d" wjs--ts)))) (wjs--next) (let ((e (wjs--condition))) (list 'with e (wjs--statement) name))))
      ((and 'import (guard (not (member (seq-take (wjs--peek) 2) '((punc \() (punc \.)))))) (wjs--import))
      ('export (wjs--export))
      (_ (if (and (not (gethash wjs--tv wjs--reserved)) (equal (seq-take (wjs--peek) 2) '(punc :)))
             (let ((l (wjs--ident))) (wjs--next) (list 'label l (wjs--statement)))
           (wjs--expression-statement)))))))

(defun wjs--expression-statement () (prog1 (list 'expr (wjs--expression)) (wjs--semicolon)))

(defun wjs--for ()
  (wjs--next)
  (let ((await (and wjs--async (wjs--eat-w 'await))) kind init)
    (wjs--need '\()
    (let ((wjs--noin t))
      (cond ((wjs--p '\;))
            ((or (wjs--w 'var) (wjs--w 'const) (wjs--let-p)) (setq kind wjs--tv) (wjs--next) (setq init (wjs--declarations kind)))
            (t (setq init (wjs--expression)))))
    (let ((target (lambda () (if kind (car (car (nth 2 init))) (wjs--pattern init)))))
      (cond
       ((wjs--eat-w 'of) (let ((to (funcall target)) (e (wjs--assign))) (wjs--need '\)) (list 'forof kind to e (wjs--statement) await)))
       ((wjs--eat-w 'in) (let ((to (funcall target)) (e (wjs--expression))) (wjs--need '\)) (list 'forin kind to e (wjs--statement))))
       (t (wjs--need '\;)
          (let ((test (and (not (wjs--p '\;)) (wjs--expression))) step)
            (wjs--need '\;)
            (setq step (and (not (wjs--p '\))) (wjs--expression)))
            (wjs--need '\))
            (list 'for (if (or kind (null init)) init (list 'expr init)) test step (wjs--statement))))))))

(defun wjs--specifiers (from)
  "{ a as b, c }: ((a b) (c c)); FROM: they are another module's names."
  (wjs--need '{)
  (let (all)
    (while (not (wjs--p '}))
      (let* ((a (nth 1 (wjs--key))) (b (if (wjs--eat-w 'as) (nth 1 (wjs--key)) a))) (ignore from) (push (list a b) all))
      (unless (wjs--p '}) (wjs--need '\,)))
    (wjs--next)
    (nreverse all)))
(defun wjs--from ()
  (unless (wjs--eat-w 'from) (wjs--error "`from' was expected"))
  (unless (eq wjs--tk 'str) (wjs--error "A module's name was expected"))
  (prog1 wjs--tv (wjs--next) (when (wjs--eat-w 'with) (wjs--object))))

(defun wjs--import ()
  "(import MODULE ((NAME LOCAL)...)), NAME `*' for all of it."
  (wjs--next)
  (if (eq wjs--tk 'str) (prog1 (list 'import wjs--tv nil) (wjs--next) (wjs--semicolon))
    (let (all)
      (when (eq wjs--tk 'id) (push (list "default" (symbol-name (wjs--ident))) all) (wjs--eat '\,))
      (cond ((wjs--eat '*) (wjs--eat-w 'as) (push (list '* (symbol-name (wjs--ident))) all))
            ((wjs--p '{) (setq all (append (nreverse (wjs--specifiers t)) all))))
      (prog1 (list 'import (wjs--from) (nreverse all)) (wjs--semicolon)))))

(defun wjs--export ()
  "(export ((LOCAL NAME)...) STATEMENT), (exportfrom MODULE ((THEIRS NAME)...)) or (exportdefault EXPRESSION)."
  (wjs--next)
  (cond
   ((wjs--eat-w 'default)
    (cond ((wjs--w 'function) (list 'exportdefault (wjs--function nil nil 'default)))
          ((and (wjs--w 'async) (equal (seq-take (wjs--peek) 2) '(id function))) (let ((start wjs--ts)) (wjs--next) (list 'exportdefault (wjs--function t start 'default))))
          ((wjs--w 'class) (list 'exportdefault (wjs--class 'default)))
          (t (prog1 (list 'exportdefault (wjs--assign)) (wjs--semicolon)))))
   ((wjs--eat '*)
    (let ((as (and (wjs--eat-w 'as) (nth 1 (wjs--key))))) (prog1 (list 'exportfrom (wjs--from) (list (list '* as))) (wjs--semicolon))))
   ((wjs--p '{)
    (let ((names (wjs--specifiers nil)))
      (prog1 (if (wjs--w 'from) (list 'exportfrom (wjs--from) names) (list 'export names nil)) (wjs--semicolon))))
   (t (let ((s (wjs--statement)) names)
        (pcase s
          (`(var ,_ ,all) (dolist (d all) (dolist (n (wjs-pattern-names (car d))) (push (list (symbol-name n) (symbol-name n)) names))))
          (`(,(or 'fdecl 'cdecl) (,_ ,name . ,_)) (push (list (symbol-name name) (symbol-name name)) names))
          (_ (wjs--error "Unexpected export")))
        (list 'export (nreverse names) s)))))

(defun wjs-pattern-names (p)
  "The names pattern P binds."
  (pcase p
    (`(id ,n) (list n))
    (`(pdef ,to ,_) (wjs-pattern-names to))
    (`(prest ,to) (wjs-pattern-names to))
    (`(parr ,all) (mapcan #'wjs-pattern-names all))
    (`(pobj ,props ,rest) (nconc (mapcan (lambda (x) (wjs-pattern-names (nth 1 x))) props) (and rest (wjs-pattern-names rest))))))

;;; ── The way in ──────────────────────────────────────────────────────────

(defun web-js-parse (text &optional module)
  "The program TEXT as a list of statements; a MODULE's may await."
  ;; (js_parse.cpp does the same as all of this file, much faster)
  (if (fboundp 'eemacs--js-parse) (eemacs--js-parse text module) (wjs--parse text module)))
(defun wjs--parse (text module)
  (let ((wjs--s text) (wjs--n (length text)) (wjs--pos 0) (wjs--tk nil) (wjs--tv nil) (wjs--ts 0) (wjs--nl nil) (wjs--esc nil) (wjs--last 0)
        (wjs--noin nil) (wjs--gen nil) (wjs--async module) (wjs--arrow nil) (max-lisp-eval-depth 20000) (case-fold-search nil) all)
    (wjs--next)
    (while (not (eq wjs--tk 'eof)) (push (wjs--statement) all))
    (nreverse all)))

(provide 'web-js-parse)
;;; web-js-parse.el ends here
