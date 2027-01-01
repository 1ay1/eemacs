;;; eemacs-preview.el --- files shown as what they are  -*- lexical-binding: t -*-

;;; A Markdown file is a document, a CSV file a table, a PDF its pages.  What a
;;; file is shown as, and how, is a row of `eemacs-previews'; an init file adds
;;; its own with `eemacs-add-preview':
;;;
;;;   (eemacs-add-preview "\\.org\\'" :program '("pandoc" "-f" "org" "-t" "gfm"))
;;;   (eemacs-add-preview "\\.log\\'" :text #'my-log-as-markdown)
;;;
;;; A row is (WHICH :shows KIND ...).  WHICH: a regexp of file names, or a major
;;; mode.  KIND: what draws it.
;;;   document   Markdown: the buffer's text, or what :text or :program makes of it
;;;   table      comma or tab separated text
;;;   page       HTML: the buffer's text, or what :html makes of the file
;;;   pages      a PDF
;;;   media      a film or a song
;;;   picture    a drawing whose file is text (SVG)
;;;   list       what :view writes: a buffer of rows (an archive's files)
;;; :text FN     called in the file's buffer; the Markdown to show.  A line of it
;;;              may carry an `eemacs-line' property: the line of the file it is of
;;; :program L   the same by a program, given the text, that writes Markdown; :self
;;;              is this one, :file and :cache the file and where its pictures go,
;;;              :name what the file is called, when it is given the text
;;; :view FN     called in a viewer's buffer (:opens): it fills it itself
;;; :first t     opening it shows this first, and its text when asked
;;; :opens t     the file isn't text: opening it shows this, and never reads it in

(require 'cl-lib)
(require 'subr-x)
(eval-when-compile (require 'pcase))

(defvar eemacs-beginner) (defvar eemacs-has-panels) (defvar eemacs-program) (defvar eemacs--tabbed) (defvar eemacs-native-browser) (defvar eemacs--web-tab)
(defvar eemacs--menu) (defvar eemacs--web-count) (defvar eemacs--web-page) (defvar eemacs--web-loading)
(declare-function eemacs--window "eemacs-frame-mouse") (declare-function eemacs--start "eemacs-files") (declare-function eemacs-remote-host "eemacs-remote-files")
(declare-function eemacs--web-tell "eemacs-web") (declare-function eemacs-browser-mode "eemacs-web") (declare-function eemacs--shell-ask "eemacs-terminal")
(declare-function eemacs--menu-of "eemacs-frame-menus") (declare-function eemacs--web-native-p "eemacs-web")
(declare-function eemacs--markdown-follow "eemacs-markdown-page") (declare-function eemacs--bytes-p "eemacs-preview-bytes") (declare-function eemacs--notebook-document "eemacs-preview-kinds")
(declare-function eemacs--bytes-too-large-p "eemacs-preview-bytes")
(declare-function shr-insert-document "shr") (declare-function image-toggle-display "image-mode")

(defvar eemacs-native-player nil "Non-nil when the frontend plays films and songs itself (it says so).")
(defvar eemacs-previews
  '(("\\.\\(?:md\\|markdown\\|mdx\\)\\'" :shows document)
    ("\\.\\(?:mmd\\|mermaid\\)\\'" :shows document :text eemacs--diagram-document)
    ("\\.ipynb\\'" :shows document :text eemacs--notebook-document :first t)
    ("\\.\\(?:csv\\|tsv\\|tab\\)\\'" :shows table)
    ("\\.\\(?:html?\\|xhtml\\)\\'" :shows page)
    ("\\.svg\\'" :shows picture)
    ("\\.\\(?:a?png\\|jpe?g\\|jfif\\|gif\\|webp\\|avif\\|hei[cf]\\|jxl\\|tiff?\\|bmp\\|ico\\|p[bgnp]m\\)\\'" :shows picture :opens t)
    ("\\.pdf\\'" :shows pages :opens t)
    ("\\.\\(?:ttf\\|otf\\|woff2?\\)\\'" :shows page :html eemacs--font-page :opens t)
    ("\\.\\(?:mp4\\|m4v\\|mkv\\|mk3d\\|webm\\|mov\\|qt\\|avi\\|wmv\\|asf\\|flv\\|f4v\\|ogv\\|ogm\\|mpg\\|mpeg\\|mpe\\|m2v\\|m2ts\\|vob\\|3gp\\|3g2\\|mxf\\|divx\\|rm\\|rmvb\\|y4m\\|ivf\\|dv\\|mp3\\|mp2\\|mp1\\|mpc\\|m4a\\|m4b\\|aac\\|ac3\\|eac3\\|dtshd\\|thd\\|truehd\\|flac\\|alac\\|ogg\\|oga\\|opus\\|wav\\|wave\\|aif\\|aiff\\|aifc\\|au\\|snd\\|wma\\|wv\\|ape\\|tak\\|tta\\|amr\\|awb\\|caf\\|mka\\|weba\\|dsf\\|dff\\|xm\\|s3m\\|spx\\|ra\\|adts\\|w64\\)\\'" :shows media :text eemacs--media-document :opens t)
    ("\\.\\(?:org\\|re?st\\)\\'" :shows document :program (:self "--text" :name))
    ("\\.\\(?:ics\\|ical\\|ifb\\|vcs\\|vcf\\|vcard\\|pem\\)\\'" :shows document :program (:self "--text" :name :cache) :first t)
    ("\\.\\(?:eml\\|mht\\(?:ml\\)?\\|mbo?x\\)\\'" :shows document :view eemacs--mail-show :opens t)
    ("\\.\\(?:crt\\|cer\\|der\\|csr\\|p10\\|p7[bc]\\|spc\\|torrent\\)\\'" :shows document :program (:self "--document" :file :cache) :opens t)
    ("\\.\\(?:textile\\|wiki\\|mediawiki\\|typ\\|tex\\)\\'" :shows document :program ("pandoc" "--sandbox" "-t" "gfm" "--wrap=none" :by-name))
    ("\\.\\(?:doc[xm]?\\|dot[xm]\\|od[tp]\\|ot[tp]\\|fodt\\|p[po][ts][xm]?\\|epub\\|rtf\\|fb2\\(?:\\.zip\\)?\\)\\'" :shows document :program (:self "--document" :file :cache) :opens t)
    ("\\.\\(?:xls[xm]?\\|xlt[xm]?\\|ods\\|ots\\)\\'" :shows table :view eemacs--sheets-show :opens t)
    ("\\.\\(?:zip\\|jar\\|[wea]ar\\|apk\\|xpi\\|whl\\|nupkg\\|vsix\\|ipa\\|cb[zr7t]\\|t[abglxz]z\\(?:[2o]\\|st\\)?\\|tbz2?\\|tzst\\|tar\\(?:\\.[a-z0-9]+\\)?\\|crate\\|gem\\|7z\\|rar\\|iso\\|u?deb\\|rpm\\|cpio\\|cab\\|xar\\|lha\\|lzh\\|a\\)\\'" :shows list :view eemacs--archive-show :opens t)
    ("\\.\\(?:sqlite[23]?\\|db3\\|s3db\\|sl3\\|gpkg\\|mbtiles\\)\\'" :shows list :view eemacs--database-show :opens t)   ; (and any other name: `eemacs--viewer-noselect')
    (eemacs-markdown-mode :shows document) (markdown-mode :shows document) (gfm-mode :shows document) (markdown-ts-mode :shows document))
  "What files are shown as: (REGEXP-OR-MODE :shows KIND ...), the first that fits (see the top of eemacs-preview.el).")

(defun eemacs-add-preview (which &rest how)
  "Show files whose name WHICH (a regexp) matches, or whose major mode it is, as HOW says.
HOW is a plist like those of `eemacs-previews'; :shows is a document unless it says otherwise."
  (setf (alist-get which eemacs-previews nil t #'equal) nil)
  (push (cons which (if (plist-member how :shows) how (append '(:shows document) how))) eemacs-previews))

(defvar eemacs--self nil "This program's own file: it reads documents too, in a process of its own (src/office).")
(defvar-local eemacs--shown-as nil "What this buffer is drawn as: `document', `table', `pages', `media'; nil for text.")
(defvar-local eemacs--document-of nil "The buffer whose file this one shows.")
(defvar-local eemacs--document-tick nil)
(defvar-local eemacs--preview-how nil "The row of `eemacs-previews' this buffer shows its file by.")
(defvar-local eemacs--preview-process nil)
(defvar-local eemacs--preview-page-file nil "The file this buffer's page is read from.")
(defvar-local eemacs--preview-changed nil "(BEG . TAIL) in a file's buffer: what changed since its preview last looked, TAIL counted from the end.")
(defvar-local eemacs--preview-acts nil "(NAME . FUNCTION): what the links to eemacs:NAME in this document do.")
(dolist (v '(eemacs--shown-as eemacs--document-of eemacs--document-tick eemacs--preview-how eemacs--preview-changed)) (put v 'permanent-local t))

(defun eemacs--preview-for (file &optional mode)
  "How FILE, in major MODE, is shown: the plist of its row, or nil."
  (let ((case-fold-search t))
    (cdr (seq-find (lambda (e) (if (stringp (car e)) (and file (string-match-p (car e) file)) (and mode (eq (car e) mode)))) eemacs-previews))))

(defvar-local eemacs--previewable-of nil "(FILE MODE PREVIEWS ANSWER), so that it is asked once.")
(defun eemacs--previewable ()
  "Has this buffer's file a preview to go to?"
  (let ((c eemacs--previewable-of))
    (if (and c (eq (car c) buffer-file-name) (eq (nth 1 c) major-mode) (eq (nth 2 c) eemacs-previews)) (nth 3 c)
      (let ((h (and (not eemacs--shown-as) (not (minibufferp)) (eemacs--preview-for buffer-file-name major-mode))))
        (nth 3 (setq eemacs--previewable-of
                     (list buffer-file-name major-mode eemacs-previews (and h (not (plist-get h :opens)) (not (derived-mode-p 'image-mode)) t))))))))
(defun eemacs--preview-windows ()
  "The windows that show this file's preview."
  (when-let* ((p (get-buffer (concat "Preview: " (buffer-name)))) ((eq (buffer-local-value 'eemacs--document-of p) (current-buffer))))
    (get-buffer-window-list p 'no-minibuffer)))
(defun eemacs--preview-offer ()
  "What the preview button of a window on this buffer does: `beside' shows it, `shown' closes it, `text' goes back to the text."
  (cond ((buffer-live-p eemacs--document-of) (and (buffer-file-name eemacs--document-of) (not (get-buffer-window eemacs--document-of)) 'text))
        ((not (eemacs--previewable)) nil)
        ((eemacs--preview-windows) 'shown)
        (t 'beside)))

;;; ── Keeping up with the text ────────────────────────────────────────────

(defun eemacs--preview-note (beg end _len)
  "The text between BEG and END changed: the preview takes that much of it."
  (let ((tail (- (1+ (buffer-size)) end)) (c eemacs--preview-changed))
    (setq eemacs--preview-changed (if c (cons (min beg (car c)) (min tail (cdr c))) (cons beg tail)))))

(defun eemacs--preview-text-of (from)
  (with-current-buffer from (save-restriction (widen) (buffer-substring-no-properties (point-min) (point-max)))))

(defun eemacs--preview-take (from b)
  "B says what FROM says, by what changed there."
  (let* ((c (buffer-local-value 'eemacs--preview-changed from)) (size (buffer-size from))
         (whole (or (null c) (null (buffer-local-value 'eemacs--document-tick b))))
         (beg (if whole 1 (car c))) (end (if whole (1+ size) (- (1+ size) (cdr c))))
         (new (with-current-buffer from (save-restriction (widen) (buffer-substring-no-properties beg (max beg end))))))
    (with-current-buffer b
      (let ((inhibit-read-only t) (inhibit-modification-hooks nil) (gone (if whole (point-max) (- (point-max) (cdr c)))))
        (save-excursion
          (goto-char beg)
          (insert new)
          (delete-region (point) (+ (max beg gone) (length new))))
        (when whole (goto-char (point-min)))))))

(defun eemacs--preview-say (b text)
  "B, a preview, says TEXT."
  (when (buffer-live-p b)
    (with-current-buffer b
      (let ((inhibit-read-only t) (at (point)))
        (erase-buffer) (insert text)
        (goto-char (min at (point-max))) (set-buffer-modified-p nil)))))

(defun eemacs--document-refresh (from b)
  "B shows what FROM says now."
  (when (and (buffer-live-p from) (buffer-live-p b))
    (let ((tick (buffer-chars-modified-tick from)) (how (buffer-local-value 'eemacs--preview-how b)))
      (unless (eql tick (buffer-local-value 'eemacs--document-tick b))
        (cond
         ((buffer-local-value 'eemacs--web-tab b) (eemacs--preview-page from b))
         ((eq (plist-get how :shows) 'page) (eemacs--preview-shr from b))
         ((plist-get how :program) (eemacs--preview-run from b (plist-get how :program)))
         ((plist-get how :text)
          (eemacs--preview-say b (with-current-buffer from
                                   (condition-case err (save-excursion (save-restriction (widen) (funcall (plist-get how :text))))
                                     (error (format "**This can't be shown yet.** %s\n" (error-message-string err)))))))
         (t (eemacs--preview-take from b)))
        (with-current-buffer from (setq eemacs--preview-changed nil))
        (with-current-buffer b (set-buffer-modified-p nil) (setq eemacs--document-tick tick))))))

(defun eemacs--previews-refresh (only)
  "The previews on screen catch up; ONLY those that take just what changed, or (nil) all of them."
  (dolist (w (window-list))
    (let* ((b (window-buffer w)) (from (buffer-local-value 'eemacs--document-of b)) (how (buffer-local-value 'eemacs--preview-how b)))
      (when (and from (or (not only) (not (or (plist-get how :text) (plist-get how :program) (eq (plist-get how :shows) 'page)))))
        (eemacs--document-refresh from b)))))
;; as you type, or once you stop when it takes more than copying a line
(run-with-idle-timer 0.03 t (lambda () (eemacs--previews-refresh t)))
(run-with-idle-timer 0.25 t (lambda () (eemacs--previews-refresh nil)))

;;; ── By a program ────────────────────────────────────────────────────────

(defun eemacs--preview-run (from b command)
  "B shows the Markdown COMMAND makes of FROM's text."
  (let* ((file (buffer-local-value 'buffer-file-name from)) (self (eq (car command) :self)) (program (if self eemacs--self (car command)))
         (args (delq nil (mapcar (lambda (a) (pcase a
                                               (:file (file-local-name file))
                                               (:name (file-name-nondirectory (or file (buffer-name from))))
                                               (:cache (directory-file-name (eemacs--preview-cache)))
                                               (:by-name (concat "--from=" (pcase (downcase (or (file-name-extension file) "")) ("tex" "latex") ("typ" "typst") ("wiki" "mediawiki") (x x))))
                                               (_ a)))
                                 (cdr command))))
         (had (buffer-local-value 'eemacs--preview-process b)))
    (when (process-live-p had) (delete-process had))
    (if (not (and program (executable-find program)))
        (eemacs--preview-say b (if self "**This file can't be shown.** This eemacs doesn't know its own program, which reads it.\n" (format "# %s isn't installed\n\nThis kind of file is shown with the help of `%s`. Install it and open the preview again.\n" program program)))
      (let* ((out (generate-new-buffer " *preview*")) (process-connection-type nil) (default-directory (buffer-local-value 'default-directory from))
             (p (make-process :name "eemacs-preview" :buffer out :command (cons program args) :connection-type 'pipe :noquery t :coding 'utf-8-unix
                              :stderr (get-buffer-create " *preview errors*")
                              :sentinel (lambda (p _e)
                                          (when (memq (process-status p) '(exit signal))
                                            (when (and (buffer-live-p b) (eq p (buffer-local-value 'eemacs--preview-process b)))
                                              (if (zerop (process-exit-status p)) (eemacs--preview-say b (with-current-buffer out (buffer-string)))
                                                (unless (eq (process-status p) 'signal)
                                                  (let ((why (string-trim (with-current-buffer " *preview errors*" (buffer-string)))))
                                                    (eemacs--preview-say b (if self (format "**This file can't be shown.** %s\n" why)
                                                                             (format "**%s couldn't read this file.**\n\n```\n%s\n```\n" program why)))))))
                                            (kill-buffer out))))))
        (with-current-buffer " *preview errors*" (erase-buffer))
        (with-current-buffer b (setq eemacs--preview-process p))
        (unless (memq :file command) (process-send-string p (eemacs--preview-text-of from)))
        (process-send-eof p)))))

;;; ── A web page beside its text ──────────────────────────────────────────

(defun eemacs--preview-cache ()
  "Where previews keep the files they make; what nobody looked at for a month goes."
  (let ((dir (expand-file-name "eemacs/previews/" (or (getenv "XDG_CACHE_HOME") "~/.cache"))))
    (unless (file-directory-p dir) (with-file-modes #o700 (make-directory dir t)))
    (unless (get 'eemacs--preview-cache 'swept)
      (put 'eemacs--preview-cache 'swept t)
      (dolist (f (directory-files dir t "\\`[^.]" t))
        (when (> (float-time (time-subtract nil (file-attribute-modification-time (file-attributes f)))) (* 30 86400)) (ignore-errors (delete-file f)))))
    dir))
(defun eemacs--preview-url (file) (concat "file://" (mapconcat #'url-hexify-string (split-string (expand-file-name file) "/") "/")))
(defun eemacs--preview-page (from b)
  "The page in B is drawn from what FROM says, saved or not."
  (let ((url (eemacs--preview-url (or (buffer-file-name from) "/untitled.html")))
        (file (expand-file-name (concat "page-" (md5 (or (buffer-file-name from) (buffer-name from))) "-" (number-to-string (emacs-pid)) ".html") (eemacs--preview-cache)))
        (coding-system-for-write 'utf-8-unix))
    (with-file-modes #o600 (write-region (eemacs--preview-text-of from) nil file nil 'quiet))
    (with-current-buffer b (setq eemacs--preview-page-file file))
    (eemacs--web-tell `(instead ,url ,file) b)))
(defun eemacs--preview-shr (from b)
  "In a terminal: the page FROM holds, as text."
  (require 'shr)
  (let ((dom (with-current-buffer from (save-restriction (widen) (libxml-parse-html-region (point-min) (point-max))))))
    (with-current-buffer b
      (let ((inhibit-read-only t) (at (point)))
        (erase-buffer) (shr-insert-document dom) (goto-char (min at (point-max)))))))

(defun eemacs--preview-web-buffer (name url)
  "A new buffer NAME that shows the page at URL."
  (let ((b (generate-new-buffer name)) (tab (format "web%d" (setq eemacs--web-count (1+ eemacs--web-count)))))
    (with-current-buffer b
      (eemacs-browser-mode)
      (setq eemacs--web-tab tab eemacs--web-page (list url "" nil nil) eemacs--web-loading t)
      (add-hook 'kill-buffer-hook (lambda () (eemacs--shell-ask "web-end" eemacs--web-tab) (when eemacs--preview-page-file (ignore-errors (delete-file eemacs--preview-page-file)))) nil t))
    b))

;;; ── To the preview and back ─────────────────────────────────────────────

(define-derived-mode eemacs-preview-mode special-mode "Preview" "A file shown as what it is." (setq buffer-undo-list t))

(defun eemacs--preview-buffer (from how)
  "The buffer that shows what FROM's file is, as HOW says."
  (let* ((name (format "Preview: %s" (buffer-name from))) (had (get-buffer name)))
    (if (and had (eq (buffer-local-value 'eemacs--document-of had) from)) had
      (let* ((web (and (eq (plist-get how :shows) 'page) (eemacs--web-native-p)))
             (b (if web (eemacs--preview-web-buffer name "about:blank") (get-buffer-create name))))
        (with-current-buffer b
          (unless web (eemacs-preview-mode))
          (setq eemacs--document-of from eemacs--tabbed t eemacs--preview-how how eemacs--document-tick nil
                eemacs--shown-as (pcase (plist-get how :shows) ('page nil) (k k))
                default-directory (buffer-local-value 'default-directory from)))
        (when web (eemacs--shell-ask "web-start" (buffer-local-value 'eemacs--web-tab b) "about:blank"))
        (with-current-buffer from (add-hook 'after-change-functions #'eemacs--preview-note nil t))
        b))))

(defun eemacs-preview (&optional beside)
  "Show this file as what it is: a document, a table, a page; again there, go back to its text."
  (interactive)
  (let ((how (eemacs--preview-for buffer-file-name major-mode)))
    (cond (eemacs--document-of
           (let ((from eemacs--document-of) (b (current-buffer)))
             (if (get-buffer-window from) (progn (select-window (get-buffer-window from)) (dolist (w (get-buffer-window-list b)) (unless (one-window-p t) (delete-window w))))
               (switch-to-buffer from))
             (kill-buffer b)))
          (eemacs--shown-as (message "This file has no text to go back to"))
          ;; an SVG's text and its picture
          ((or (derived-mode-p 'image-mode) (bound-and-true-p image-minor-mode)) (image-toggle-display))
          ((or (null how) (eq (plist-get how :shows) 'picture)) (message "This kind of file has no preview"))
          (t (let* ((from (current-buffer)) (b (eemacs--preview-buffer from how)))
               (eemacs--document-refresh from b)
               ;; it opens where the text is
               (when (memq (plist-get how :shows) '(document table))
                 (let ((line (if (> (window-start) (point-min)) (line-number-at-pos) 1))) (with-current-buffer b (goto-char (point-min)) (forward-line (1- line)))))
               (cond ((not beside) (switch-to-buffer b))
                     ((get-buffer-window b))
                     (t (select-window (split-window-right)) (switch-to-buffer b) (other-window -1))))))))
(defun eemacs-preview-beside () "Show what this file is beside its text." (interactive) (eemacs-preview t))
(defun eemacs--preview-first ()
  "A file whose text is for programs opens as what it is."
  (when (and (bound-and-true-p eemacs-beginner) (plist-get (eemacs--preview-for buffer-file-name major-mode) :first))
    (let ((b (current-buffer)) (tries 0) look)
      ;; once somebody looks at it: it may be opened only to be searched
      (setq look (lambda ()
                   (cond ((not (buffer-live-p b)))
                         ((eq (window-buffer (selected-window)) b) (with-current-buffer b (eemacs-preview)))
                         ((< (setq tries (1+ tries)) 20) (run-with-timer 0.05 nil look)))))
      (run-with-timer 0 nil look))))
(add-hook 'find-file-hook #'eemacs--preview-first)
(defun eemacs-preview-pane (id)
  "The preview button of window ID: what its file is, beside it; again, away with it.
Where two would be too narrow to read, and in a preview, the one takes the other's place."
  (when-let* ((w (eemacs--window id)))
    (eemacs--leave-prompt
     (select-window w)
     (pcase (eemacs--preview-offer)
       ('shown (let ((ws (eemacs--preview-windows)))
                 (with-current-buffer (window-buffer (car ws)) (eemacs-preview))))
       ('beside (eemacs-preview (>= (window-total-width w) 80)))
       ('text (eemacs-preview))))))
;; the names they had when only Markdown had one
(defalias 'eemacs-markdown-preview #'eemacs-preview)
(defalias 'eemacs-markdown-beside #'eemacs-preview-beside)

(defun eemacs--preview-text (id)
  "The buffer whose text window ID shows."
  (when-let* ((w (eemacs--window id)) (b (buffer-local-value 'eemacs--document-of (window-buffer w))) ((buffer-live-p b))) b))
(defun eemacs--preview-line (b line)
  "The line of the file that LINE of B, its preview, is of."
  (let ((how (buffer-local-value 'eemacs--preview-how b)))
    (if (not (plist-get how :text)) (and (not (plist-get how :program)) line)
      (with-current-buffer b
        (save-excursion
          (goto-char (point-min)) (forward-line (1- line)) (end-of-line)
          (let ((at (point)))
            (while (and (> at (point-min)) (not (get-text-property at 'eemacs-line))) (setq at (previous-single-property-change at 'eemacs-line nil (point-min))))
            (when-let* ((n (get-text-property at 'eemacs-line))) (+ n (if (get-text-property at 'eemacs-follows) (- line (line-number-at-pos at)) 0)))))))))
(defun eemacs-preview-to-text (id line)
  "Twice on a block of the document in window ID: to LINE of its text."
  (when-let* ((b (eemacs--preview-text id)) (w (eemacs--window id)) ((buffer-file-name b)))   ; (Keyboard Shortcuts is no file's)
    (let ((line (or (eemacs--preview-line (window-buffer w) line) 1)))
      (if (get-buffer-window b) (select-window (get-buffer-window b)) (select-window w) (switch-to-buffer b))
      (goto-char (point-min)) (forward-line (1- line)) (back-to-indentation))))
(defun eemacs-preview-tick (id line)
  "A click on a task's box in window ID: [ ] on LINE of the text becomes [x], and back."
  (when-let* ((b (eemacs--preview-text id)) (page (window-buffer (eemacs--window id))) ((not (plist-get (buffer-local-value 'eemacs--preview-how page) :text))))
    (with-current-buffer b
      (barf-if-buffer-read-only)
      (save-excursion
        (goto-char (point-min)) (forward-line (1- line))
        (when (re-search-forward "\\[\\([ xX]\\)\\]" (line-end-position) t)
          (undo-boundary)
          (replace-match (if (equal (match-string 1) " ") "x" " ") t t nil 1)
          (undo-boundary))))
    (eemacs--document-refresh b page)))

(defun eemacs-follow-link (to &optional id)
  "A click on a link to TO in the preview in window ID."
  (when-let* ((w (and id (eemacs--window id)))) (select-window w))   ; (a link is from where the document is)
  (eemacs--leave-prompt
    (cond ((string-match "\\`eemacs:\\(.*\\)\\'" to)   ; only what the document's own maker put there: a file can't ask for anything
           (let ((f (cdr (assoc (match-string 1 to) eemacs--preview-acts)))) (if f (funcall f) (message "This link does nothing"))))
          ((string-match-p "\\`\\(https?\\|mailto\\):" to)
           (if eemacs-program (progn (eemacs--start (if (eq system-type 'darwin) "open" "xdg-open") to) (message "Opened %s" to))
             (kill-new to) (message "Copied %s" to)))
          ((string-prefix-p "#" to)
           (message "That heading is further on in this page"))
          (t (let ((file (expand-file-name (url-unhex-string (replace-regexp-in-string "[#?].*\\'" "" to)))) (name (and (string-match "#\\(.*\\)\\'" to) (match-string 1 to))))
               (if (file-exists-p file) (eemacs--markdown-follow file name) (message "%s isn't there" (abbreviate-file-name file))))))))

;;; ── A table ─────────────────────────────────────────────────────────────

(defun eemacs--table-quoted (value separator)
  "VALUE as a cell of a file whose cells are separated by SEPARATOR."
  (if (or (string-match-p "[\"\n\r]\\|\\`[ \t]\\|[ \t]\\'" value) (string-search separator value))
      (concat "\"" (string-replace "\"" "\"\"" value) "\"")
    value))
(defun eemacs-table-edit (id line col length missing separator was)
  "Ask for the cell of the table in window ID that is LENGTH characters at LINE, COL of the text, and WAS;
its row lacks MISSING cells before it."
  (when-let* ((b (eemacs--preview-text id)) (w (eemacs--window id)))
    (select-window w)
    (with-current-buffer b (barf-if-buffer-read-only))
    (let ((value (read-string "Cell: " was)))
      (unless (equal value was)
        (with-current-buffer b
          (save-excursion
            (save-restriction
              (widen)
              (goto-char (point-min)) (forward-line line) (forward-char col)   ; (past a line end: it is in a quoted cell before)
              (undo-boundary)
              (delete-char length)
              (insert (apply #'concat (make-list missing separator)) (eemacs--table-quoted value separator))
              (undo-boundary))))
        (eemacs--document-refresh b (window-buffer w))))))
(defun eemacs--table-rows (id line count change)
  "CHANGE the COUNT lines from LINE of the text of the table in window ID: `delete' them, or `insert' a row after them."
  (when-let* ((b (eemacs--preview-text id)))
    (with-current-buffer b
      (barf-if-buffer-read-only)
      (save-excursion
        (save-restriction
          (widen) (goto-char (point-min)) (forward-line line) (undo-boundary)
          (if (eq change 'delete) (delete-region (point) (progn (forward-line count) (point)))
            (forward-line count) (unless (bolp) (insert "\n"))
            (insert (or (car-safe (cdr-safe change)) "") "\n"))
          (undo-boundary))))
    (eemacs--document-refresh b (window-buffer (eemacs--window id)))))
(defun eemacs-table-menu (id line lines col length missing separator was blank copied)
  "A right click on a cell of the table in window ID.  Its row is LINES lines from LINE; BLANK is an empty row, COPIED the cells chosen."
  (eemacs--menu-of
   `(("Copy" ,(lambda () (kill-new copied) (message "Copied")) "C-c")
     ,@(when (eemacs--preview-text id)   ; (a workbook's is only looked at)
         `(("Edit Cell" ,(lambda () (eemacs-table-edit id line col length missing separator was)) "RET") nil
           ("Insert Row Below" ,(lambda () (eemacs--table-rows id line lines (list 'insert blank))))
           ("Delete Row" ,(lambda () (eemacs--table-rows id line lines 'delete))) nil
           ("Go to Its Text" ,(lambda () (eemacs-preview-to-text id (1+ line)))))))))

(defun eemacs--diagram-document ()
  "A Mermaid file as a document that is the diagram."
  (concat "```mermaid\n" (propertize (concat (string-trim-right (buffer-string)) " ") 'eemacs-line 1 'eemacs-follows t) "\n```\n"))

;;; ── Files that aren't text ──────────────────────────────────────────────

(defvar-local eemacs--viewer-menu nil "In a viewer: a function that says what a right click offers, as `eemacs--menu-of' takes it.")

(define-derived-mode eemacs-viewer-mode special-mode "Viewer"
  "A file that is no text, shown."
  (setq buffer-undo-list t)
  (setq-local revert-buffer-function (lambda (&rest _) (eemacs--viewer-show) (set-visited-file-modtime) (set-buffer-modified-p nil))
              buffer-stale-function (lambda (&optional _n) (not (verify-visited-file-modtime)))))

(defun eemacs--only-in (mode commands says)
  "COMMANDS, asked for by name in a buffer that isn't in MODE, do nothing there but say what SAYS.
They write over the text and close the buffer: a list of a database's tables came in place of a letter."
  (dolist (c commands)
    (advice-add c :before
                (eval `(lambda (&rest _)
                         (interactive (lambda (spec)
                                        (unless (derived-mode-p ',mode) (user-error ,says))
                                        (advice-eval-interactive-spec spec)))
                         nil)
                      t)
                '((name . eemacs-only-in)))))

(defun eemacs--viewer-show ()
  "Show this buffer's file again, as it is now."
  (let* ((how eemacs--preview-how) (b (current-buffer)))
    (cond ((eq (plist-get how :shows) 'pages) (setq eemacs--shown-as 'pages) (eemacs--pages-text))
          ((and (eq (plist-get how :shows) 'media) eemacs-native-player) (setq eemacs--shown-as 'media))
          ((eq (plist-get how :shows) 'picture) (setq eemacs--shown-as 'picture major-mode 'image-mode mode-name "Image"))
          ((plist-get how :view) (funcall (plist-get how :view)))
          ((plist-get how :html)
           (setq eemacs--shown-as 'document)
           (if (not (eemacs--web-native-p)) (eemacs--preview-say b "A font can only be shown in a window.\n")))
          ((plist-get how :program) (setq eemacs--shown-as 'document) (eemacs--preview-run b b (plist-get how :program)))
          (t (setq eemacs--shown-as 'document)
             (eemacs--preview-say b (condition-case err (funcall (plist-get how :text)) (error (format "**This can't be shown.** %s\n" (error-message-string err)))))))))

(defun eemacs--viewer-open (file how)
  "A buffer that shows FILE as HOW says; its bytes stay where they are."
  (let* ((file (expand-file-name file)) (name (file-name-nondirectory file))
         (web (and (plist-get how :html) (eemacs--web-native-p)))
         (b (if web (eemacs--preview-web-buffer name "about:blank") (generate-new-buffer name))))
    (with-current-buffer b
      (unless web (eemacs-viewer-mode))
      (setq buffer-file-name file buffer-file-truename (abbreviate-file-name (file-truename file)) default-directory (file-name-directory file)
            eemacs--preview-how how buffer-read-only t)
      (set-visited-file-modtime)
      (if (not web) (eemacs--viewer-show)
        (let ((page (expand-file-name (concat "page-" (md5 file) ".html") (eemacs--preview-cache))) (coding-system-for-write 'utf-8-unix))
          (write-region (funcall (plist-get how :html)) nil page nil 'quiet)
          (setq eemacs--preview-page-file page)
          (eemacs--shell-ask "web-start" eemacs--web-tab (eemacs--preview-url page))))
      (set-buffer-modified-p nil)
      (run-hooks 'find-file-hook))
    b))

(defun eemacs--viewer-noselect (open file &optional nowarn raw wild)
  "A PDF, a song, a program: shown, never read into a buffer as bytes."
  (let* ((plain (and (stringp file) (not (and wild (string-match-p "[[*?]" file))) (not (file-remote-p file)) (file-regular-p file)))
         ;; (in Emacs Mode a file is Emacs's to show: but for one there isn't the memory for, whatever was asked)
         (large (and plain (eemacs--bytes-too-large-p file)))
         (mine (and plain (or large (and (bound-and-true-p eemacs-beginner) (not raw) (not (bound-and-true-p eemacs--bytes-as-text))))))
         (how (and mine (eemacs--preview-for file))))
    (cond ((not mine) (funcall open file nowarn raw wild))
          ((get-file-buffer file))
          ((and (plist-get how :opens) (not raw)) (eemacs--viewer-open file how))
          ((and (or (null how) large) (let ((eemacs--bytes-as-text nil)) (setq how (eemacs--bytes-p (expand-file-name file)))))
           (eemacs--viewer-open file (list :shows 'list :view (if (eq how 'database) #'eemacs--database-show #'eemacs--bytes-show) :opens t)))
          (t (funcall open file nowarn raw wild)))))
(advice-add 'find-file-noselect :around #'eemacs--viewer-noselect)

(defun eemacs--pages-ask (id what &optional rest)
  "Have the window do WHAT to the PDF in window ID."
  (eemacs--shell-ask (concat "pages-" what) (number-to-string id) (or rest "")))
(defun eemacs-pages-go (id &optional typed)
  "Ask for a page of the PDF in window ID, TYPED already there, and go to it."
  (when-let* ((w (eemacs--window id)))
    (select-window w)
    (let ((n (string-trim (read-string "Page: " typed))))
      (unless (equal n "") (eemacs--pages-ask id "go" n)))))
(defun eemacs-pages-chapters (id headings now)
  "Pick one of HEADINGS, each (INDEX DEPTH TITLE PAGE), and go to it in the PDF in window ID; NOW is the one being read."
  (if (null headings) (message "This document has no contents list.")
    (when-let* ((w (eemacs--window id)))
      (select-window w)
      (let ((choices nil) (at nil))
        (dolist (h headings)
          (let ((says (concat (make-string (* 2 (nth 1 h)) ?\s) (nth 2 h) "  " (nth 3 h))))
            (while (assoc says choices) (setq says (concat says " ")))   ; (two alike: each is itself)
            (push (cons says (car h)) choices)
            (when (eql (car h) now) (setq at says))))
        (setq choices (nreverse choices))
        (let* ((completion-styles '(substring flex)) (completion-ignore-case t)
               (picked (completing-read "Go to a chapter: "
                                        (lambda (s p a)
                                          (if (eq a 'metadata) '(metadata (display-sort-function . identity))
                                            (complete-with-action a choices s p)))
                                        nil t nil nil at)))
          (when-let* ((h (assoc picked choices))) (eemacs--pages-ask id "chapter" (number-to-string (cdr h)))))))))
(defun eemacs-pages-save-attached (id index name)
  "Save the file NAME attached to the PDF in window ID, its INDEXth."
  (when-let* ((w (eemacs--window id)))
    (let ((to (expand-file-name (read-file-name (format "Save %s as: " name) (file-name-directory (buffer-file-name (window-buffer w))) nil nil (file-name-nondirectory name)))))
      (when (file-directory-p to) (setq to (expand-file-name (file-name-nondirectory name) to)))
      (when (or (not (file-exists-p to)) (y-or-n-p (format "%s is there already. Replace it? " (file-name-nondirectory to))))
        (eemacs--pages-ask id "extract" (format "%d %s" index to))))))
(defun eemacs-pages-note (id what &optional old mark)
  "Ask for a note's text, OLD to begin with, and do WHAT with it in the PDF in window ID, to its MARK if one is given."
  (when-let* ((w (eemacs--window id)))
    (select-window w)
    (let ((says (string-trim (read-string "Note: " old))))
      (unless (and (equal says "") (null mark))
        (eemacs--pages-ask id what (if mark (concat mark " " says) says))))))
(defun eemacs-pages-choose (id field choices now menu)
  "Pick one of CHOICES for FIELD of the form in window ID, which says NOW; MENU: from a menu at the pointer, if they are few."
  (let ((pick (lambda (to) (eemacs--pages-ask id "fill" (concat field " " to)))))
    (if (and menu (length< choices 16))
        (eemacs--menu-of (mapcar (lambda (c) (list c (lambda () (funcall pick c)) nil (equal c now))) choices))
      (when-let* ((w (eemacs--window id)))
        (select-window w)
        (let ((to (completing-read "Choose: " (lambda (s p a) (if (eq a 'metadata) '(metadata (display-sort-function . identity)) (complete-with-action a choices s p)))
                                   nil t nil nil now)))
          (unless (equal to "") (funcall pick to)))))))
(defun eemacs-pages-password (id again)
  "Ask for the password of the PDF in window ID; AGAIN: the last one was wrong."
  (let ((word (read-passwd (if again "That isn't its password. Try again: " "Password for this PDF: "))))
    (eemacs--pages-ask id "password" word)
    (clear-string word)
    (let ((asked (car eemacs--shell-requests))) (run-at-time 2 nil (lambda () (setcdr asked ""))))))   ; (it isn't kept)
(defun eemacs-pages-view-menu (id on)
  "How the pages of the PDF in window ID are shown; ON is what is chosen now."
  (let ((item (lambda (label what &optional keys) (list label (lambda () (eemacs--pages-ask id what)) keys (and (memq (intern what) on) t)))))
    (eemacs--menu-of
     (list (funcall item "Fit Width" "width" "Ctrl+0") (funcall item "Fit Page" "whole" "F") (funcall item "Actual Size" "actual" "A") nil
           (funcall item "One Page at a Time" "single" "C") nil
           (funcall item "One Page Across" "one") (funcall item "Two Pages Across" "two" "T") (funcall item "Two Pages, Cover Alone" "cover") nil
           (funcall item "Rotate Right" "right" "R") (funcall item "Rotate Left" "left" "Shift+R") nil
           (funcall item "Dark Pages" "dark" "I") (funcall item (if (memq 'chapters on) "Table of Contents" "Side Panel") "panel" "F9")))))
(defun eemacs-pages-menu (id chosen chapters &optional mark note)
  "A right click on the PDF in window ID, where something is selected if CHOSEN; on its MARK, which says NOTE.
CHAPTERS: it has a contents list."
  (eemacs--menu-of
   `(,@(when chosen
         `(("Copy" ,(lambda () (eemacs--pages-ask id "copy")) "C-c") nil
           ("Highlight" ,(lambda () (eemacs--pages-ask id "mark" "highlight")) "H")
           ("Underline" ,(lambda () (eemacs--pages-ask id "mark" "underline")) "U")
           ("Strike Out" ,(lambda () (eemacs--pages-ask id "mark" "strike")) "S")
           ("Highlight with a Note…" ,(lambda () (eemacs-pages-note id "mark-note")) "M") nil))
     ,@(when mark
         `((,(if (equal note "") "Write a Note on This Mark…" "Change This Note…") ,(lambda () (eemacs-pages-note id "note" note mark)))
           ("Delete This Mark" ,(lambda () (eemacs--pages-ask id "unmark" mark)) "Delete") nil))
     ,@(unless (or chosen mark) `(("Add a Note Here…" ,(lambda () (eemacs-pages-note id "note-here")) "M") nil))
     ("Select All" ,(lambda () (eemacs--pages-ask id "all")) "C-a")
     ("Copy Page as a Picture" ,(lambda () (eemacs--pages-ask id "copy-page")) "Ctrl+Shift+C")
     ("Copy a Part as a Picture…" ,(lambda () (eemacs--pages-ask id "copy-part")) "X") nil
     ("Back" ,(lambda () (eemacs--pages-ask id "back")) "Alt+Left")
     ("Go to a Page…" ,(lambda () (eemacs-pages-go id)))
     ,@(when chapters
         `(("Go to a Chapter…" ,(lambda () (eemacs--pages-ask id "chapters")) "G")
           ("Next Chapter" ,(lambda () (eemacs--pages-ask id "next-chapter")) "]")
           ("Previous Chapter" ,(lambda () (eemacs--pages-ask id "previous-chapter")) "[")))
     ("Find…" ,(lambda () (call-interactively #'eemacs-find)) "C-f") nil
     ("About This PDF" ,(lambda () (eemacs--pages-ask id "about")))
     ("Open in the System's Viewer" ,(lambda () (eemacs--start (if (eq system-type 'darwin) "open" "xdg-open") (buffer-file-name (window-buffer (eemacs--window id))))))
     ("Show in File Manager" ,(lambda () (with-current-buffer (window-buffer (eemacs--window id)) (eemacs-reveal-file)))))))

(defun eemacs--pages-drawn ()
  "The window draws pages: the PDFs opened before it said so (the last session's) are shown as theirs."
  (dolist (b (buffer-list))
    (with-current-buffer b
      (when (and (eq (plist-get eemacs--preview-how :shows) 'pages) (not eemacs--shown-as)) (eemacs--viewer-show)))))

(defun eemacs--pages-text ()
  "This PDF's text, in the buffer its pages are drawn over: Find looks there, and a terminal shows it."
  (let ((b (current-buffer)) (file buffer-file-name))
    (if (not (executable-find "pdftotext"))
        (eemacs--preview-say b (if eemacs-has-panels "" "# This PDF can't be shown\n\nInstall `poppler` (its `pdftotext`) to read PDFs here.\n"))
      (unless eemacs-has-panels (setq eemacs--shown-as nil))   ; (its text, then)
      (let ((out (generate-new-buffer " *pdf text*")))
        (setq eemacs--preview-process
              (make-process :name "eemacs-pdf" :buffer out :command (list "pdftotext" "-layout" "-enc" "UTF-8" file "-") :connection-type 'pipe :noquery t :coding 'utf-8-unix
                            :stderr (get-buffer-create " *preview errors*")
                            :sentinel (lambda (p _e)
                                        (when (memq (process-status p) '(exit signal))
                                          (when (and (buffer-live-p b) (eq p (buffer-local-value 'eemacs--preview-process b)))
                                            (let ((text (with-current-buffer out (buffer-string))) (n 1))
                                              ;; (the window counts pages by the form feeds; a terminal says where one ends)
                                              (unless eemacs-has-panels
                                                (setq text (replace-regexp-in-string "\f" (lambda (_) (format "\n──────────  %d  ──────────\n\n" (setq n (1+ n)))) (string-remove-suffix "\f" text) t t)))
                                              (eemacs--preview-say b text)))
                                          (kill-buffer out)))))))))

(provide 'eemacs-preview)
;;; eemacs-preview.el ends here
