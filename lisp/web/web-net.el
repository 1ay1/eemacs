;;; web-net.el --- getting things off the web  -*- lexical-binding: t -*-

;;; A process beside the tab's (src/gui/app/editor/web_net.hpp) keeps the
;;; connections and gets things side by side over as few as the servers allow;
;;; without its library, what is asked for in one go is handed to one curl.
;;; Redirects, cookies and what may be kept are seen to here.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)
(require 'url-util)

(defvar wnet-agent "Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Gecko/20100101 Firefox/140.0")
(defvar wnet-directory (locate-user-emacs-file "web/") "Where cookies and pages' storage are kept.")
(defvar wnet--waiting nil "What the next curl gets, last first: [ID URL OPTIONS DONE].")
(defvar wnet--timer nil)
(defvar wnet--id 0)
(defvar wnet--tmp nil)

;;; ── Cookies ─────────────────────────────────────────────────────────────

(defvar wnet-cookies nil "[NAME VALUE DOMAIN PATH EXPIRES SECURE HTTP-ONLY HOST-ONLY]...")
(defvar wnet--cookies-read nil)
(defvar wnet--cookies-timer nil)
(defun wnet--cookies-file () (expand-file-name "cookies.el" wnet-directory))
(defun wnet--read-cookies ()
  (unless wnet--cookies-read
    (setq wnet--cookies-read t)
    (let ((f (wnet--cookies-file)))
      (when (file-readable-p f) (ignore-errors (with-temp-buffer (insert-file-contents f) (setq wnet-cookies (read (current-buffer)))))))))
(defun wnet--save-cookies ()
  (setq wnet--cookies-timer nil)
  (ignore-errors
    (make-directory wnet-directory t)
    (with-file-modes #o600
      (let ((now (float-time)) (print-length nil) (print-level nil))
        (write-region (prin1-to-string (seq-filter (lambda (c) (and (aref c 4) (> (aref c 4) now))) wnet-cookies)) nil (wnet--cookies-file) nil 'quiet)))))
(defun wnet--host (url) (if (string-match "\\`[a-z]+://\\(?:[^/?#@]*@\\)?\\([^/?#:]*\\)" url) (downcase (match-string 1 url)) ""))
(defun wnet--path (url) (if (string-match "\\`[a-z]+://[^/?#]*\\(/[^?#]*\\)" url) (match-string 1 url) "/"))
(defun wnet--under-p (host domain) (or (equal host domain) (string-suffix-p (concat "." domain) host)))
(defconst wnet--shared-hosts '("github.io" "gitlab.io" "netlify.app" "vercel.app" "pages.dev" "workers.dev" "herokuapp.com" "blogspot.com" "web.app" "firebaseapp.com" "cloudfront.net" "amazonaws.com" "azurewebsites.net" "fly.dev" "onrender.com" "surge.sh" "neocities.org")
  "Domains whose subdomains belong to different people.")
(defun wnet-site (host)
  "The part of HOST one owner has: what is under it is one site."
  (let* ((l (split-string host "\\.")) (n (length l)) (last2 (string-join (last l 2) ".")))
    (cond ((or (< n 3) (string-match-p "\\`[0-9.]+\\'\\|:" host)) host)
          ((or (member last2 wnet--shared-hosts)
               ;; co.uk, com.au and their like
               (and (= 2 (length (car (last l)))) (member (car (last l 2)) '("co" "com" "net" "org" "gov" "edu" "ac" "or" "ne" "go" "gob" "nom" "mil" "sch" "ltd" "plc" "me" "id" "web" "ad"))))
           (string-join (last l 3) "."))
          (t last2))))
(defun wnet-same-site-p (a b) "Are addresses A and B one owner's?" (and (string-match-p "\\`https?:" a) (string-match-p "\\`https?:" b) (equal (wnet-site (wnet--host a)) (wnet-site (wnet--host b)))))
(defun wnet--cookies-p (url o)
  "Do cookies go with a request to URL made with options O?  Never with what one site has on another's page."
  (and (not (plist-get o :no-cookies)) (or (null (plist-get o :for)) (wnet-same-site-p (plist-get o :for) url))))
(defun wnet-cookies-for (url &optional script)
  "The Cookie header for URL, or nil.  SCRIPT: only those a script may see."
  (wnet--read-cookies)
  (let ((host (wnet--host url)) (path (wnet--path url)) (secure (string-prefix-p "https" url)) (now (float-time)) out)
    (dolist (c wnet-cookies)
      (when (and (if (aref c 7) (equal host (aref c 2)) (wnet--under-p host (aref c 2))) (string-prefix-p (aref c 3) path)
                 (or secure (not (aref c 5))) (not (and script (aref c 6))) (or (null (aref c 4)) (> (aref c 4) now)))
        (push (concat (aref c 0) (if (equal (aref c 0) "") "" "=") (aref c 1)) out)))
    (and out (string-join out "; "))))
(defun wnet-set-cookie (url text &optional script)
  "Keep the cookie of Set-Cookie header TEXT, got from URL."
  (wnet--read-cookies)
  (let* ((parts (mapcar #'string-trim (split-string text ";"))) (host (wnet--host url)) (e (string-search "=" (car parts)))
         (name (if e (string-trim (substring (car parts) 0 e)) "")) (value (string-trim (substring (car parts) (if e (1+ e) 0))))
         (path (let ((p (wnet--path url))) (if (string-match "\\`\\(/.*\\)/[^/]*\\'" p) (match-string 1 p) "/"))) (domain host) (expires nil) secure http-only (host-only t) age)
    (dolist (p (cdr parts))
      (let* ((e (string-search "=" p)) (k (downcase (substring p 0 e))) (v (if e (string-trim (substring p (1+ e))) "")))
        (pcase k
          ("domain" (let ((d (downcase (string-remove-prefix "." v)))) (unless (string-empty-p d) (setq domain d host-only nil))))
          ("path" (when (string-prefix-p "/" v) (setq path v))) ("secure" (setq secure t)) ("httponly" (setq http-only t))
          ("max-age" (setq age (string-to-number v) expires (+ (float-time) age))) ("expires" (unless age (setq expires (or (wnet--date v) expires)))))))
    (when (and (or host-only (and (wnet--under-p host domain) (wnet--under-p domain (wnet-site host)))) (not (and script http-only)))
      (setq wnet-cookies (seq-remove (lambda (c) (and (equal (aref c 0) name) (equal (aref c 2) domain) (equal (aref c 3) path))) wnet-cookies))
      (unless (and expires (<= expires (float-time))) (push (vector name value domain path expires secure http-only host-only) wnet-cookies))
      (unless wnet--cookies-timer (setq wnet--cookies-timer (run-with-timer 3 nil #'wnet--save-cookies))))))
(defun wnet--date (s)
  (when (string-match "\\([0-9]\\{1,2\\}\\)[- ]\\([A-Za-z]\\{3\\}\\)[a-z]*[- ]\\([0-9]\\{2,4\\}\\)[ ]+\\([0-9]+\\):\\([0-9]+\\):\\([0-9]+\\)" s)
    (let* ((n (lambda (i) (string-to-number (match-string i s)))) (y (funcall n 3)) (m (seq-position '("jan" "feb" "mar" "apr" "may" "jun" "jul" "aug" "sep" "oct" "nov" "dec") (downcase (match-string 2 s)))))
      (and m (ignore-errors (float-time (encode-time (list (funcall n 6) (funcall n 5) (funcall n 4) (funcall n 1) (1+ m) (cond ((< y 70) (+ 2000 y)) ((< y 100) (+ 1900 y)) (t y)) nil nil 0))))))))

;;; ── What was got before ─────────────────────────────────────────────────

(defvar wnet--cache (make-hash-table :test 'equal) "URL -> (UNTIL . RESULT).")
(defvar wnet--cache-size 0)
(defvar wnet-cache-directory (expand-file-name "eemacs/web-cache/" (or (getenv "XDG_CACHE_HOME") "~/.cache")) "What was got, kept for next time: every tab's.")
(defconst wnet-cache-most 400000000)
(defun wnet-kept-file (url kind) (expand-file-name (concat kind "-" (md5 url nil nil 'utf-8)) wnet-cache-directory))
(defun wnet-write-file (bytes file)
  "Write BYTES to FILE, whole or not at all."
  (ignore-errors
    (make-directory (file-name-directory file) t)
    (let ((coding-system-for-write 'binary) (tmp (format "%s.%d" file (emacs-pid)))) (with-file-modes #o600 (write-region bytes nil tmp nil 'quiet)) (rename-file tmp file t))))
(defun wnet--good-for (r)
  "For how many seconds result R is good (negative: to be asked about each time), or nil when it isn't to be kept."
  (let ((cc (or (wnet-header r "cache-control") "")) (expires (wnet-header r "expires")) (modified (wnet-header r "last-modified")) (now (float-time)) d)
    (cond ((string-match-p "no-store" cc) nil) ((string-match-p "no-cache\\|max-age=0" cc) (and (or modified (wnet-header r "etag")) -1))
          ((string-match "max-age=\\([0-9]+\\)" cc) (string-to-number (match-string 1 cc))) ((and expires (setq d (wnet--date expires))) (max -1 (- d now)))
          ((and modified (setq d (wnet--date modified))) (min 86400 (* 0.1 (- now d)))) (t nil))))
(defun wnet--keep (url r)
  (let ((good (wnet--good-for r)) (n (length (plist-get r :body))))
    (when (and good (eql (plist-get r :status) 200) (< n 12000000))
      (when (> (+ wnet--cache-size n) 120000000) (clrhash wnet--cache) (setq wnet--cache-size 0))
      (unless (gethash url wnet--cache) (setq wnet--cache-size (+ wnet--cache-size n)))
      (let ((until (+ (float-time) good)))
        (puthash url (cons until r) wnet--cache)
        (let ((head (encode-coding-string (let ((print-length nil) (print-level nil) (print-escape-newlines t)) (prin1-to-string (list until (plist-get r :url) (plist-get r :headers)))) 'utf-8)))
          (wnet-write-file (concat head "\n" (plist-get r :body)) (wnet-kept-file url "page")))))))
(defun wnet--kept (url)
  "(UNTIL . RESULT) of what URL gave before, or nil."
  (or (gethash url wnet--cache)
      (let ((f (wnet-kept-file url "page")))
        (when (file-exists-p f)
          (ignore-errors
            (with-temp-buffer
              (set-buffer-multibyte nil) (insert-file-contents-literally f)
              (let* ((nl (progn (goto-char (point-min)) (line-end-position))) (h (car (read-from-string (decode-coding-string (buffer-substring (point-min) nl) 'utf-8)))) (body (buffer-substring (1+ nl) (point-max))))
                (setq wnet--cache-size (+ wnet--cache-size (length body)))
                (puthash url (cons (car h) (list :status 200 :url (nth 1 h) :headers (nth 2 h) :body body)) wnet--cache))))))))
(defun wnet-trim-cache ()
  "Throw out what was used longest ago when too much is kept."
  (ignore-errors
    (let* ((all (directory-files-and-attributes wnet-cache-directory t "\\`[a-z]+-" t)) (size (apply #'+ (mapcar (lambda (f) (file-attribute-size (cdr f))) all))))
      (when (> size wnet-cache-most)
        (dolist (f (sort all (lambda (a b) (time-less-p (file-attribute-modification-time (cdr a)) (file-attribute-modification-time (cdr b)))))) (when (> size (* 0.7 wnet-cache-most)) (ignore-errors (delete-file (car f))) (setq size (- size (file-attribute-size (cdr f))))))))))

;;; ── Asking ──────────────────────────────────────────────────────────────

(defun wnet-header (r name) (cdr (assoc name (plist-get r :headers))))
(defun wnet-type (r) (downcase (string-trim (car (split-string (or (wnet-header r "content-type") "") ";")))))

(defvar wnet-instead nil "(ADDRESS . FILE): what is read for a file's address, a text that isn't saved yet.")
(defun wnet-fetch (url options done)
  "Get URL; DONE is called with (:status N :headers ALIST :body BYTES :url URL), or (:error TEXT).
OPTIONS: :method :headers :body :fresh :accept :referrer :sync; :for the address of the
page that wants it, whose cookies and files it may then not have; :no-send no cookies go out;
:owner who waits for it (`wnet-drop'); :stream called with what DONE gets but the body, and
each new piece of that, as it comes (or never)."
  (let ((url (substring url 0 (string-search "#" url))) had)
    (cond
     ((string-prefix-p "data:" url) (wnet--reply done (wnet--data url)))
     ;; a page from the web gets no file of this machine
     ((and (string-prefix-p "file:" url) (plist-get options :for) (not (string-prefix-p "file:" (plist-get options :for)))) (wnet--reply done (list :error "Not allowed to load a local file" :url url)))
     ((string-prefix-p "file:" url)
      (wnet--reply done (let ((f (decode-coding-string (url-unhex-string (string-remove-prefix "file://" (substring url 0 (string-search "?" url)))) 'utf-8)))
                          (condition-case err (list :status 200 :url url :headers (list (cons "content-type" (wnet--file-type f))) :body (with-temp-buffer (set-buffer-multibyte nil) (insert-file-contents-literally (or (cdr (assoc url wnet-instead)) f)) (buffer-string)))
                            (error (list :error (error-message-string err)))))))
     ((not (string-match-p "\\`https?://" url)) (wnet--reply done (list :error (format "Can't open %s" url))))
     ((and (equal (or (plist-get options :method) "GET") "GET") (not (plist-get options :fresh)) (not (assoc "range" (plist-get options :headers))) (setq had (wnet--kept url)) (> (car had) (float-time))) (wnet--reply done (cdr had)))
     (t (when had   ; is it still the same?
          (let ((etag (wnet-header (cdr had) "etag")) (modified (wnet-header (cdr had) "last-modified")))
            (when (or etag modified) (setq options (plist-put (plist-put (copy-sequence options) :had had) :headers (append (if etag (list (cons "if-none-match" etag)) (list (cons "if-modified-since" modified))) (plist-get options :headers)))))))
        (push (vector (setq wnet--id (1+ wnet--id)) url options done) wnet--waiting)
        (if (plist-get options :sync) (let* ((end nil) (r (car wnet--waiting)) (f done) (until (+ (float-time) 20))) (aset r 3 (lambda (x) (setq end t) (funcall f x))) (wnet--go) (while (and (not end) (< (float-time) until)) (accept-process-output nil 0.02)))
          (unless wnet--timer (setq wnet--timer (run-with-timer 0.002 nil #'wnet--go))))))))
(defun wnet--reply (done r) (run-with-timer 0 nil done r) nil)
(defun wnet--file-type (f) (pcase (downcase (or (file-name-extension f) "")) ((or "html" "htm") "text/html") ("css" "text/css") ((or "js" "mjs") "text/javascript") ("json" "application/json") ("svg" "image/svg+xml") ("png" "image/png") ((or "jpg" "jpeg") "image/jpeg") ("gif" "image/gif") (_ "text/plain")))
(defun wnet--data (url)
  (if (not (string-match "\\`data:\\([^,]*\\)," url)) (list :error "Bad data: address")
    (let* ((head (match-string 1 url)) (body (substring url (match-end 0))) (b64 (string-match-p ";[ ]*base64\\'" head)) (type (replace-regexp-in-string ";[ ]*base64\\'" "" head)) (raw (url-unhex-string (encode-coding-string body 'utf-8))))
      (condition-case err (list :status 200 :url url :headers (list (cons "content-type" (if (string-empty-p type) "text/plain" type))) :body (if b64 (base64-decode-string (replace-regexp-in-string "[ \t\r\n]" "" raw)) raw))
        (error (list :error (error-message-string err)))))))

(defun wnet-own-directory ()
  "A new directory for this process's passing files, named for it."
  (make-temp-file (format "eemacs-web-%d-" (emacs-pid)) t))
(defun wnet-sweep ()
  "Clear away the directories of processes that were killed before they could."
  (ignore-errors
    (dolist (d (directory-files temporary-file-directory t "\\`eemacs-web-[0-9]+-"))
      (let ((a (file-attributes d 'integer)) (pid (and (string-match "eemacs-web-\\([0-9]+\\)-[^/]*\\'" d) (string-to-number (match-string 1 d)))))
        ;; (a real directory, and ours: anyone can put a name there)
        (when (and a pid (eq (file-attribute-type a) t) (eql (file-attribute-user-id a) (user-uid)) (not (process-attributes pid)))
          (ignore-errors (delete-directory d t)))))))
(defun wnet--dir ()
  (unless (and wnet--tmp (file-directory-p wnet--tmp)) (wnet-sweep) (setq wnet--tmp (file-name-as-directory (wnet-own-directory))))
  wnet--tmp)
(defun wnet--clean () (when (and wnet--tmp (file-directory-p wnet--tmp)) (ignore-errors (delete-directory wnet--tmp t))))
(add-hook 'kill-emacs-hook #'wnet--clean)
(defun wnet--quote (s) (concat "\"" (replace-regexp-in-string "[\\\\\"]" "\\\\\\&" (replace-regexp-in-string "[\n\r]" " " s)) "\""))

;; ── the process that keeps the connections

(defvar wnet--worker nil "It, or `none' when there can be none.")
(defvar wnet--going (make-hash-table :test 'eql) "ID -> [REQUEST HEADERS PIECES STATUS] of what is on its way.")
(defvar wnet--pieces nil "What it said that isn't whole yet, last first.")
(defvar wnet--have 0 "How much that is.")
(defvar wnet--need nil "How much there has to be before it is worth a look.")
(defvar wnet--told nil "What it said, not yet acted on: (KIND ID BYTES)...")

(defun wnet--worker ()
  "The process, started if it isn't there; nil: do without."
  (cond ((eq wnet--worker 'none) nil) ((and wnet--worker (process-live-p wnet--worker)) wnet--worker)
        (t (let ((program (and (fboundp 'eemacs--web-net-program) (eemacs--web-net-program))) (process-connection-type nil) (default-directory temporary-file-directory))
             (setq wnet--pieces nil wnet--have 0 wnet--need nil wnet--told nil
                   wnet--worker (or (and program (condition-case nil (make-process :name "eemacs-web-net" :buffer nil :noquery t :command (list program "--web-net") :coding '(binary . binary) :filter #'wnet--heard :sentinel #'wnet--worker-gone) (error nil))) 'none))
             (and (processp wnet--worker) wnet--worker)))))
(defun wnet--worker-gone (p _event)
  "It ended: with 2 there is no library for it.  What it was getting is asked for again."
  (unless (process-live-p p)
    (while wnet--told (apply #'wnet--said (pop wnet--told)))   ; (what it did say counts)
    (when (eq p wnet--worker) (setq wnet--worker (if (eql (process-exit-status p) 2) 'none nil)))
    (let (l) (maphash (lambda (_ g) (push g l)) wnet--going) (clrhash wnet--going)
         (dolist (g (sort l (lambda (a b) (< (aref (aref a 0) 0) (aref (aref b 0) 0)))))
           (let ((r (aref g 0)))
             (if (or (aref g 2) (plist-get (aref r 2) :again) (not (member (or (plist-get (aref r 2) :method) "GET") '("GET" "HEAD")))) (wnet--answer r 0 1 "The connection was lost" nil "")
               (aset r 2 (plist-put (copy-sequence (aref r 2)) :again t))
               (push r wnet--waiting))))
         (when wnet--waiting (wnet--go)))))
(defun wnet--heard (_p s)
  (push s wnet--pieces) (setq wnet--have (+ wnet--have (length s)))
  (when (or (null wnet--need) (>= wnet--have wnet--need))
    (let ((text (if (cdr wnet--pieces) (apply #'concat (nreverse wnet--pieces)) (car wnet--pieces))) (at 0) (more t) got)
      (setq wnet--need nil)
      (while more
        (let ((nl (string-search "\n" text at)))
          (if (null nl) (setq more nil)
            (let* ((f (split-string (substring text at nl) " ")) (end (+ nl 1 (string-to-number (nth 2 f)))))
              (if (> end (length text)) (setq more nil wnet--need (- end at))
                (push (list (aref (car f) 0) (string-to-number (nth 1 f)) (substring text (1+ nl) end)) got)
                (setq at end))))))
      (setq wnet--pieces (and (< at (length text)) (list (substring text at))) wnet--have (- (length text) at) wnet--told (nconc wnet--told (nreverse got)))
      (unless wnet--telling (wnet--tell-on)))))
(defvar wnet--telling nil "The timer that goes on with what was said.")
(defun wnet--tell-on ()
  "Act on what was said, a little at a time: a page's scripts come all at once, and it is to be seen and used meanwhile."
  (setq wnet--telling nil)
  (let ((end (+ (float-time) 0.008)))
    ;; (one at a time: what one sets off may wait for another)
    (while (and wnet--told (< (float-time) end)) (apply #'wnet--said (pop wnet--told)))
    (when (and wnet--told (not wnet--telling)) (setq wnet--telling (run-with-timer 0 nil #'wnet--tell-on)))))
(defun wnet--said (kind id bytes)
  (let ((g (gethash id wnet--going)))
    (when g
      (let ((r (aref g 0)))
        (pcase kind
          (?h (aset g 3 (if (string-match "\\`HTTP/[0-9.]+ \\([0-9]+\\)" bytes) (string-to-number (match-string 1 bytes)) 0)) (aset g 1 (wnet--head bytes)) (wnet--take-cookies r (aref g 1)))
          (?d (aset g 2 (cons bytes (aref g 2)))
              (let ((f (plist-get (aref r 2) :stream)))
                (when (and f (not (memq (aref g 3) '(301 302 303 304 307 308)))) (funcall f (list :status (aref g 3) :url (aref r 1) :headers (aref g 1)) bytes))))
          (?e (remhash id wnet--going)
              (let ((gap (string-search " " bytes)))
                (wnet--answer r (aref g 3) (string-to-number bytes) (decode-coding-string (substring bytes (1+ gap)) 'utf-8) (aref g 1) (if (cdr (aref g 2)) (apply #'concat (reverse (aref g 2))) (or (car (aref g 2)) ""))))))))))
(defun wnet-drop (owner)
  "Nobody waits any more for what was asked with OWNER."
  (setq wnet--waiting (seq-remove (lambda (r) (eq (plist-get (aref r 2) :owner) owner)) wnet--waiting))
  (let (l) (maphash (lambda (id g) (when (eq (plist-get (aref (aref g 0) 2) :owner) owner) (push id l))) wnet--going)
       (dolist (id l) (remhash id wnet--going) (when (and (processp wnet--worker) (process-live-p wnet--worker)) (wnet--tell (format "cancel %d\n" id))))))
(defun wnet--tell (message) (let ((m (if (multibyte-string-p message) (encode-coding-string message 'utf-8 t) message))) (process-send-string wnet--worker (concat (format "%d\n" (length m)) m))))

(defun wnet--address (url) "URL with nothing in it that has to be written otherwise." (replace-regexp-in-string "[^!-~]" (lambda (m) (url-hexify-string m)) url t t))
(defun wnet--headers (r)
  "What request R says of itself: (NAME . VALUE)..."
  (let* ((o (aref r 2)) (url (aref r 1)) (given (plist-get o :headers)) (cookies (and (not (plist-get o :no-send)) (wnet--cookies-p url o) (wnet-cookies-for url))) l)
    (cl-flet ((head (k v) (unless (assoc k given) (push (cons k v) l))))
      (head "user-agent" wnet-agent) (head "accept" (or (plist-get o :accept) "*/*")) (head "accept-language" "en-US,en;q=0.7")
      (when cookies (head "cookie" cookies)) (when (plist-get o :referrer) (head "referer" (plist-get o :referrer)))
      (when (plist-get o :document) (head "upgrade-insecure-requests" "1") (head "sec-fetch-dest" "document") (head "sec-fetch-mode" "navigate") (head "sec-fetch-site" "none") (head "sec-fetch-user" "?1")))
    (mapcar (lambda (h) (cons (car h) (replace-regexp-in-string "[\n\r]" " " (or (cdr h) "")))) (append (nreverse l) given))))

(defun wnet--go ()
  "Have what is waiting got."
  (when (timerp wnet--timer) (cancel-timer wnet--timer))
  (setq wnet--timer nil)
  (let ((all (prog1 (nreverse wnet--waiting) (setq wnet--waiting nil))))
    (when all
      (if (not (wnet--worker)) (wnet--go-curl all)
        (dolist (r all)
          (let* ((o (aref r 2)) (body (plist-get o :body)))
            (puthash (aref r 0) (vector r nil nil 0) wnet--going)
            (condition-case nil
                (wnet--tell (concat (encode-coding-string (concat (format "id %d\nurl %s\nmethod %s\n" (aref r 0) (wnet--address (aref r 1)) (replace-regexp-in-string "[^A-Za-z]" "" (or (plist-get o :method) "GET"))) (if (plist-get o :stream) "stream 1\n" "")
                                                                  (mapconcat (lambda (h) (concat "header " (car h) ": " (cdr h) "\n")) (wnet--headers r) "") "\n") 'utf-8 t)
                                    (if body (if (multibyte-string-p body) (encode-coding-string body 'utf-8 t) body) "")))
              (error nil))))))))   ; (it is gone: its sentinel sees to what it had)

;; ── a curl for what is waiting

(defun wnet--go-curl (all)
  "Hand ALL to a curl."
  (let* ((dir (wnet--dir)) (config "") (default-directory temporary-file-directory)
         (coding-system-for-write 'utf-8-unix) (coding-system-for-read 'utf-8-unix) (process-connection-type nil))
      (dolist (r all)
        (let* ((o (aref r 2)) (f (format "%s%d" dir (aref r 0))) (method (or (plist-get o :method) "GET")) (body (plist-get o :body)) (headers (wnet--headers r))
               (lines (list (concat "url = " (wnet--quote (wnet--address (aref r 1)))) (concat "output = " (wnet--quote f)) (concat "dump-header = " (wnet--quote (concat f ".h"))) "compressed" "globoff" "connect-timeout = 15" "max-time = 90"
                            (concat "write-out = " (wnet--quote (format "%%{stderr}@%d %%{http_code} %%{exitcode} %%{errormsg}\\n" (aref r 0)))))))
          (dolist (h headers) (push (concat "header = " (wnet--quote (concat (car h) ": " (cdr h)))) lines))
          (cond ((equal method "HEAD") (push "head" lines)) ((and (equal method "GET") (null body))) (t (push (concat "request = " (wnet--quote method)) lines)))
          (when (or body (member method '("POST" "PUT" "PATCH")))
            (let ((coding-system-for-write 'binary)) (write-region (let ((b (or body ""))) (if (multibyte-string-p b) (encode-coding-string b 'utf-8) b)) nil (concat f ".b") nil 'quiet))
            (push (concat "data-binary = " (wnet--quote (concat "@" f ".b"))) lines)
            (unless (assoc "content-type" headers) (push "header = \"content-type: application/x-www-form-urlencoded\"" lines)))
          (setq config (concat config (if (string-empty-p config) "" "next\n") (string-join (nreverse lines) "\n") "\n"))))
      (let ((left (mapcar (lambda (r) (cons (aref r 0) r)) all)) (rest "") p)
        (condition-case err
            (progn
              (setq p (make-process :name "eemacs-web" :buffer nil :noquery t :command `(;; (one whose tab was killed must not live on)
                                                                                                ,@(and (executable-find "timeout") '("timeout" "-k" "5" "120")) "curl" "--silent" "--parallel" "--parallel-max" "24" "--config" "-")
                                    :filter (lambda (_p s) (setq rest (concat rest s))
                                              (while (string-match "@\\([0-9]+\\) \\([0-9]+\\) \\([0-9]+\\) ?\\([^\n]*\\)\n" rest)
                                                (let ((c (assq (string-to-number (match-string 1 rest)) left)) (status (string-to-number (match-string 2 rest))) (code (string-to-number (match-string 3 rest))) (msg (match-string 4 rest)))
                                                  (setq rest (substring rest (match-end 0)))
                                                  (when c (setq left (delq c left)) (wnet--arrived (cdr c) status code msg)))))
                                    :sentinel (lambda (p _e) (unless (process-live-p p) (dolist (c (prog1 left (setq left nil))) (wnet--arrived (cdr c) 0 1 "The connection was lost"))))))
              (process-send-string p config) (process-send-eof p))
          (error (dolist (r all) (wnet--reply (aref r 3) (list :error (if (executable-find "curl") (error-message-string err) "The browser needs curl, which isn't installed")))))))))

(defun wnet--head (text)
  "The headers in TEXT, an answer's before its body: (NAME . VALUE)..."
  (let ((from (or (string-search "\n" text) (length text))) l)
    (while (string-match "\n\\([^:\r\n]+\\):[ \t]*\\([^\r\n]*\\)" text from) (setq from (match-end 0)) (push (cons (downcase (match-string 1 text)) (string-trim (match-string 2 text))) l))
    (nreverse l)))
(defun wnet--take-cookies (r headers) (when (wnet--cookies-p (aref r 1) (aref r 2)) (dolist (h headers) (when (equal (car h) "set-cookie") (wnet-set-cookie (aref r 1) (cdr h))))))
(defun wnet--arrived (r status code msg)
  "What a curl got for R is in its files."
  (let* ((f (format "%s%d" (wnet--dir) (aref r 0))) headers (body ""))
    (when (file-exists-p (concat f ".h"))
      (with-temp-buffer
        (let ((coding-system-for-read 'latin-1)) (insert-file-contents (concat f ".h")))
        ;; the last answer's (a proxy or an early hint may have come before)
        (goto-char (point-max)) (skip-chars-backward "\r\n") (if (re-search-backward "\r?\n\r?\n" nil t) (goto-char (match-end 0)) (goto-char (point-min)))
        (setq headers (wnet--head (buffer-substring (point) (point-max))))))
    (when (and (file-exists-p f) (not (equal (plist-get (aref r 2) :method) "HEAD"))) (with-temp-buffer (set-buffer-multibyte nil) (insert-file-contents-literally f) (setq body (buffer-string))))
    (dolist (x '("" ".h" ".b")) (ignore-errors (delete-file (concat f x))))
    (wnet--take-cookies r headers)
    (wnet--answer r status code msg headers body)))
(defun wnet--answer (r status code msg headers body)
  "R was answered: HEADERS and BODY, or CODE and MSG say what went wrong."
  (let* ((url (aref r 1)) (o (aref r 2)) (done (aref r 3)) to)
    (cond
     ((and (= status 0) (/= code 0)) (funcall done (list :error (if (string-empty-p msg) "Nothing came back" msg) :url url)))
     ((and (= status 304) (plist-get o :had))
      (let* ((had (cdr (plist-get o :had))) (r (list :status 200 :url (plist-get had :url) :body (plist-get had :body) :headers (append headers (seq-remove (lambda (h) (assoc (car h) headers)) (plist-get had :headers))))))
        (wnet--keep url r) (funcall done r)))
     ((and (memq status '(301 302 303 307 308)) (setq to (cdr (assoc "location" headers))) (< (or (plist-get o :hops) 0) 20))
      (let* ((o (plist-put (copy-sequence o) :hops (1+ (or (plist-get o :hops) 0)))) (to (wnet-join to url)))
        (when (and (memq status '(301 302 303)) (not (member (or (plist-get o :method) "GET") '("GET" "HEAD")))) (setq o (plist-put (plist-put (plist-put o :method "GET") :body nil) :headers (seq-remove (lambda (h) (equal (car h) "content-type")) (plist-get o :headers)))))
        (unless (equal (wnet--host to) (wnet--host url)) (setq o (plist-put o :headers (seq-remove (lambda (h) (equal (car h) "authorization")) (plist-get o :headers)))))
        ;; (nothing on the web sends anyone to a file, or anywhere but on the web)
        (if (string-match-p "\\`https?://" to) (wnet-fetch to o done) (funcall done (list :error "Sent on to an address that isn't on the web" :url url)))))
     (t (let ((res (list :status status :url url :headers headers :body body)))
          (when (and (= code 0) (equal (or (plist-get o :method) "GET") "GET") (not (plist-get o :no-keep))) (wnet--keep url res))
          (funcall done res))))))
(defvar wnet-join-function nil "(ADDRESS BASE): in full.")
(defun wnet-join (to base) (if wnet-join-function (funcall wnet-join-function to base) (url-expand-file-name to base)))

(defun wnet-coding (b type)
  "The coding system of text B, a Content-Type of TYPE."
  (let* ((cs (cond ((string-prefix-p "\xef\xbb\xbf" b) "utf-8") ((string-match "charset=[\"']?\\([-_a-zA-Z0-9]+\\)" type) (match-string 1 type))
                   ((let ((case-fold-search t) (head (substring b 0 (min (length b) 2048)))) (and (string-match "<meta[^>]*charset=[\"' ]*\\([-_a-zA-Z0-9]+\\)" head) (match-string 1 head)))) (t "utf-8")))
         (sym (intern (pcase (downcase cs) ((or "iso-8859-1" "latin1" "us-ascii" "ascii") "windows-1252") ((or "gb2312" "gbk") "gb18030") ((or "shift_jis" "sjis" "x-sjis") "japanese-shift-jis") ("utf8" "utf-8") (x x)))))
    (if (coding-system-p sym) sym 'utf-8)))
(defun wnet-text (r)
  "Result R's body as text, in the character set it says."
  (let ((b (or (plist-get r :body) ""))) (string-remove-prefix "\ufeff" (decode-coding-string b (wnet-coding b (or (wnet-header r "content-type") ""))))))

(provide 'web-net)
;;; web-net.el ends here
