;;; web-html.el --- HTML's text as a document  -*- lexical-binding: t -*-

;;; A node is a JavaScript object (web-js.el) with a tree's links after its
;;; first seven slots: what a script holds is the node itself.
;;;
;;; The parser follows the standard's tree building where pages depend on it:
;;; tags left out, blocks that end a paragraph, tables, bold that ends inside
;;; another block.  It stops where a script has to run and goes on after.

(require 'cl-lib)
(require 'subr-x)

(defmacro wd-parent (n) `(aref ,n 7))
(defmacro wd-first (n) `(aref ,n 8))
(defmacro wd-last (n) `(aref ,n 9))
(defmacro wd-prev (n) `(aref ,n 10))
(defmacro wd-next (n) `(aref ,n 11))
(defmacro wd-type (n) "1 element, 3 text, 8 comment, 9 document, 10 doctype, 11 fragment." `(aref ,n 12))
(defmacro wd-tag (n) "Its name, a symbol." `(aref ,n 13))
(defmacro wd-attrs (n) "((NAME . VALUE)...), NAME a symbol." `(aref ,n 14))
(defmacro wd-text (n) `(aref ,n 4))
(defmacro wd-style (n) `(aref ,n 15))
(defmacro wd-boxes (n) `(aref ,n 16))
(defmacro wd-ns (n) "nil for HTML, `svg' or `math'." `(aref ,n 17))
(defmacro wd-listeners (n) `(aref ,n 18))
(defmacro wd-doc (n) `(aref ,n 19))
(defmacro wd-state (n) "What it is like now, a plist: :value, :checked, :scroll..." `(aref ,n 20))
(defmacro wd-class-cache (n) `(aref ,n 21))
(defmacro wd-observers (n) `(aref ,n 22))
(defmacro wd-built (n) "The boxes it has, kept: [BOXES PARENT-STYLE SCOPE COUNTERS-BEFORE COUNTERS-AFTER]." `(aref ,n 23))
(defconst wd-size 24)
(defsubst wd-node-p (x) (and (recordp x) (= (length x) wd-size)))
(defsubst wd-element-p (x) (and (recordp x) (= (length x) wd-size) (eq (aref x 12) 1)))

(defvar wd-prototype-function #'ignore "Called with (TYPE TAG NS): the prototype of a node a script may see.")
(defvar wd-document nil "The document new nodes belong to.")
(defvar wd-changed-function #'ignore "Called with (NODE WHAT) when a document changed: `children', `attributes', `text'.")
(defvar wd-inserted-function #'ignore "Called with a node put into the document.")
(defvar wd-removed-function #'ignore "Called with a node taken out of it.")

(defun wd-make (type tag &optional ns)
  (record 'js (funcall wd-prototype-function type tag ns) nil 'Node nil nil nil nil nil nil nil nil type tag nil nil nil ns nil wd-document nil 'none nil nil))
(defsubst wd-element (tag &optional ns) (wd-make 1 tag ns))
(defun wd-text-node (s) (let ((n (wd-make 3 '\#text))) (aset n 4 s) n))
(defun wd-comment (s) (let ((n (wd-make 8 '\#comment))) (aset n 4 s) n))

(defsubst wd-attr (n name) (cdr (assq name (wd-attrs n))))
(defun wd-in-document-p (n) (while (wd-parent n) (setq n (wd-parent n))) (and (eq (wd-type n) 9) (or (null wd-document) (eq n wd-document))))
(defun wd-host (n) "The element whose shadow root N is, or nil." (and (eq (wd-type n) 11) (plist-get (wd-state n) :host)))
(defun wd-connected-p (n) "Is N in the document, or in the shadow of what is?" (let (p) (while (setq p (or (wd-parent n) (wd-host n))) (setq n p)) (eq (wd-type n) 9)))
(defun wd-attach-shadow (n) "Give N a shadow root: it." (let ((r (wd-make 11 '\#shadow-root))) (setf (wd-state r) (list :host n) (wd-state n) (plist-put (wd-state n) :shadow r)) r))
(defun wd-classes (n)
  (let ((c (wd-class-cache n)))
    (if (not (eq c 'none)) c
      (setf (wd-class-cache n) (let ((s (wd-attr n 'class))) (and s (mapcar #'intern (split-string s "[ \t\n\r\f]+" t))))))))
(defun wd-set-attr (n name value)
  (let* ((c (assq name (wd-attrs n))) (old (cdr c)))
    (unless (equal old value)
      (if c (setcdr c value) (setf (wd-attrs n) (nconc (wd-attrs n) (list (cons name value)))))
      (when (eq name 'class) (setf (wd-class-cache n) 'none))
      (when (eq name 'id) (wd--id-changed n old value))
      (funcall wd-changed-function n 'attributes name old))
    value))
(defun wd-remove-attr (n name)
  (let ((c (assq name (wd-attrs n))))
    (when c
      (setf (wd-attrs n) (delq c (wd-attrs n)))
      (when (eq name 'class) (setf (wd-class-cache n) 'none))
      (when (eq name 'id) (wd--id-changed n (cdr c) nil))
      (funcall wd-changed-function n 'attributes name (cdr c)))))

;;; ── The tree ────────────────────────────────────────────────────────────

(defmacro wd-each-child (spec &rest body)
  "BODY with each child of a node: SPEC is (VAR NODE)."
  (declare (indent 1))
  (let ((next (make-symbol "next"))) `(let ((,(car spec) (wd-first ,(cadr spec))) ,next) (while ,(car spec) (setq ,next (wd-next ,(car spec))) ,@body (setq ,(car spec) ,next)))))
(defun wd-children (n) (let ((c (wd-last n)) out) (while c (push c out) (setq c (wd-prev c))) out))
(defun wd-elements (n) (let ((c (wd-last n)) out) (while c (when (eq (wd-type c) 1) (push c out)) (setq c (wd-prev c))) out))
(defun wd-walk (n f)
  "Call F with N and every node under it, in order."
  (funcall f n)
  (let ((c (wd-first n)) next) (while c (setq next (wd-next c)) (wd-walk c f) (setq c next))))
(defun wd-follow (n root)
  "The node after N in document order, inside ROOT."
  (or (wd-first n) (progn (while (and n (not (eq n root)) (null (wd-next n))) (setq n (wd-parent n))) (and n (not (eq n root)) (wd-next n)))))
(defun wd-contains (a b) (while (and b (not (eq a b))) (setq b (wd-parent b))) (and b t))

(defvar wd--ids nil "ID -> the document's nodes with it, of the page at work.")
(defun wd--id-changed (n old new)
  (when (and wd--ids (or old new) (wd-in-document-p n))
    (when old (puthash old (delq n (gethash old wd--ids)) wd--ids))
    (when new (puthash new (append (gethash new wd--ids) (list n)) wd--ids))))
(defun wd-by-id (id)
  (let ((l (gethash id wd--ids)))
    (if (null (cdr l)) (car l) (let ((first (car l))) (dolist (n (cdr l)) (when (wd-before-p n first) (setq first n))) first))))
(defun wd-before-p (a b)
  "Is A before B in the document?"
  (let (pa pb) (let ((n a)) (while n (push n pa) (setq n (wd-parent n)))) (let ((n b)) (while n (push n pb) (setq n (wd-parent n))))
       (while (and pa pb (eq (car pa) (car pb))) (setq pa (cdr pa) pb (cdr pb)))
       (cond ((null pa) t) ((null pb) nil) (t (let ((x (car pa)) r) (while (and x (not (setq r (eq x (car pb))))) (setq x (wd-next x))) r)))))

(defun wd-unlink (n)
  (let ((p (wd-parent n)))
    (when p
      (if (wd-prev n) (setf (wd-next (wd-prev n)) (wd-next n)) (setf (wd-first p) (wd-next n)))
      (if (wd-next n) (setf (wd-prev (wd-next n)) (wd-prev n)) (setf (wd-last p) (wd-prev n)))
      (setf (wd-parent n) nil (wd-prev n) nil (wd-next n) nil))))
(defun wd-link (p n ref)
  "Put N in P before REF (nil: last)."
  (setf (wd-parent n) p (wd-next n) ref (wd-prev n) (if ref (wd-prev ref) (wd-last p)))
  (if (wd-prev n) (setf (wd-next (wd-prev n)) n) (setf (wd-first p) n))
  (if ref (setf (wd-prev ref) n) (setf (wd-last p) n)))

(defun wd-remove (n)
  (let ((p (wd-parent n)))
    (when p
      (let ((in (wd-connected-p p)))
        (when (and in wd--ids (wd-in-document-p p)) (wd-walk n (lambda (x) (when (and (eq (wd-type x) 1) (wd-attr x 'id)) (let ((id (wd-attr x 'id))) (puthash id (delq x (gethash id wd--ids)) wd--ids))))))
        (wd-unlink n)
        (when in (funcall wd-removed-function n)))
      (funcall wd-changed-function p 'children n nil))))
(defun wd-insert (p n ref)
  "Put N (or a fragment's nodes) in P before REF; N."
  (if (eq (wd-type n) 11) (dolist (c (wd-children n)) (wd-insert p c ref))
    (when (eq n ref) (setq ref (wd-next n)))
    (when (wd-parent n) (wd-remove n))
    (wd-link p n ref)
    (when (wd-connected-p p)
      (when (and wd--ids (wd-in-document-p p)) (wd-walk n (lambda (x) (when (and (eq (wd-type x) 1) (wd-attr x 'id)) (let ((id (wd-attr x 'id))) (puthash id (append (gethash id wd--ids) (list x)) wd--ids))))))
      (funcall wd-inserted-function n))
    (funcall wd-changed-function p 'children nil n))
  n)
(defsubst wd-append (p n) (wd-insert p n nil))

(defun wd-text-content (n)
  (if (memq (wd-type n) '(3 8)) (wd-text n)
    (let (out) (wd-walk n (lambda (x) (when (eq (wd-type x) 3) (push (wd-text x) out)))) (apply #'concat (nreverse out)))))
(defun wd-clone (n deep)
  (let ((c (let ((wd-document (wd-doc n))) (wd-make (wd-type n) (wd-tag n) (wd-ns n)))))
    (setf (wd-text c) (and (memq (wd-type n) '(3 8)) (wd-text n)) (wd-attrs c) (mapcar (lambda (a) (cons (car a) (cdr a))) (wd-attrs n)))
    (let ((v (plist-get (wd-state n) :content))) (when v (setf (wd-state c) (list :content (if deep (wd-clone v t) (wd-make 11 '\#fragment))))))
    (when deep (wd-each-child (k n) (wd-link c (wd-clone k t) nil)))
    c))

;;; ── Entities ────────────────────────────────────────────────────────────

(defconst wh--entities
  (let ((h (make-hash-table :test 'equal)) (l (split-string "amp 38 lt 60 gt 62 quot 34 apos 39 nbsp 160 iexcl 161 cent 162 pound 163 curren 164 yen 165 brvbar 166 sect 167 uml 168 copy 169 ordf 170 laquo 171 not 172 shy 173 reg 174 macr 175 deg 176 plusmn 177 sup2 178 sup3 179 acute 180 micro 181 para 182 middot 183 cedil 184 sup1 185 ordm 186 raquo 187 frac14 188 frac12 189 frac34 190 iquest 191 Agrave 192 Aacute 193 Acirc 194 Atilde 195 Auml 196 Aring 197 AElig 198 Ccedil 199 Egrave 200 Eacute 201 Ecirc 202 Euml 203 Igrave 204 Iacute 205 Icirc 206 Iuml 207 ETH 208 Ntilde 209 Ograve 210 Oacute 211 Ocirc 212 Otilde 213 Ouml 214 times 215 Oslash 216 Ugrave 217 Uacute 218 Ucirc 219 Uuml 220 Yacute 221 THORN 222 szlig 223 agrave 224 aacute 225 acirc 226 atilde 227 auml 228 aring 229 aelig 230 ccedil 231 egrave 232 eacute 233 ecirc 234 euml 235 igrave 236 iacute 237 icirc 238 iuml 239 eth 240 ntilde 241 ograve 242 oacute 243 ocirc 244 otilde 245 ouml 246 divide 247 oslash 248 ugrave 249 uacute 250 ucirc 251 uuml 252 yacute 253 thorn 254 yuml 255 OElig 338 oelig 339 Scaron 352 scaron 353 Yuml 376 fnof 402 circ 710 tilde 732 Alpha 913 Beta 914 Gamma 915 Delta 916 Epsilon 917 Zeta 918 Eta 919 Theta 920 Iota 921 Kappa 922 Lambda 923 Mu 924 Nu 925 Xi 926 Omicron 927 Pi 928 Rho 929 Sigma 931 Tau 932 Upsilon 933 Phi 934 Chi 935 Psi 936 Omega 937 alpha 945 beta 946 gamma 947 delta 948 epsilon 949 zeta 950 eta 951 theta 952 iota 953 kappa 954 lambda 955 mu 956 nu 957 xi 958 omicron 959 pi 960 rho 961 sigmaf 962 sigma 963 tau 964 upsilon 965 phi 966 chi 967 psi 968 omega 969 ensp 8194 emsp 8195 thinsp 8201 zwnj 8204 zwj 8205 lrm 8206 rlm 8207 ndash 8211 mdash 8212 lsquo 8216 rsquo 8217 sbquo 8218 ldquo 8220 rdquo 8221 bdquo 8222 dagger 8224 Dagger 8225 bull 8226 hellip 8230 permil 8240 prime 8242 Prime 8243 lsaquo 8249 rsaquo 8250 oline 8254 frasl 8260 euro 8364 image 8465 weierp 8472 real 8476 trade 8482 alefsym 8501 larr 8592 uarr 8593 rarr 8594 darr 8595 harr 8596 crarr 8629 lArr 8656 uArr 8657 rArr 8658 dArr 8659 hArr 8660 forall 8704 part 8706 exist 8707 empty 8709 nabla 8711 isin 8712 notin 8713 ni 8715 prod 8719 sum 8721 minus 8722 lowast 8727 radic 8730 prop 8733 infin 8734 ang 8736 and 8743 or 8744 cap 8745 cup 8746 int 8747 there4 8756 sim 8764 cong 8773 asymp 8776 ne 8800 equiv 8801 le 8804 ge 8805 sub 8834 sup 8835 nsub 8836 sube 8838 supe 8839 oplus 8853 otimes 8855 perp 8869 sdot 8901 lceil 8968 rceil 8969 lfloor 8970 rfloor 8971 lang 9001 rang 9002 loz 9674 spades 9824 clubs 9827 hearts 9829 diams 9830 star 9734 starf 9733 check 10003 cross 10007 phone 9742 num 35 dollar 36 percnt 37 lpar 40 rpar 41 ast 42 plus 43 comma 44 period 46 sol 47 colon 58 semi 59 equals 61 quest 63 commat 64 lsqb 91 lbrack 91 bsol 92 rsqb 93 rbrack 93 lowbar 95 grave 96 lbrace 123 lcub 123 verbar 124 vert 124 rbrace 125 rcub 125 Tab 9 NewLine 10 excl 33 hyphen 8208 dash 8208 numsp 8199 hairsp 8202 rarrw 8605 rtrif 9656 ltrif 9666 utri 9653 dtri 9663 caron 711 breve 728 inodot 305 Zcaron 381 zcaron 382 Lstrok 321 lstrok 322 Sacute 346 sacute 347 Zacute 377 zacute 378 Zdot 379 zdot 380 Cacute 262 cacute 263 Nacute 323 nacute 324 Aogon 260 aogon 261 Eogon 280 eogon 281 Ccaron 268 ccaron 269 Ecaron 282 ecaron 283 Rcaron 344 rcaron 345 Uring 366 uring 367")))
    (while l (puthash (pop l) (string (string-to-number (pop l))) h)) h))

(defun wh-decode (s &optional attribute)
  "S with its character references meant."
  (if (not (string-search "&" s)) s
    (let ((case-fold-search nil))
      (replace-regexp-in-string
       "&\\(?:#\\([0-9]+\\);?\\|#[xX]\\([0-9a-fA-F]+\\);?\\|\\([a-zA-Z][a-zA-Z0-9]*\\)\\(;\\)?=?\\)"
       (lambda (m)
         (let ((d (match-string 1 m)) (x (match-string 2 m)) (n (match-string 3 m)) (semi (match-string 4 m)) (eq (string-suffix-p "=" m)))
           (if n (let ((v (gethash n wh--entities)))
                   (cond ((and v semi) (concat v (if eq "=" ""))) ((or attribute (null semi)) (let ((v (and (not (and attribute eq)) (member n '("amp" "lt" "gt" "quot" "nbsp" "copy" "reg" "middot" "raquo" "laquo")) (gethash n wh--entities)))) (if v (concat v (if eq "=" "")) m))) (v v) (t m)))
             (let ((c (if d (string-to-number d) (string-to-number x 16))))
               (string (cond ((or (= c 0) (> c #x10ffff) (<= #xd800 c #xdfff)) #xfffd) ((<= 128 c 159) (or (cdr (assq c '((128 . 8364) (130 . 8218) (132 . 8222) (133 . 8230) (145 . 8216) (146 . 8217) (147 . 8220) (148 . 8221) (149 . 8226) (150 . 8211) (151 . 8212) (153 . 8482)))) c)) (t c)))))))
       s t t))))

(defun wh-escape (s &optional attribute)
  (if (not (string-match-p "[&<>\"\u00a0]" s)) s
    (let ((s (string-replace "\u00a0" "&nbsp;" (string-replace "&" "&amp;" s)))) (if attribute (string-replace "\"" "&quot;" s) (string-replace ">" "&gt;" (string-replace "<" "&lt;" s))))))

;;; ── Tags ────────────────────────────────────────────────────────────────

(defmacro wh--deftags (name &rest tags) `(progn (dolist (s ',tags) (put s ',name t))))
(wh--deftags wh-void area base br col embed hr img input link meta param source track wbr basefont bgsound frame keygen)
(wh--deftags wh-raw script style xmp iframe noembed noframes)
(wh--deftags wh-ends-p address article aside blockquote center details dialog dir div dl fieldset figcaption figure footer header hgroup main menu nav ol p search section summary ul h1 h2 h3 h4 h5 h6 pre listing form table hr plaintext xmp li dd dt)
(wh--deftags wh-block address article aside blockquote button center details dialog dir div dl fieldset figcaption figure footer header hgroup listing main menu nav ol pre search section summary ul form)
(wh--deftags wh-formatting a b big code em font i nobr s small strike strong tt u)
(wh--deftags wh-special address applet area article aside base basefont bgsound blockquote body br button caption center col colgroup dd details dir div dl dt embed fieldset figcaption figure footer form frame frameset h1 h2 h3 h4 h5 h6 head header hgroup hr html iframe img input li link listing main marquee menu meta nav noembed noframes noscript object ol p param plaintext pre script section select source style summary table tbody td template textarea tfoot th thead title tr track ul wbr xmp)
(wh--deftags wh-scope applet caption html table td th marquee object template)
(wh--deftags wh-head base link meta script style title noscript template basefont bgsound)

(cl-defstruct (wh-parser (:constructor wh-parser-make) (:copier nil))
  (s "") (pos 0) document html head body open formatting fragment on-script stop form foster skip-newline scripting
  more)   ; t: the text goes on, what isn't whole yet waits; `write': it doesn't, but it isn't the document's end

(defvar wh nil "The parser at work.")
(defsubst wh--top () (car (wh-parser-open wh)))
(defsubst wh--top-tag () (let ((n (car (wh-parser-open wh)))) (and n (wd-tag n))))

(defun wh--place ()
  "(PARENT . BEFORE) where the next node goes: beside a table when it doesn't belong in one."
  (let ((top (wh--top)))
    (if (and (wh-parser-foster wh) (memq (wd-tag top) '(table tbody thead tfoot tr)))
        (let ((table (seq-find (lambda (n) (eq (wd-tag n) 'table)) (wh-parser-open wh)))) (if (and table (wd-parent table)) (cons (wd-parent table) table) (cons top nil)))
      (cons (if (eq (wd-tag top) 'template) (or (plist-get (wd-state top) :content) top) top) nil))))
(defun wh--insert (n) (let ((p (wh--place))) (if (wd-connected-p (car p)) (wd-insert (car p) n (cdr p)) (wd-link (car p) n (cdr p))) n))
(defun wh--push (tag attrs &optional ns)
  "Open an element."
  (let ((n (wd-element tag ns)))
    (setf (wd-attrs n) attrs)
    (if (and (eq tag 'template) (assq 'shadowrootmode attrs) (not (wh-parser-fragment wh)) (eq (wd-type (wh--top)) 1) (null (plist-get (wd-state (wh--top)) :shadow)))
        (setf (wd-state n) (list :content (wd-attach-shadow (wh--top))))   ; (it isn't in the tree itself)
      (when (and (eq tag 'template) (null ns)) (setf (wd-state n) (list :content (wd-make 11 '\#fragment))))
      (wh--insert n))
    (push n (wh-parser-open wh)) n))
(defun wh--pop () (pop (wh-parser-open wh)))
(defun wh--pop-to (tag) "Close up to and with TAG." (while (and (cdr (wh-parser-open wh)) (not (eq (wd-tag (wh--pop)) tag)))))

(defun wh--in-scope (tag &optional more)
  "Is TAG open, nothing between that hides it (MORE: that too)?"
  (let ((l (wh-parser-open wh)) r)
    (while l (let ((x (wd-tag (car l)))) (cond ((if (consp tag) (memq x tag) (eq x tag)) (setq r t l nil)) ((or (get x 'wh-scope) (memq x more) (wd-ns (car l))) (setq l nil)) (t (setq l (cdr l)))))) r))
(defun wh--in-table-scope (tag) (let ((l (wh-parser-open wh)) r) (while l (let ((x (wd-tag (car l)))) (cond ((if (consp tag) (memq x tag) (eq x tag)) (setq r t l nil)) ((memq x '(html table template)) (setq l nil)) (t (setq l (cdr l)))))) r))
(defun wh--implied-end (&optional but) (while (and (memq (wh--top-tag) '(dd dt li optgroup option p rb rp rt rtc)) (not (eq (wh--top-tag) but))) (wh--pop)))
(defun wh--close-p () (when (wh--in-scope 'p '(button)) (wh--implied-end 'p) (wh--pop-to 'p)))

(defun wh--reconstruct ()
  "Open again the bold, links... that a block's end closed."
  (let ((l (wh-parser-formatting wh)) again)
    (while (and l (not (eq (car l) 'marker)) (not (memq (car l) (wh-parser-open wh)))) (push l again) (setq l (cdr l)))
    (dolist (c again) (let ((n (car c))) (setcar c (wh--push (wd-tag n) (copy-alist (wd-attrs n))))))))
(defun wh--clear-formatting () (let ((l (wh-parser-formatting wh))) (while (and l (not (eq (pop l) 'marker)))) (setf (wh-parser-formatting wh) l)))

(defun wh--adopt (tag)
  "The end of formatting element TAG, wherever it was opened."
  (if (and (eq (wh--top-tag) tag) (not (memq (wh--top) (wh-parser-formatting wh)))) (wh--pop)
    (let ((n 0) (go t))
      (while (and go (< n 8))
        (setq n (1+ n))
        (let* ((f (let ((l (wh-parser-formatting wh)) r) (while (and l (not r) (not (eq (car l) 'marker))) (when (eq (wd-tag (car l)) tag) (setq r (car l))) (setq l (cdr l))) r))
               (above (and f (memq f (wh-parser-open wh)) (seq-take-while (lambda (x) (not (eq x f))) (wh-parser-open wh)))) (block (and above (car (last (seq-filter (lambda (x) (and (get (wd-tag x) 'wh-special) (null (wd-ns x)))) above))))))
          (cond
           ((null f) (setq go nil) (when (= n 1) (wh--any-end tag)))
           ((not (memq f (wh-parser-open wh))) (setf (wh-parser-formatting wh) (delq f (wh-parser-formatting wh))) (setq go nil))
           ((not (wh--in-scope tag)) (setq go nil))
           ((null block) (while (not (eq (wh--pop) f))) (setf (wh-parser-formatting wh) (delq f (wh-parser-formatting wh))) (setq go nil))
           (t
            (let* ((open (wh-parser-open wh)) (common (cadr (memq f open))) (last block) (i 0) (mark (memq f (wh-parser-formatting wh))))
              ;; the elements between the formatting one and the block, from the block outwards
              (dolist (x (let ((l (cdr (memq block open)))) (seq-take-while (lambda (y) (not (eq y f))) l)))
                (setq i (1+ i))
                (if (or (> i 3) (not (memq x (wh-parser-formatting wh))))
                    (progn (setf (wh-parser-formatting wh) (delq x (wh-parser-formatting wh))) (setf (wh-parser-open wh) (delq x (wh-parser-open wh))))
                  (let ((c (wd-element (wd-tag x)))) (setf (wd-attrs c) (copy-alist (wd-attrs x)))
                       (setcar (memq x (wh-parser-formatting wh)) c) (setcar (memq x (wh-parser-open wh)) c)
                       (wd-unlink last) (wd-link c last nil) (setq last c))))
              (wd-unlink last)
              (if (memq (wd-tag common) '(table tbody tfoot thead tr))
                  (let ((table (seq-find (lambda (y) (eq (wd-tag y) 'table)) (wh-parser-open wh)))) (if (and table (wd-parent table)) (wd-link (wd-parent table) last table) (wd-link common last nil)))
                (wd-link common last nil))
              (let ((c (wd-element (wd-tag f)))) (setf (wd-attrs c) (copy-alist (wd-attrs f)))
                   (dolist (k (wd-children block)) (wd-unlink k) (wd-link c k nil))
                   (wd-link block c nil)
                   (when mark (setcar mark c))
                   (setf (wh-parser-open wh) (delq f (wh-parser-open wh)))
                   (let ((at (memq block (wh-parser-open wh)))) (if (eq at (wh-parser-open wh)) (push c (wh-parser-open wh)) (let ((l (wh-parser-open wh))) (while (not (eq (cdr l) at)) (setq l (cdr l))) (setcdr l (cons c at))))))))))))))

(defun wh--any-end (tag)
  (let ((l (wh-parser-open wh)))
    (while l
      (let ((n (car l)))
        (cond ((eq (wd-tag n) tag) (wh--implied-end tag) (while (not (eq (wh--pop) n))) (setq l nil))
              ((and (get (wd-tag n) 'wh-special) (null (wd-ns n))) (setq l nil))
              (t (setq l (cdr l))))))))

;;; ── Building ────────────────────────────────────────────────────────────

(defun wh--need-html () (unless (wh-parser-html wh) (let ((n (wd-element 'html))) (wd-link (wh-parser-document wh) n nil) (setf (wh-parser-html wh) n (wh-parser-open wh) (list n)))))
(defun wh--need-head () (wh--need-html) (unless (wh-parser-head wh) (setf (wh-parser-head wh) (wh--push 'head nil))))
(defun wh--need-body (&optional attrs)
  (unless (or (wh-parser-body wh) (wh-parser-fragment wh))
    (wh--need-head)
    (while (cdr (wh-parser-open wh)) (wh--pop))
    (setf (wh-parser-body wh) (wh--push 'body attrs))
    (when wd--ids (when (wd-attr (wh-parser-body wh) 'id) (wd--id-changed (wh-parser-body wh) nil (wd-attr (wh-parser-body wh) 'id))))))

(defun wh--characters (s)
  (when (wh-parser-skip-newline wh) (setf (wh-parser-skip-newline wh) nil) (when (string-prefix-p "\n" s) (setq s (substring s 1))))
  (unless (string-empty-p s)
    (let ((blank (not (string-match-p "[^ \t\n\r\f]" s))))
      (cond
       ((and (not (wh-parser-body wh)) (not (wh-parser-fragment wh)) (null (wd-ns* (wh--top))))
        ;; space in the head and after it is kept, before it isn't
        (let ((n (string-match "[^ \t\n\r\f]\\|\\'" s)))
          (when (and (> n 0) (wh-parser-head wh)) (wh--add-text (substring s 0 n)))
          (unless blank (wh--need-body) (wh--characters (substring s n)))))
       ((and (memq (wh--top-tag) '(table tbody thead tfoot tr)) (null (wd-ns (wh--top))))
        (if blank (wh--add-text s) (setf (wh-parser-foster wh) t) (wh--reconstruct) (wh--add-text s) (setf (wh-parser-foster wh) nil)))
       ((eq (wh--top-tag) 'colgroup) (unless blank (wh--pop) (wh--characters s)))
       (t (unless (or (wd-ns (wh--top)) blank) (wh--reconstruct)) (wh--add-text s))))))
(defun wd-ns* (n) (and n (wd-ns n)))
(defun wh--add-text (s)
  (let* ((p (wh--place)) (last (if (cdr p) (wd-prev (cdr p)) (wd-last (car p)))))
    (if (and last (eq (wd-type last) 3)) (setf (wd-text last) (concat (wd-text last) s)) (wh--insert (wd-text-node s)))))

(defconst wh--svg-names
  (let ((h (make-hash-table :test 'eq)))
    (dolist (n '("viewBox" "preserveAspectRatio" "linearGradient" "radialGradient" "clipPath" "gradientUnits" "gradientTransform" "foreignObject" "textPath" "feGaussianBlur" "feOffset" "feBlend" "feColorMatrix" "feComposite" "feFlood" "feMerge" "feMergeNode" "stdDeviation" "patternUnits" "patternTransform" "patternContentUnits" "clipPathUnits" "maskUnits" "maskContentUnits" "markerWidth" "markerHeight" "markerUnits" "refX" "refY" "spreadMethod" "startOffset" "textLength" "pathLength" "animateTransform" "animateMotion" "attributeName" "repeatCount" "keyTimes" "calcMode" "baseFrequency" "numOctaves" "tableValues" "feTurbulence" "feDropShadow" "feComponentTransfer" "feFuncA" "feFuncR" "feFuncG" "feFuncB"))
      (puthash (intern (downcase n)) (intern n) h)) h))
(defsubst wh--svg-name (s) (gethash s wh--svg-names s))

(defun wh--start (tag attrs closed)
  "Start tag TAG; CLOSED: it ends with />."
  (setf (wh-parser-skip-newline wh) nil)
  (let ((top (wh--top)))
    (cond
     ;; inside an <svg>
     ((and top (wd-ns top) (not (memq tag '(b big blockquote body br center code dd div dl dt em embed h1 h2 h3 h4 h5 h6 head hr i img li listing menu meta nobr ol p pre ruby s small span strong strike sub sup table tt u ul var)))
           (not (memq (wd-tag top) '(foreignObject desc title annotation-xml))))
      (wh--push (if (eq (wd-ns top) 'svg) (wh--svg-name tag) tag) (mapc (lambda (a) (setcar a (wh--svg-name (car a)))) attrs) (wd-ns top))
      (when closed (wh--pop)))
     (t
      (when (and top (wd-ns top) (not (memq (wd-tag top) '(foreignObject desc title annotation-xml)))) (while (wd-ns (wh--top)) (wh--pop)))
      (wh--start-html tag attrs closed)))))

(defun wh--start-html (tag attrs closed)
  (pcase tag
    ('html (wh--need-html) (dolist (a attrs) (unless (assq (car a) (wd-attrs (wh-parser-html wh))) (setf (wd-attrs (wh-parser-html wh)) (append (wd-attrs (wh-parser-html wh)) (list a))))) (setf (wd-class-cache (wh-parser-html wh)) 'none))
    ('head (unless (wh-parser-fragment wh) (wh--need-html) (unless (wh-parser-head wh) (setf (wh-parser-head wh) (wh--push 'head attrs)))))
    ('body (unless (wh-parser-fragment wh)
             (if (wh-parser-body wh) (dolist (a attrs) (unless (assq (car a) (wd-attrs (wh-parser-body wh))) (wd-set-attr (wh-parser-body wh) (car a) (cdr a)))) (wh--need-body attrs))))
    ((and (or 'frameset 'frame) (guard (wh-parser-body wh))))
    ((guard (and (not (wh-parser-body wh)) (not (wh-parser-fragment wh)) (get tag 'wh-head)))
     (wh--need-head)
     (unless (or (memq (wh-parser-head wh) (wh-parser-open wh)) (cdr (wh-parser-open wh))) (push (wh-parser-head wh) (wh-parser-open wh)))
     (wh--put tag attrs)
     (unless (get tag 'wh-void) nil))
    (_
     (wh--need-body)
     (cond
      ;; tables
      ((memq tag '(caption colgroup col tbody thead tfoot tr td th))
       (when (or (wh--in-table-scope 'table) (wh-parser-fragment wh))
         (pcase tag
           ((or 'td 'th)
            (when (wh--in-table-scope '(td th)) (wh--close-cell))
            (while (not (memq (wh--top-tag) '(tr tbody thead tfoot table html template))) (wh--pop))
            (when (memq (wh--top-tag) '(table)) (wh--push 'tbody nil)) (when (memq (wh--top-tag) '(tbody thead tfoot)) (wh--push 'tr nil))
            (wh--push tag attrs) (push 'marker (wh-parser-formatting wh)))
           ('tr (when (wh--in-table-scope '(td th)) (wh--close-cell)) (when (wh--in-table-scope 'tr) (wh--pop-to 'tr))
                (while (not (memq (wh--top-tag) '(tbody thead tfoot table html template))) (wh--pop))
                (when (eq (wh--top-tag) 'table) (wh--push 'tbody nil)) (wh--push tag attrs))
           ('col (if (eq (wh--top-tag) 'colgroup) nil (while (not (memq (wh--top-tag) '(table html template))) (wh--pop)) (when (eq (wh--top-tag) 'table) (wh--push 'colgroup nil))) (wh--push tag attrs) (wh--pop))
           (_ (when (wh--in-table-scope '(td th)) (wh--close-cell)) (while (not (memq (wh--top-tag) '(table html template))) (wh--pop)) (wh--push tag attrs) (when (eq tag 'caption) (push 'marker (wh-parser-formatting wh)))))))
      ((and (memq (wh--top-tag) '(table tbody thead tfoot tr)) (not (memq tag '(script style template form input table))))
       (setf (wh-parser-foster wh) t) (wh--in-body tag attrs closed) (setf (wh-parser-foster wh) nil))
      ((and (eq (wh--top-tag) 'colgroup) (not (eq tag 'template))) (wh--pop) (wh--start-html tag attrs closed))
      (t (wh--in-body tag attrs closed))))))

(defun wh--close-cell () (wh--implied-end) (while (not (memq (wd-tag (wh--pop)) '(td th html)))) (wh--clear-formatting))

(defun wh--in-body (tag attrs closed)
  (cond
   ((eq tag 'svg) (wh--reconstruct) (wh--push 'svg (mapc (lambda (a) (setcar a (wh--svg-name (car a)))) attrs) 'svg) (when closed (wh--pop)))
   ((eq tag 'math) (wh--reconstruct) (wh--push 'math attrs 'math) (when closed (wh--pop)))
   ((memq tag '(li dd dt))
    (let ((l (wh-parser-open wh)) (these (if (eq tag 'li) '(li) '(dd dt))))
      (while l (let ((x (wd-tag (car l)))) (cond ((memq x these) (wh--implied-end x) (wh--pop-to x) (setq l nil)) ((and (get x 'wh-special) (not (memq x '(address div p)))) (setq l nil)) (t (setq l (cdr l)))))))
    (wh--close-p) (wh--push tag attrs))
   ((memq tag '(h1 h2 h3 h4 h5 h6)) (wh--close-p) (when (memq (wh--top-tag) '(h1 h2 h3 h4 h5 h6)) (wh--pop)) (wh--push tag attrs))
   ((eq tag 'form) (when (or (null (wh-parser-form wh)) (seq-some (lambda (n) (eq (wd-tag n) 'template)) (wh-parser-open wh))) (wh--close-p) (setf (wh-parser-form wh) (wh--push tag attrs))))
   ((eq tag 'button) (when (wh--in-scope 'button) (wh--implied-end) (wh--pop-to 'button)) (wh--reconstruct) (wh--push tag attrs))
   ((eq tag 'table) (wh--close-p) (wh--push tag attrs))
   ((eq tag 'a) (when (let ((l (wh-parser-formatting wh)) r) (while (and l (not (eq (car l) 'marker))) (when (eq (wd-tag (car l)) 'a) (setq r t)) (setq l (cdr l))) r) (wh--adopt 'a)) (wh--reconstruct) (push (wh--push tag attrs) (wh-parser-formatting wh)))
   ((get tag 'wh-formatting) (wh--reconstruct) (push (wh--push tag attrs) (wh-parser-formatting wh)))
   ((memq tag '(option optgroup)) (when (eq (wh--top-tag) 'option) (wh--pop)) (when (and (eq tag 'optgroup) (eq (wh--top-tag) 'optgroup)) (wh--pop)) (wh--reconstruct) (wh--push tag attrs))
   ((memq tag '(rb rt rp rtc)) (when (wh--in-scope 'ruby) (wh--implied-end 'rtc)) (wh--push tag attrs))
   ((eq tag 'hr) (wh--close-p) (when (memq (wh--top-tag) '(option)) (wh--pop)) (wh--push tag attrs) (wh--pop))
   ((eq tag 'image) (wh--in-body 'img attrs closed))
   (t (when (or (get tag 'wh-block) (get tag 'wh-ends-p)) (wh--close-p))
      (unless (or (get tag 'wh-block) (memq tag '(p script style link meta template title base))) (wh--reconstruct))
      (wh--put tag attrs))))

(defun wh--raw-end (s from tag) (if (fboundp 'eemacs--html-end-of) (eemacs--html-end-of s from (symbol-name tag)) (let ((case-fold-search t)) (string-match (format "</%s[ \t\n\r\f/>]" tag) s from))))
(defun wh--raw-p (tag) (or (get tag 'wh-raw) (memq tag '(textarea title)) (and (eq tag 'noscript) (wh-parser-scripting wh))))
(defun wh--put (tag attrs)
  "Open TAG as it is; raw text goes in at once, a script runs."
  (let ((n (wh--push tag attrs)))
    (cond
     ((get tag 'wh-void) (wh--pop))
     ((wh--raw-p tag)
      (let* ((s (wh-parser-s wh)) (from (wh-parser-pos wh)) (e (wh--raw-end s from tag)) (end (or e (length s))) (text (substring s from end)))
        (setf (wh-parser-pos wh) (if e (let ((c (string-search ">" s e))) (if c (1+ c) (length s))) (length s)))
        (when (eq tag 'textarea) (setq text (string-remove-prefix "\n" text)))
        (when (memq tag '(textarea title)) (setq text (wh-decode text)))
        (unless (string-empty-p text) (wd-link n (wd-text-node text) nil))
        (wh--pop)
        (when (memq tag '(style script)) (funcall wd-changed-function n 'children nil nil))
        (when (and (eq tag 'script) (wh-parser-on-script wh)) (funcall (wh-parser-on-script wh) n))))
     ((memq tag '(pre listing)) (setf (wh-parser-skip-newline wh) t)))))

(defun wh--end (tag)
  (setf (wh-parser-skip-newline wh) nil)
  (let ((top (wh--top)))
    (cond
     ((and top (wd-ns top))
      (let ((l (wh-parser-open wh)) (name (if (eq (wd-ns top) 'svg) (wh--svg-name tag) tag)))
        (while (and l (wd-ns (car l)) (not (eq (wd-tag (car l)) name))) (setq l (cdr l)))
        (if (and l (wd-ns (car l))) (let ((n (car l))) (while (not (eq (wh--pop) n)))) (when (and l (eq (wd-tag (car l)) name)) (while (wd-ns (wh--top)) (wh--pop)) (wh--end tag)))))
     ((and (not (wh-parser-body wh)) (not (wh-parser-fragment wh)))
      (pcase tag ('head (when (memq (wh-parser-head wh) (wh-parser-open wh)) (wh--pop-to 'head))) ((or 'noscript 'template) (when (wh--in-scope tag) (wh--pop-to tag))) ((or 'body 'html 'br) (wh--need-body) (when (eq tag 'br) (wh--start 'br nil nil)))))
     (t
      (pcase tag
        ((or 'body 'html))
        ('p (unless (wh--in-scope 'p '(button)) (wh--push 'p nil)) (wh--close-p))
        ('br (wh--start 'br nil nil))
        ((or 'li) (when (wh--in-scope tag '(ol ul)) (wh--implied-end tag) (wh--pop-to tag)))
        ((or 'dd 'dt) (when (wh--in-scope tag) (wh--implied-end tag) (wh--pop-to tag)))
        ((or 'h1 'h2 'h3 'h4 'h5 'h6) (when (wh--in-scope '(h1 h2 h3 h4 h5 h6)) (wh--implied-end) (while (not (memq (wd-tag (wh--pop)) '(h1 h2 h3 h4 h5 h6))))))
        ('form (let ((f (wh-parser-form wh))) (setf (wh-parser-form wh) nil) (when (memq f (wh-parser-open wh)) (wh--implied-end) (setf (wh-parser-open wh) (delq f (wh-parser-open wh))))))
        ((guard (get tag 'wh-formatting)) (wh--adopt tag))
        ((or 'td 'th) (when (wh--in-table-scope tag) (wh--implied-end) (wh--pop-to tag) (wh--clear-formatting)))
        ('tr (when (wh--in-table-scope 'tr) (wh--pop-to 'tr)))
        ((or 'tbody 'thead 'tfoot 'table) (when (wh--in-table-scope tag) (when (wh--in-table-scope '(td th)) (wh--close-cell)) (wh--pop-to tag)))
        ((or 'caption 'colgroup) (when (wh--in-table-scope tag) (wh--pop-to tag) (when (eq tag 'caption) (wh--clear-formatting))))
        ('template (when (seq-some (lambda (n) (eq (wd-tag n) 'template)) (wh-parser-open wh)) (wh--pop-to 'template)))
        ((guard (get tag 'wh-block)) (when (wh--in-scope tag) (wh--implied-end) (wh--pop-to tag)))
        (_ (wh--any-end tag)))))))

;;; ── Reading ─────────────────────────────────────────────────────────────

(defun wh--attributes (s i)
  "The attributes at I: (ATTRS END CLOSED)."
  (let ((n (length s)) attrs closed (go t))
    (while go
      (string-match "[ \t\n\r\f/]*" s i)
      (setq closed (and (> (match-end 0) i) (eq (aref s (1- (match-end 0))) ?/)) i (match-end 0))
      (cond ((>= i n) (setq go nil)) ((eq (aref s i) ?>) (setq i (1+ i) go nil))
            (t (string-match "=?[^ \t\n\r\f/>=]*" s i)
               (let ((name (intern (downcase (substring s i (match-end 0))))) (value ""))
                 (setq i (match-end 0))
                 (when (eq (string-match "[ \t\n\r\f]*=[ \t\n\r\f]*" s i) i)
                   (setq i (match-end 0))
                   (let ((q (and (< i n) (aref s i))) e)
                     (if (memq q '(?\" ?\')) (setq e (or (string-search (if (eq q ?\") "\"" "'") s (1+ i)) n) value (substring s (1+ i) e) i (min n (1+ e)))
                       (string-match "[^ \t\n\r\f>]*" s i) (setq value (match-string 0 s) i (match-end 0)))))
                 (unless (assq name attrs) (push (cons name (wh-decode value t)) attrs))))))
    (list (nreverse attrs) i closed)))

(defun wh-run (parser)
  "Go on with PARSER to the end, or to where it is stopped; non-nil at the end."
  (let ((wh parser) (case-fold-search nil) wait)
    (while (and (not wait) (not (wh-parser-stop wh)) (< (wh-parser-pos wh) (length (wh-parser-s wh))))
      (let* ((s (wh-parser-s wh)) (i (wh-parser-pos wh)) (lt (string-search "<" s i)) (n (length s)) (more (eq (wh-parser-more wh) t)))
        (cond
         ((and more (or (null lt) (and (= lt i) (< (- n i) 10)))) (setq wait t))
         ((null lt) (setf (wh-parser-pos wh) n) (wh--characters (wh-decode (substring s i))))
         ((> lt i) (setf (wh-parser-pos wh) lt) (wh--characters (wh-decode (substring s i lt))))
         (t
          (let ((c (if (< (1+ i) n) (aref s (1+ i)) 0)))
            (cond
             ;; (a tag is read natively where it can be, html_scan.cpp: the same reading)
             ((and (or (<= ?a c ?z) (<= ?A c ?Z)) (fboundp 'eemacs--html-tag))
              (let* ((a (eemacs--html-tag s i)) (e (nth 2 a)))
                (if (and more (or (>= e n) (and (wh--raw-p (car a)) (let ((r (wh--raw-end s e (car a)))) (not (and r (string-search ">" s r))))))) (setq wait t)
                  (setf (wh-parser-pos wh) e) (wh--start (car a) (nth 1 a) (nth 3 a)))))
             ((or (<= ?a c ?z) (<= ?A c ?Z))
              (string-match "[^ \t\n\r\f/>]+" s (1+ i))
              (let* ((tag (intern (downcase (match-string 0 s)))) (a (wh--attributes s (match-end 0))) (e (nth 1 a)))
                (if (and more (or (>= e n) (and (wh--raw-p tag) (let ((r (wh--raw-end s e tag))) (not (and r (string-search ">" s r))))))) (setq wait t)
                  (setf (wh-parser-pos wh) e) (wh--start tag (car a) (nth 2 a)))))
             ((and more (not (string-search (cond ((eq (string-search "<!--" s i) i) "-->") ((eq (string-search "<![CDATA[" s i) i) "]]>") (t ">")) s i)) (memq c '(?/ ?! ??))) (setq wait t))
             ((and (eq c ?/) (< (+ i 2) n) (let ((d (aref s (+ i 2)))) (or (<= ?a d ?z) (<= ?A d ?Z))) (fboundp 'eemacs--html-tag))
              (let ((a (eemacs--html-tag s i))) (setf (wh-parser-pos wh) (nth 2 a)) (wh--end (car a))))
             ((and (eq c ?/) (< (+ i 2) n) (let ((d (aref s (+ i 2)))) (or (<= ?a d ?z) (<= ?A d ?Z))))
              (string-match "[^ \t\n\r\f/>]+" s (+ i 2))
              (let ((tag (intern (downcase (match-string 0 s)))) (e (string-search ">" s (match-end 0)))) (setf (wh-parser-pos wh) (if e (1+ e) n)) (wh--end tag)))
             ((eq c ?!)
              (cond ((eq (string-search "<!--" s i) i)
                     (let ((e (string-search "-->" s (+ i 4)))) (setf (wh-parser-pos wh) (if e (+ e 3) n))
                          (let ((c (wd-comment (substring s (min n (+ i 4)) (or e n))))) (if (wh-parser-open wh) (wh--insert c) (wd-link (wh-parser-document wh) c nil)))))
                    ((and (wh--top) (wd-ns (wh--top)) (eq (string-search "<![CDATA[" s i) i)) (let ((e (or (string-search "]]>" s i) n))) (setf (wh-parser-pos wh) (min n (+ 3 e))) (wh--add-text (substring s (+ i 9) e))))
                    (t (let ((e (or (string-search ">" s i) (1- n))))
                         (setf (wh-parser-pos wh) (1+ e))
                         (when (and (wh-parser-document wh) (null (wh-parser-html wh)) (string-match-p "\\`<!doctype" (downcase (substring s i (min n (+ i 10)))))) (wd-link (wh-parser-document wh) (wd-make 10 '\#doctype) nil))))))
             ;; <?...> is a comment, whatever it was meant to be (templates count on that)
             ((memq c '(?? ?/))
              (let* ((e (or (string-search ">" s i) n)) (from (if (eq c ??) (1+ i) (+ i 2))))
                (setf (wh-parser-pos wh) (min n (1+ e)))
                (unless (and (eq c ?/) (<= e from))
                  (let ((c (wd-comment (substring s (min from e) e)))) (if (wh-parser-open wh) (wh--insert c) (wd-link (wh-parser-document wh) c nil))))))
             (t (setf (wh-parser-pos wh) (1+ i)) (wh--characters "<"))))))))
    (when (and (not (wh-parser-stop wh)) (not (wh-parser-more wh)) (not (wh-parser-fragment wh))) (wh--need-body) t)))
(defun wh-feed (parser text &optional last)
  "PARSER's text goes on with TEXT, and with LAST ends there."
  (setf (wh-parser-s parser) (concat (substring (wh-parser-s parser) (wh-parser-pos parser)) text) (wh-parser-pos parser) 0 (wh-parser-more parser) (not last)))

(defun wh-parse-document (text document &optional on-script)
  "A parser of TEXT into DOCUMENT, at its start (`wh-run' goes on with it)."
  (wh-parser-make :s (string-replace "\r" "\n" (string-replace "\r\n" "\n" text)) :document document :on-script on-script :scripting (and on-script t)))

(defun wh-parse-fragment (text &optional context)
  "TEXT as the nodes it is inside element CONTEXT."
  (pcase (and context (eq (wd-type context) 1) (null (wd-ns context)) (wd-tag context))
    ((or 'script 'style 'xmp 'iframe 'noembed 'noframes) (and (not (string-empty-p text)) (list (wd-text-node text))))
    ((or 'textarea 'title) (and (not (string-empty-p text)) (list (wd-text-node (wh-decode text)))))
    (_ (wh--parse-fragment text context))))
(defun wh--parse-fragment (text context)
  (let* ((root (wd-element 'html)) (ctx (and context (eq (wd-type context) 1) (wd-tag context))) (p (wh-parser-make :s text :fragment t :html root :body root :open (list root) :scripting t)))
    ;; the context's place in a table is taken
    (dolist (x (pcase ctx ((or 'tbody 'thead 'tfoot) '(table)) ('tr '(table tbody)) ((or 'td 'th) nil) (_ nil))) (let ((n (wd-element x))) (wd-link (wh-parser-open* p) n nil) (push n (wh-parser-open p))))
    (when (or (memq ctx '(table tbody thead tfoot tr select svg)) (and context (wd-ns context)))
      (let ((n (wd-element ctx (and context (wd-ns context))))) (wd-link (wh-parser-open* p) n nil) (push n (wh-parser-open p))))
    (let ((at (wh-parser-open* p)) (wd--ids nil)) (wh-run p) (wd-children at))))
(defun wh-parser-open* (p) (car (wh-parser-open p)))

;;; ── Writing ─────────────────────────────────────────────────────────────

(defun wh-serialize (n &optional inner)
  "Node N as HTML (INNER: only what is in it)."
  (let (out)
    (cl-labels ((go (n raw)
                  (pcase (wd-type n)
                    (3 (push (if raw (wd-text n) (wh-escape (wd-text n))) out))
                    (8 (push (concat "<!--" (wd-text n) "-->") out))
                    (10 (push "<!DOCTYPE html>" out))
                    (1 (let ((tag (symbol-name (wd-tag n))))
                         (push (concat "<" tag) out)
                         (dolist (a (wd-attrs n)) (push (concat " " (symbol-name (car a)) "=\"" (wh-escape (or (cdr a) "") t) "\"") out))
                         (push ">" out)
                         (unless (and (get (wd-tag n) 'wh-void) (null (wd-ns n))) (kids n) (push (concat "</" tag ">") out))))
                    (_ (kids n))))
                (kids (n) (let ((raw (and (get (wd-tag n) 'wh-raw) t))) (wd-each-child (c (if (eq (wd-tag n) 'template) (or (plist-get (wd-state n) :content) n) n)) (go c raw)))))
      (if inner (kids n) (go n nil)))
    (apply #'concat (nreverse out))))

(provide 'web-html)
;;; web-html.el ends here
