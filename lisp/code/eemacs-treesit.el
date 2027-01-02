;;; eemacs-treesit.el --- tree-sitter highlighting with no setup  -*- lexical-binding: t -*-

;;; Tree-sitter: precise highlighting, as Zed has, with no setup.  A file
;;; whose language has a `*-ts-mode' opens in it once the grammar is
;;; installed; the first time, the grammar is built in the background (git and
;;; a C compiler, in a child process) while the classic mode shows the file.

(require 'cl-lib)
(defvar eglot-autoshutdown)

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
    ("\\.[cm]?ts\\'" typescript-ts-mode typescript) ("\\.tsx\\'" tsx-ts-mode tsx)
    ("\\.ya?ml\\'\\|/\\.clang\\(?:-format\\|-tidy\\|d\\)\\'" yaml-ts-mode yaml) ("\\.lua\\'" lua-ts-mode lua)
    ("Dockerfile\\'" dockerfile-ts-mode dockerfile) ("CMakeLists\\.txt\\'" cmake-ts-mode cmake))
  "(REGEXP TS-MODE LANGUAGE): files Emacs has no classic mode for.")

(defun eemacs--ts-grammar-dir ()
  (expand-file-name "tree-sitter" (or (bound-and-true-p eemacs-data-directory)
                                      (locate-user-emacs-file ""))))

(declare-function eemacs--bytes-free "eemacs-preview-bytes")
(defun eemacs--ts-ready (lang)
  (and (treesit-available-p) (treesit-language-available-p lang)))

(defconst eemacs--ts-system-dirs
  (append '("/usr/lib" "/usr/lib64" "/usr/local/lib" "/usr/local/lib64" "/opt/homebrew/lib")
          (file-expand-wildcards "/usr/lib/*-linux-gnu"))
  "Where the system's own grammars are.")

(defun eemacs--ts-there (lang)
  "Is there a grammar of LANG to load?
Only looked for: loading each of them, at every start, took longer than all else
there is to do (`eemacs--ts-proven' loads the one a file wants)."
  (if (memq system-type '(gnu/linux darwin))
      (locate-file (format "libtree-sitter-%s" lang)
                   (append (bound-and-true-p treesit-extra-load-path)
                           (list (locate-user-emacs-file "tree-sitter")) eemacs--ts-system-dirs)
                   (if (eq system-type 'darwin) '(".dylib" ".so") '(".so" ".so.0")))
    (eemacs--ts-ready lang)))

(defun eemacs--ts-proven (mode)
  "MODE, chosen for a file; what it stands in for, if it is a ts-mode whose grammar doesn't load after all."
  (let ((e (seq-find (lambda (e) (eq (cadr e) mode)) (append eemacs--ts-modes eemacs--ts-files))))
    (if (or (null e) (eemacs--ts-ready (nth 2 e))) mode
      (setq major-mode-remap-alist (rassq-delete-all mode major-mode-remap-alist)
            auto-mode-alist (rassq-delete-all mode auto-mode-alist))
      (if (symbolp (car e)) (car e) 'fundamental-mode))))
(advice-add 'major-mode-remap :filter-return #'eemacs--ts-proven)

(defun eemacs--ts-setup ()
  "Use the ts-mode of every language whose grammar is installed."
  (when (and eemacs-tree-sitter (fboundp 'treesit-available-p) (treesit-available-p))
    (defvar treesit-extra-load-path) (defvar treesit-font-lock-level) (defvar treesit-auto-install-grammar)
    ;; (a mode that wants one more grammar, as js-ts-mode wants jsdoc, asked
    ;; "Tree-sitter grammar for `jsdoc' is missing; install it?" in the middle
    ;; of opening a file: grammars are built here, unasked, or done without)
    (setq treesit-auto-install-grammar 'never)
    (add-to-list 'treesit-extra-load-path (eemacs--ts-grammar-dir))
    (setq treesit-font-lock-level 4)
    (pcase-dolist (`(,classic ,ts ,lang) eemacs--ts-modes)
      (when (and (fboundp ts) (eemacs--ts-there lang))
        (add-to-list 'major-mode-remap-alist (cons classic ts))))
    (pcase-dolist (`(,re ,ts ,lang) eemacs--ts-files)
      (when (and (fboundp ts) (eemacs--ts-there lang))
        (add-to-list 'auto-mode-alist (cons re ts))))))

(defvar eemacs--ts-data-most 20000000
  "The largest JSON to have a syntax tree: past it the tree is a gigabyte and
takes seconds to make, for colours that need none.  (Code keeps its tree: to
know where a string ends its other modes read all there is above.)")

(defun eemacs--ts-within-memory (setup &rest args)
  "The tree of a file is some forty times its size: large data, and with less memory free than that any large file, gets the mode that needs none."
  (let* ((size (buffer-size))
         (none (cond ((and (> size 20000000) (when-let* ((free (eemacs--bytes-free))) (> (* 40 size) free))) "-ts-mode")
                     ((> size eemacs--ts-data-most) "json-ts-mode")))
         (major-mode-remap-alist
          (if none (cl-remove-if (lambda (e) (string-suffix-p none (format "%s" (cdr e)))) major-mode-remap-alist)
            major-mode-remap-alist)))
    (apply setup args)))
(advice-add 'set-auto-mode :around #'eemacs--ts-within-memory)

(defun eemacs--json-colours ()
  "The colours a tree gives JSON, where there is none: keys, numbers and brackets."
  (when eemacs-tree-sitter
    (font-lock-add-keywords
     nil '(("\\(\"\\(?:[^\"\\\n]\\|\\\\.\\)*\"\\)[ \t]*:" 1 'font-lock-property-name-face t)
           ("-?\\_<[0-9][0-9.eE+-]*" . 'font-lock-number-face)
           ("[][{}]" . 'font-lock-bracket-face)
           ("[,:]" . 'font-lock-delimiter-face)))))
(add-hook 'js-json-mode-hook #'eemacs--json-colours)

(defvar eemacs--ts-installing nil "Languages whose grammar is being built.")
(defvar eemacs--ts-failed nil "Grammars that could not be built: not tried again before a restart.")

(defun eemacs--ts-language-for-buffer ()
  "The tree-sitter language this buffer would use, if one has a ts-mode."
  (or (nth 2 (assq major-mode eemacs--ts-modes))
      (nth 2 (cl-find major-mode eemacs--ts-modes :key #'cadr))
      (and buffer-file-name
           (cl-some (lambda (e) (and (string-match-p (car e) buffer-file-name) (nth 2 e))) eemacs--ts-files))))

(defun eemacs--ts-source (lang)
  "Where LANG's grammar comes from: the ts-mode's own recipe."
  (let ((mode (or (nth 1 (cl-find lang eemacs--ts-modes :key #'caddr))
                  (nth 1 (cl-find lang eemacs--ts-files :key #'caddr)))))
    (when mode (ignore-errors (require (intern (replace-regexp-in-string
                                                 "\\`\\(c\\|c\\+\\+\\|c-or-c\\+\\+\\)-ts-mode\\'" "c-ts-mode"
                                                 (symbol-name mode))))))
    (require 'treesit nil t)   ; (a package's own mode for the language loads none of this)
    (assq lang (bound-and-true-p treesit-language-source-alist))))

(defconst eemacs--ts-extras '((javascript jsdoc))
  "(LANGUAGE EXTRA...): grammars a language's mode uses besides its own, when it has them.")

(defun eemacs--ts-maybe-install ()
  "After a file opens: build its language's grammar if it's missing, in the
background; the file (and later ones) switch to tree-sitter when it's done."
  (when-let* (((and eemacs-tree-sitter (fboundp 'treesit-available-p) (treesit-available-p)
                    (bound-and-true-p eemacs--installer)))
              (lang (eemacs--ts-language-for-buffer))
              (missing (seq-remove (lambda (l) (or (eemacs--ts-ready l) (memq l eemacs--ts-failed)))
                                   (cons lang (cdr (assq lang eemacs--ts-extras)))))
              ((not (memq lang eemacs--ts-installing)))
              (src (eemacs--ts-source lang))
              ((executable-find "git")) ((or (executable-find "cc") (executable-find "gcc") (executable-find "c++"))))
    (push lang eemacs--ts-installing)
    (let* ((dir (eemacs--ts-grammar-dir))
           (form `(progn (require 'treesit)
                         (setq treesit-language-source-alist
                               ',(delq nil (mapcar (lambda (l) (assq l treesit-language-source-alist)) missing)))
                         (dolist (l ',missing) (ignore-errors (treesit-install-language-grammar l ,dir)))))
           (out (generate-new-buffer " *eemacs-grammar*")))
      (make-directory dir t)
      (make-process
       :name (format "eemacs-grammar-%s" lang) :buffer out :noquery t :connection-type 'pipe
       :command (append eemacs--installer (list (prin1-to-string form)))
       :sentinel (lambda (proc _)
                   (unless (process-live-p proc)
                     (setq eemacs--ts-installing (delq lang eemacs--ts-installing))
                     (kill-buffer out)
                     (dolist (l missing) (unless (eemacs--ts-ready l) (push l eemacs--ts-failed)))
                     (clrhash eemacs--ts-valid)   ; (a grammar that came says yes where there was none to ask)
                     (when (and (memq lang missing) (eemacs--ts-ready lang))
                       (eemacs--ts-setup)
                       ;; files already open in that language get the new highlighting
                       (dolist (b (buffer-list))
                         (with-current-buffer b
                           (when (and buffer-file-name (eq (eemacs--ts-language-for-buffer) lang)
                                      (not (string-suffix-p "-ts-mode" (symbol-name major-mode))))
                             ;; a new major mode leaves eglot: rejoin the project's
                             ;; server, which stays up meanwhile
                             (let ((inhibit-message t) (eglot-autoshutdown nil)) (normal-mode))
                             (eemacs--maybe-eglot)))))))))))

;; The remaps are ready before the first file opens.  At each start: the snapshot
;; starts are restored from was made at the first, when no grammar was there yet,
;; and in every later one code was in its classic mode, its grammar installed.
(add-hook 'eemacs--at-start-hook #'eemacs--ts-setup)

;; Whether a grammar knows a keyword is asked by compiling a query for it:
;; c-ts-mode asks seven such at every file it opens, 5 ms of them.  The
;; answer for a grammar and a query does not change while eemacs runs.
(defvar eemacs--ts-valid (make-hash-table :test 'equal) "(LANGUAGE . QUERY) -> `yes' or `no'.")
(defun eemacs--ts-valid-once (f language query)
  (let* ((key (cons language query)) (known (gethash key eemacs--ts-valid)))
    (if known (eq known 'yes)
      (let ((ok (funcall f language query)))
        (puthash key (if ok 'yes 'no) eemacs--ts-valid)
        ok))))
(defun eemacs--ts-first-valid-once (f language &rest queries)
  (let* ((key (cons language queries)) (known (gethash key eemacs--ts-valid)))
    (if known (car known)
      (let ((query (apply f language queries)))
        ;; (none, when the grammar isn't here yet, is no answer to keep)
        (when query (puthash key (list query) eemacs--ts-valid))
        query))))
(with-eval-after-load 'treesit
  (advice-add 'treesit-query-first-valid :around #'eemacs--ts-first-valid-once '((name . eemacs-valid-once)))
  (advice-add 'treesit-query-valid-p :around #'eemacs--ts-valid-once '((name . eemacs-valid-once))))

;; c-ts-mode keeps a second parser going for the FOR_EACH_* macros of Emacs's
;; own C sources, and searches the whole file with it whenever the file is
;; parsed: 90 ms in a 3 MB file, for macros that are in one program's sources.
;; It is kept for those (a file beside lisp.h).
(defvar c-ts-mode-emacs-sources-support)
(defun eemacs--ts-emacs-sources-only (mode &rest args)
  (let ((mine (and (bound-and-true-p c-ts-mode-emacs-sources-support) buffer-file-name
                   (file-exists-p (expand-file-name "lisp.h" (file-name-directory buffer-file-name))))))
    (prog1 (let ((c-ts-mode-emacs-sources-support mine)) (apply mode args))
      ;; (what the mode reads later, finding a function or indenting a line, is the same answer)
      (setq-local c-ts-mode-emacs-sources-support mine))))
(dolist (m '(c-ts-mode c++-ts-mode))
  (advice-add m :around #'eemacs--ts-emacs-sources-only '((name . eemacs-emacs-sources))))

;; A mode's rules for a grammar that isn't there (js-ts-mode's for jsdoc, in
;; comments) are switched off: compiling them signalled in the middle of the
;; mode, which left the file with colours and no indentation.
(defun eemacs--ts-without-missing (settings)
  (let (known)   ; (LANGUAGE . AVAILABLE)
    (dolist (s settings)
      (when (treesit-font-lock-setting-enable s)
        (let* ((lang (treesit-font-lock-setting-language s))
               (k (or (assq lang known) (car (push (cons lang (and (treesit-language-available-p lang) t)) known)))))
          (unless (cdr k) (setf (nth 1 s) nil)))))))
(with-eval-after-load 'treesit
  (advice-add 'treesit-validate-and-compile-font-lock-rules :before #'eemacs--ts-without-missing))

;; Clearing out the parsers of the mode before, `treesit-major-mode-setup'
;; deletes every overlay of the buffer: a file's breakpoints and folds were
;; gone when its grammar arrived, or with Choose Language.
(defun eemacs--ts-keep-ours (setup &rest args)
  (let ((ours (save-restriction
                (widen)
                (delq nil (mapcar (lambda (o) (and (or (overlay-get o 'eemacs-breakpoint) (overlay-get o 'eemacs-fold))
                                                   (list o (overlay-start o) (overlay-end o))))
                                  (overlays-in (point-min) (point-max)))))))
    (prog1 (apply setup args)
      (pcase-dolist (`(,o ,beg ,end) ours)
        (unless (overlay-buffer o) (move-overlay o beg end (current-buffer)))))))
(with-eval-after-load 'treesit
  (advice-add 'treesit-major-mode-setup :around #'eemacs--ts-keep-ours '((name . eemacs-keep-ours))))

;; The first file of a language compiles its highlighting queries and loads
;; eglot: half a second or more, once.  Done while nobody is typing, a step
;; per pause, the first click on a file doesn't pay for it.
(defun eemacs--warm-up (names)
  "Get ready for files called like NAMES (\"x.cpp\"), when idle."
  (eemacs--warm-later (cons (lambda () (require 'eglot nil t))
                            (mapcar (lambda (n) (lambda () (eemacs--warm-mode n))) names))
                      1))

(defun eemacs--warm-later (steps idle)
  (when steps
    (run-with-idle-timer
     idle nil
     (lambda ()
       (unless (input-pending-p)
         (let ((inhibit-message t)) (ignore-errors (funcall (pop steps)))))
       (eemacs--warm-later steps (time-add (or (current-idle-time) 0) 0.2))))))

(defun eemacs--warm-mode (name)
  (with-temp-buffer
    (let ((buffer-file-name (expand-file-name name)))
      (delay-mode-hooks (set-auto-mode)))))

;; Fontifying a stretch asks which children of the root cover it; treesit.el
;; walks them by `treesit-node-next-sibling', which tree-sitter answers by
;; counting from the first child.  elispp has the same walk with one cursor.
(with-eval-after-load 'treesit
  (when (fboundp 'treesit-children-covering-range)
    (advice-add 'treesit--children-covering-range-recurse :override
                #'treesit-children-covering-range '((name . eemacs-one-cursor)))))

;; A mode's `syntax-propertize-function' has read a file only as far as
;; something asked.  The first key far down a long file asked for all that
;; lies before it: 0.1 s in the middle of 23 MB.  In pauses, a slice at a
;; time, it is read up to where the cursor and the window are.
(defvar syntax-propertize--done)
(defvar eemacs--parses)
(defvar treesit-primary-parser)
(declare-function treesit-background-busy-p "treesit.cpp")
(defun eemacs--propertize-ahead ()
  (let ((buf (window-buffer (selected-window))))
    (when (and (buffer-live-p buf) (not (input-pending-p)) (not (active-minibuffer-window)))
      (with-current-buffer buf
        (when (and syntax-propertize-function (> (buffer-size) 100000) (not (buffer-narrowed-p))
                   ;; (not from a tree that is still being made: what it says of `<' would be kept)
                   (not (assq buf (bound-and-true-p eemacs--parses)))
                   (not (and (fboundp 'treesit-background-busy-p) (bound-and-true-p treesit-primary-parser)
                             (treesit-background-busy-p treesit-primary-parser))))
          (let ((goal (min (point-max) (+ (max (point) (window-start)) 20000)))
                (done (max (point-min) syntax-propertize--done)))
            (when (< done goal)
              (ignore-errors (syntax-propertize (min goal (+ done 500000))))
              (when (< (max (point-min) syntax-propertize--done) goal)
                (run-with-idle-timer (time-add (or (current-idle-time) 0) 0.03) nil
                                     #'eemacs--propertize-ahead)))))))))
(unless noninteractive (run-with-idle-timer 0.4 t #'eemacs--propertize-ahead))
;; A mode's highlighting rules are a couple of dozen queries, compiled one
;; after another when its first file opens: here all at once, a core each.
(defvar treesit--query-cache)
(with-eval-after-load 'treesit
  (when (fboundp 'treesit-query-compile-many)
    (advice-add
     'treesit-validate-and-compile-font-lock-rules :before
     (lambda (settings)
       (let (wanted)   ; (LANG SOURCE...) each
         (dolist (s settings)
           (let* ((q (treesit-font-lock-setting-query s)) (lang (treesit-font-lock-setting-language s))
                  (src (if (treesit-compiled-query-p q) (and (not (treesit-query-eagerly-compiled-p q)) (treesit-query-source q)) q)))
             (when (and src (treesit-font-lock-setting-enable s) (not (gethash (cons lang src) treesit--query-cache)))
               (cl-pushnew src (alist-get lang wanted) :test #'equal))))
         (pcase-dolist (`(,lang . ,sources) wanted)
           (when (cdr sources)
             (ignore-errors
               (cl-mapc (lambda (src c) (when (treesit-query-eagerly-compiled-p c) (puthash (cons lang src) c treesit--query-cache)))
                        sources (treesit-query-compile-many lang sources)))))))
     '((name . eemacs-at-once)))))
(eemacs--hook-safely 'find-file-hook #'eemacs--ts-maybe-install)
;; ... and at the next start with such a file, while Lisp is still loading.
(declare-function treesit-note-queries "treesit_ahead.cpp")
(add-hook 'eemacs--at-start-hook
          (lambda () (when (fboundp 'treesit-note-queries) (run-with-idle-timer 0.5 nil #'treesit-note-queries))))

(provide 'eemacs-treesit)
;;; eemacs-treesit.el ends here
