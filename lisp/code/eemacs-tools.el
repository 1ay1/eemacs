;;; eemacs-tools.el --- formatters and checkers that are programs of their own  -*- lexical-binding: t -*-
;;;
;;; A language server formats and checks where it can.  Much of the rest is done by a
;;; program that reads the file and writes it anew (prettier, black, shfmt), or says what is
;;; wrong with it (eslint, ruff, hadolint).  The project's own is used first: the one in its
;;; node_modules or its Python environment, with the settings the project keeps for it.

(require 'cl-lib)
(require 'seq)
(defvar eemacs-beginner) (defvar eemacs-format-on-save) (defvar eemacs--code-language)
(declare-function eglot-managed-p "eglot") (declare-function eglot-server-capable "eglot") (declare-function eglot-format-buffer "eglot")
(declare-function flymake-make-diagnostic "flymake") (declare-function flymake-diag-region "flymake")

;;; ── Which program ─────────────────────────────────────────────────────────

(defconst eemacs--formatters
  ;; (PROGRAM LANGUAGES ARGUMENTS . PLIST).  LANGUAGES: ids of `eemacs--code-languages', or modes.
  ;; In ARGUMENTS `file' is the file's name.  It reads the text and writes it formatted.
  ;;   :config   files that say the project uses it (a string with a space: FILE that has WORD in it)
  ;;   :first    with its config there, it goes before the language server
  ;;   :one-way  the language has one style: a save may format with no config to ask for it
  '(("biome" (typescript typescriptreact js-base-mode css-base-mode js-json-mode json-ts-mode graphql) ("format" "--stdin-file-path" file) :config ("biome.json" "biome.jsonc") :first t)
    ("prettier" (typescript typescriptreact js-base-mode css-base-mode js-json-mode json-ts-mode graphql handlebars yaml yaml-ts-mode mhtml-mode html-mode eemacs-vue-mode eemacs-svelte-mode eemacs-astro-mode markdown-mode)
     ("--stdin-filepath" file)
     :config (".prettierrc" ".prettierrc.json" ".prettierrc.yml" ".prettierrc.yaml" ".prettierrc.js" ".prettierrc.cjs" ".prettierrc.mjs" ".prettierrc.toml" "prettier.config.js" "prettier.config.cjs" "prettier.config.mjs" "prettier.config.ts" "package.json \"prettier\"")
     :first t)
    ("ruff" (python-base-mode python-mode) ("format" "--stdin-filename" file "-") :config ("ruff.toml" ".ruff.toml" "pyproject.toml [tool.ruff") :first t)
    ("black" (python-base-mode python-mode) ("-q" "--stdin-filename" file "-") :config ("pyproject.toml [tool.black") :first t)
    ("yapf" (python-base-mode python-mode) () :config (".style.yapf" "pyproject.toml [tool.yapf") :first t)
    ("gofmt" (go go-ts-mode) () :one-way t) ("rustfmt" (rust rust-ts-mode) ("--edition" edition "--emit" "stdout") :one-way t) ("zig" (zig) ("fmt" "--stdin") :one-way t)
    ("gleam" (gleam) ("format" "--stdin") :one-way t) ("dart" (dart) ("format" "--output" "show" "--summary" "none") :one-way t) ("mix" (elixir) ("format" "-") :one-way t)
    ("terraform" (terraform) ("fmt" "-") :one-way t) ("tofu" (terraform) ("fmt" "-") :one-way t) ("nixfmt" (nix) () :one-way t) ("alejandra" (nix) ("-q" "-")) ("elm-format" (elm) ("--stdin") :one-way t)
    ("just" (just) ("--dump" "--justfile" "/dev/stdin")) ("buildifier" (starlark) ("-path" file) :one-way t) ("cue" (cue) ("fmt" "-") :one-way t) ("fish_indent" (fish) () :one-way t)
    ("ormolu" (haskell) ("--stdin-input-file" file)) ("fourmolu" (haskell) ("--stdin-input-file" file) :config ("fourmolu.yaml")) ("ocamlformat" (ocaml) ("--name" file "-") :config (".ocamlformat"))
    ("shfmt" (sh-base-mode sh-mode) ("-filename" file) :config (".editorconfig shell_variant")) ("stylua" (lua-base-mode lua-mode lua-ts-mode) ("--stdin-filepath" file "-") :config ("stylua.toml" ".stylua.toml"))
    ("clang-format" (c-mode c++-mode objc-mode java-mode c-ts-base-mode java-ts-mode proto glsl hlsl opencl) ("--assume-filename" file) :config (".clang-format" "_clang-format"))
    ("google-java-format" (java-mode java-ts-mode) ("-")) ("ktlint" (kotlin) ("--format" "--stdin" "--log-level=none")) ("ktfmt" (kotlin) ("-")) ("scalafmt" (scala) ("--stdin" "--assume-filename" file) :config (".scalafmt.conf"))
    ("swift-format" (swift) ("format") :config (".swift-format")) ("swiftformat" (swift) ("--stdinpath" file "--quiet") :config (".swiftformat")) ("csharpier" (csharp-mode csharp-ts-mode) ("format"))
    ("rubocop" (ruby-base-mode ruby-mode) ("--stdin" file "-a" "--stderr" "--format" "quiet") :config (".rubocop.yml")) ("rufo" (ruby-base-mode ruby-mode) ("--filename" file)) ("perltidy" (perl-mode cperl-mode) ("-st" "-se") :config (".perltidyrc"))
    ("taplo" (toml-ts-mode conf-toml-mode) ("format" "--stdin-filepath" file "-")) ("sqlfluff" (sql-mode) ("format" "--stdin-filename" file "-") :config (".sqlfluff")) ("pg_format" (sql-mode) ("-")) ("sql-formatter" (sql-mode) ())
    ("xmllint" (nxml-mode) ("--format" "-")) ("jq" (js-json-mode json-ts-mode) (".")) ("cmake-format" (cmake) ("-") :config (".cmake-format" ".cmake-format.yaml" ".cmake-format.py")) ("gersemi" (cmake) ("-"))
    ("nimpretty" (nim) nil) ("fantomas" (fsharp) nil) ("latexindent" (latex-mode tex-mode) ("-")) ("typstyle" (typst) ()) ("bean-format" (beancount) ()) ("dockerfmt" (dockerfile) ()) ("purs-tidy" (purescript) ("format"))
    ("cljfmt" (clojure) ("fix" "-")) ("air" (r) ("format" "--stdin-file-path" file)) ("erlfmt" (erlang) ("-")) ("verible-verilog-format" (verilog-mode) ("-")) ("crystal" (crystal) ("tool" "format" "-") :one-way t))
  "The formatters there are; the first that is here and fits is used.")

(defun eemacs--tool-for-p (languages)
  "Is this buffer's language one of LANGUAGES (ids and modes)?"
  (or (and (bound-and-true-p eemacs--code-language) (memq (intern eemacs--code-language) languages))
      (apply #'derived-mode-p (seq-filter #'fboundp languages))))

(defvar eemacs--tool-roots (make-hash-table :test 'equal) "(DIRECTORY . CONFIGS) -> (WHEN . the directory that has one, or nil).")
(defun eemacs--tool-config (names)
  "The directory above this file with one of NAMES in it; \"FILE WORD\" is a FILE that has WORD in it."
  (let* ((key (cons default-directory names)) (known (gethash key eemacs--tool-roots)))
    (if (and known (< (- (float-time) (car known)) 5)) (cdr known)
      (let ((found (unless (file-remote-p default-directory)
                     (locate-dominating-file
                      default-directory
                      (lambda (d) (seq-some (lambda (n)
                                              (let* ((at (string-search " " n)) (f (expand-file-name (if at (substring n 0 at) n) d)))
                                                (and (file-regular-p f)
                                                     (or (not at) (with-temp-buffer (insert-file-contents f nil 0 200000) (and (search-forward (substring n (1+ at)) nil t) t))))))
                                            names))))))
        (puthash key (cons (float-time) found) eemacs--tool-roots)
        found))))

(defun eemacs--tool-program (name)
  "The project's own NAME (node_modules, a Python environment), or the system's; nil: neither."
  (unless (file-remote-p default-directory)
    (or (seq-some (lambda (sub)
                    (when-let* ((d (locate-dominating-file default-directory (lambda (d) (file-executable-p (expand-file-name (concat sub name) d))))))
                      (expand-file-name (concat sub name) d)))
                  '("node_modules/.bin/" ".venv/bin/" "venv/bin/" "vendor/bin/"))
        (executable-find name))))

(defun eemacs--formatter (&optional saving)
  "(PROGRAM ARGUMENTS PLIST) that formats this buffer, or nil.
SAVING: only one the project asks for, or whose language has one style."
  (let (loose)
    (or (seq-some (pcase-lambda (`(,name ,languages ,arguments . ,plist))
                    (when (and arguments (eemacs--tool-for-p languages))
                      (let ((wanted (and (plist-get plist :config) (eemacs--tool-config (plist-get plist :config)))))
                        (when-let* (((or wanted (not loose))) (program (eemacs--tool-program name)) (it (list program arguments plist)))
                          (if wanted it
                            (when (or (not saving) (plist-get plist :one-way)) (setq loose it))
                            nil)))))
                  ;; (no arguments at all is written (): the ones that only take a file's name are nil, and wait)
                  (mapcar (lambda (r) (if (and (null (nth 2 r)) (not (member (car r) '("nimpretty" "fantomas")))) (append (list (car r) (cadr r) '("")) (nthcdr 3 r)) r)) eemacs--formatters))
        loose)))

;; (rustfmt reads what it is given, not the package it is of: with the wrong edition it refuses let chains)
(defun eemacs--rust-edition ()
  "The edition of the Rust package this file is in."
  (let ((d default-directory) found)
    (while (and d (not found) (setq d (locate-dominating-file d "Cargo.toml")))
      (with-temp-buffer
        (insert-file-contents (expand-file-name "Cargo.toml" d))
        (when (re-search-forward "^[ \t]*\\(?:package\\.\\)?edition[ \t]*=[ \t]*[\"']\\([0-9]+\\)" nil t) (setq found (match-string 1))))
      (setq d (file-name-directory (directory-file-name d))))   ; (edition.workspace: the folder above says)
    (or found "2021")))

;;; ── Formatting ────────────────────────────────────────────────────────────

(defun eemacs--format-with (tool seconds)
  "Format this buffer with TOOL, waiting SECONDS at most.
t: done; a string: why not.  The cursor and the marks stay with their text."
  (pcase-let* ((`(,program ,arguments ,_) tool) (name (file-name-nondirectory program)) (file (or buffer-file-name (buffer-name))) (here (current-buffer)) (tick (buffer-chars-modified-tick)))
    (let* ((out (generate-new-buffer " *format*" t)) (err (generate-new-buffer " *format-said*" t)) (process-adaptive-read-buffering nil)
           (default-directory (if buffer-file-name (file-name-directory buffer-file-name) default-directory)) (end (+ (float-time) seconds)) p said)
      (unwind-protect
          (progn
            (setq p (make-process :name "eemacs-format" :buffer out :stderr err :connection-type 'pipe :noquery t :coding 'utf-8-unix :sentinel #'ignore
                                  :command (cons program (delete "" (mapcar (lambda (a) (pcase a ('file file) ('edition (eemacs--rust-edition)) (_ a))) arguments)))))
            (when-let* ((e (get-buffer-process err))) (set-process-query-on-exit-flag e nil) (set-process-sentinel e #'ignore))
            (condition-case nil (save-restriction (widen) (process-send-region p (point-min) (point-max)) (process-send-eof p)) (error nil))
            ;; (whatever else runs while it waits, and fails, is no failure of the formatter)
            (while (and (process-live-p p) (< (float-time) end)) (condition-case nil (accept-process-output p 0.05) (error nil)))
            (condition-case nil (accept-process-output p 0.01) (error nil))
            (cond ((process-live-p p) (format "%s took too long" name))
                  ((/= (process-exit-status p) 0)
                   (setq said (string-trim (with-current-buffer err (buffer-string))))
                   (if (string-empty-p said) (format "%s couldn't read it" name) (format "%s: %s" name (truncate-string-to-width (car (split-string said "\n" t)) 160))))
                  ((= (buffer-size out) 0) (if (= (buffer-size) 0) t (format "%s gave nothing back" name)))
                  ((/= tick (buffer-chars-modified-tick here)) "The file changed meanwhile")
                  (t (unless (save-restriction (widen) (= 0 (let ((case-fold-search nil)) (compare-buffer-substrings here nil nil out nil nil))))
                       (save-restriction (widen) (replace-region-contents (point-min) (point-max) out 0.3)))
                     t)))
        (when (and p (process-live-p p)) (delete-process p))
        (kill-buffer out) (when-let* ((e (get-buffer-process err))) (delete-process e)) (kill-buffer err)))))

(defun eemacs--server-formats-p ()
  (and (fboundp 'eglot-managed-p) (eglot-managed-p) (eglot-server-capable :documentFormattingProvider)))
(defun eemacs--formatter-first ()
  "The project's own formatter, where it goes before the server."
  (when-let* ((tool (eemacs--formatter t))) (and (plist-get (nth 2 tool) :first) tool)))

(defun eemacs--tool-format (&rest _)
  "Format Document: the project's own formatter first, then the server, then any formatter there is."
  (unless buffer-read-only
    (when-let* ((tool (or (eemacs--formatter-first) (and (not (eemacs--server-formats-p)) (eemacs--formatter)))))
      (let ((done (eemacs--format-with tool 10)))
        (message "%s" (if (eq done t) (format "Formatted with %s" (file-name-nondirectory (car tool))) (concat "Not formatted. " done)))
        t))))
(advice-add 'eemacs-format :before-until #'eemacs--tool-format '((name . eemacs-tools) (depth . 50)))

(defun eemacs--tool-format-on-save ()
  "Before a save, where the server doesn't format (or the project's own formatter goes first)."
  (when (and (pcase (bound-and-true-p eemacs-format-on-save) ('beginner (bound-and-true-p eemacs-beginner)) (v v))
             buffer-file-name (not buffer-read-only) (< (buffer-size) 1000000) (not (file-remote-p buffer-file-name)))
    (when-let* ((tool (if (eemacs--server-formats-p) (eemacs--formatter-first) (eemacs--formatter t))))
      (let ((done (condition-case e (eemacs--format-with tool 2) (error (error-message-string e)))))
        (unless (eq done t) (message "Saved without formatting. %s" done))))))
(add-hook 'before-save-hook #'eemacs--tool-format-on-save -20)
;; (the server leaves it, then)
(advice-add 'eemacs--format-before-save :before-until #'eemacs--formatter-first '((name . eemacs-tools)))

;;; ── Checking ──────────────────────────────────────────────────────────────

(defconst eemacs--linters
  ;; (PROGRAM LANGUAGES ARGUMENTS CONFIGS): it reads the text and writes FILE:LINE:COLUMN: WHAT lines.
  ;; CONFIGS nil: always; else only in a project that has one of them.
  '(("eslint" (typescript typescriptreact js-base-mode eemacs-vue-mode eemacs-svelte-mode eemacs-astro-mode) ("--no-color" "--stdin" "--stdin-filename" file "--format" "stylish")
     ("eslint.config.js" "eslint.config.mjs" "eslint.config.cjs" "eslint.config.ts" ".eslintrc" ".eslintrc.js" ".eslintrc.cjs" ".eslintrc.json" ".eslintrc.yml" ".eslintrc.yaml" "package.json \"eslintConfig\""))
    ("ruff" (python-base-mode python-mode) ("check" "--quiet" "--output-format" "concise" "--stdin-filename" file "-"))
    ("hadolint" (dockerfile) ("--no-color" "-")) ("yamllint" (yaml yaml-ts-mode) ("-f" "parsable" "-") (".yamllint" ".yamllint.yml" ".yamllint.yaml"))
    ("actionlint" (yaml yaml-ts-mode) ("-no-color" "-oneline" "-stdin-filename" file "-") workflow) ("selene" (lua-base-mode lua-mode) ("--display-style" "quiet" "-") ("selene.toml"))
    ("luacheck" (lua-base-mode lua-mode) ("--no-color" "--formatter" "plain" "--filename" file "-") (".luacheckrc"))
    ("rubocop" (ruby-base-mode ruby-mode) ("--stdin" file "--format" "emacs" "--force-exclusion") (".rubocop.yml")) ("sqlfluff" (sql-mode) ("lint" "--nocolor" "--format" "github-annotation-native" "--stdin-filename" file "-") (".sqlfluff"))
    ("checkmake" (makefile-mode) ("--format" "{{.FileName}}:{{.LineNumber}}:1: {{.Violation}}" "/dev/stdin")) ("statix" (nix) ("check" "--stdin" "--format" "errfmt")) ("buf" (proto) nil))
  "Programs that say what is wrong with a file.  (Not shellcheck: `sh-mode' runs that itself; nor vint, which fails on a pipe.)")

(defun eemacs--linters-here ()
  "((PROGRAM . ARGUMENTS)...) that check this buffer."
  (seq-keep (pcase-lambda (`(,name ,languages ,arguments ,config))
              (when (and arguments (eemacs--tool-for-p languages)
                         (cond ((null config) t) ((eq config 'workflow) (string-search "/.github/workflows/" (or buffer-file-name ""))) (t (eemacs--tool-config config))))
                (when-let* ((program (eemacs--tool-program name))) (cons program arguments))))
            eemacs--linters))

(defun eemacs--lint-read (name here)
  "What NAME wrote, in this buffer, as flymake's diagnostics of the buffer HERE."
  (let (all)
    (goto-char (point-min))
    (while (not (eobp))
      (when (or (looking-at "\\(?:[^:\n]\\|:[^0-9\n]\\)*:\\([0-9]+\\)\\(?::\\([0-9]+\\)\\)?\\(?:-[0-9]+\\)?:[ \t]*\\(.+\\)")     ; FILE:LINE:COLUMN: WHAT
                (looking-at "[^: \t\n]+:\\([0-9]+\\)\\(\\) \\([[:upper:]]+[0-9]+ .+\\)")                            ; hadolint's
                (looking-at "::[a-z]+ [^\n]*?line=\\([0-9]+\\),col=\\([0-9]+\\)[^:\n]*::\\(.+\\)")                 ; sqlfluff's
                (looking-at "[ \t]+\\([0-9]+\\):\\([0-9]+\\)[ \t]+\\(\\(?:error\\|warning\\)[ \t].+\\)"))                   ; eslint's
        (let* ((line (string-to-number (match-string 1))) (column (and (match-string 2) (not (string-empty-p (match-string 2))) (string-to-number (match-string 2)))) (what (string-trim (match-string 3)))
               (type (cond ((string-match-p "\\`\\(?:[[:upper:]]+[0-9]+ \\|\\[\\)?\\(?:fatal \\)?error\\|\\`E[0-9]\\|\\`[EF]:\\|SyntaxError\\|invalid-syntax" what) :error) ((string-match-p "\\`\\(?:[[:upper:]]+[0-9]+ \\|\\[\\)?\\(?:note\\|info\\|style\\)\\|\\`[RC]:" what) :note) (t :warning)))
               (where (with-current-buffer here (flymake-diag-region here line column))))
          (setq what (replace-regexp-in-string "\\`\\([[:upper:]]+[0-9]+ \\)\\(?:error\\|warning\\|note\\|info\\|style\\): " "\\1" what))
          (setq what (replace-regexp-in-string "\\`\\[?\\(?:error\\|warning\\|note\\|info\\|style\\)\\]?:?[ \t]*" "" what))
          (when where (push (flymake-make-diagnostic here (car where) (cdr where) type (format "%s (%s)" (replace-regexp-in-string "[ \t]\\{2,\\}" "  " (string-replace "[*] " "" what)) name)) all))))
      (forward-line 1))
    all))

(defvar-local eemacs--lint-runs nil "The checkers' processes that are running for this buffer.")
(defun eemacs--lint (report &rest _)
  "Flymake's backend for the programs of `eemacs--linters'."
  ;; (none of those before has anything to say any more: flymake never asks a checker again that answers late)
  (dolist (p (prog1 eemacs--lint-runs (setq eemacs--lint-runs nil))) (when (process-live-p p) (delete-process p)))
  (let ((here (current-buffer)) (tools (eemacs--linters-here)) (left 0) (all nil) (default-directory (if buffer-file-name (file-name-directory buffer-file-name) default-directory)))
    (if (null tools) (funcall report nil)
      (setq left (length tools))
      (pcase-dolist (`(,program . ,arguments) tools)
        (let* ((out (generate-new-buffer " *lint*" t)) (name (file-name-nondirectory program))
               (p (make-process :name "eemacs-lint" :buffer out :connection-type 'pipe :noquery t :coding 'utf-8-unix
                                :command (cons program (mapcar (lambda (a) (if (eq a 'file) (or buffer-file-name "file") a)) arguments))
                                :sentinel (lambda (p _e)
                                            (when (memq (process-status p) '(exit signal))
                                              (when (and (buffer-live-p here) (buffer-live-p out) (memq p (buffer-local-value 'eemacs--lint-runs here)))
                                                (setq all (nconc (with-current-buffer out (ignore-errors (eemacs--lint-read name here))) all) left (1- left))
                                                (when (= left 0) (with-current-buffer here (funcall report all))))
                                              (kill-buffer out))))))
          (push p eemacs--lint-runs)
          (condition-case nil (save-restriction (widen) (process-send-region p (point-min) (point-max)) (process-send-eof p)) (error nil)))))))

(defun eemacs--lint-on ()
  "Check this file with the programs there are for it, beside what its server says."
  (when (and (bound-and-true-p eemacs-beginner) buffer-file-name (not (file-remote-p buffer-file-name)) (< (buffer-size) 1000000) (not buffer-read-only)
             (or (eemacs--linters-here) (and (derived-mode-p 'sh-base-mode) (executable-find "shellcheck"))))
    (when (eemacs--linters-here) (add-hook 'flymake-diagnostic-functions #'eemacs--lint nil t))
    (unless (bound-and-true-p flymake-mode) (flymake-mode 1))
    (when (fboundp 'flymake-start) (flymake-start))))
;; (once the file is shown: looking for a project's programs and settings is no part of opening it)
(defun eemacs--lint-soon ()
  (let ((b (current-buffer))) (run-with-idle-timer 0.3 nil (lambda () (when (buffer-live-p b) (with-current-buffer b (ignore-errors (eemacs--lint-on))))))))
(add-hook 'after-change-major-mode-hook (lambda () (when buffer-file-name (eemacs--lint-soon))))   ; (a file opened, and one whose language was chosen by hand)
(add-hook 'eglot-managed-mode-hook #'eemacs--lint-soon)

;;; ── Makefiles ─────────────────────────────────────────────────────────────

(defun eemacs--makefile-indent ()
  "A new line under a rule or in its recipe begins with a tab: without one make can't read it."
  (if (and (memq last-command-event '(?\n ?\r)) (save-excursion (beginning-of-line) (looking-at-p "[ \t]*$"))
           (save-excursion (and (= 0 (forward-line -1)) (looking-at-p "\t[ \t]*[^ \t\n]\\|.*\\\\$\\|[^ \t#=:\n][^=\n]*::?\\(?:[^=\n].*\\)?$"))))
      (let ((in (save-excursion (forward-line -1)
                                (let ((on (looking-at-p ".*\\\\$")) (from (and (looking-at "\t[ \t]*") (match-string 0))) (first (or (bobp) (save-excursion (forward-line -1) (not (looking-at-p ".*\\\\$"))))))
                                  ;; what goes on with a line is a tab further in; after the last of them, as the first
                                  (cond ((not on) "\t") ((null from) "\t") (first (concat from "\t")) (t from))))))
        (delete-region (line-beginning-position) (line-end-position)) (insert in))
    'noindent))
(add-hook 'makefile-mode-hook (lambda () (when (bound-and-true-p eemacs-beginner) (setq-local indent-line-function #'eemacs--makefile-indent))))

(provide 'eemacs-tools)
;;; eemacs-tools.el ends here
