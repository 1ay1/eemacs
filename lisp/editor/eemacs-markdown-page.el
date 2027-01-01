;;; eemacs-markdown-page.el --- What a Markdown preview does: its menu, links between documents, a page of HTML  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)

(declare-function eemacs--markdown-page "engine.cpp")
(declare-function eemacs--preview-text "eemacs-preview")
(declare-function eemacs--document-refresh "eemacs-preview")
(declare-function eemacs--md-place "eemacs-markdown")
(declare-function eemacs-preview "eemacs-preview") (declare-function eemacs--preview-for "eemacs-preview")
(declare-function eemacs-preview-to-text "eemacs-preview")
(declare-function eemacs--start "eemacs-files")
(declare-function eemacs--menu-items "eemacs-frame-menus")
(defvar eemacs-beginner) (defvar eemacs-complete-writing) (defvar eemacs--files-changed) (defvar eemacs-has-panels) (defvar eemacs--document-of) (defvar eemacs--menu) (defvar eemacs-program)

(defcustom eemacs-markdown-web-pictures nil
  "Show the pictures of a Markdown preview that are on the web.
Off, they are links: the sites they are on would see that you opened it."
  :type 'boolean :group 'eemacs)
(declare-function eemacs--run-in-frontend "eemacs-frame-requests")

;;; ── The page as HTML ────────────────────────────────────────────────────

(defun eemacs--markdown-source ()
  "The Markdown buffer the current one is, or shows as a document."
  (let ((b (or (and (buffer-live-p (bound-and-true-p eemacs--document-of)) eemacs--document-of) (current-buffer))))
    (if (with-current-buffer b (or (derived-mode-p 'eemacs-markdown-mode 'markdown-mode 'markdown-ts-mode)
                                   (and buffer-file-name (string-match-p "\\.\\(?:md\\|markdown\\|mdx\\)\\'" buffer-file-name))))
        b
      (user-error "This isn't a Markdown file"))))

(defun eemacs--markdown-html (b &optional inside)
  "The document in buffer B as a page of HTML; INSIDE: its pictures are in it."
  (with-current-buffer b
    (save-restriction
      (widen)
      (eemacs--markdown-page (buffer-substring-no-properties (point-min) (point-max))
                             (file-name-base (or buffer-file-name (buffer-name)))
                             (and inside (not (file-remote-p default-directory)) (expand-file-name default-directory))))))

(defun eemacs-markdown-export (file)
  "Write this Markdown document as a web page, FILE: one file, with its pictures, formulas and diagrams in it."
  (interactive
   (let* ((b (eemacs--markdown-source)) (from (or (buffer-file-name b) (buffer-name b))))
     ;; (a name to give, as in Save As: Enter takes it, not the first file of the list)
     (list (let* ((eemacs-complete-writing eemacs-beginner)
                  (file (expand-file-name (read-file-name "Export as HTML: " (file-name-directory (expand-file-name from)) nil nil (concat (file-name-base from) ".html")))))
             (when (or (file-directory-p file) (directory-name-p file)) (user-error "Type a name for the page"))
             (when (and (file-exists-p file) (not (equal "Replace it" (eemacs--choose (format "%s is there already" (file-name-nondirectory file)) "Keep it" "Replace it"))))
               (user-error "Not exported: %s was kept" (file-name-nondirectory file)))
             file))))
  (let ((page (eemacs--markdown-html (eemacs--markdown-source) t)) (coding-system-for-write 'utf-8-unix))
    (make-directory (file-name-directory (expand-file-name file)) t)
    (with-temp-file file (insert page))
    (cl-incf eemacs--files-changed)   ; the panel shows it
    (message "Wrote %s" (abbreviate-file-name file))))

(defun eemacs-markdown-open-in-browser ()
  "Show this Markdown document in the web browser, to print it or save it as a PDF."
  (interactive)
  (let* ((b (eemacs--markdown-source)) (coding-system-for-write 'utf-8-unix)
         ;; (the same file each time: looked at again, the browser's page is only reloaded)
         (file (expand-file-name (format "eemacs-%s-%s.html" (user-uid) (secure-hash 'md5 (or (buffer-file-name b) (buffer-name b)))) temporary-file-directory)))
    (with-file-modes #o600 (with-temp-file file (insert (eemacs--markdown-html b t))))
    (if (not eemacs-program) (progn (kill-new file) (message "Copied %s" file))
      (eemacs--start (if (eq system-type 'darwin) "open" "xdg-open") file)
      (message "Opened in the browser: print there for a PDF"))))

(defun eemacs-markdown-copy-html ()
  "Copy this Markdown document, or what is selected of it, as HTML."
  (interactive)
  (let ((page (with-current-buffer (eemacs--markdown-source)
                (eemacs--markdown-page (if (use-region-p) (buffer-substring-no-properties (region-beginning) (region-end))
                                         (save-restriction (widen) (buffer-substring-no-properties (point-min) (point-max))))
                                       nil nil))))
    (kill-new page)
    (message "Copied as HTML")))

;;; ── A right click on the page ───────────────────────────────────────────

(defun eemacs-preview-menu (id line chosen)
  "A right click in the preview in window ID, on what LINE of the text says; CHOSEN is what is selected there."
  (when-let* ((b (eemacs--preview-text id)))
    (let* ((m (make-sparse-keymap))
           (add (lambda (key label fn) (define-key-after m (vector key) (list 'menu-item label (lambda () (interactive) (funcall fn)))))))
      (unless (equal chosen "")
        (funcall add 'copy "Copy" (lambda () (kill-new chosen) (message "Copied")))
        (define-key-after m [sep0] '(menu-item "--")))
      (funcall add 'text "Go to Its Text" (lambda () (eemacs-preview-to-text id line)))
      (define-key-after m [sep1] '(menu-item "--"))
      (when (and eemacs-has-panels (or eemacs-markdown-web-pictures
                (with-current-buffer b (save-excursion (goto-char (point-min)) (re-search-forward "!\\[[^]\n]*\\](<?https?://\\|<img[^>]+src=[\"']?https?://" nil t)))))
        (funcall add 'web (if eemacs-markdown-web-pictures "Hide Pictures from the Web" "Show Pictures from the Web")
                 (lambda () (eemacs--run-in-frontend (if eemacs-markdown-web-pictures "web-pictures 0" "web-pictures 1")))))
      (funcall add 'browser "Open in Browser" (lambda () (with-current-buffer b (eemacs-markdown-open-in-browser))))
      (funcall add 'export "Export as HTML…" (lambda () (with-current-buffer b (call-interactively #'eemacs-markdown-export))))
      (funcall add 'html "Copy as HTML" (lambda () (with-current-buffer b (eemacs-markdown-copy-html))))
      (setq eemacs--menu (list m nil (vconcat (eemacs--menu-items m)))))))

;;; ── From one document to another ────────────────────────────────────────

(defun eemacs--markdown-line-of (name)
  "The line of the heading a link to #NAME means in this buffer, nil for none."
  (when-let* ((at (eemacs--md-place name))) (save-restriction (widen) (line-number-at-pos at))))

(defun eemacs--markdown-follow (file name)
  "From a preview to FILE, at its heading NAME when there is one: a document is shown as one."
  (let ((from (selected-window)) (page (and (bound-and-true-p eemacs--document-of) t)))
    (ignore from)
    (find-file file)
    (when-let* ((line (and name (not (equal name "")) (eemacs--markdown-line-of name))))
      (goto-char (point-min))
      (forward-line (1- line)))
    (when (and page (not (bound-and-true-p eemacs--shown-as)) (eq (plist-get (eemacs--preview-for file) :shows) 'document))
      (eemacs-preview))))

(provide 'eemacs-markdown-page)
;;; eemacs-markdown-page.el ends here
