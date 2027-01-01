;;; web_js.el --- scripts, and lines laid out natively (loaded by web.el)  -*- lexical-binding: t -*-

(let* ((page (wt-html "<title>x</title><p>x")) (js (lambda (s) (wt-js page (concat "document.title = String((() => {" s "})())")) (wpg-with page (wpg-title page)))))
  (dolist (c '(("return [new Uint8Array(3), new Float64Array(2)].join('|')" . "0,0,0|0,0")
               ("const a = new Uint8Array(4); a[0] = 257; a[1] = -1; a[2] = 3.9; a[3] = -1.5; a[9] = 1; return a + ' ' + a.length + ' ' + a[9]" . "1,255,3,255 4 undefined")
               ("const a = new Int8Array(3); a[0] = 200; a[1] = -129; a[2] = 127; return a" . "-56,127,127")
               ("const a = new Int16Array(2), b = new Uint16Array(2); a[0] = 40000; b[0] = -1; return a + ' ' + b" . "-25536,0 65535,0")
               ("const a = new Int32Array(2), b = new Uint32Array(1); a[0] = 2 ** 31; a[1] = 2 ** 32 + 5; b[0] = -1; return a + ' ' + b" . "-2147483648,5 4294967295")
               ("const a = new Uint8ClampedArray(3); a[0] = 300; a[1] = -5; a[2] = 1.5; return a" . "255,0,2")
               ("const a = new Uint8Array(2); a[0] = '7'; a[1] = NaN; return a" . "7,0")
               ("const a = new Float64Array(2); a[0] = 1.5; a[1] = 2; return a" . "1.5,2")
               ("const a = new Uint8Array(4), w = new Uint16Array(a.buffer); a[0] = 1; w[1] = 258; return a + ' ' + w" . "1,0,2,1 1,258")
               ("try { new Uint8Array(-1); return 'made' } catch (e) { return e.name }" . "RangeError")))
    (wt-check (car c) (funcall js (car c)) (cdr c))))

;; looking for something: every place is known, and one starts from what is in sight
(let* ((page (wt-html "<body style='margin:0'><p>needle one <b>nee</b>dle<div style='height:900px'></div><p>Needle two<div style='height:900px'></div>")))
  (wpg-with page
    (wpg-flush page) (wp-paint page)
    (let ((r (wp-find page "needle" 'here nil))) (wt-check "found" (list (car r) (cadr r)) '(1 3)))
    (wt-check "each is marked" (let ((n 0)) (maphash (lambda (_ e) (setq n (+ n (length (aref e 1))))) (wpg-marks page)) n) 4)   ; (one of them is in two pieces)
    (wt-check "and drawn" (seq-count (lambda (o) (and (vectorp o) (eql (aref o 0) 1) (eql (aref o 5) wp-found-colour))) (wp-paint page)) 4)
    (setf (wpg-selection page) nil) (wpg-scroll page nil 0 500)
    (wt-check "from what is in sight" (car (wp-find page "needle" 'here nil)) 3)
    (wt-check "capitals" (cadr (wp-find page "Needle" 'here t)) 1)
    (wt-check "nowhere" (list (wp-find page "nothing" 'here nil) (wpg-marks page)) '(nil nil))))

;; what floats is painted first, and is still found where it is
(let ((page (wt-html "<body style='margin:0'><p>word one<div style='height:300px'></div><div style='float:right;width:100px'>word two</div><p>text<p>word three")))
  (wpg-with page
    (wpg-flush page) (wp-paint page)
    (wt-check "down the page" (mapcar (lambda (dir) (let ((r (wp-find page "word" dir nil))) (list (car r) (aref (cddr r) 4)))) '(here next next next previous))
              '((1 "word one") (2 "word two") (3 "word three") (1 "word one") (3 "word three")))))

;; the lines C++ makes are those of the Lisp it was made from
(when (fboundp 'wl--lines/lisp)
  (let* ((names '(wl--lines wl--edges wl-text-width)) (native (mapcar #'symbol-function names))
         (text "<style>body{width:420px}.b{overflow-wrap:anywhere;width:90px}.f{float:left;width:60px;height:50px}.k{display:-webkit-box;-webkit-line-clamp:2;overflow:hidden}.p{padding:0 6px;border:2px solid}</style>
<p style='text-align:justify'>Justified text that <b>goes on</b> for a while so there are <span class=p>several words in a box that wraps over</span> lines <a href=x>and one</a>.
<p style='text-align:center'>middle <span style='display:inline-block;width:30px;vertical-align:middle'>x</span> <sub>sub</sub> <sup>super</sup><br><br>after
<p style='text-align:right;letter-spacing:2px;word-spacing:5px;text-transform:uppercase'>To the right<br>twice, spaced out and long enough to need another line
<p class=b>Supercalifragilisticexpialidocious averyverylongwordindeed<div class=f></div><p>Text beside a float, long enough to go under it when it ends, and then as wide as it can be again, and on.
<p class=k>Only two lines of this may be seen although there is much more of it, enough for three or four lines at this width at the very least.
<p style='text-indent:30px'>First <span style='white-space:nowrap'>words that stay together always</span> <span style='float:left'>afloat</span> <i style='position:absolute'>abs</i> end
<pre>pre  text\ttab\n  second</pre><p style='white-space:pre-wrap'>kept   spaces\nand lines<p>日本語のテキストはどこでも折り返すことができます。これは長い文です。<span style='font-size:30px;line-height:1'>big</span><span style='vertical-align:-20%'>down</span>")
         (ops (lambda (html) (let ((page (wt-html html))) (wpg-with page (wpg-flush page) (mapcar (lambda (o) (if (listp o) (mapcar (lambda (x) (if (floatp x) (/ (round (* x 100)) 100.0) x)) o) o)) (wp-paint page)))))))
    (dolist (doctype '("<!doctype html>" ""))
      (let ((cpp (funcall ops (concat doctype text)))
            (lisp (unwind-protect (progn (dolist (n names) (fset n (intern (format "%s/lisp" n)))) (funcall ops (concat doctype text))) (cl-mapc #'fset names native))))
        (wt-check (if (equal doctype "") "lines, in quirks" "lines") (list (> (length cpp) 40) (cl-every #'equal cpp lisp) (= (length cpp) (length lisp))) '(t t t))))))
