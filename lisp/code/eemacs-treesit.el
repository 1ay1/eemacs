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
    (require 'treesit nil t)   ; (a package's own mode for the language loads none of this)
    (assq lang (bound-and-true-p treesit-language-source-alist))))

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
                             ;; a new major mode leaves eglot: rejoin the project's
                             ;; server, which stays up meanwhile
                             (let ((inhibit-message t) (eglot-autoshutdown nil)) (normal-mode))
                             (eemacs--maybe-eglot)))))))))))

(eemacs--ts-setup)   ; the remaps are ready before the first file opens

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

(provide 'eemacs-treesit)
;;; eemacs-treesit.el ends here
