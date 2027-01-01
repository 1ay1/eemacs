;;; eemacs-web.el --- web pages in a buffer (eww, shr)  -*- lexical-binding: t -*-

;;; Emacs's browser draws a page with shr.  Two of its defaults assume a
;;; display that eemacs's text area isn't:
;;;
;;;  * it measures text in pixels to wrap proportional fonts, and lays headings
;;;    out in one.  The text area is a grid of cells: pages are filled by
;;;    columns.
;;;  * it paints the page's own colours behind its text.  On a theme that is
;;;    a white box under a link drawn in the theme's light blue: unreadable.
;;;    A page takes the theme's colours, as a reader view does.
;;;
;;; Both are set before init.el runs, so an init.el that wants them otherwise
;;; says so and wins.  The form controls (a search box, its buttons) are grey
;;; slabs meant for a white page: here they are the theme's.

(defvar shr-use-fonts)
(defvar shr-use-colors)
(defvar shr-max-width)
(defvar shr-inhibit-images)
(require 'cl-lib)
(setq shr-use-fonts nil
      shr-use-colors nil
      shr-max-width 100)   ; a line of prose, not the width of a wide window

(defun eemacs--web-faces ()
  "A page's text boxes and buttons in the theme's colours."
  (dolist (f '(eww-form-text eww-form-textarea))
    (when (facep f)
      (set-face-attribute f nil :background 'unspecified :foreground 'unspecified :box nil
                          :underline t :inherit 'highlight)))
  (dolist (f '(eww-form-submit eww-form-file eww-form-checkbox eww-form-select))
    (when (facep f)
      (set-face-attribute f nil :background 'unspecified :foreground 'unspecified :box nil
                          :inherit '(bold highlight)))))
(with-eval-after-load 'eww (eemacs--web-faces))

;;; A page's pictures.  shr inserts one only where `display-graphic-p', which
;;; the engine's frame isn't (it is a grid of cells that can show images), and
;;; put its description there instead.
(declare-function shr-put-image "shr")
(defun eemacs--web-put-image (spec alt &optional flags)
  "`shr-put-image' for a frame that shows images without being graphical:
the picture SPEC at the size the page gives it, never wider than the text."
  (if (or (display-graphic-p) (not (display-images-p))) (shr-put-image spec alt flags)
    (let* ((data (if (consp spec) (car spec) spec))
           (type (and (consp spec) (cadr spec)))
           (alt (let ((a (string-trim (or alt "")))) (if (string-empty-p a) "*" a)))
           (w (plist-get flags :width)) (h (plist-get flags :height))
           (make (lambda (&rest props)
                   (ignore-errors (apply #'create-image data nil t :ascent 100
                                         :format (if (stringp type) (intern type) type) props))))
           (image (funcall make))
           (px (and image (ignore-errors (image-size image t))))      ; nil: nothing that can be drawn
           (cells (and px (ignore-errors (image-size image)))))
      (if (not (and px cells (> (car px) 0) (> (car cells) 0))) (insert alt)
        (let* ((cell (/ (car px) (float (car cells))))
               (cols (min (or shr-max-width 1000)
                          (max 10 (- (window-body-width (get-buffer-window (current-buffer))) 6)))))
          (setq image (apply make (append (list :max-width (round (* cell cols)))
                                          (and (numberp w) (> w 1) (list :width w))
                                          (and (numberp h) (> h 1) (list :height h)))))
          (when (and (> (current-column) 0) (> (car px) 400)) (insert "\n"))   ; a big one on a line of its own
          (insert-image image alt)
          image)))))
(defvar shr-put-image-function)
(with-eval-after-load 'shr
  (when (eq shr-put-image-function 'shr-put-image)
    (setq shr-put-image-function #'eemacs--web-put-image)))

;;; ── A browser ───────────────────────────────────────────────────────────

;;; In the window a page has a browser's bar over it (back, forward, reload,
;;; the address, more), a tab called what the page is called, and a menu for
;;; what was clicked.  A terminal, and Emacs Mode, keep eww's header line.

(defvar eww-data) (defvar eww-search-prefix) (defvar eww-history) (defvar eww-history-position) (defvar eww-mode-map) (defvar eww-auto-rename-buffer)
(defvar eemacs-beginner) (defvar eemacs-has-panels)
(defvar-local eemacs--web-loading nil "Non-nil while the page is on its way.")
(put 'eemacs--web-loading 'permanent-local t)

;;; ── Real pages ──────────────────────────────────────────────────────────
;;
;; In the window a page is drawn by the browser's own engine (lisp/web), a
;; process a tab: the frontend starts it, shows what it says and hands it the
;; mouse and the keys (src/gui/app/editor/web.cpp).  The buffer is the tab's
;; name and nothing else; eww is for the terminal, and for reading only the text.

(defvar eemacs-native-browser nil "Non-nil when the frontend can show real web pages (it says so).")
(defvar-local eemacs--web-tab nil "The frontend's name for the page this buffer shows.")
(defvar-local eemacs--web-page nil "(URL TITLE BACK FORWARD) of the page, as its tab last said.")
(defvar eemacs--web-count 0)
(declare-function eemacs--shell-ask "eemacs-terminal")
(defvar eemacs--document-of) (defvar eemacs--preview-page-file) (declare-function eemacs--preview-url "eemacs-preview")
(define-derived-mode eemacs-browser-mode fundamental-mode "Web"
  "A web page, drawn by the browser's own engine."
  (setq buffer-read-only t cursor-type nil) (setq buffer-undo-list t))
(defun eemacs--web-native-p () (and eemacs-native-browser eemacs-beginner))
(defun eemacs--web-tell (form &optional buffer)
  "Tell the tab of BUFFER (this one) FORM (web-child.el)."
  (when-let* ((tab (buffer-local-value 'eemacs--web-tab (or buffer (current-buffer))))) (eemacs--shell-ask "web-tell" tab (prin1-to-string form))))
(defun eemacs--web-buffer (tab) (seq-find (lambda (b) (equal (buffer-local-value 'eemacs--web-tab b) tab)) (buffer-list)))
(defun eemacs--web-search (words)
  "The address of a web search for WORDS."
  (require 'eww)
  (concat eww-search-prefix (mapconcat #'url-hexify-string (split-string words) "+")))
(defun eemacs--web-expand (to)
  "The address TO is, or that of a search for it."
  (require 'eww)
  (let ((to (string-trim to)))
    (cond ((string-match-p "\\`\\(?:[a-z][a-z0-9+.-]*://\\|about:\\|data:\\|file:\\)" to) to)
          ((string-match-p "\\`[/~]" to) (concat "file://" (expand-file-name to)))
          ;; a site named without saying how to reach it: safely, as every browser does now
          ((string-match-p "\\`\\(?:localhost\\|[0-9]+\\(?:\\.[0-9]+\\)\\{3\\}\\)\\(?::[0-9]+\\)?\\(?:/[^ ]*\\)?\\'" to) (concat "http://" to))
          ((string-match-p "\\`[[:alnum:]-]+\\(?:\\.[[:alnum:]-]+\\)*\\.[[:alpha:]]\\{2,\\}\\(?::[0-9]+\\)?\\(?:[/?#][^ ]*\\)?\\'" to) (concat "https://" to))
          (t (eemacs--web-search to)))))
(defun eemacs--web-open (to &optional new)
  "Show TO in this tab when it shows a page, else (or NEW) in one of its own."
  (let ((url (eemacs--web-expand to)))
    (if (and eemacs--web-tab (not new)) (progn (setq eemacs--web-loading t) (eemacs--web-tell `(open ,url)))
      (let ((b (generate-new-buffer "Web Page")) (tab (format "web%d" (setq eemacs--web-count (1+ eemacs--web-count)))))
        (with-current-buffer b
          (eemacs-browser-mode)
          (setq eemacs--web-tab tab eemacs--web-page (list url "" nil nil) eemacs--web-loading t)
          (add-hook 'kill-buffer-hook (lambda () (eemacs--shell-ask "web-end" eemacs--web-tab)) nil t))
        (eemacs--shell-ask "web-start" tab url)
        (switch-to-buffer b)))))
(defun eemacs--web-said (tab url title back forward loading)
  "TAB's page changed."
  (when-let* ((b (eemacs--web-buffer tab)))
    (with-current-buffer b
      (setq eemacs--web-page (list url title back forward) eemacs--web-loading loading)
      (when-let* (((not (bound-and-true-p eemacs--preview-how))) (name (eemacs--web-name))) (unless (equal name (buffer-name)) (rename-buffer (generate-new-buffer-name name (buffer-name))))))))
(defun eemacs--web-ended (tab)
  "TAB's process is gone, though its buffer isn't."
  (when-let* ((b (eemacs--web-buffer tab)))
    (with-current-buffer b (setq eemacs--web-loading nil) (message "This page stopped working. Reload it to start again."))))
(defun eemacs--web-choose (tab rows)
  "Offer a page's list of choices: ROWS are (TEXT CHOSEN OFF)."
  (let ((i -1) (b (eemacs--web-buffer tab)))
    (eemacs--menu-of (delq nil (mapcar (lambda (r) (setq i (1+ i)) (let ((n i)) (unless (nth 2 r) (list (concat (if (nth 1 r) "✓ " "") (car r)) (lambda () (eemacs--web-tell `(pick ,n) b)))))) rows)))))
(defun eemacs--web-context (tab link selected field)
  "A right click on TAB's page: on LINK, with SELECTED text, in a FIELD."
  (when-let* ((b (eemacs--web-buffer tab)))
    (let ((url (car (buffer-local-value 'eemacs--web-page b))))
      (cl-flet ((tell (form) (lambda () (eemacs--web-tell form b))) (copy (s) (lambda () (kill-new s) (message "Copied"))))
        (eemacs--menu-of
         `(,@(and link `(("Open Link" ,(tell `(open ,link))) ("Open Link in New Tab" ,(lambda () (eemacs--web-open link t)))
                         ("Open Link in the System's Browser" ,(lambda () (eemacs--web-outside link))) ("Copy Link" ,(copy link)) nil))
           ,@(and selected `(("Copy" ,(copy selected) "C-c")
                             ("Search the Web for It" ,(lambda () (eemacs--web-open (eemacs--web-search (truncate-string-to-width selected 200)) t))) nil))
           ,@(and field `(("Cut" ,(tell '(cut)) "C-x") ("Paste" ,(lambda () (eemacs--web-tell `(paste ,(or (current-kill 0 t) "")) b)) "C-v") nil))
           ("Back" ,(tell '(back)) "M-<left>") ("Forward" ,(tell '(forward)) "M-<right>") ("Reload" ,(tell '(reload)) "<f5>") nil
           ("Select All" ,(tell '(select-all)) "C-a") ("Copy Address" ,(copy url))
           ("Only the Text (Reader)" ,(lambda () (eemacs--web-reader url)))
           ("Open in the System's Browser" ,(lambda () (eemacs--web-outside url)))))))))
(defun eemacs--web-outside (url)
  (if (and (eq system-type 'gnu/linux) (executable-find "xdg-open")) (call-process "xdg-open" nil 0 nil url) (eww-browse-with-external-browser url)))
(defvar-local eemacs--web-reading nil "In a reader's tab: the address of the whole page it is the text of.")
(put 'eemacs--web-reading 'permanent-local t)
(defun eemacs--web-reader (url) "Only the text of the page at URL, in a tab of its own." (require 'eww)
  (let ((eemacs-native-browser nil)) (eww url t))
  (setq eemacs--web-reading url))
(defun eemacs--web-whole ()
  "From a reader's tab back to the whole page: its tab if it is still open, and the reader goes."
  (let* ((url eemacs--web-reading) (reader (current-buffer))
         (page (seq-find (lambda (b) (and (buffer-local-value 'eemacs--web-tab b) (equal (car (buffer-local-value 'eemacs--web-page b)) url))) (buffer-list))))
    (if page (switch-to-buffer page) (eemacs--web-open url t))
    (kill-buffer reader)))

(defun eemacs--web-child (socket)
  "Be the process of one tab, whose window listens at SOCKET."
  (let* ((modules (eemacs--web-modules))
         (dir (expand-file-name (concat "eemacs/web-" (substring (md5 (mapconcat #'cdr modules "")) 0 12) "/") (or (getenv "XDG_CACHE_HOME") "~/.cache"))))
    (unless (file-exists-p (expand-file-name "ready" dir)) (eemacs--web-build modules dir))
    (setq load-path (cons dir load-path))
    (dolist (m modules) (load (expand-file-name (concat (file-name-base (car m)) ".elc") dir) nil t))
    (funcall (intern "wch-run") socket)))
(defun eemacs--web-build (modules dir)
  "Compile the browser's MODULES into DIR, once for each version of them."
  (require 'bytecomp)
  (make-directory (file-name-directory (directory-file-name dir)) t)
  (let* ((tmp (file-name-as-directory (make-temp-file (directory-file-name dir) t))) (load-path (cons tmp load-path)) (byte-compile-verbose nil) (byte-compile-warnings nil) (coding-system-for-write 'utf-8-unix))
    (dolist (m modules)
      (let ((el (expand-file-name (concat (file-name-base (car m)) ".el") tmp)))
        (write-region (cdr m) nil el nil 'quiet)
        (unless (byte-compile-file el) (error "Can't compile %s" (car m)))
        (load (concat el "c") nil t)))
    (write-region "" nil (expand-file-name "ready" tmp) nil 'quiet)
    ;; (another tab may have been quicker)
    (condition-case nil (rename-file (directory-file-name tmp) (directory-file-name dir)) (error (unless (file-exists-p (expand-file-name "ready" dir)) (delete-directory dir t) (rename-file (directory-file-name tmp) (directory-file-name dir)))))
    ;; those of versions gone by
    (dolist (old (directory-files (file-name-directory (directory-file-name dir)) t "\\`web-"))
      (unless (or (file-equal-p old dir) (< (float-time (time-subtract nil (file-attribute-modification-time (file-attributes old)))) 86400)) (ignore-errors (delete-directory old t))))))

(defun eemacs--web-bar-p ()
  ;; (a page the window's own engine draws is drawn in either profile: its buffer holds no text to fall back on)
  (and (bound-and-true-p eemacs-has-panels)
       (or (derived-mode-p 'eemacs-browser-mode) (and eemacs-beginner (derived-mode-p 'eww-mode)))))

(defun eemacs--web-bar-page ()
  "(URL TITLE BACK FORWARD) as the bar says it: a page made to show a file goes by the file's address, not its own."
  (let ((file (or buffer-file-name (and (bound-and-true-p eemacs--document-of) (buffer-file-name eemacs--document-of)))) (url (car eemacs--web-page)))
    (if (and file (or (equal url "about:blank") (and eemacs--preview-page-file (equal url (eemacs--preview-url eemacs--preview-page-file)))))
        (cons (eemacs--preview-url file) (cdr eemacs--web-page))
      eemacs--web-page)))
(defun eemacs--web-state (ws)
  "(ID URL TITLE BACK FORWARD LOADING TAB) for each of the windows WS that shows a page."
  (delq nil
        (mapcar (lambda (w)
                  (with-current-buffer (window-buffer w)
                    (if eemacs--web-tab (and (eemacs--web-bar-p) `(,(eemacs--window-id w) ,@(eemacs--web-bar-page) ,(and eemacs--web-loading t) ,eemacs--web-tab))
                      (and (eemacs--web-bar-p)
                         (list (eemacs--window-id w) (or (plist-get eww-data :url) "")
                               (string-trim (replace-regexp-in-string "[ \t\n]+" " " (or (plist-get eww-data :title) "")))
                               (< eww-history-position (length eww-history)) (> eww-history-position 1)
                               (and eemacs--web-loading t))))))
                ws)))

(defun eemacs--web-url () (if eemacs--web-tab (car eemacs--web-page) (plist-get (bound-and-true-p eww-data) :url)))
(defun eemacs--web-name ()
  "What the page's tab is called: its title, else its site."
  (when eemacs-beginner
    (let* ((title (string-trim (replace-regexp-in-string "[ \t\n]+" " " (or (if eemacs--web-tab (nth 1 eemacs--web-page) (plist-get eww-data :title)) ""))))
           (name (if (string-empty-p title)
                     (or (ignore-errors (url-host (url-generic-parse-url (eemacs--web-url)))) "")
                   title))
           (name (if (string-empty-p name) "Web Page" (truncate-string-to-width name 40 nil nil "…"))))
      ;; the editor's own pages are known by their names
      (if (or (member name '("Welcome" "Settings" "Extensions" "Find in Project")) (string-match-p "\\`[ *]" name))
          (concat "Web: " (string-trim name)) name))))

(defun eemacs--web-try (f)
  "Run F, or say why it can't be done as the bar's buttons mean it."
  (if (not (derived-mode-p 'eww-mode)) (message "This isn't a web page")
    (condition-case err (funcall f) (error (message "%s" (error-message-string err))))))

(defun eemacs-web-back () "The page before." (interactive) (if eemacs--web-tab (eemacs--web-tell '(back)) (eemacs--web-try #'eww-back-url)))
(defun eemacs-web-forward () "The page after." (interactive) (if eemacs--web-tab (eemacs--web-tell '(forward)) (eemacs--web-try #'eww-forward-url)))
(defun eemacs-web-reload () "Get the page again." (interactive) (setq eemacs--web-loading t)
  (if eemacs--web-tab (eemacs--shell-ask "web-reload" eemacs--web-tab (car eemacs--web-page)) (eemacs--web-try #'eww-reload)))
(defun eemacs-web-reader () "Only the page's main text, or all of it." (interactive)
  (cond (eemacs--web-tab (eemacs--web-reader (eemacs--web-url)))
        (eemacs--web-reading (eemacs--web-whole))
        (t (eemacs--web-try #'eww-readable))))
(defun eemacs-web-outside () "Open the page in the system's browser." (interactive)
  (eemacs--web-outside (or (eemacs--web-url) (user-error "This isn't a web page"))))
(defun eemacs-web-address ()
  "Go to an address, or search the web for some words."
  (interactive)
  (let* ((url (or (eemacs--web-url) ""))
         (to (string-trim (minibuffer-with-setup-hook (lambda () (when (fboundp 'eemacs-select-all) (eemacs-select-all)))
                            (read-string "Address, or words to search for: " url 'eww-prompt-history)))))
    (unless (string-empty-p to) (setq eemacs--web-loading t) (if eemacs--web-tab (eemacs--web-open to) (eww to)))))
(defun eemacs-browser (&optional url)
  "Open the web browser in a tab: at an address, or searching for some words."
  (interactive)
  (require 'eww)
  (let ((to (or url (string-trim (read-string "Address, or words to search for: " nil 'eww-prompt-history)))))
    (unless (string-empty-p to) (if (eemacs--web-native-p) (eemacs--web-open to t) (eww to t)))))

;;; Find in the page (Ctrl+F): the find bar, over a page its tab searches.
;;; What is found is what is selected on the page, as in every browser.
(defvar-local eemacs--web-find nil "While finding in the page: (QUERY K N CASE ALL), the Kth of N places is shown; ALL: the field is selected whole.")
(defun eemacs--web-find-ask (dir)
  (eemacs--web-tell `(find ,(car eemacs--web-find) ,dir ,(nth 3 eemacs--web-find))))
(defun eemacs--web-found (tab k n)
  "TAB's answer: what it selected is the Kth of N."
  (when-let* ((b (eemacs--web-buffer tab)))
    (with-current-buffer b (when eemacs--web-find (setf (nth 1 eemacs--web-find) k (nth 2 eemacs--web-find) n)))))
(defun eemacs--web-find-all-p () "Is all of the field selected (Ctrl+A)?" (nth 4 eemacs--web-find))
(defun eemacs-web-find-select-all () "All of what is searched for: what is typed next takes its place." (interactive)
  (when eemacs--web-find (setf (nth 4 eemacs--web-find) (not (string-empty-p (car eemacs--web-find))))))
(defun eemacs-web-find-type ()
  (interactive)
  (when (and eemacs--web-find (characterp last-command-event))
    (setf (car eemacs--web-find) (concat (if (eemacs--web-find-all-p) "" (car eemacs--web-find)) (string last-command-event)) (nth 4 eemacs--web-find) nil)
    (eemacs--web-find-ask 'here)))
(defun eemacs-web-find-erase ()
  (interactive)
  (when eemacs--web-find
    (let ((q (car eemacs--web-find))) (setf (car eemacs--web-find) (if (eemacs--web-find-all-p) "" (substring q 0 (max 0 (1- (length q))))) (nth 4 eemacs--web-find) nil))
    (when (string-empty-p (car eemacs--web-find)) (setf (nth 1 eemacs--web-find) 0 (nth 2 eemacs--web-find) 0))
    (eemacs--web-find-ask 'here)))
(defun eemacs-web-find-paste ()
  (interactive)
  (when eemacs--web-find
    (setf (car eemacs--web-find) (concat (if (eemacs--web-find-all-p) "" (car eemacs--web-find)) (car (split-string (or (current-kill 0 t) "") "\n"))) (nth 4 eemacs--web-find) nil)
    (eemacs--web-find-ask 'here)))
(defun eemacs-web-find-next () (interactive) (when eemacs--web-find (eemacs--web-find-ask 'next)))
(defun eemacs-web-find-previous () (interactive) (when eemacs--web-find (eemacs--web-find-ask 'previous)))
(defun eemacs-web-find-case () (when eemacs--web-find (setf (nth 3 eemacs--web-find) (not (nth 3 eemacs--web-find))) (eemacs--web-find-ask 'here)))
(defun eemacs-web-find-close () "The bar goes; what was found stays selected." (interactive) (setq eemacs--web-find nil) (eemacs--web-tell '(find-end)))
(defvar eemacs-web-find-map
  (let ((m (make-sparse-keymap)))
    (define-key m [remap self-insert-command] #'eemacs-web-find-type)
    (dotimes (i 95) (define-key m (string (+ 32 i)) #'eemacs-web-find-type))
    (dolist (k '("DEL" "<backspace>")) (define-key m (kbd k) #'eemacs-web-find-erase))
    (dolist (k '("RET" "<return>" "<f3>" "C-f")) (define-key m (kbd k) #'eemacs-web-find-next))
    (dolist (k '("S-<return>" "S-<f3>")) (define-key m (kbd k) #'eemacs-web-find-previous))
    (dolist (k '("<escape>" "C-g")) (define-key m (kbd k) #'eemacs-web-find-close))
    (define-key m (kbd "C-v") #'eemacs-web-find-paste)
    (define-key m (kbd "C-a") #'eemacs-web-find-select-all)
    (define-key m (kbd "<delete>") #'eemacs-web-find-erase)
    ;; (the field's own: they move nothing on the page while it is up)
    (dolist (k '("<left>" "<right>" "<home>" "<end>")) (define-key m (kbd k) #'ignore))
    m))
(defun eemacs-web-find ()
  "Find in the page."
  (interactive)
  (when eemacs--web-tab
    (unless eemacs--web-find (setq eemacs--web-find (list "" 0 0 nil nil)))
    ;; the keys are the bar's for as long as it is up in the tab that has them
    (set-transient-map eemacs-web-find-map (lambda () (and eemacs--web-find t)))))

(defun eemacs-web-act (id what)
  "A click on WHAT in the bar over window ID."
  (eemacs--leave-prompt
    (when-let* ((w (eemacs--window id)))
      (select-window w)
      (pcase what
        ('more (eemacs--menu-of (eemacs--web-more)))
        (_ (call-interactively (pcase what ('back #'eemacs-web-back) ('forward #'eemacs-web-forward) ('reload #'eemacs-web-reload)
                                 ('address #'eemacs-web-address) ('reader #'eemacs-web-reader) ('outside #'eemacs-web-outside))))))))

(defun eemacs--web-more ()
  (let ((b (current-buffer)) (url (eemacs--web-url)))
    (cl-flet ((in (f) (lambda () (with-current-buffer b (call-interactively f)))))
      (if eemacs--web-tab
          `(("New Tab…" ,(in #'eemacs-browser)) ("Find in Page…" ,(in #'eemacs-web-find) "C-f") nil ("Only the Text (Reader)" ,(in #'eemacs-web-reader)) ("Select All" ,(lambda () (eemacs--web-tell '(select-all) b))) nil
            ("Copy Address" ,(lambda () (kill-new url) (message "Copied %s" url))) ("Open in the System's Browser" ,(in #'eemacs-web-outside)))
      `(("New Tab…" ,(in #'eemacs-browser))
        ("Find in Page…" ,(in #'eemacs-find) "C-f")
        nil
        ("Only the Text (Reader)" ,(in #'eemacs-web-reader))
        (,(if shr-inhibit-images "Show Pictures" "Hide Pictures") ,(in #'eww-toggle-images))
        ("View Source" ,(in #'eww-view-source))
        nil
        ("Copy Address" ,(lambda () (kill-new url) (message "Copied %s" url)))
        ("Open in the System's Browser" ,(in #'eemacs-web-outside))
        nil
        ("Bookmark This Page" ,(in #'eww-add-bookmark))
        ("Bookmarks" ,(in #'eww-list-bookmarks))
        ("History" ,(in #'eww-list-histories)))))))

(defun eemacs--web-menu ()
  "What a right click on a page offers: the link's, then the page's."
  (let ((link (get-text-property (point) 'shr-url)) (b (current-buffer)))
    (cl-flet ((in (f) (lambda () (with-current-buffer b (call-interactively f)))))
      `(,@(and link
               `(("Open Link" ,(lambda () (with-current-buffer b (eww link))))
                 ("Open Link in New Tab" ,(lambda () (eww link t)))
                 ("Open Link in the System's Browser" ,(lambda () (call-process "xdg-open" nil 0 nil link)))
                 ("Copy Link" ,(lambda () (kill-new link) (message "Copied %s" link)))
                 nil))
        ("Back" ,(in #'eemacs-web-back) "M-<left>")
        ("Forward" ,(in #'eemacs-web-forward) "M-<right>")
        ("Reload" ,(in #'eemacs-web-reload) "<f5>")
        nil
        ("Copy Address" ,(let ((url (plist-get eww-data :url))) (lambda () (kill-new url) (message "Copied %s" url))))
        ("View Source" ,(in #'eww-view-source))
        nil))))

(dolist (b '((eemacs-go-back . eemacs-web-back) (eemacs-go-forward . eemacs-web-forward) (eemacs-select-line . eemacs-web-address) (eemacs-debug-go . eemacs-web-reload)))
  (define-key eemacs-browser-mode-map (vector 'remap (car b)) (cdr b)))
(with-eval-after-load 'eww
  ;; a page asked of eww from anywhere is a real one in the window
  (advice-add 'eww :around (lambda (f url &rest more) (if (and (eemacs--web-native-p) (stringp url)) (eemacs--web-open url (or (and (car more) t) (not eemacs--web-tab))) (apply f url more))) '((name . eemacs-native)))
  (unless eww-auto-rename-buffer (setq eww-auto-rename-buffer #'eemacs--web-name))
  ;; a browser's keys, wherever the editor's own for the same thing are
  (dolist (b '((eemacs-go-back . eemacs-web-back) (eemacs-go-forward . eemacs-web-forward) (eemacs-select-line . eemacs-web-address)
               (eemacs-debug-go . eemacs-web-reload)))
    (define-key eww-mode-map (vector 'remap (car b))
                `(menu-item "" ,(cdr b) :filter ,(lambda (cmd) (and eemacs-beginner cmd)))))
  (add-hook 'eww-after-render-hook (lambda () (setq eemacs--web-loading nil)))
  (advice-add 'eww :before (lambda (&rest _) (when (derived-mode-p 'eww-mode) (setq eemacs--web-loading t))) '((name . eemacs-loading)))
  ;; headings that look like headings, in one size of text
  (dolist (f '((shr-h1 . (:weight bold :underline t :inherit font-lock-keyword-face)) (shr-h2 . (:weight bold :inherit font-lock-keyword-face))
               (shr-h3 . (:weight bold :inherit font-lock-type-face))))
    (when (facep (car f)) (apply #'set-face-attribute (car f) nil :height 'unspecified (cdr f)))))

(provide 'eemacs-web)
;;; eemacs-web.el ends here
