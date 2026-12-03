;;; eemacs-code.el --- code intelligence, out of the box  -*- lexical-binding: t -*-

;; Emacs's own eglot (LSP) and flymake, configured so a newcomer gets what
;; Zed gives them with no setup, and an Emacs user gets exactly eglot:
;;
;;  * a file whose language has a server installed (clangd, rust-analyzer,
;;    pyright, gopls, typescript-language-server...) starts eglot by itself;
;;    no server, no prompt, nothing happens.  `eemacs-auto-eglot' turns it off.
;;  * diagnostics (flymake, from eglot or any backend) go to the frontends,
;;    which underline them, mark the gutter, show the message at the line's
;;    end and count them in the mode line.
;;  * completion at point is a popup (corfu's shape): it opens as you type a
;;    word (`eemacs-auto-complete') or on M-/ / C-M-i, C-n/C-p or the arrows
;;    move, RET/TAB insert, C-g/Escape close.  Its candidates are
;;    `completion-at-point-functions' (eglot's when a server runs).
;;  * M-. / M-, are xref's, as always; C-h . shows the doc at point.

(require 'cl-lib)

(defgroup eemacs-code nil "Code intelligence." :group 'tools)

(defcustom eemacs-auto-eglot t
  "Start eglot for a file when a language server for it is installed."
  :type 'boolean)

;;; Zero-config eglot

(defun eemacs--eglot-program ()
  "The server program eglot would run for this buffer, if it is installed."
  (when (and buffer-file-name (require 'eglot nil t))
    (let ((contact (ignore-errors (nth 3 (eglot--guess-contact)))))
      (when (and (consp contact) (stringp (car contact)) (executable-find (car contact)))
        (car contact)))))

(defun eemacs--maybe-eglot ()
  ;; not `eglot-ensure': it waits for the next command in the buffer, so a
  ;; file opened from the shell or a click showed no problems until a key
  (when (and eemacs-auto-eglot (not (file-remote-p default-directory))
             (derived-mode-p 'prog-mode) (eemacs--eglot-program))
    (let ((b (current-buffer)))
      (run-at-time 0 nil
                   (lambda ()
                     (when (and (buffer-live-p b) (not (buffer-local-value 'eglot--managed-mode b)))
                       (with-current-buffer b
                         (condition-case err
                             (let ((inhibit-message t))
                               (if (eglot-current-server)
                                   (eglot--maybe-activate-editing-mode)   ; the project's server: join it
                                 (apply #'eglot (eglot--guess-contact))))
                           (error (message "Couldn't start the language server: %s"
                                           (error-message-string err)))))))))))

(add-hook 'find-file-hook #'eemacs--maybe-eglot)

(with-eval-after-load 'eglot
  ;; quieter by default: the frontends show progress and problems themselves
  (setq eglot-report-progress nil
        eglot-autoshutdown t
        eglot-events-buffer-config '(:size 0 :format full))
  ;; typing must never wait on the server: on-type formatting is a
  ;; synchronous request after newline, braces, semicolons
  (add-to-list 'eglot-ignored-server-capabilities :documentOnTypeFormattingProvider)
  ;; a newcomer isn't told "[eglot] Connected! Server `clangd' now managing
  ;; `(c-mode c-ts-mode ...)'": it's logged, not shown (Zed says nothing)
  (advice-add 'eglot--message :around
              (lambda (f &rest args)
                (if (bound-and-true-p eemacs-beginner)
                    (let ((inhibit-message t)) (apply f args))
                  (apply f args)))
              '((name . eemacs-quiet-for-beginners)))
  ;; flymake defers its first check to the next command in the buffer; a file
  ;; just opened (and only looked at) should show its problems anyway
  (add-hook 'eglot-managed-mode-hook
            (lambda ()
              (when (eglot-managed-p)
                (let ((b (current-buffer)))
                  (run-at-time 0 nil (lambda ()
                                       (when (and (buffer-live-p b) (buffer-local-value 'flymake-mode b))
                                         (with-current-buffer b (flymake-start))))))))))

(defcustom eemacs-format-on-save 'beginner
  "Format a file with its language server when it's saved.
`beginner' (the default) does it in Beginner mode, as Zed does, and
leaves an Emacs user's saves alone; t always; nil never."
  :type '(choice (const :tag "In Beginner mode" beginner) (const :tag "Always" t) (const :tag "Never" nil))
  :group 'eemacs-code)

(defun eemacs--format-before-save ()
  "Format the buffer with its server before it's written (bounded: a slow
server never holds up the save)."
  (when (and (pcase eemacs-format-on-save ('beginner (bound-and-true-p eemacs-beginner)) (v v))
             (fboundp 'eglot-managed-p) (eglot-managed-p)
             (eglot-server-capable :documentFormattingProvider))
    (condition-case err
        (let ((jsonrpc-default-request-timeout 2))
          (eglot-format-buffer))
      (error (message "Saved without formatting: %s" (error-message-string err))))))

(add-hook 'eglot-managed-mode-hook
          (lambda ()
            (if (eglot-managed-p)
                (add-hook 'before-save-hook #'eemacs--format-before-save nil t)
              (remove-hook 'before-save-hook #'eemacs--format-before-save t))))

;;; Inline blame: who last changed the cursor's line, at its end (Zed, GitLens)

(defcustom eemacs-inline-blame t
  "Show who last changed the cursor's line, and when, at the line's end."
  :type 'boolean :group 'eemacs-code)

(defvar eemacs--blame nil
  "What the frontends draw: (WINDOW-ID LINE TEXT), LINE 1-based, or nil.")
(defvar eemacs--blame-key nil)
(defvar eemacs--blame-proc nil)

(defun eemacs--blame-age (secs)
  (let ((d (- (float-time) secs)))
    (cond ((< d 90) "just now")
          ((< d 5400) (format "%d minutes ago" (round d 60)))
          ((< d 129600) (format "%d hours ago" (round d 3600)))
          ((< d 1209600) (format "%d days ago" (round d 86400)))
          ((< d 5259600) (format "%d weeks ago" (round d 604800)))
          ((< d 47336400) (format "%d months ago" (round d 2629800)))
          (t (format "%d years ago" (round d 31557600))))))

(defvar eemacs--blame-me 'unknown)

(defun eemacs--blame-parse (out)
  "The note for `git blame --porcelain' OUT of one line."
  (let ((get (lambda (k) (and (string-match (concat "^" k " \\(.*\\)$") out) (match-string 1 out)))))
    (when-let* ((author (funcall get "author")))
      (if (string-prefix-p "0000000000000000000000000000000000000000" out)
          "You • Uncommitted changes"
        (when (eq eemacs--blame-me 'unknown)
          (setq eemacs--blame-me (ignore-errors (string-trim (shell-command-to-string "git config user.name")))))
        (format "%s, %s • %s" (if (equal author eemacs--blame-me) "You" author)
                (eemacs--blame-age (string-to-number (or (funcall get "author-time") "0")))
                (or (funcall get "summary") ""))))))

(defun eemacs--blame-update ()
  "On idle: blame the selected window's cursor line, unsaved edits included
\(`git blame --contents -'), in the background."
  (let* ((w (selected-window)) (b (window-buffer w)) (file (buffer-file-name b)))
    (if (not (and eemacs-inline-blame file (not (minibufferp b))
                  (locate-dominating-file file ".git")))
        (setq eemacs--blame nil eemacs--blame-key nil)
      (with-current-buffer b
        (let* ((line (line-number-at-pos (window-point w)))
               (key (list w b line (buffer-chars-modified-tick))))
          (unless (equal key eemacs--blame-key)
            (setq eemacs--blame-key key)
            (when (and eemacs--blame (not (equal (cadr eemacs--blame) line))) (setq eemacs--blame nil))
            (when (process-live-p eemacs--blame-proc) (delete-process eemacs--blame-proc))
            (let* ((id (eemacs--window-id w)) (out (generate-new-buffer " *eemacs-blame*"))
                   (default-directory (file-name-directory file))
                   (p (make-process
                       :name "eemacs-blame" :buffer out :noquery t :connection-type 'pipe
                       :command (list "git" "blame" "--porcelain" "-L" (format "%d,%d" line line)
                                      "--contents" "-" "--" (file-name-nondirectory file))
                       :sentinel (lambda (proc _)
                                   (unless (process-live-p proc)
                                     (when (and (eq proc eemacs--blame-proc) (zerop (process-exit-status proc)))
                                       (let ((note (eemacs--blame-parse (with-current-buffer out (buffer-string)))))
                                         (setq eemacs--blame (and note (list id line note)))))
                                     (kill-buffer out))))))
              (setq eemacs--blame-proc p)
              (process-send-region p (point-min) (point-max))
              (process-send-eof p))))))))

(defvar eemacs--blame-timer (run-with-idle-timer 0.4 t #'eemacs--blame-update))

;;; Tree-sitter: precise highlighting, as Zed has, with no setup.  A file
;;; whose language has a `*-ts-mode' opens in it once the grammar is
;;; installed; the first time, the grammar is built in the background (git and
;;; a C compiler, in a child process) while the classic mode shows the file.

(defcustom eemacs-tree-sitter t
  "Highlight code with tree-sitter, installing grammars on first use."
  :type 'boolean :group 'eemacs-code)

(defconst eemacs--ts-modes
  '((c-mode c-ts-mode c) (c++-mode c++-ts-mode cpp) (c-or-c++-mode c-or-c++-ts-mode cpp)
    (python-mode python-ts-mode python) (js-mode js-ts-mode javascript)
    (javascript-mode js-ts-mode javascript) (css-mode css-ts-mode css)
    (sh-mode bash-ts-mode bash) (java-mode java-ts-mode java)
    (json-mode json-ts-mode json) (js-json-mode json-ts-mode json)
    (ruby-mode ruby-ts-mode ruby) (conf-toml-mode toml-ts-mode toml)
    (go-mode go-ts-mode go) (rust-mode rust-ts-mode rust)
    (yaml-mode yaml-ts-mode yaml) (lua-mode lua-ts-mode lua))
  "(CLASSIC-MODE TS-MODE LANGUAGE): what tree-sitter replaces.")

(defconst eemacs--ts-files
  '(("\\.rs\\'" rust-ts-mode rust) ("\\.go\\'" go-ts-mode go) ("/go\\.mod\\'" go-mod-ts-mode gomod)
    ("\\.ts\\'" typescript-ts-mode typescript) ("\\.tsx\\'" tsx-ts-mode tsx)
    ("\\.ya?ml\\'" yaml-ts-mode yaml) ("\\.lua\\'" lua-ts-mode lua)
    ("Dockerfile\\'" dockerfile-ts-mode dockerfile) ("CMakeLists\\.txt\\'" cmake-ts-mode cmake))
  "(REGEXP TS-MODE LANGUAGE): files Emacs has no classic mode for.")

(defun eemacs--ts-grammar-dir ()
  (expand-file-name "tree-sitter" (or (bound-and-true-p eemacs-data-directory)
                                      (locate-user-emacs-file ""))))

(defun eemacs--ts-ready (lang)
  (and (treesit-available-p) (treesit-language-available-p lang)))

(defun eemacs--ts-setup ()
  "Use the ts-mode of every language whose grammar is installed."
  (when (and eemacs-tree-sitter (fboundp 'treesit-available-p) (treesit-available-p))
    (defvar treesit-extra-load-path) (defvar treesit-font-lock-level)
    (add-to-list 'treesit-extra-load-path (eemacs--ts-grammar-dir))
    (setq treesit-font-lock-level 4)
    (pcase-dolist (`(,classic ,ts ,lang) eemacs--ts-modes)
      (when (and (fboundp ts) (eemacs--ts-ready lang))
        (add-to-list 'major-mode-remap-alist (cons classic ts))))
    (pcase-dolist (`(,re ,ts ,lang) eemacs--ts-files)
      (when (and (fboundp ts) (eemacs--ts-ready lang))
        (add-to-list 'auto-mode-alist (cons re ts))))))

(defvar eemacs--ts-installing nil "Languages whose grammar is being built.")

(defun eemacs--ts-language-for-buffer ()
  "The tree-sitter language this buffer would use, if one has a ts-mode."
  (or (nth 2 (assq major-mode eemacs--ts-modes))
      (and buffer-file-name
           (cl-some (lambda (e) (and (string-match-p (car e) buffer-file-name) (nth 2 e))) eemacs--ts-files))))

(defun eemacs--ts-source (lang)
  "Where LANG's grammar comes from: the ts-mode's own recipe."
  (let ((mode (or (nth 1 (cl-find lang eemacs--ts-modes :key #'caddr))
                  (nth 1 (cl-find lang eemacs--ts-files :key #'caddr)))))
    (when mode (ignore-errors (require (intern (replace-regexp-in-string
                                                 "\\`\\(c\\|c\\+\\+\\|c-or-c\\+\\+\\)-ts-mode\\'" "c-ts-mode"
                                                 (symbol-name mode))))))
    (assq lang treesit-language-source-alist)))

(defun eemacs--ts-maybe-install ()
  "After a file opens: build its language's grammar if it's missing, in the
background; the file (and later ones) switch to tree-sitter when it's done."
  (when-let* (((and eemacs-tree-sitter (fboundp 'treesit-available-p) (treesit-available-p)
                    (bound-and-true-p eemacs--installer)))
              (lang (eemacs--ts-language-for-buffer))
              ((not (eemacs--ts-ready lang)))
              ((not (memq lang eemacs--ts-installing)))
              (src (eemacs--ts-source lang))
              ((executable-find "git")) ((or (executable-find "cc") (executable-find "gcc") (executable-find "c++"))))
    (push lang eemacs--ts-installing)
    (let* ((dir (eemacs--ts-grammar-dir))
           (form `(progn (require 'treesit)
                         (setq treesit-language-source-alist ',(list src))
                         (treesit-install-language-grammar ',lang ,dir)))
           (out (generate-new-buffer " *eemacs-grammar*")))
      (make-directory dir t)
      (make-process
       :name (format "eemacs-grammar-%s" lang) :buffer out :noquery t :connection-type 'pipe
       :command (append eemacs--installer (list (prin1-to-string form)))
       :sentinel (lambda (proc _)
                   (unless (process-live-p proc)
                     (setq eemacs--ts-installing (delq lang eemacs--ts-installing))
                     (kill-buffer out)
                     (when (and (zerop (process-exit-status proc)) (eemacs--ts-ready lang))
                       (eemacs--ts-setup)
                       ;; files already open in that language get the new highlighting
                       (dolist (b (buffer-list))
                         (with-current-buffer b
                           (when (and buffer-file-name (eq (eemacs--ts-language-for-buffer) lang)
                                      (not (string-suffix-p "-ts-mode" (symbol-name major-mode))))
                             (let ((inhibit-message t)) (normal-mode))
                             ;; a new major mode leaves eglot: rejoin the project's server
                             (eemacs--maybe-eglot)))))))))))

(eemacs--ts-setup)   ; the remaps are ready before the first file opens
(add-hook 'find-file-hook #'eemacs--ts-maybe-install)

;;; Changes against git: undo or stage the change at a line (the gutter's menu,
;;; diff-hl's revert-hunk and Zed's "Stage hunk"), from `diff -u HEAD buffer'.

(defun eemacs--git-root (file)
  (let ((d (locate-dominating-file file ".git"))) (and d (expand-file-name d))))

(defun eemacs--hunk-at (line)
  "The `diff -u' hunk of the buffer against HEAD that covers LINE (1-based):
\(OLD-START OLD-LINES NEW-START NEW-LINES TEXT REL ROOT), TEXT the hunk with
its @@ header.  nil when LINE is unchanged or the file isn't in git."
  (when-let* ((file buffer-file-name) (root (eemacs--git-root file))
              (rel (file-relative-name file root)))
    (let* ((default-directory root)
           (head (with-temp-buffer
                   (and (zerop (call-process "git" nil t nil "show" (concat "HEAD:" rel))) (buffer-string))))
           (a (make-temp-file "eemacs-head")) (b (make-temp-file "eemacs-buf")))
      (unwind-protect
          (progn
            (with-temp-file a (when head (insert head)))
            (let ((text (buffer-substring-no-properties (point-min) (point-max))))
              (with-temp-file b (insert text)))
            (with-temp-buffer
              (call-process "diff" nil t nil "-U0" a b)
              (goto-char (point-min))
              (let (found)
                (while (and (not found)
                            (re-search-forward "^@@ -\\([0-9]+\\)\\(?:,\\([0-9]+\\)\\)? \\+\\([0-9]+\\)\\(?:,\\([0-9]+\\)\\)? @@.*\n" nil t))
                  (let* ((os (string-to-number (match-string 1)))
                         (ol (if (match-string 2) (string-to-number (match-string 2)) 1))
                         (ns (string-to-number (match-string 3)))
                         (nl (if (match-string 4) (string-to-number (match-string 4)) 1))
                         (beg (match-beginning 0))
                         (end (if (re-search-forward "^@@" nil t) (match-beginning 0) (point-max))))
                    (goto-char end)
                    ;; a deletion (NL 0) sits after line NS: it's "at" NS and NS+1
                    (when (if (zerop nl) (<= ns line (1+ ns)) (<= ns line (+ ns nl -1)))
                      (setq found (list os ol ns nl (buffer-substring beg end) rel root)))))
                found)))
        (delete-file a) (delete-file b)))))

(defun eemacs-revert-change (&optional line)
  "Put the change at LINE (default: point's) back as it is in the last commit."
  (interactive)
  (let ((h (eemacs--hunk-at (or line (line-number-at-pos)))))
    (if (not h) (message (if eemacs-beginner "There's no change here" "No hunk at point"))
      (pcase-let ((`(,_os ,_ol ,ns ,nl ,text . ,_) h))
        (let ((old (mapconcat (lambda (l) (concat (substring l 1) "\n"))
                              (seq-filter (lambda (l) (string-prefix-p "-" l)) (split-string text "\n" t))
                              "")))
          (save-excursion
            (goto-char (point-min))
            (if (zerop nl)
                (progn (forward-line ns) (insert old))
              (forward-line (1- ns))
              (let ((beg (point)))
                (forward-line nl)
                (delete-region beg (point))
                (insert old))))
          (message (if eemacs-beginner "Put back as in the last commit" "Reverted hunk")))))))

(defun eemacs-stage-change (&optional line)
  "Stage the change at LINE (default: point's) for the next commit: that
hunk only, as it is in the buffer (save the file to stage the rest of it)."
  (interactive)
  (let ((h (eemacs--hunk-at (or line (line-number-at-pos)))))
    (if (not h) (message (if eemacs-beginner "There's no change here" "No hunk at point"))
      (pcase-let ((`(,_os ,_ol ,_ns ,_nl ,text ,rel ,root) h))
        (let* ((default-directory root)
               (patch (concat "--- a/" rel "\n+++ b/" rel "\n" text
                              (if (string-suffix-p "\n" text) "" "\n")))
               (out (with-temp-buffer
                      (insert patch)
                      (list (call-process-region (point-min) (point-max) "git" t t nil
                                                 "apply" "--cached" "--unidiff-zero" "-")
                            (buffer-string)))))
          (if (zerop (car out))
              (message (if eemacs-beginner "Staged this change for the next commit" "Staged hunk"))
            (message "Couldn't stage this change: %s" (string-trim (cadr out)))))))))

;;; Signature help: inside a call, the function's parameters above the
;;; cursor with the one being typed highlighted (Zed's, VS Code's).  The
;;; sources are eldoc's signature functions: the language server's
;;; signatureHelp, Emacs Lisp's arglists.

(defcustom eemacs-signature-help t
  "Show a function's parameters above the cursor while typing its arguments."
  :type 'boolean :group 'eemacs-code)

(defvar eemacs--signature nil
  "What the frontends draw: (WINDOW-ID TEXT ACTIVE-BEG ACTIVE-END), the
active parameter's character range in TEXT (nil: none), or nil.")
(defvar eemacs--signature-key nil)
(defvar eemacs--signature-seq 0)

(defun eemacs--signature-active (s)
  "The range of S whose face marks the parameter being typed."
  (let ((p 0) beg end)
    (while (and (< p (length s)) (not end))
      (let* ((f (get-text-property p 'face s)) (fs (if (listp f) f (list f)))
             (next (or (next-single-property-change p 'face s) (length s))))
        (when (memq 'eldoc-highlight-function-argument fs) (setq beg p end next))
        (setq p next)))
    (and beg (list beg end))))

(defun eemacs--signature-sources ()
  (seq-filter #'functionp
              (list (and (fboundp 'eglot-managed-p) (eglot-managed-p) #'eglot-signature-eldoc-function)
                    (and (derived-mode-p 'emacs-lisp-mode 'lisp-interaction-mode) #'elisp-eldoc-funcall))))

(defun eemacs--signature-update ()
  "On idle: ask for the signature of the call point is in."
  (let* ((w (selected-window)) (b (window-buffer w)))
    (with-current-buffer b
      (let* ((open (and eemacs-signature-help (not (minibufferp)) buffer-file-name
                        (nth 1 (syntax-ppss))))
             (sources (and open (eq (char-after open) ?\() (eemacs--signature-sources)))
             (key (and sources (list w b open (point) (buffer-chars-modified-tick)))))
        (cond
         ((not sources) (setq eemacs--signature nil eemacs--signature-key nil))
         ((equal key eemacs--signature-key))
         (t
          (setq eemacs--signature-key key)
          ;; the server must see what was just typed (eglot sends changes on idle)
          (when (fboundp 'eglot--signal-textDocument/didChange)
            (ignore-errors (eglot--signal-textDocument/didChange)))
          (let ((seq (cl-incf eemacs--signature-seq)) (id (eemacs--window-id w)))
            (dolist (f sources)
              (ignore-errors
                (let ((r (funcall f (lambda (doc &rest plist)
                                      (when (and (= seq eemacs--signature-seq) (stringp doc) (not (string-empty-p doc)))
                                        (let* ((echo (plist-get plist :echo))
                                               (s (car (split-string (if (stringp echo) echo doc) "\n")))
                                               (thing (plist-get plist :thing))
                                               (s (if (and thing (string-prefix-p "(" s))
                                                      (concat (format "%s " thing) (substring s 1 -1))
                                                    s))
                                               (act (eemacs--signature-active s)))
                                          (setq eemacs--signature
                                                (list id (substring-no-properties s) (car act) (cadr act)))))))))
                  (when (stringp r) nil)))))))))))

(defvar eemacs--signature-timer (run-with-idle-timer 0.15 t #'eemacs--signature-update))

(defun eemacs--signature-after-command ()
  "Typing `(' or `,' asks at once (the trigger characters); moving out of the
call or closing it drops the card at once."
  (when eemacs-signature-help
    (cond ((memq last-command-event '(?\( ?,)) (eemacs--signature-update))
          ((and eemacs--signature (not (nth 1 (syntax-ppss))))
           (setq eemacs--signature nil eemacs--signature-key nil)))))
(add-hook 'post-command-hook #'eemacs--signature-after-command)

;;; Diagnostics for the frontends

(defun eemacs--diagnostic-severity (type)
  (let ((name (symbol-name (or type 'note))))
    (cond ((string-match-p "error" name) 'error)
          ((string-match-p "warn" name) 'warning)
          (t 'note))))

(defun eemacs--diagnostic-sentence (text)
  "TEXT's first line as a newcomer reads it: without eglot's \"clang
[code]: \" (the Problems list keeps the source and code), capitalized."
  (let ((s (car (split-string (or text "") "\n"))))
    (when (string-match "\\`[[:alnum:]_.-]+\\(?: \\[[^]\n]*\\]\\)?: " s)
      (setq s (substring s (match-end 0))))
    (if (string-empty-p s) s (concat (upcase (substring s 0 1)) (substring s 1)))))

(defun eemacs--buffer-diagnostics ()
  "(BEG END SEVERITY TEXT) for every flymake diagnostic in the buffer."
  (when (and (bound-and-true-p flymake-mode) (fboundp 'flymake-diagnostics))
    (let ((plain (bound-and-true-p eemacs-beginner)) out)
      (dolist (d (flymake-diagnostics))
        (push (list (flymake-diagnostic-beg d) (flymake-diagnostic-end d)
                    (eemacs--diagnostic-severity (flymake-diagnostic-type d))
                    (if plain (eemacs--diagnostic-sentence (flymake-diagnostic-text d))
                      (car (split-string (or (flymake-diagnostic-text d) "") "\n"))))
              out))
      out)))

;;; Completion at point: a popup

(defcustom eemacs-auto-complete t
  "Open the completion popup by itself after typing part of a word."
  :type 'boolean)
(defcustom eemacs-auto-complete-prefix 2
  "Characters of a word typed before the popup opens by itself."
  :type 'integer)
(defcustom eemacs-auto-complete-count 10
  "Rows the popup shows."
  :type 'integer)

(defvar-local eemacs-popup--items nil "Candidates, a vector.")
(defvar-local eemacs-popup--index 0)
(defvar-local eemacs-popup--offset 0)
(defvar-local eemacs-popup--beg nil "Marker: where the completed text starts.")
(defvar-local eemacs-popup--end nil "Marker: where it ends.")
(defvar-local eemacs-popup--props nil "The capf's extra properties (exit function, annotations).")
(defvar-local eemacs-popup--table nil)
(defvar eemacs-popup--auto nil "Non-nil while the popup opens by itself.")

(defvar eemacs-popup-map
  (let ((m (make-sparse-keymap)))
    (define-key m (kbd "C-n") #'eemacs-popup-next)
    (define-key m (kbd "<down>") #'eemacs-popup-next)
    (define-key m (kbd "C-p") #'eemacs-popup-previous)
    (define-key m (kbd "<up>") #'eemacs-popup-previous)
    (define-key m (kbd "RET") #'eemacs-popup-insert)
    (define-key m (kbd "<return>") #'eemacs-popup-insert)
    (define-key m (kbd "TAB") #'eemacs-popup-insert)
    (define-key m (kbd "<tab>") #'eemacs-popup-insert)
    (define-key m (kbd "C-g") #'eemacs-popup-close)
    (define-key m (kbd "<escape>") #'eemacs-popup-close)
    m)
  "Keys while the completion popup is open.")

(define-minor-mode eemacs-popup-mode
  "The completion popup is open (its keys take precedence)."
  :keymap eemacs-popup-map)

(defun eemacs-popup--open-p () (and eemacs-popup-mode eemacs-popup--items (> (length eemacs-popup--items) 0)))

(defun eemacs-popup-close ()
  "Close the completion popup."
  (interactive)
  (setq eemacs-popup--items nil)
  (eemacs-popup-mode -1))

(defun eemacs-popup--goto (i)
  (let ((n (length eemacs-popup--items)))
    (setq eemacs-popup--index (if (> n 0) (mod i n) 0))
    (cond ((< eemacs-popup--index eemacs-popup--offset) (setq eemacs-popup--offset eemacs-popup--index))
          ((>= eemacs-popup--index (+ eemacs-popup--offset eemacs-auto-complete-count))
           (setq eemacs-popup--offset (1+ (- eemacs-popup--index eemacs-auto-complete-count)))))))

(defun eemacs-popup-next () (interactive) (eemacs-popup--goto (1+ eemacs-popup--index)))
(defun eemacs-popup-previous () (interactive) (eemacs-popup--goto (1- eemacs-popup--index)))
(defun eemacs-popup-select (i) (eemacs-popup--goto i))

(defun eemacs-popup-insert (&optional i)
  "Insert the selected candidate (or candidate I, a click)."
  (interactive)
  (when (and i (eemacs-popup--open-p)) (eemacs-popup--goto i))
  (when (eemacs-popup--open-p)
    (let* ((cand (aref eemacs-popup--items eemacs-popup--index))
           (exit (plist-get eemacs-popup--props :exit-function))
           (beg (marker-position eemacs-popup--beg)) (end (marker-position eemacs-popup--end)))
      (eemacs-popup-close)
      (completion--replace beg end (substring-no-properties cand))
      ;; eglot's exit function expands snippets and applies extra edits
      (when exit (funcall exit cand 'finished)))))

(defun eemacs-popup--candidates (beg end table pred)
  (let* ((input (buffer-substring-no-properties beg end))
         (all (completion-all-completions input table pred (length input)))
         (last (last all)))
    (when last (setcdr last nil))
    (let ((sorter (completion-metadata-get (completion-metadata input table pred) 'display-sort-function)))
      (if sorter (funcall sorter all)
        (sort all (lambda (a b) (or (< (length a) (length b))
                                    (and (= (length a) (length b)) (string< a b)))))))))

(defun eemacs-popup--completion-in-region (beg end table &optional pred)
  "`completion-in-region-function': the popup instead of *Completions*."
  (let ((items (eemacs-popup--candidates beg end table pred)))
    (cond
     ((null items) (eemacs-popup-close) nil)
     ((and (null (cdr items)) (not eemacs-popup--auto))   ; one match on M-/: just insert it
      (setq eemacs-popup--props completion-extra-properties)
      (completion--replace beg end (substring-no-properties (car items)))
      (let ((exit (plist-get completion-extra-properties :exit-function)))
        (when exit (funcall exit (car items) 'finished)))
      t)
     (t
      (setq eemacs-popup--items (vconcat items)
            eemacs-popup--index 0 eemacs-popup--offset 0
            eemacs-popup--table table
            eemacs-popup--props completion-extra-properties
            eemacs-popup--beg (copy-marker beg)
            eemacs-popup--end (copy-marker end t))
      (eemacs-popup-mode 1)
      t))))

(setq completion-in-region-function #'eemacs-popup--completion-in-region)

(defun eemacs-popup--refresh ()
  "After a command: follow the word being typed, or close."
  (when (eemacs-popup--open-p)
    (cond ((memq this-command '(completion-at-point complete-symbol indent-for-tab-command
                               eemacs-popup-next eemacs-popup-previous eemacs-popup-select)))   ; opened or moved it
          ((not (memq this-command '(self-insert-command delete-backward-char backward-delete-char-untabify)))
           (eemacs-popup-close))
          ((or (< (point) eemacs-popup--beg) (> (point) (+ eemacs-popup--end 0))
               (not (memq (char-syntax (or (char-before) ?\s)) '(?w ?_))))
           (eemacs-popup-close))
          ((memq this-command '(self-insert-command delete-backward-char backward-delete-char-untabify))
           (set-marker eemacs-popup--end (point))
           (let ((items (eemacs-popup--candidates eemacs-popup--beg eemacs-popup--end eemacs-popup--table nil)))
             (if items (setq eemacs-popup--items (vconcat items) eemacs-popup--index 0 eemacs-popup--offset 0)
               (eemacs-popup-close)))))))

(defun eemacs-popup--auto-open ()
  "After typing part of a word: open the popup by itself."
  (when (and eemacs-auto-complete (eq this-command 'self-insert-command)
             ;; a completion UI the user chose draws its own popup
             (not (bound-and-true-p corfu-mode)) (not (bound-and-true-p company-mode))
             (not (eemacs-popup--open-p)) (not (minibufferp))
             (derived-mode-p 'prog-mode)
             (memq (char-syntax (or (char-before) ?\s)) '(?w ?_)))
    (let ((len (- (point) (save-excursion (skip-syntax-backward "w_") (point)))))
      (when (>= len eemacs-auto-complete-prefix)
        (let ((eemacs-popup--auto t))
          (ignore-errors (completion-at-point)))))))

(defun eemacs-popup--post-command ()
  (eemacs-popup--refresh)
  (eemacs-popup--auto-open))
(add-hook 'post-command-hook #'eemacs-popup--post-command)

(global-set-key (kbd "M-/") #'completion-at-point)

;;; Navigation keys every editor has (Emacs's own stay: M-. M-? M-,)

(global-set-key (kbd "<f12>") #'xref-find-definitions)
(global-set-key (kbd "S-<f12>") #'xref-find-references)
;; F2 is Emacs's two-column prefix: rename takes it only for a beginner
(global-set-key (kbd "<f2>")
                `(menu-item "" eglot-rename
                            :filter ,(lambda (cmd) (if (bound-and-true-p eemacs-beginner) cmd
                                                     (lookup-key global-map (kbd "C-x 6"))))))

(defun eemacs-definition-at (id line col)
  "\\[xref-find-definitions] for the identifier clicked in window ID (\u2318/Ctrl-click)."
  (eemacs-click id line col)
  (call-interactively #'xref-find-definitions))

(defun eemacs-popup--state ()
  "For the frontends: nil, or (POINT-WHERE-IT-STARTS INDEX OFFSET TOTAL ROWS)
with ROWS the shown candidates as (TEXT KIND DETAIL)."
  (when (eemacs-popup--open-p)
    (let* ((ann (or (plist-get eemacs-popup--props :annotation-function)
                    (completion-metadata-get (completion-metadata "" eemacs-popup--table nil) 'annotation-function)))
           (kindf (plist-get eemacs-popup--props :company-kind))
           (end (min (length eemacs-popup--items) (+ eemacs-popup--offset eemacs-auto-complete-count)))
           (rows nil) (i eemacs-popup--offset))
      (while (< i end)
        (let ((c (aref eemacs-popup--items i)))
          (push (list (substring-no-properties c)
                      (let ((k (and kindf (ignore-errors (funcall kindf c))))) (and k (symbol-name k)))
                      (let ((a (and ann (ignore-errors (funcall ann c))))) (and a (string-trim a))))
                rows))
        (setq i (1+ i)))
      (list (marker-position eemacs-popup--beg) eemacs-popup--index eemacs-popup--offset
            (length eemacs-popup--items) (nreverse rows)))))

(provide 'eemacs-code)
;;; eemacs-code.el ends here
