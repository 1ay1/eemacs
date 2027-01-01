;;; web.el --- the browser's engine on a small site of its own  -*- lexical-binding: t -*-
;; eemacs --batch-eval '(load ".../tests/elisp/web.el")' : a line for each check, and "all N passed" at the end.

(let* ((modules (eemacs--web-modules)) (dir (expand-file-name (concat "eemacs/web-" (substring (md5 (mapconcat #'cdr modules "")) 0 12) "/") (or (getenv "XDG_CACHE_HOME") "~/.cache"))))
  (unless (file-exists-p (expand-file-name "ready" dir)) (eemacs--web-build modules dir))
  (setq load-path (cons dir load-path))
  (dolist (m modules) (load (expand-file-name (concat (file-name-base (car m)) ".elc") dir) nil t)))

(defvar wt-here (file-name-directory (or load-file-name buffer-file-name)))
(defvar wt-done 0) (defvar wt-failed 0)
(defun wt-check (name got want)
  (setq wt-done (1+ wt-done))
  (unless (equal got want) (setq wt-failed (1+ wt-failed)) (princ (format "FAILED %s: %S, not %S\n" name got want))))
(defun wt-until (f &optional seconds) (let ((end (+ (float-time) (or seconds 10))) r) (while (and (not (setq r (funcall f))) (< (float-time) end)) (accept-process-output nil 0.005)) r))
(defvar wnet-directory) (defvar wnet-cache-directory)
(setq wnet-directory (file-name-as-directory (make-temp-file "wt-" t)) wnet-cache-directory (expand-file-name "cache/" wnet-directory))
(defvar wt-port nil)
(defvar wt-server (make-process :name "site" :noquery t :command (list "python3" "-u" (expand-file-name "web_site.py" wt-here)) :filter (lambda (_p s) (when (and (not wt-port) (string-match "\\`[0-9]+" s)) (setq wt-port (match-string 0 s))))))
(unless (wt-until (lambda () wt-port)) (error "The site didn't start"))
(defun wt-url (path) (concat "http://127.0.0.1:" wt-port path))
(defun wt-get (path &rest options) (let (r) (wnet-fetch (wt-url path) (append options (list :fresh t :no-keep t)) (lambda (x) (setq r x))) (wt-until (lambda () r))))
(defun wt-page (path &optional changed)
  (let* ((page nil)) (setq page (wpg-new (wt-url path) (list :changed (lambda () (when changed (funcall changed page)))) 800 600)) (wpg-load page nil) page))
(defun wt-html (text)
  "A page of TEXT, loaded."
  (let ((page (wpg-new "http://127.0.0.1/t" (list :changed #'ignore) 800 600))) (wpg-parse page text) (wt-until (lambda () (wpg-loaded page))) page))
(defun wt-js (page source) (wpg-with page (funcall (wjs-compile source) wjs--global)))

;;; ── the network ─────────────────────────────────────────────────────────
(dolist (how '(worker curl))
  (when (or (eq how 'curl) (wnet--worker))
    (setq wnet--worker (if (eq how 'curl) (progn (when (processp wnet--worker) (delete-process wnet--worker)) 'none) wnet--worker))
    (cl-flet ((name (s) (format "%s (%s)" s how)))
      (let ((r (wt-get "/bytes"))) (wt-check (name "a megabyte of any bytes") (list (plist-get r :status) (length (plist-get r :body)) (string-to-list (substring (plist-get r :body) 0 256))) (list 200 (* 256 4096) (number-sequence 0 255))))
      (wt-check (name "sent on") (plist-get (wt-get "/to") :url) (wt-url "/slow.html"))
      (wt-check (name "not there") (plist-get (wt-get "/nowhere") :status) 404)
      (wt-check (name "posted") (plist-get (wt-get "/post" :method "POST" :body "a=é") :body) (encode-coding-string "application/x-www-form-urlencoded|a=é" 'utf-8))
      (wt-check (name "head") (let ((r (wt-get "/a.css" :method "HEAD"))) (list (plist-get r :status) (plist-get r :body))) '(200 ""))
      (wt-check (name "nobody there") (and (plist-get (let (r) (wnet-fetch "http://127.0.0.1:1/" '(:fresh t) (lambda (x) (setq r x))) (wt-until (lambda () r))) :error) t) t)
      (let ((l nil)) (dotimes (i 12) (wnet-fetch (wt-url (format "/a.css?%d" i)) '(:fresh t :no-keep t) (lambda (r) (push (plist-get r :status) l)))) (wt-until (lambda () (= 12 (length l)))) (wt-check (name "twelve at once") l (make-list 12 200)))
      ;; (whoever asked is gone: nothing is told)
      (let ((told nil)) (wnet-fetch (wt-url "/a.css") '(:fresh t :owner me) (lambda (_) (setq told t))) (wnet-drop 'me) (wt-get "/a.css") (wt-check (name "dropped") told nil)))))
(setq wnet--worker nil)
(when (wnet--worker)
  (wt-get "/a.css")
  (let ((n (string-to-number (plist-get (wt-get "/count") :body)))) (dotimes (_ 5) (wt-get "/a.css")) (wt-check "one connection serves many" (- (string-to-number (plist-get (wt-get "/count") :body)) n) 0))
  ;; it ends in the middle of something: that is asked for again
  (let (r) (wnet-fetch (wt-url "/a.css?again") '(:fresh t) (lambda (x) (setq r x))) (wt-until (lambda () (> (hash-table-count wnet--going) 0))) (delete-process wnet--worker) (wt-until (lambda () r)) (wt-check "asked for again" (plist-get r :status) 200)))

;;; ── a page as it comes ──────────────────────────────────────────────────
(let* ((shown nil) (page (wt-page "/slow.html" (lambda (p) (unless shown (wpg-with p (setq shown (list (and (wpg-parser p) t) (and (wd-by-id "one") t) (and (wd-by-id "two") t)))))))))
  (wt-check "loaded" (wt-until (lambda () (wpg-loaded page))) t)
  (when (processp wnet--worker) (wt-check "shown before it was all here" (and shown (list (nth 0 shown) (nth 1 shown) (nth 2 shown))) '(t t nil)))
  (wpg-with page
    (wt-check "its title" (wpg-title page) "Slow")
    (wt-check "cut anywhere, read the same" (wh-serialize (wpg--body page))
              "<body><p id=\"one\" title=\"a>b\">café &amp; tea</p><!-- not > yet --><ul><li>x</li><li>y</li></ul><textarea>raw &lt;b&gt; text</textarea><script src=\"/s.js\"></script><p id=\"two\">seen whole</p><img src=\"/p.png\"></body>")
    (wt-check "its sheet" (wb-h (wd-boxes (wd-by-id "one"))) 40)
    (wt-check "a script sees what is before it, and the cookie" (wjs-get wjs--global (wjs-key "ran")) "true,false,k=v")
    (wt-check "laid out to the end" (> (nth 1 (wpg-rect page (wd-by-id "two"))) 60) t)))
(let ((page (wt-page "/latin"))) (wt-until (lambda () (wpg-loaded page))) (wt-check "Latin-1" (wpg-title page) "é"))

;;; ── cut at every place, read as it is whole ─────────────────────────────
(let* ((text "<!doctype html><title>T &amp; U</title><style>a{b:c}</style><p class='x>y' id=q>one<!-- c --><b>two<table><tr><td>3</table><script>1<2</script><svg viewBox='0 0 1 1'><title>s</title><path d='M0 0'/></svg><pre>\n x</pre>end &lt;tag&gt; é")
       (doc (lambda (cuts) (let* ((wd--ids nil) (d (wd-make 9 '\#document)) (wd-document d) (p (wh-parse-document "" d nil)) (at 0))
                             (setf (wh-parser-more p) t)
                             (dolist (c cuts) (wh-feed p (substring text at c)) (wh-run p) (setq at c))
                             (wh-feed p (substring text at) t) (wh-run p) (wh-serialize d))))
       (whole (funcall doc nil)) (bad nil))
  (dotimes (i (length text)) (unless (equal whole (funcall doc (list i))) (push i bad)))
  (wt-check "cut in two anywhere" bad nil)
  (wt-check "cut into letters" (funcall doc (number-sequence 1 (1- (length text)))) whole))

;;; ── scripts ─────────────────────────────────────────────────────────────
(let ((f (expand-file-name "web_js.el" wt-here))) (when (file-exists-p f) (load f nil t)))

(delete-process wt-server)
(ignore-errors (delete-directory wnet-directory t))
(princ (if (= 0 wt-failed) (format "all %d passed\n" wt-done) (format "%d of %d failed\n" wt-failed wt-done)))
