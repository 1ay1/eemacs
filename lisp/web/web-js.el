;;; web-js.el --- what JavaScript's values do  -*- lexical-binding: t -*-

;;; The objects and operators web-js-compile.el's code calls, and the language's
;;; own machinery: functions, classes, iterators, generators, promises.  Its
;;; library (Array, String...) is web-js-lib.el.
;;;
;;; An object is a record [js PROTO PROPS CLASS DATA EXOTIC FIXED LENGTH]:
;;; PROPS a property list while there are few, then a hash table; DATA what its
;;; class keeps (an array's vector); EXOTIC a function asked first about every
;;; property (a proxy, a style); FIXED non-nil when it isn't extensible.  A
;;; property that is more than a value is a [wjs-slot VALUE GET SET FLAGS].
;;; A function is a Lisp function; its properties are kept beside it.

(require 'cl-lib)
(require 'web-js-parse)
(require 'web-js-compile)

(define-error 'js-throw "JavaScript exception")
(define-error 'js-stopped "Script stopped" 'quit)

(defconst wjs--none (make-symbol "none"))
(defconst wjs--done 'wjs--done)
(defsubst aref* (s) (if (string-empty-p s) 0 (aref s 0)))
(defvar wjs-realm nil "The page's own objects (a plist): prototypes by class, the window.")
(defvar wjs--protos nil "CLASS -> prototype, of the page whose script runs.")
(defvar wjs--global nil "Its window.")
(defvar wjs--lexical nil "Its scripts' top-level let, const and class.")
(defvar wjs--functions nil "FUNCTION -> the object its properties are in (weak).")
(defvar wjs--new-target nil)
(defvar wjs--found nil)

(defmacro wjs-k (name) "Property NAME, a literal, as a symbol." (list 'quote (wjs-key name)))
(defsubst functionp* (x) (or (byte-code-function-p x) (interpreted-function-p x) (and (subrp x) t)))
(defsubst wjs-object-p (x) (or (recordp x) (functionp* x)))
(defsubst wjs-js-p (x) (and (recordp x) (eq (aref x 0) 'js)))
(defsubst wjs-slot-p (x) (and (recordp x) (eq (aref x 0) 'wjs-slot)))
(defsubst wjs-proto (o) (aref o 1))
(defsubst wjs-class-of (o) (aref o 3))
(defsubst wjs-data (o) (aref o 4))
(defsubst wjs-bool (x) "Lisp's truth as JavaScript's." (if x t :false))
(defsubst wjs-window () wjs--global)
(defun wjs-this (v)
  "What `this' is in a function that isn't strict, called with V."
  (cond ((recordp v) v) ((or (null v) (eq v :null)) wjs--global) ((functionp* v) v) (t (wjs-to-object v))))

(defun wjs-prototype (class) (gethash class wjs--protos))
(defun wjs-make (&optional class data) "A new object of CLASS (a symbol), with DATA." (record 'js (gethash (or class 'Object) wjs--protos) nil (or class 'Object) data nil nil))
(defsubst wjs-array-p (x) (and (recordp x) (= (length x) 8)))

;;; ── Throwing ────────────────────────────────────────────────────────────

(defun wjs-throw (v) (signal 'js-throw (list v)))
(defun wjs-make-error (class message)
  (let ((e (wjs-make (intern class) 'error))) (wjs-define-hidden e (wjs-k "message") message) (wjs-define-hidden e (wjs-k "stack") (concat class ": " message "\n    at <page>")) e))
(defun wjs-throw-error (class message &rest args) (wjs-throw (wjs-make-error class (if args (apply #'format message args) message))))
(defsubst wjs-type-error (fmt &rest args) (apply #'wjs-throw-error "TypeError" fmt args))

(defun wjs-caught (err)
  "What `catch' gets for Lisp error ERR."
  (pcase err
    (`(js-throw ,v) v)
    (`(js-throw) nil)
    (`(,(or 'void-function 'invalid-function) ,f . ,_) (wjs-make-error "TypeError" (format "%s is not a function" (wjs-brief f))))
    (`(web-js-syntax ,m . ,_) (wjs-make-error "SyntaxError" m))
    (`(,(or 'excessive-lisp-nesting 'recursion-error) . ,_) (wjs-make-error "RangeError" "Maximum call stack size exceeded"))
    (_ (wjs-make-error "TypeError" (let ((print-length 4) (print-level 2) (print-circle nil)) (let ((s (error-message-string err))) (if (> (length s) 300) (concat (substring s 0 300) "…") s)))))))
(defun wjs-rethrow (err) (signal (car err) (cdr err)))
(defun wjs-brief (v)
  (cond ((null v) "undefined") ((eq v :null) "null") ((eq v t) "true") ((eq v :false) "false") ((stringp v) (format "%S" v)) ((numberp v) (wjs-number-string v))
        ((wjs-array-p v) "[object Array]") ((functionp* v) "function") ((symbolp v) (symbol-name v)) (t "object")))
(defun wjs-error-text (err)
  "Lisp error ERR as a console says it."
  (let ((v (wjs-caught err)))
    (condition-case nil (if (and (recordp v) (eq (wjs-data v) 'error)) (format "%s: %s" (wjs-string (wjs-get v (wjs-k "name"))) (wjs-string (wjs-get v (wjs-k "message")))) (wjs-string v))
      (error "error"))))

;;; ── What values are ─────────────────────────────────────────────────────

(defun wjs-true (v)
  (not (or (null v) (eq v :false) (eq v :null) (and (numberp v) (or (and (integerp v) (eq v 0)) (and (floatp v) (or (= v 0.0) (/= v v))))) (and (stringp v) (string-empty-p v)) (and (consp v) (eq (cdr v) 0)))))

(defun wjs-typeof (v)
  (cond ((null v) "undefined") ((stringp v) "string") ((numberp v) "number") ((or (eq v t) (eq v :false)) "boolean") ((eq v :null) "object")
        ((symbolp v) "symbol") ((consp v) "bigint") ((functionp* v) "function") ((and (recordp v) (eq (aref v 3) 'CallableProxy)) "function") (t "object")))

(defun wjs-primitive (v &optional hint)
  "V, or for an object what it gives as a string or a number."
  (if (not (or (recordp v) (functionp* v))) v
    (let ((f (wjs-get v 'wjs@toPrimitive)))
      (if (and f (not (eq f :null))) (funcall f v (or hint "default"))
        (catch 'got
          (dolist (m (if (or (equal hint "string") (and (null hint) (eq (and (recordp v) (aref v 3)) 'Date))) '("toString" "valueOf") '("valueOf" "toString")))
            (let ((f (wjs-get v (wjs-key m)))) (when (functionp* f) (let ((r (funcall f v))) (unless (or (recordp r) (functionp* r)) (throw 'got r))))))
          (wjs-type-error "Cannot convert object to primitive value"))))))

(defun wjs-number (v)
  "V as a number, or a BigInt as it is."
  (cond ((numberp v) v) ((null v) 0.0e+NaN) ((stringp v) (wjs-string-number v)) ((eq v t) 1) ((or (eq v :false) (eq v :null)) 0) ((consp v) v)
        ((symbolp v) (wjs-type-error "Cannot convert a Symbol value to a number")) (t (wjs-number (wjs-primitive v "number")))))
(defun wjs-to-number (v) (let ((n (wjs-number v))) (if (consp n) (wjs-type-error "Cannot convert a BigInt value to a number") n)))

(defun wjs-string-number (s)
  (let ((s (string-trim s "[ \t\n\r\v\f\u00a0\ufeff\u2028\u2029]+" "[ \t\n\r\v\f\u00a0\ufeff\u2028\u2029]+")) (case-fold-search nil))
    (cond ((string-empty-p s) 0)
          ((string-match-p "\\`[-+]?\\(?:[0-9]+\\(?:\\.[0-9]*\\)?\\|\\.[0-9]+\\)\\(?:[eE][-+]?[0-9]+\\)?\\'" s)
           (if (string-match-p "[.eE]" s) (wjs-integral (float (string-to-number (replace-regexp-in-string "\\.\\([eE]\\|\\'\\)" ".0\\1" s))))
             (let ((n (string-to-number s))) (cond ((> (abs n) 9007199254740992) (float n)) ((and (eq n 0) (eq (aref s 0) ?-)) -0.0) (t n)))))
          ((string-match "\\`0[xX]\\([0-9a-fA-F]+\\)\\'" s) (string-to-number (match-string 1 s) 16))
          ((string-match "\\`0[bB]\\([01]+\\)\\'" s) (string-to-number (match-string 1 s) 2))
          ((string-match "\\`0[oO]\\([0-7]+\\)\\'" s) (string-to-number (match-string 1 s) 8))
          ((string-match "\\`\\([-+]?\\)Infinity\\'" s) (if (equal (match-string 1 s) "-") -1.0e+INF 1.0e+INF))
          (t 0.0e+NaN))))

(defun wjs-number-string (n &optional radix)
  (cond ((and radix (/= radix 10)) (wjs--radix-string n radix))
        ((integerp n) (if (> (abs n) 9007199254740992) (wjs-number-string (float n)) (number-to-string n)))
        ((/= n n) "NaN") ((= n 1.0e+INF) "Infinity") ((= n -1.0e+INF) "-Infinity") ((= n 0.0) "0")
        (t (let ((s (number-to-string n)))
             (if (not (string-match "\\`\\(-?\\)\\([0-9]+\\)\\(?:\\.\\([0-9]*\\)\\)?\\(?:e\\([-+]?[0-9]+\\)\\)?\\'" s)) s
               (let* ((sign (match-string 1 s)) (a (match-string 2 s)) (b (or (match-string 3 s) "")) (e (string-to-number (or (match-string 4 s) "0")))
                      (digits (concat a b)) (point (+ (length a) e)) (lead (progn (string-match "\\`0*" digits) (match-end 0))))
                 (setq digits (string-trim-right (substring digits lead) "0+") point (- point lead))
                 (let ((k (length digits)))
                   (concat sign
                           (cond ((= k 0) "0")
                                 ((<= k point 21) (concat digits (make-string (- point k) ?0)))
                                 ((< 0 point 22) (concat (substring digits 0 point) "." (substring digits point)))
                                 ((< -6 point 1) (concat "0." (make-string (- point) ?0) digits))
                                 (t (concat (substring digits 0 1) (if (> k 1) (concat "." (substring digits 1)) "") (format "e%s%d" (if (< (1- point) 0) "-" "+") (abs (1- point)))))))))))))) 

(defun wjs--radix-string (n radix)
  (if (and (floatp n) (/= n n)) "NaN"
    (let* ((neg (< n 0)) (n (abs n)) (i (truncate n)) (f (- n i)) (d "0123456789abcdefghijklmnopqrstuvwxyz") out)
      (if (= i 0) (push ?0 out) (while (> i 0) (push (aref d (% i radix)) out) (setq i (/ i radix))))
      (concat (if neg "-" "") out
              (when (> f 0) (let (o (k 0)) (while (and (> f 0) (< k 52)) (setq f (* f radix)) (push (aref d (truncate f)) o) (setq f (- f (truncate f)) k (1+ k))) (concat "." (nreverse o))))))))

(defun wjs-string (v)
  (cond ((stringp v) v) ((numberp v) (wjs-number-string v)) ((null v) "undefined") ((eq v t) "true") ((eq v :false) "false") ((eq v :null) "null")
        ((consp v) (number-to-string (cdr v))) ((symbolp v) (wjs-type-error "Cannot convert a Symbol value to a string")) (t (wjs-string (wjs-primitive v "string")))))
(defun wjs-template (&rest all) (mapconcat #'wjs-string all ""))

(defun wjs-integer (v &optional default)
  "V as a whole number (an infinite one stays infinite)."
  (if (integerp v) v
    (if (and (null v) default) default
      (let ((n (wjs-to-number v))) (cond ((integerp n) n) ((/= n n) 0) ((< -1e18 n 1e18) (truncate n)) (t (if (> n 0) most-positive-fixnum most-negative-fixnum)))))))

(defun wjs-key-of (v)
  "V as a property's name: a symbol, or an index."
  (cond ((integerp v) v) ((stringp v) (or (wjs--index v) (wjs-key v))) ((and (symbolp v) v (not (keywordp v)) (not (eq v t))) v)
        ((floatp v) (if (and (= v (ftruncate v)) (< (abs v) 1e15)) (truncate v) (wjs-key (wjs-number-string v))))
        (t (let ((p (wjs-primitive v "string"))) (if (and p (symbolp p) (not (keywordp p)) (not (eq p t))) p (wjs-key-of (wjs-string p)))))))
(defsubst wjs--index (s)
  (let ((n (length s))) (and (< 0 n 10) (<= ?0 (aref s 0) ?9) (or (= n 1) (/= (aref s 0) ?0)) (not (string-match-p "[^0-9]" s)) (string-to-number s))))
(defsubst wjs--as-name (k) (if (integerp k) (wjs-key (number-to-string k)) k))
(defun wjs-key-value (k) "Key K as a script sees it." (cond ((integerp k) (number-to-string k)) ((wjs--symbol-p k) k) (t (symbol-name k))))
(defsubst wjs--symbol-p (k) (get k 'wjs-symbol))

(defun wjs-to-object (v)
  (cond ((or (recordp v) (functionp* v)) v) ((or (null v) (eq v :null)) (wjs-type-error "Cannot convert undefined or null to object"))
        (t (wjs-make (cond ((stringp v) 'String) ((numberp v) 'Number) ((consp v) 'BigInt) ((memq v '(t :false)) 'Boolean) (t 'Symbol)) v))))

;;; ── Properties ──────────────────────────────────────────────────────────

(defun wjs-holder (f)
  "The object function F's properties are in."
  (or (gethash f wjs--functions)
      (let ((h (record 'js (gethash 'Function wjs--protos) nil 'Function f nil nil))) (puthash f h wjs--functions) h)))
(defsubst wjs-meta (f) (and (byte-code-function-p f) (> (length f) 4) (let ((m (aref f 4))) (and (wjs-meta-p m) m))))

(defun wjs--function-own (f k)
  "Function F's own property K, or `wjs--none': what every one has is made when asked for."
  (let* ((h (gethash f wjs--functions)) (v (if h (wjs--own h k) wjs--none)))
    (if (not (eq v wjs--none)) v
      (cond ((eq k (wjs-k "prototype"))
             (let ((m (wjs-meta f)))
               (if (or (null m) (memq (wjs-meta-kind m) '(arrow method async))) wjs--none
                 (let ((p (record 'js (gethash (pcase (wjs-meta-kind m) ('gen 'Generator) ('asyncgen 'AsyncGenerator) (_ 'Object)) wjs--protos) nil 'Object nil nil nil)))
                   (unless (memq (wjs-meta-kind m) '(gen asyncgen)) (wjs-define-hidden p (wjs-k "constructor") f))
                   (wjs--define-slot f k (record 'wjs-slot p nil nil 2)) p))))   ; (to be written, not listed, not taken away)
            ((eq k (wjs-k "name")) (let ((m (wjs-meta f))) (if m (wjs-meta-name m) "")))
            ((eq k (wjs-k "length")) (let ((m (wjs-meta f))) (if m (wjs-meta-length m) 0)))
            (t wjs--none)))))

(defsubst wjs--own (o k)
  "Object O's own property K as it is kept, or `wjs--none'."
  (let ((props (aref o 2)))
    (if (hash-table-p props) (gethash k props wjs--none) (let ((c (plist-member props k))) (if c (car (cdr c)) wjs--none)))))

(defsubst wjs--value (v this) (if (wjs-slot-p v) (if (aref v 2) (funcall (aref v 2) this) (aref v 1)) v))

(defun wjs--find (p k this)
  "K in P or in what it inherits from, for THIS."
  (let ((v wjs--none))
    (while p
      (if (recordp p)
          (progn (when (aref p 5) (setq v (funcall (aref p 5) 'get p k this)))
                 (when (eq v wjs--none) (setq v (wjs--own p k)))
                 (setq p (and (eq v wjs--none) (aref p 1))))
        (setq v (wjs--function-own p k)   ; (a class that extends another inherits its statics)
              p (and (eq v wjs--none) (let ((h (gethash p wjs--functions))) (if h (aref h 1) (gethash 'Function wjs--protos)))))))
    (if (eq v wjs--none) nil (wjs--value v this))))
(defun wjs-get (o k)
  "O.K, K a symbol."
  (cond
   ((recordp o)
    (if (and (= (length o) 8) (eq k (wjs-k "length"))) (aref o 7) (wjs--find o k o)))
   ((stringp o) (if (eq k (wjs-k "length")) (length o) (wjs--find (gethash 'String wjs--protos) k o)))
   ((functionp* o) (wjs--find o k o))
   ((or (null o) (eq o :null)) (wjs-type-error "Cannot read properties of %s (reading '%s')" (if o "null" "undefined") (symbol-name (wjs--as-name k))))
   (t (wjs--find (gethash (cond ((numberp o) 'Number) ((consp o) 'BigInt) ((memq o '(t :false)) 'Boolean) (t 'Symbol)) wjs--protos) k o))))
(defalias 'wjs-get-method #'wjs-get)

(defun wjs-get-el (o k)
  "O[K], K any value."
  (cond
   ((and (integerp k) (wjs-array-p o) (null (aref o 5))) (if (and (>= k 0) (< k (aref o 7))) (aref (aref o 4) k) (wjs-get o (wjs--as-name k))))
   ((and (integerp k) (stringp o)) (if (and (>= k 0) (< k (length o))) (substring o k (1+ k)) nil))
   (t (let ((k (wjs-key-of k)))
        (if (integerp k)
            (cond ((wjs-array-p o) (if (aref o 5) (let ((v (funcall (aref o 5) 'get o k o))) (if (eq v wjs--none) (and (< -1 k (aref o 7)) (aref (aref o 4) k)) v)) (if (< -1 k (aref o 7)) (aref (aref o 4) k) (wjs-get o (wjs--as-name k)))))
                  ((stringp o) (if (< -1 k (length o)) (substring o k (1+ k)) nil))
                  ((and (recordp o) (aref o 5)) (let ((v (funcall (aref o 5) 'get o k o))) (if (eq v wjs--none) (wjs-get o (wjs--as-name k)) v)))
                  (t (wjs-get o (wjs--as-name k))))
          (wjs-get o k))))))
(defalias 'wjs-get-method-el #'wjs-get-el)

(defconst wjs--few 16 "A property list this long becomes a hash table.")
(defsubst wjs--add (o k v)
  "Add own property K to object O (it has none)."
  (let ((props (aref o 2)))
    (cond ((hash-table-p props) (puthash k v props))
          ((null props) (aset o 2 (list k v)))
          ((< (length props) wjs--few) (nconc props (list k v)))
          (t (let ((h (make-hash-table :test 'eq :size 24))) (while props (puthash (car props) (cadr props) h) (setq props (cddr props))) (puthash k v h) (aset o 2 h))))))
(defsubst wjs--put-raw (o k v)
  (let ((props (aref o 2))) (if (hash-table-p props) (puthash k v props) (let ((c (plist-member props k))) (if c (setcar (cdr c) v) (wjs--add o k v))))))

(defun wjs-put (o k v)
  "O.K = V, K a symbol; V."
  (cond
   ((recordp o)
    (cond
     ((or (aref o 5) (aref o 6)) (wjs--put-slow o k v))
     ((and (= (length o) 8) (eq k (wjs-k "length"))) (wjs-set-length o (wjs-integer v)))
     ((get k 'wjs-watched) (wjs--put-slow o k v))
     (t (let ((props (aref o 2)))
          (if (hash-table-p props) (puthash k v props) (let ((c (plist-member props k))) (if c (setcar (cdr c) v) (wjs--add o k v))))))))
   ((functionp* o) (when (eq k (wjs-k "prototype")) (wjs--function-own o k))   ; (it is there, hidden, before it is given another)
                   (if (get k 'wjs-watched) (wjs--put-slow (wjs-holder o) k v o) (wjs--put-raw (wjs-holder o) k v)))
   ((or (null o) (eq o :null)) (wjs-type-error "Cannot set properties of %s (setting '%s')" (if o "null" "undefined") (symbol-name k))))
  v)

(defun wjs--put-slow (o k v &optional this)
  "The same where there may be a setter, a proxy, a frozen object."
  (let ((this (or this o)) (p o) (go t) x)
    (when (and (aref o 5) (not (eq (funcall (aref o 5) 'set o k v) wjs--none))) (setq go nil))
    (while (and go p)
      (setq x (wjs--own p k))
      (if (eq x wjs--none) (progn (setq p (aref p 1)) (when (functionp* p) (setq p (wjs-holder p))))
        (setq go nil)
        (cond ((not (wjs-slot-p x)) (cond ((eq p o) (unless (eq (aref o 6) 'frozen) (wjs--put-raw o k v))) (t (setq go 'own))))
              ((or (aref x 2) (aref x 3)) (when (aref x 3) (funcall (aref x 3) this v)))
              ((= (logand (aref x 4) 2) 0) nil)
              ((eq p o) (unless (eq (aref o 6) 'frozen) (aset x 1 v)))
              (t (setq go 'own)))
        (when (eq go 'own) (setq p nil))))
    (when (and go (not (aref o 6)))
      (if (and (= (length o) 8) (eq k (wjs-k "length"))) (wjs-set-length o (wjs-integer v)) (wjs--put-raw o k v)))))

(defun wjs-put-el (o k v)
  "O[K] = V."
  (if (and (integerp k) (>= k 0) (wjs-array-p o) (null (aref o 5)) (null (aref o 6)))
      (progn (unless (< k (aref o 7)) (wjs--grow o (1+ k))) (aset (aref o 4) k v))
    (let ((k (wjs-key-of k)))
      (cond ((not (integerp k)) (wjs-put o k v))
            ((and (recordp o) (aref o 5) (not (eq (funcall (aref o 5) 'set o k v) wjs--none))))
            ((and (wjs-array-p o) (>= k 0)) (cond ((eq (aref o 6) 'frozen)) ((< k (aref o 7)) (aset (aref o 4) k (if (consp (aref o 6)) (funcall (cdr (aref o 6)) v) v))) ((null (aref o 6)) (wjs--grow o (1+ k)) (aset (aref o 4) k v))))
            (t (wjs-put o (wjs--as-name k) v)))))
  v)

(defun wjs--grow (a n)
  "Make array A N long."
  (when (> n 50000000) (wjs-throw-error "RangeError" "Invalid array length"))
  (let ((v (aref a 4)))
    (when (> n (length v)) (aset a 4 (vconcat v (make-vector (- (max n (+ 8 (* 2 (length v)))) (length v)) nil))))
    (aset a 7 n)))
(defun wjs-set-length (a n) (if (>= n (aref a 7)) (wjs--grow a n) (cl-loop for i from n below (aref a 7) do (aset (aref a 4) i nil)) (aset a 7 n)) n)

(defun wjs-define (o k v) "Define O's own property K, whatever it inherits." (let ((k (wjs-key-of k)))
  (cond ((functionp* o) (wjs--put-raw (wjs-holder o) (wjs--as-name k) v)) ((and (integerp k) (wjs-array-p o)) (wjs-put-el o k v)) (t (wjs--put-raw o (wjs--as-name k) v)))))
(defun wjs--define-slot (o k slot)
  (let ((h (if (functionp* o) (wjs-holder o) o)) (k (wjs--as-name (wjs-key-of k))))
    (when (or (aref slot 2) (aref slot 3) (= (logand (aref slot 4) 2) 0)) (put k 'wjs-watched t))
    (wjs--put-raw h k slot)))
(defun wjs-define-hidden (o k v) (wjs--define-slot o k (record 'wjs-slot v nil nil 6)))
(defun wjs--define-accessor (o k get set flags)
  (let* ((h (if (functionp* o) (wjs-holder o) o)) (k (wjs--as-name (wjs-key-of k))) (old (wjs--own h k)) (slot (if (and (wjs-slot-p old) (or (aref old 2) (aref old 3))) old (record 'wjs-slot nil nil nil flags))))
    (when get (aset slot 2 get)) (when set (aset slot 3 set) (unless (aref slot 2) (aset slot 2 #'ignore)))
    (wjs--define-slot h k slot)))
(defun wjs-define-getter (o k f) (wjs--define-accessor o k f nil 5))
(defun wjs-define-setter (o k f) (wjs--define-accessor o k nil f 5))
(defun wjs-define-hidden-getter (o k f) (wjs--define-accessor o k f nil 4))
(defun wjs-define-hidden-setter (o k f) (wjs--define-accessor o k nil f 4))
(defun wjs-put-hidden (o k v)
  "A private field."
  (let ((x (and (recordp o) (wjs--own o k)))) (if (and (wjs-slot-p x) (not (aref x 2)) (not (aref x 3))) (aset x 1 v) (if (functionp* o) (wjs-define-hidden o k v) (wjs--put-slow o k v)))) v)

(defun wjs-own-p (o k)
  "Has O (an object) a property K of its own?"
  (let ((k (wjs-key-of k)))
    (cond ((functionp* o) (not (eq (wjs--function-own o (wjs--as-name k)) wjs--none)))
          ((stringp o) (or (eq k (wjs-k "length")) (and (integerp k) (< -1 k (length o)))))
          ((not (recordp o)) nil)
          ((and (aref o 5) (let ((r (funcall (aref o 5) 'has o k nil))) (and (not (eq r wjs--none)) (progn (setq wjs--found r) t)))) wjs--found)
          ((and (integerp k) (wjs-array-p o)) (< -1 k (aref o 7)))
          ((and (wjs-array-p o) (eq k (wjs-k "length"))) t)
          (t (not (eq (wjs--own o (wjs--as-name k)) wjs--none))))))
(defun wjs-has-own (o k) (wjs-own-p o k))
(defun wjs-proto-of (o)
  (cond ((recordp o) (aref o 1)) ((functionp* o) (let ((h (gethash o wjs--functions))) (if h (aref h 1) (gethash 'Function wjs--protos)))) ((null o) nil) (t (aref (wjs-to-object o) 1))))
(defun wjs-in (k o)
  (unless (wjs-object-p o) (wjs-type-error "Cannot use 'in' operator to search for '%s' in %s" (wjs-brief k) (wjs-brief o)))
  (let (r) (while (and o (not (setq r (wjs-own-p o k)))) (setq o (wjs-proto-of o))) (and r t)))
(defun wjs-delete (o k)
  (let* ((k (wjs-key-of k)) (h (if (functionp* o) (wjs-holder o) o)) (o* h))
    (cond ((not (recordp h)) t)
          ((and (aref h 5) (not (eq (funcall (aref h 5) 'delete h k nil) wjs--none))) t)
          ((memq (aref h 6) '(frozen sealed)) nil)
          ((and (integerp k) (wjs-array-p h)) (when (< -1 k (aref h 7)) (aset (aref h 4) k nil)) t)
          ((let ((x (wjs--own h (wjs--as-name k)))) (and (wjs-slot-p x) (= 0 (logand 4 (aref x 4))))) nil)   ; (it is not to be taken away)
          (t (let ((props (aref h 2)) (k (wjs--as-name k)))
               (if (hash-table-p props)
                   ;; (a table fills the hole with the next one in: kept in order while that is cheap)
                   (if (> (hash-table-count props) 64) (remhash k props)
                     (let ((h (make-hash-table :test 'eq :size (hash-table-size props)))) (maphash (lambda (n v) (unless (eq n k) (puthash n v h))) props) (aset o* 2 h)))
                 (let (out) (while props (unless (eq (car props) k) (push (car props) out) (push (cadr props) out)) (setq props (cddr props))) (aset h 2 (nreverse out)))))
             t))))

(defun wjs-own-keys (o &optional hidden symbols)
  "O's own keys in order, those that are enumerable (HIDDEN: all); SYMBOLS: those that are symbols instead."
  (let* ((h (if (functionp* o) (wjs-holder o) o)) names indexes)
    (cond
     ((stringp h) (unless symbols (number-sequence 0 (1- (length h)))))
     ((not (recordp h)) nil)
     ((and (aref h 5) (let ((r (funcall (aref h 5) 'keys h nil nil))) (and (not (eq r wjs--none)) (progn (setq wjs--found r) t)))) (unless symbols wjs--found))
     (t
      (let ((each (lambda (k v)
                    (when (and (eq (and (wjs--symbol-p k) t) (and symbols t)) (not (get k 'wjs-private)) (or hidden (not (wjs-slot-p v)) (/= 0 (logand 1 (aref v 4)))))
                      (let ((i (and (not symbols) (wjs--index (symbol-name k))))) (if i (push i indexes) (unless (eq (aref* (symbol-name k)) ?#) (push k names))))))))
        (if (hash-table-p (aref h 2)) (maphash each (aref h 2)) (let ((p (aref h 2))) (while p (funcall each (car p) (cadr p)) (setq p (cddr p))))))
      (nconc (and (not symbols) (or (and (wjs-array-p h) (number-sequence 0 (1- (aref h 7)))) (and (eq (aref h 3) 'String) (stringp (aref h 4)) (number-sequence 0 (1- (length (aref h 4)))))))
             ;; (what every function has, kept or not, comes first)
             (and hidden (not symbols) (functionp* o) (delq nil (mapcar (lambda (k) (and (not (eq (wjs--function-own o k) wjs--none)) k)) (list (wjs-k "length") (wjs-k "name") (wjs-k "prototype")))))
             (sort indexes #'<) (let ((names (nreverse names))) (if (and hidden (not symbols) (functionp* o)) (seq-remove (lambda (k) (memq k (list (wjs-k "length") (wjs-k "name") (wjs-k "prototype")))) names) names)))))))

(defun wjs-for-in-keys (o)
  (let ((seen (make-hash-table :test 'eql)) out)
    (unless (or (null o) (eq o :null))
      (let ((o (if (wjs-object-p o) o (wjs-to-object o))))
        (while o (dolist (k (wjs-own-keys o)) (unless (gethash k seen) (puthash k t seen) (push (wjs-key-value k) out))) (setq o (wjs-proto-of o)))))
    (nreverse out)))

(defun wjs-object (&rest plist) (record 'js (gethash 'Object wjs--protos) (if (<= (length plist) wjs--few) (wjs--unique plist) (let ((h (make-hash-table :test 'eq :size (length plist)))) (while plist (puthash (pop plist) (pop plist) h)) h)) 'Object nil nil nil))
(defun wjs--unique (p) (let ((l p) dup) (while l (when (plist-member (cddr l) (car l)) (setq dup t)) (setq l (cddr l))) (if (not dup) p (let (o) (while p (setq o (plist-put o (car p) (cadr p)) p (cddr p))) o))))
(defun wjs-copy-props (to from)
  (unless (or (null from) (memq from '(:null t :false)) (numberp from))
    (dolist (k (nconc (wjs-own-keys from) (wjs-own-keys from nil t))) (wjs-define to k (wjs-get-el from k))))
  to)
(defun wjs-object-rest (o &rest keys)
  (let ((r (wjs-object)) (ks (mapcar #'wjs-key-of keys))) (dolist (k (wjs-own-keys o)) (unless (memql k ks) (wjs-define r k (wjs-get-el o k)))) r))
(defun wjs-set-proto (o p) (when (or (wjs-object-p p) (eq p :null)) (aset (if (functionp* o) (wjs-holder o) o) 1 (if (eq p :null) nil p))) o)
(defun wjs-need-object (o) (when (or (null o) (eq o :null)) (wjs-type-error "Cannot destructure '%s' as it is %s." (wjs-brief o) (wjs-brief o))))

;;; ── Globals ─────────────────────────────────────────────────────────────

(defun wjs-global-ref (k)
  (let ((b (gethash k wjs--lexical)))
    (if b (car b)
      (let ((v (wjs--own wjs--global k)))
        (if (not (eq v wjs--none)) (wjs--value v wjs--global)
          (if (wjs-in k wjs--global) (wjs-get wjs--global k) (wjs-throw-error "ReferenceError" "%s is not defined" (symbol-name k))))))))
(defun wjs-global-soft (k) (let ((b (gethash k wjs--lexical))) (if b (car b) (wjs-get wjs--global k))))
(defun wjs-global-typeof (k) (let ((b (gethash k wjs--lexical))) (wjs-typeof (if b (car b) (wjs-get wjs--global k)))))
(defun wjs-global-set (k v) (let ((b (gethash k wjs--lexical))) (if b (setcar b v) (wjs-put wjs--global k v))))
(defun wjs-with-p (k o) "Is K looked for in O, a `with' object?" (and (wjs-in k o) (let ((u (wjs-get o 'wjs@unscopables))) (not (and (wjs-object-p u) (wjs-true (wjs-get u k)))))))
(defun wjs-declare-lexical (k) (puthash k (list nil) wjs--lexical))
(defun wjs-declare-var (k) (unless (wjs-own-p wjs--global k) (wjs-put wjs--global k nil)))

;;; ── Operators ───────────────────────────────────────────────────────────

(defsubst wjs--fit (n) (if (or (floatp n) (<= -9007199254740992 n 9007199254740992)) n (float n)))
(defun wjs-add (a b)
  (cond ((and (numberp a) (numberp b)) (wjs--fit (+ a b)))
        ((and (stringp a) (stringp b)) (concat a b))
        (t (let ((a (wjs-primitive a)) (b (wjs-primitive b)))
             (if (or (stringp a) (stringp b)) (concat (wjs-string a) (wjs-string b)) (wjs--arith #'+ a b))))))
(defun wjs--arith (f a b)
  (let ((x (wjs-number a)) (y (wjs-number b)))
    (cond ((and (consp x) (consp y)) (cons 'big (funcall f (cdr x) (cdr y))))
          ((or (consp x) (consp y)) (wjs-type-error "Cannot mix BigInt and other types, use explicit conversions"))
          (t (wjs--fit (funcall f x y))))))
(defun wjs-sub (a b) (if (and (numberp a) (numberp b)) (wjs--fit (- a b)) (wjs--arith #'- a b)))
(defun wjs-mul (a b) (if (and (numberp a) (numberp b)) (if (and (integerp a) (integerp b) (or (and (eq a 0) (< b 0)) (and (eq b 0) (< a 0)))) -0.0 (wjs--fit (* a b)))
                        (let ((x (wjs-number a)) (y (wjs-number b))) (if (and (numberp x) (numberp y)) (wjs-mul x y) (wjs--arith #'* x y)))))
(defun wjs-div (a b)
  (let ((a (wjs-number a)) (b (wjs-number b)))
    (cond ((and (integerp a) (integerp b) (/= b 0) (= 0 (% a b)) (not (and (= a 0) (< b 0)))) (/ a b))
          ((and (consp a) (consp b)) (if (= 0 (cdr b)) (wjs-throw-error "RangeError" "Division by zero") (cons 'big (/ (cdr a) (cdr b)))))
          (t (/ (float a) b)))))
(defun wjs-rem (a b)
  (let ((a (wjs-number a)) (b (wjs-number b)))
    (cond ((and (integerp a) (integerp b) (/= b 0)) (let ((r (% a b))) (if (and (= r 0) (< a 0)) -0.0 r)))
          ((and (consp a) (consp b)) (cons 'big (% (cdr a) (cdr b))))
          ((or (= b 0) (/= a a) (/= b b) (= (abs a) 1.0e+INF)) 0.0e+NaN)
          ((= (abs b) 1.0e+INF) a)
          (t (let* ((x (abs (float a))) (y (abs (float b))) (r (mod x y)))
               (when (< r 0) (setq r (+ r y))) (when (>= r y) (setq r (- r y)))
               (if (< (copysign 1.0 (float a)) 0) (- (float r)) (wjs-integral r)))))))
(defun wjs-pow (a b)
  (let ((a (wjs-number a)) (b (wjs-number b)))
    (cond ((and (consp a) (consp b)) (cons 'big (expt (cdr a) (cdr b))))
          ((and (integerp a) (integerp b) (>= b 0) (< (* (logb* a) b) 200)) (wjs--fit (expt a b)))
          ((and (floatp b) (/= b b)) b)
          ((and (floatp b) (= (abs b) 1.0e+INF) (= (abs a) 1)) 0.0e+NaN)
          (t (wjs-integral (condition-case nil (expt (float a) b) (error 0.0e+NaN)))))))
(defun logb* (n) (if (= n 0) 0 (1+ (logb n))))
(defun wjs-negate (a) (let ((n (wjs-number a))) (cond ((consp n) (cons 'big (- (cdr n)))) ((eq n 0) -0.0) (t (- n)))))
(defun wjs-inc (a) (let ((n (wjs-number a))) (if (consp n) (cons 'big (1+ (cdr n))) (wjs--fit (1+ n)))))
(defun wjs-dec (a) (let ((n (wjs-number a))) (if (consp n) (cons 'big (1- (cdr n))) (wjs--fit (1- n)))))

(defsubst wjs--int32 (n) (if (<= -2147483648 n 2147483647) n (let ((x (logand n 4294967295))) (if (> x 2147483647) (- x 4294967296) x))))
(defun wjs-int32 (v)
  (cond ((integerp v) (wjs--int32 v))
        (t (let ((n (wjs-to-number v))) (cond ((integerp n) (wjs--int32 n)) ((or (/= n n) (= (abs n) 1.0e+INF)) 0) (t (wjs--int32 (truncate n))))))))
(defmacro wjs--bits (name form big) `(defun ,name (a b) (if (and (consp a) (consp b)) (let ((a (cdr a)) (b (cdr b))) (cons 'big ,big)) (let ((a (if (integerp a) (wjs--int32 a) (wjs-int32 a))) (b (if (integerp b) (wjs--int32 b) (wjs-int32 b)))) ,form))))
(wjs--bits wjs-and (logand a b) (logand a b))
(wjs--bits wjs-or (logior a b) (logior a b))
(wjs--bits wjs-xor (logxor a b) (logxor a b))
(wjs--bits wjs-shl (wjs--int32 (ash a (logand b 31))) (ash a b))
(wjs--bits wjs-shr (ash a (- (logand b 31))) (ash a (- b)))
(wjs--bits wjs-ushr (ash (logand a 4294967295) (- (logand b 31))) (ash a (- b)))
(defun wjs-not (a) (if (consp a) (cons 'big (lognot (cdr a))) (lognot (wjs-int32 a))))

(defun wjs-same (a b)
  "=== as t or nil."
  (or (and (eq a b) (not (floatp a)))
      (cond ((numberp a) (and (numberp b) (= a b))) ((stringp a) (and (stringp b) (string= a b))) ((consp a) (and (consp b) (= (cdr a) (cdr b)))))))
(defun wjs-same-value-zero (a b) (or (wjs-same a b) (and (floatp a) (floatp b) (/= a a) (/= b b))))
(defun wjs-equal (a b)
  "== as t or nil."
  (cond ((wjs-same a b) t)
        ((memq a '(nil :null)) (and (memq b '(nil :null)) t)) ((memq b '(nil :null)) nil)
        ((and (numberp a) (numberp b)) nil) ((and (stringp a) (stringp b)) nil)
        ((and (wjs-object-p a) (wjs-object-p b)) nil)
        ((memq a '(t :false)) (wjs-equal (wjs-number a) b)) ((memq b '(t :false)) (wjs-equal a (wjs-number b)))
        ((wjs-object-p a) (wjs-equal (wjs-primitive a) b)) ((wjs-object-p b) (wjs-equal a (wjs-primitive b)))
        ((or (symbolp a) (symbolp b)) nil)
        (t (let ((x (wjs-number a)) (y (wjs-number b))) (= (if (consp x) (cdr x) x) (if (consp y) (cdr y) y))))))
(defmacro wjs--compare (name op str)
  `(defun ,name (a b)
     (if (and (numberp a) (numberp b)) (,op a b)
       (let ((a (wjs-primitive a "number")) (b (wjs-primitive b "number")))
         (if (and (stringp a) (stringp b)) ,str (let ((x (wjs-number a)) (y (wjs-number b))) (,op (if (consp x) (cdr x) x) (if (consp y) (cdr y) y))))))))
(wjs--compare wjs-lt < (string< a b))
(wjs--compare wjs-gt > (string< b a))
(wjs--compare wjs-le <= (not (string< b a)))
(wjs--compare wjs-ge >= (not (string< a b)))

(defun wjs-instanceof (o f)
  (unless (wjs-object-p f) (wjs-type-error "Right-hand side of 'instanceof' is not callable"))
  (let ((h (wjs-get f 'wjs@hasInstance)))
    (if (and h (not (eq h :null))) (wjs-true (funcall h f o))
      (when (wjs-object-p o) (let ((p (wjs-get f (wjs-k "prototype"))) (x (wjs-proto-of o)) r) (while (and x (not (setq r (eq x p)))) (setq x (wjs-proto-of x))) r)))))

(defun wjs--step (o k d before)
  (let* ((k (wjs-key-of k)) (old (wjs-number (wjs-get-el o k))) (new (if (consp old) (cons 'big (+ d (cdr old))) (wjs--fit (+ old d)))))
    (if (and (symbolp k) (eq (aref* (symbol-name k)) ?#)) (wjs-put-hidden o k new) (wjs-put-el o k new)) (if before new old)))
(defun wjs-step-before (o k d) (wjs--step o k d t))
(defun wjs-step-after (o k d) (wjs--step o k d nil))

;;; ── Functions and classes ───────────────────────────────────────────────

(defun wjs-native (name length f)
  "Make Lisp function F (THIS ...) known as NAME."
  (let ((h (wjs-holder f))) (wjs-define-hidden h (wjs-k "name") name) (wjs-define-hidden h (wjs-k "length") length) f))
(defun wjs-take-new-target () (prog1 wjs--new-target (setq wjs--new-target nil)))
(defun wjs-arguments (l) (let ((a (wjs-list-array l))) (aset a 3 'Arguments) a))

(defun wjs-construct (f args nt)
  (let* ((m (and (functionp* f) (wjs-meta f))) (kind (and m (wjs-meta-kind m))) make)
    (cond
     ((and (null m) (setq make (and (functionp* f) (let ((h (gethash f wjs--functions))) (and h (wjs--own h 'wjs@construct))))) (not (eq make wjs--none)))
      (let ((o (apply make nt args)))
        ;; a class that extends a built-in one: its own prototype
        (unless (or (eq nt f) (not (recordp o))) (let ((p (wjs-get nt (wjs-k "prototype")))) (when (recordp p) (aset o 1 p))))
        o))
     ((and (recordp f) (eq (aref f 3) 'CallableProxy)) (funcall (aref f 5) 'construct f args nt))
     ((or (null m) (memq kind '(arrow method async gen asyncgen))) (wjs-type-error "%s is not a constructor" (if (functionp* f) (wjs-get f (wjs-k "name")) (wjs-brief f))))
     ((eq kind 'derived) (setq wjs--new-target nt) (let ((o (apply f nil args))) (if (wjs-object-p o) o (wjs-throw-error "ReferenceError" "Must call super constructor in derived class before accessing 'this' or returning from derived constructor"))))
     (t (let* ((p (wjs-get nt (wjs-k "prototype"))) (o (record 'js (if (wjs-object-p p) p (gethash 'Object wjs--protos)) nil 'Object nil nil nil)))
          (when (wjs-meta-nt m) (setq wjs--new-target nt))
          (let ((r (apply f o args))) (if (wjs-object-p r) r o)))))))
(defun wjs-new (f &rest args) (wjs-construct f args f))

(defun wjs-class (ctor extends super fbox hbox)
  "Set up class CTOR; its boxes are told what it and its prototype are."
  (let ((proto (record 'js (gethash 'Object wjs--protos) nil 'Object nil nil nil)))
    (when extends
      (cond ((eq super :null) (aset proto 1 nil))
            ((not (functionp* super)) (wjs-type-error "Class extends value %s is not a constructor or null" (wjs-brief super)))
            (t (aset (wjs-holder ctor) 1 super) (let ((p (wjs-get super (wjs-k "prototype")))) (aset proto 1 (if (eq p :null) nil p))))))
    (wjs-define-hidden proto (wjs-k "constructor") ctor)
    (wjs-define-hidden ctor (wjs-k "prototype") proto)
    (setcar fbox ctor) (setcar hbox proto)
    ctor))
(defun wjs-super-call (f nt args) (wjs-construct (wjs-proto-of f) args (or nt f)))
(defun wjs-init-fields (fields this) (when fields (funcall fields this)))
(defun wjs-super-get (home k this)
  (let ((p (wjs-proto-of home)) (k (wjs--as-name (wjs-key-of k)))) (and p (wjs--find p k this))))

(defun wjs-call (f this &rest args) (if (functionp* f) (apply f this args) (if (and (recordp f) (eq (aref f 3) 'CallableProxy)) (funcall (aref f 5) 'call f args this) (wjs-type-error "%s is not a function" (wjs-brief f)))))

;;; ── Arrays, from Lisp ───────────────────────────────────────────────────

(defsubst wjs-vector-array (v) (record 'js (gethash 'Array wjs--protos) nil 'Array v nil nil (length v)))
(defun wjs-array (&rest all) (wjs-vector-array (vconcat all)))
(defun wjs-literal (e)
  "What literal tree E, all data, stands for."
  (pcase (car e)
    ((or 'num 'str) (nth 1 e)) ('null :null) ('true t) ('false :false)
    ('array (wjs-list-array (mapcar #'wjs-literal (nth 1 e))))
    ('object (let ((o (wjs-object))) (dolist (p (nth 1 e)) (wjs-define o (wjs-key-of (nth 1 (nth 1 p))) (wjs-literal (nth 2 p)))) o))))
(defun wjs-list-array (l) (wjs-vector-array (vconcat l)))
(defun wjs-array-list (a) "Array(-like) A's elements as a list."
  (cond ((and (wjs-array-p a) (null (aref a 5))) (append (if (= (length (aref a 4)) (aref a 7)) (aref a 4) (seq-subseq (aref a 4) 0 (aref a 7))) nil))
        ((or (null a) (eq a :null)) nil)
        (t (let (out) (dotimes (i (wjs-integer (wjs-get a (wjs-k "length")))) (push (wjs-get-el a i) out)) (nreverse out)))))
(defun wjs-push (a v) (let ((n (aref a 7))) (wjs--grow a (1+ n)) (aset (aref a 4) n v)))
(defun wjs-template-object (parts) (let ((a (wjs-list-array (car parts)))) (wjs-define-hidden a (wjs-k "raw") (wjs-list-array (nth 1 parts))) a))

;;; ── Iterators ───────────────────────────────────────────────────────────

;;; [wjs-iter KIND SOURCE I VALUE]: an array and a string are gone through
;;; without an object a step.

(defun wjs-iter (v)
  (cond ((and (wjs-array-p v) (null (aref v 5)) (eq (wjs--own v 'wjs@iterator) wjs--none)) (record 'wjs-iter 'array v 0 nil))
        ((stringp v) (record 'wjs-iter 'string v 0 nil))
        ((or (null v) (eq v :null)) (wjs-type-error "%s is not iterable" (wjs-brief v)))
        (t (let ((f (wjs-get v 'wjs@iterator)))
             (unless (functionp* f) (wjs-type-error "%s is not iterable" (wjs-brief v)))
             (let ((it (funcall f v)))
               (if (and (recordp it) (eq (aref it 3) 'wjs-list-iterator)) (record 'wjs-iter 'lisp (aref it 4) 0 nil)
                 (record 'wjs-iter 'js it 0 nil)))))))
(defun wjs-iter-next (it)
  "The next value of IT, or `wjs--done'."
  (let ((s (aref it 2)) (i (aref it 3)))
    (pcase (aref it 1)
      ('array (if (< i (aref s 7)) (progn (aset it 3 (1+ i)) (aref (aref s 4) i)) 'wjs--done))
      ('string (if (< i (length s)) (progn (aset it 3 (1+ i)) (substring s i (1+ i))) 'wjs--done))
      ('lisp (funcall s))
      ('js (when (eq i 0) (aset it 3 (wjs-get s (wjs-k "next"))))
           (let ((r (funcall (aref it 3) s)))
             (unless (wjs-object-p r) (wjs-type-error "Iterator result %s is not an object" (wjs-brief r)))
             (if (wjs-true (wjs-get r (wjs-k "done"))) (progn (aset it 4 (wjs-get r (wjs-k "value"))) 'wjs--done) (wjs-get r (wjs-k "value")))))
      (_ 'wjs--done))))
(defun wjs-iter-value (it) (aref it 4))
(defun wjs-iter-step (it) (let ((v (wjs-iter-next it))) (if (eq v 'wjs--done) (progn (aset it 1 'over) nil) v)))
(defun wjs-iter-list (it) (let (out v) (while (not (eq (setq v (wjs-iter-next it)) 'wjs--done)) (push v out)) (nreverse out)))
(defun wjs-iter-rest (it) (wjs-list-array (wjs-iter-list it)))
(defun wjs-iter-close (it)
  (when (eq (aref it 1) 'js) (let* ((s (aref it 2)) (f (wjs-get s (wjs-k "return")))) (when (functionp* f) (funcall f s)))))
(defun wjs-spread (v) (if (and (wjs-array-p v) (null (aref v 5))) (wjs-array-list v) (wjs-iter-list (wjs-iter v))))
(defun wjs-list-iterator (next)
  "An iterator object over Lisp function NEXT (`wjs--done' at the end)."
  (wjs-make 'wjs-list-iterator next))
(defun wjs-iterator-of (l) (wjs-list-iterator (lambda () (if l (pop l) 'wjs--done))))
(defun wjs-result (v done) (wjs-object (wjs-k "value") v (wjs-k "done") (wjs-bool done)))

(defun wjs-async-iter (v)
  (let ((f (wjs-get v 'wjs@asyncIterator))) (if (functionp* f) (record 'wjs-iter 'js (funcall f v) 0 nil) (wjs-iter v))))
(defun wjs-async-iter-next (it)
  "What `for await' waits for: a promise of a result."
  (if (eq (aref it 1) 'js) (let ((s (aref it 2))) (funcall (wjs-get s (wjs-k "next")) s))
    (let ((v (wjs-iter-next it))) (if (eq v 'wjs--done) (wjs-result nil t) (wjs-then (wjs-resolved v) (lambda (_ x) (wjs-result x nil)))))))
(defun wjs-iter-result (r) (if (wjs-true (wjs-get r (wjs-k "done"))) 'wjs--done (wjs-get r (wjs-k "value"))))

;;; ── Generators ──────────────────────────────────────────────────────────

(defun wjs-lazy-closure (later &rest captures)
  "A closure of LATER (`wjc--compile-later') over CAPTURES, that is compiled when it is called."
  (if (eq (aref later 1) t) (apply #'make-closure (aref later 0) captures)   ; (one like it has been called)
    (let* ((consts (vector #'wjs--wake nil 'apply nil)) (f (make-byte-code 385 wjs--lazy-code consts 7 (aref later 1))))
        (aset consts 1 (vector f later captures)) (aset consts 3 f) f)))
;; (lambda (this &rest args) (let ((was (wjs--wake CELL))) (apply SELF this args))): WAS, what this one was made of, stays on the stack till it returns
(defconst wjs--lazy-code (unibyte-string 192 193 33 194 195 4 4 35 135))
(defun wjs--wake (cell)
  "Compile the function CELL is of, and make it that; what it was until now."
  (pcase-let ((`[,f ,later ,captures] cell))
    (unless (eq (aref later 1) t) (let* ((how (aref later 0)) (proto (if (consp how) (eemacs--js-compile-later how) (funcall how)))) (aset later 0 proto) (aset later 1 t)))
    (let ((real (apply #'make-closure (aref later 0) captures)))
      (internal-swap-closures f real) real)))
(defun wjs-generator-closure (proto &rest captures)
  "A function that makes a generator of PROTO (web-js-compile.el), or runs it as an async function."
  (let* ((run (apply #'make-closure proto captures)) (m (aref proto 4)) (kind (wjs-meta-kind m)) (size (car (wjs-meta-size m))) (nargs (cadr (wjs-meta-size m))) (rest (cddr (wjs-meta-size m))) f)
    (let ((cell (list nil))) (setq f (make-byte-code 385 wjs--generator-code (vector #'wjs--start cell run kind size nargs rest) 10 m)) (setcar cell f))
    f))
;; (lambda (this &rest args) (wjs--start this args CELL RUN KIND SIZE NARGS REST))
(defconst wjs--generator-code (unibyte-string 192 2 2 193 194 195 196 197 198 38 8 135))

(defun wjs--start (this args cell run kind size nargs rest)
  (let ((frame (make-vector (max size (+ 5 nargs)) nil)) (i 3))
    (aset frame 0 0) (aset frame 2 this)
    (dotimes (_ nargs) (aset frame i (pop args)) (setq i (1+ i)))
    (when rest (aset frame i args))
    (pcase kind
      ('async (let ((p (wjs-make-promise))) (wjs--async-step p run frame nil nil) p))
      (_ (let ((g (wjs-make (if (eq kind 'asyncgen) 'AsyncGenerator 'Generator) (vector run frame nil nil))) (p (wjs-get (car cell) (wjs-k "prototype")))) (when (recordp p) (aset g 1 p)) g)))))

(defun wjs--resume (g mode v)
  "Go on with generator G: (VALUE . DONE)."
  (let* ((d (aref g 4)) (frame (aref d 1)))
    (when (aref d 2) (wjs-type-error "Generator is already running"))
    (cond ((or (eq (aref frame 0) -1) (and (eq (aref frame 0) 0) mode))
           (aset frame 0 -1) (if (eq mode 'throw) (wjs-throw v) (cons (and mode v) t)))
          (t (aset d 2 t)
             (let ((ok nil) r)
               (unwind-protect (setq r (funcall (aref d 0) frame mode v) ok t) (aset d 2 nil) (unless ok (aset frame 0 -1)))
               (cons r (eq (aref frame 1) 'done)))))))
(defun wjs-generator-step (g mode v) (let ((r (wjs--resume g mode v))) (wjs-result (car r) (cdr r))))

(defun wjs--async-step (promise run frame mode v)
  "Go on with an async function until it waits; PROMISE is what it gave."
  (condition-case err
      (let ((r (funcall run frame mode v)))
        (if (eq (aref frame 1) 'done) (wjs-resolve promise r)
          (wjs-settle-with r (lambda (x) (wjs--async-step promise run frame nil x)) (lambda (e) (wjs--async-step promise run frame 'throw e)))))
    (error (wjs-reject promise (wjs-caught err)))))

(defun wjs-async-generator-step (g mode v)
  "The same for an async generator: a promise of the result.  Asked while it runs, it answers in turn."
  (let* ((d (aref g 4)) (p (wjs-make-promise)))
    (aset d 3 (append (aref d 3) (list (list p mode v))))
    (unless (aref d 2) (wjs--async-generator-run g))
    p))
(defun wjs--async-generator-run (g)
  (let* ((d (aref g 4)) (job (car (aref d 3))))
    (when job
      (pcase-let ((`(,p ,mode ,v) job) (frame (aref d 1)))
        (cl-labels ((finish (f) (aset d 2 nil) (aset d 3 (cdr (aref d 3))) (funcall f) (wjs--async-generator-run g))
                    (go (mode v)
                      (condition-case err
                          (if (or (eq (aref frame 0) -1) (and (eq (aref frame 0) 0) mode))
                              (progn (aset frame 0 -1) (finish (lambda () (if (eq mode 'throw) (wjs-reject p v) (wjs-resolve p (wjs-result (and mode v) t))))))
                            (let ((r (funcall (aref d 0) frame mode v)))
                              (pcase (aref frame 1)
                                ('await (wjs-settle-with r (lambda (x) (go nil x)) (lambda (e) (go 'throw e))))
                                (k (finish (lambda () (wjs-resolve p (wjs-result r (eq k 'done)))))))))
                        (error (aset frame 0 -1) (finish (lambda () (wjs-reject p (wjs-caught err))))))))
          (aset d 2 t)
          (go mode v))))))

;;; ── Promises ────────────────────────────────────────────────────────────

;;; A promise's data: [STATE VALUE REACTIONS HANDLED].

(defvar wjs--microtasks nil "(FIRST . LAST-CELL) of what runs when the script is done.")
(defvar wjs-report-function #'ignore "Called with an error nobody caught (a JavaScript value).")

(defun wjs-microtask (f) (let ((c (list f))) (if (car wjs--microtasks) (setcdr (cdr wjs--microtasks) c) (setq wjs--microtasks (cons nil nil)) (setcar wjs--microtasks c)) (setcdr wjs--microtasks c)))
(defun wjs-run-microtasks ()
  (let ((n 0))
    (while (and (car wjs--microtasks) (< n 200000))
      (let ((f (caar wjs--microtasks)))
        (setcar wjs--microtasks (cdar wjs--microtasks)) (setq n (1+ n))
        (condition-case err (funcall f) (error (funcall wjs-report-function (wjs-caught err))))))))

(defun wjs-make-promise () (wjs-make 'Promise (vector 'pending nil nil nil)))
(defsubst wjs-promise-p (x) (and (recordp x) (eq (aref x 3) 'Promise)))
(defun wjs--settle (p state v)
  (let ((d (aref p 4)))
    (when (eq (aref d 0) 'pending)
      (aset d 0 state) (aset d 1 v)
      (let ((all (nreverse (aref d 2)))) (aset d 2 nil)
           (dolist (r all) (let ((f (if (eq state 'fulfilled) (car r) (cdr r)))) (wjs-microtask (lambda () (funcall f v))))))
      (when (and (eq state 'rejected) (not (aref d 3))) (wjs-microtask (lambda () (wjs-microtask (lambda () (unless (aref d 3) (funcall wjs-report-function v))))))))))
(defun wjs-reject (p e) (wjs--settle p 'rejected e))
(defun wjs-resolve (p v)
  "Settle promise P with V, or as V does if that is one."
  (cond ((eq p v) (wjs-reject p (wjs-make-error "TypeError" "Chaining cycle detected for promise")))
        ((wjs-promise-p v) (wjs--react v (lambda (x) (wjs--settle p 'fulfilled x)) (lambda (e) (wjs-reject p e))))
        ((wjs-object-p v)
         (condition-case err
             (let ((then (wjs-get v (wjs-k "then"))))
               (if (not (functionp* then)) (wjs--settle p 'fulfilled v)
                 (wjs-microtask (lambda () (let ((done nil)) (condition-case err (funcall then v (lambda (_ &optional x &rest _) (unless done (setq done t) (wjs-resolve p x)) nil) (lambda (_ &optional e &rest _) (unless done (setq done t) (wjs-reject p e)) nil)) (error (unless done (wjs-reject p (wjs-caught err))))))))))
           (error (wjs-reject p (wjs-caught err)))))
        (t (wjs--settle p 'fulfilled v))))
(defun wjs--react (p ok bad)
  (let ((d (aref p 4)))
    (aset d 3 t)
    (pcase (aref d 0)
      ('pending (aset d 2 (cons (cons ok bad) (aref d 2))))
      ('fulfilled (let ((v (aref d 1))) (wjs-microtask (lambda () (funcall ok v)))))
      (_ (let ((v (aref d 1))) (wjs-microtask (lambda () (funcall bad v))))))))
(defun wjs-resolved (v) (if (wjs-promise-p v) v (let ((p (wjs-make-promise))) (wjs-resolve p v) p)))
(defun wjs-settle-with (v ok bad) (wjs--react (wjs-resolved v) ok bad))
(defun wjs-then (p &optional ok bad)
  "P.then(OK, BAD): functions (THIS VALUE)."
  (let ((q (wjs-make-promise)))
    (cl-flet ((run (f) (lambda (v) (condition-case err (wjs-resolve q (funcall f nil v)) (error (wjs-reject q (wjs-caught err)))))))
      (wjs--react p (if (functionp* ok) (run ok) (lambda (v) (wjs-resolve q v))) (if (functionp* bad) (run bad) (lambda (e) (wjs-reject q e)))))
    q))

;;; ── Modules ─────────────────────────────────────────────────────────────

(defvar wjs-import-function nil "Called with a module's name and who asks; gives a promise of its namespace.")
(defun wjs-import (name from) (if wjs-import-function (funcall wjs-import-function (wjs-string name) from) (wjs-type-error "Modules can't be loaded here")))
(defun wjs-import-meta (url) (wjs-object (wjs-k "url") (or url "")))
(defun wjs-import-ref (cell key)
  "KEY of the module in CELL (its namespace), `*' for all of it."
  (if (eq key '*) (car cell) (wjs-get (car cell) key)))
(defun wjs-namespace-add (ns name box) (wjs--define-slot ns name (record 'wjs-slot nil (lambda (_) (car box)) nil 1)))

(put (wjs-k "prototype") 'wjs-watched t)   ; (a function's is a slot of its own kind: never just put over)

;;; ── Natively ────────────────────────────────────────────────────────────

;;; What scripts do all the time is done by js_runtime.cpp and js_lib.cpp where
;;; those are there; the function here, as NAME/lisp, is what they call for all
;;; but the usual.  (EEMACS_JS_LISP: only the first of the two, to compare.)
(defun wjs--go-native (names)
  "Make each of NAMES (wjs-X) the native eemacs--js-X, where there is one."
  (dolist (f names)
    (let ((native (intern-soft (concat "eemacs--" (substring (symbol-name f) 1)))))
      (when (and native (fboundp native))
        (defalias (intern (concat (symbol-name f) "/lisp")) (indirect-function f))
        (defalias f (symbol-function native))))))
(wjs--go-native '(wjs-get wjs-get-method wjs-get-el wjs-get-method-el wjs-put wjs-put-el wjs-true wjs-same wjs-equal wjs-add wjs-sub wjs-mul wjs-div wjs-rem wjs-inc wjs-dec wjs-lt wjs-gt wjs-le wjs-ge
                   wjs-and wjs-or wjs-xor wjs-shl wjs-shr wjs-ushr wjs-global-ref wjs-array wjs-object wjs-new
                   wjs-typeof wjs-key-of wjs-number wjs-to-number wjs-in wjs-instanceof wjs-list-array wjs-call))
(unless (getenv "EEMACS_JS_LISP")
  (wjs--go-native '(wjs-own-keys wjs-for-in-keys wjs-copy-props wjs-own-p wjs-string wjs-integer wjs-array-list wjs-spread wjs-push wjs-arguments
                     wjs-iter wjs-iter-next wjs-iter-step wjs-lazy-closure)))

(provide 'web-js)
;;; web-js.el ends here
