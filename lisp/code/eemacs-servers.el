;;; eemacs-servers.el --- language servers with nothing to set up  -*- lexical-binding: t -*-

;;; Completions that know the language, problems as you type, go to
;;; definition: those are a language server's, and without one the popup has
;;; only the words of the file.  Zed fetches the server for a file's language
;;; by itself; so does eemacs.  The first file of a language whose server is
;;; not on this computer gets it in the background (by npm, go or pip:
;;; whichever it comes by and is installed here), into eemacs's own folder,
;;; and the files of that language are taken up by it when it is there.
;;; Nothing is asked and nothing waits.  A server that is already installed is
;;; used as it is, and `eemacs-auto-install-servers' turns the fetching off.
;;; A file on a server (/ssh:) has its language server there too: it is looked
;;; for there, and fetched there, into ~/.local/share/eemacs/servers.

(require 'cl-lib)

(defcustom eemacs-auto-install-servers t
  "Fetch a language's server the first time one of its files is opened.
It goes into eemacs's own folder (`eemacs--server-dir'), not the system's."
  :type 'boolean :group 'eemacs-code)

(defconst eemacs--server-recipes
  ;; (PROGRAM LANGUAGE MODES TOOL WHAT...): PROGRAM is what eglot runs for MODES
  ;; (`eglot-server-programs'), TOOL what installs it, WHAT its package(s)
  '(("pyright-langserver" "Python" (python-mode python-ts-mode) npm "pyright")
    ("basedpyright-langserver" "Python" (python-mode python-ts-mode) pip "basedpyright")
    ("typescript-language-server" "JavaScript and TypeScript"
     (js-mode js-ts-mode typescript-ts-mode tsx-ts-mode eemacs-typescript-mode eemacs-typescriptreact-mode)
     ;; (TypeScript 7 is the compiler alone: the server still wants the one before it)
     npm "typescript-language-server" "typescript@<7")
    ("vscode-json-language-server" "JSON" (js-json-mode json-ts-mode) npm "vscode-langservers-extracted")
    ("vscode-css-language-server" "CSS" (css-mode css-ts-mode) npm "vscode-langservers-extracted")
    ("svelteserver" "Svelte" (eemacs-svelte-mode) npm "svelte-language-server")
    ("vscode-html-language-server" "HTML" (html-mode) npm "vscode-langservers-extracted")
    ("bash-language-server" "shell scripts" (sh-mode bash-ts-mode) npm "bash-language-server")
    ("yaml-language-server" "YAML" (yaml-ts-mode eemacs-yaml-mode) npm "yaml-language-server")
    ("docker-langserver" "Dockerfiles" (dockerfile-ts-mode eemacs-dockerfile-mode) npm "dockerfile-language-server-nodejs")
    ("intelephense" "PHP" (eemacs-php-mode php-ts-mode) npm "intelephense")
    ("graphql-lsp" "GraphQL" (eemacs-graphql-mode graphql-mode) npm "graphql-language-service-cli")
    ("prisma-language-server" "Prisma" (eemacs-prisma-mode) npm "@prisma/language-server")
    ("nomicfoundation-solidity-language-server" "Solidity" (eemacs-solidity-mode solidity-mode)
     npm "@nomicfoundation/solidity-language-server")
    ("elm-language-server" "Elm" (eemacs-elm-mode elm-mode) npm "@elm-tooling/elm-language-server")
    ("rescript-language-server" "ReScript" (eemacs-rescript-mode) npm "@rescript/language-server")
    ("dot-language-server" "Graphviz" (eemacs-dot-mode) npm "dot-language-server")
    ("perlnavigator" "Perl" (perl-mode cperl-mode) npm "perlnavigator-server")
    ("awk-language-server" "AWK" (awk-mode) npm "awk-language-server")
    ("fortls" "Fortran" (f90-mode fortran-mode) pip "fortls")
    ("gopls" "Go" (go-ts-mode go-mod-ts-mode eemacs-go-mode) go "golang.org/x/tools/gopls@latest")
    ;; published as a download for each kind of computer: REPOSITORY, which file of its
    ;; latest release (%A is x86_64 or aarch64, %X x64 or arm64, %M amd64 or aarch64,
    ;; %B x86_64 or arm64, %N amd64 or arm64), where the program is in it.  A file
    ;; that is not among the release's own is given as its address, {v} the version.
    ("clangd" "C and C++" (c-mode c++-mode c-ts-mode c++-ts-mode c-or-c++-mode c-or-c++-ts-mode objc-mode)
     github "clangd/clangd" "/clangd-linux-[0-9.]+\\.zip$" "clangd_*/bin/clangd")
    ("rust-analyzer" "Rust" (rust-ts-mode eemacs-rust-mode)
     github "rust-lang/rust-analyzer" "/rust-analyzer-%A-unknown-linux-gnu\\.gz$" "rust-analyzer-*")
    ("lua-language-server" "Lua" (lua-mode lua-ts-mode)
     github "LuaLS/lua-language-server" "/lua-language-server-[0-9.]+-linux-%X\\.tar\\.gz$" "bin/lua-language-server")
    ("tombi" "TOML" (conf-toml-mode toml-ts-mode)
     github "tombi-toml/tombi" "/tombi-cli-[0-9.]+-%A-unknown-linux-musl\\.tar\\.gz$" "tombi*/tombi tombi")
    ("texlab" "LaTeX" (tex-mode) github "latex-lsp/texlab" "/texlab-%A-linux\\.tar\\.gz$" "texlab")
    ("tinymist" "Typst" (eemacs-typst-mode)
     github "Myriad-Dreamin/tinymist" "/tinymist-%A-unknown-linux-gnu\\.tar\\.gz$" "tinymist*/tinymist tinymist")
    ("zls" "Zig" (eemacs-zig-mode zig-mode zig-ts-mode) github "zigtools/zls" "/zls-%A-linux\\.tar\\.xz$" "zls")
    ("neocmakelsp" "CMake" (cmake-ts-mode eemacs-cmake-mode cmake-mode)
     github "neocmakelsp/neocmakelsp" "/neocmakelsp-%A-unknown-linux-gnu\\.tar\\.gz$" "neocmakelsp")
    ("clojure-lsp" "Clojure" (eemacs-clojure-mode clojure-mode clojure-ts-mode)
     github "clojure-lsp/clojure-lsp" "/clojure-lsp-native-linux-%M\\.zip$" "clojure-lsp")
    ("glsl_analyzer" "GLSL" (eemacs-glsl-mode glsl-mode)
     github "nolanderc/glsl_analyzer" "/%A-linux-musl\\.zip$" "bin/glsl_analyzer")
    ("wgsl-analyzer" "WGSL" (eemacs-wgsl-mode)
     github "wgsl-analyzer/wgsl-analyzer" "/wgsl-analyzer-%A-unknown-linux-gnu\\.gz$" "wgsl-analyzer-*")
    ("just-lsp" "Just" (eemacs-just-mode just-mode)
     github "terror/just-lsp" "/just-lsp-[0-9.]+-%A-unknown-linux-gnu\\.tar\\.gz$" "just-lsp")
    ("ols" "Odin" (eemacs-odin-mode) github "DanielGavin/ols" "/ols-%B-unknown-linux-gnu\\.zip$" "ols-*")
    ("gleam" "Gleam" (eemacs-gleam-mode)
     github "gleam-lang/gleam" "/gleam-v[0-9.]+-%A-unknown-linux-musl\\.tar\\.gz$" "gleam")
    ("starpls" "Starlark" (eemacs-starlark-mode) github "withered-magic/starpls" "/starpls-linux-%M$" "starpls-linux-*")
    ("buf" "Protocol Buffers" (eemacs-proto-mode protobuf-mode) github "bufbuild/buf" "/buf-Linux-%A$" "buf-Linux-*")
    ("terraform-ls" "Terraform" (eemacs-terraform-mode terraform-mode)
     github "hashicorp/terraform-ls" "https://releases.hashicorp.com/terraform-ls/{v}/terraform-ls_{v}_linux_%N.zip"
     "terraform-ls"))
  "The servers eemacs can fetch: (PROGRAM LANGUAGE MODES TOOL WHAT...).")

(defconst eemacs--server-tools '((npm "npm" "Node.js") (go "go" "Go") (pip "python3" "Python") (github "curl" "curl"))
  "(TOOL PROGRAM NAME): what a recipe's TOOL needs on this computer.")

(defconst eemacs--server-download
  "set -e
dir=$0 repo=$1 want=$2 prog=$3 inner=$4
latest=$(curl -fsSL \"https://api.github.com/repos/$repo/releases/latest\")
case \"$want\" in
  https://*) v=$(printf '%s' \"$latest\" | grep -o '\"tag_name\": *\"[^\"]*\"' | head -n 1 | cut -d'\"' -f4); v=${v#v}
    [ -n \"$v\" ] && url=$(printf '%s' \"$want\" | sed \"s/{v}/$v/g\") ;;
  *) url=$(printf '%s' \"$latest\" | grep -o '\"browser_download_url\": *\"[^\"]*\"' | cut -d'\"' -f4 | grep -E \"$want\" | head -n 1) ;;
esac
[ -n \"$url\" ] || { echo \"there is no $prog to download for this kind of computer\"; exit 1; }
rm -rf \"$dir/$prog.d\"; mkdir -p \"$dir/bin\" \"$dir/$prog.d\"; cd \"$dir/$prog.d\"
f=${url##*/}
curl -fsSL -o \"$f\" \"$url\"
case \"$f\" in
  *.zip) unzip -qo \"$f\"; rm -f \"$f\" ;;
  *.tar.gz|*.tgz) tar -xzf \"$f\"; rm -f \"$f\" ;;
  *.tar.xz) tar -xJf \"$f\"; rm -f \"$f\" ;;
  *.gz) gunzip -f \"$f\" ;;
esac
p=$(ls -d $inner 2>/dev/null | head -n 1)
[ -n \"$p\" ] || { echo \"$prog is not in what was downloaded\"; exit 1; }
chmod +x \"$p\"
printf '#!/bin/sh\\nexec \"%s\" \"$@\"\\n' \"$dir/$prog.d/$p\" > \"$dir/bin/$prog\"
chmod +x \"$dir/bin/$prog\"
"
  "sh: fetch the file of a repository's latest release that matches, unpack it
under the servers' folder, and leave a program of that name in its bin/.")

(defun eemacs--server-dir ()
  (expand-file-name "servers" (or (bound-and-true-p eemacs-data-directory) (locate-user-emacs-file ""))))

;; what was fetched is found like any program, after the system's own (a
;; server someone installed themselves is the one they want)
(let ((dir (eemacs--server-dir)))
  (dolist (d (list (expand-file-name "node_modules/.bin" dir) (expand-file-name "bin" dir)))
    (add-to-list 'exec-path d t)
    (unless (member d (split-string (or (getenv "PATH") "") path-separator))
      (setenv "PATH" (concat (getenv "PATH") path-separator d)))))

(defun eemacs--server-place ()
  "The folder of fetched servers on the computer `default-directory' is on, as it is called there."
  (if-let* ((host (eemacs-remote-host))) (concat (car (eemacs--remote-info host)) "/.local/share/eemacs/servers")
    (eemacs--server-dir)))
(defun eemacs--server-arm-p ()
  (string-match-p "\\`\\(?:aarch64\\|arm64\\)" (or (nth 4 (and (eemacs-remote-host) (eemacs--remote-info (eemacs-remote-host)))) system-configuration)))
(defun eemacs--server-linux-p ()
  (if-let* ((host (eemacs-remote-host))) (equal (nth 3 (eemacs--remote-info host)) "Linux") (eq system-type 'gnu/linux)))

(defun eemacs--server-command (recipe)
  "The command that installs RECIPE into `eemacs--server-place'."
  (pcase-let ((`(,program ,_ ,_ ,tool . ,what) recipe) (dir (eemacs--server-place)))
    (pcase tool
      ;; (no install scripts: a server is its files, and nothing of a package runs before it is asked to)
      ('npm `("npm" "install" "--prefix" ,dir "--ignore-scripts" "--no-audit" "--no-fund" "--loglevel=error" ,@what))
      ('go `("env" ,(concat "GOBIN=" (expand-file-name "bin" dir)) "go" "install" ,@what))
      ('pip `("sh" "-c" ,(concat "python3 -m venv \"$0/py\" && \"$0/py/bin/pip\" install --quiet --disable-pip-version-check \"$1\""
                                 " && mkdir -p \"$0/bin\" && ln -sf \"$0/py/bin/$2\" \"$0/bin/$2\"")
               ,dir ,(car what) ,program))
      ('github
       (let* ((arm (eemacs--server-arm-p))
              (want (nth 1 what)))
         (pcase-dolist (`(,sign ,on-arm ,else) '(("%A" "aarch64" "x86_64") ("%X" "arm64" "x64") ("%M" "aarch64" "amd64")
                                                 ("%B" "arm64" "x86_64") ("%N" "arm64" "amd64")))
           (setq want (string-replace sign (if arm on-arm else) want)))
         `("sh" "-c" ,eemacs--server-download ,dir ,(nth 0 what)
           ,want ,program ,(nth 2 what)))))))

(defun eemacs--server-recipe ()
  "The recipe for this buffer's language that this computer can follow; or
\(nil LANGUAGE TOOL-NAME) when it has one but not the tool it needs."
  (let* ((here (lambda (r) (or (not (eq (nth 3 r) 'github)) (eemacs--server-linux-p))))   ; (the downloads listed are Linux's)
         (mine (cl-remove-if-not (lambda (r) (and (funcall here r)
                                                  (or (memq major-mode (nth 2 r)) (apply #'derived-mode-p (nth 2 r)))))
                                 eemacs--server-recipes)))
    (or (cl-find-if (lambda (r) (executable-find (nth 1 (assq (nth 3 r) eemacs--server-tools)) t)) mine)
        (and mine (list nil (nth 1 (car mine)) (nth 2 (assq (nth 3 (car mine)) eemacs--server-tools)))))))

(defvar eemacs--server-queue nil "Recipes waiting to be installed: (\"\" or \"/ssh:HOST:\" . RECIPE) each.")
(defvar eemacs--server-process nil "The installer that is running.")
(defvar eemacs--server-tried nil "(HOST . PROGRAM) asked for since eemacs started: once each.")
(defvar eemacs--server-said 'unread
  "Languages whose missing tool was mentioned: once, not once every time
eemacs starts (the list is kept beside the servers).")

(defun eemacs--server-said-p (language)
  "Whether LANGUAGE's missing tool was mentioned before; it has been now."
  (let ((file (expand-file-name "mentioned" (eemacs--server-dir))))
    (when (eq eemacs--server-said 'unread)
      (setq eemacs--server-said
            (ignore-errors (with-temp-buffer (insert-file-contents file) (let ((l (read (current-buffer)))) (and (listp l) l))))))
    (or (member language eemacs--server-said)
        (progn (push language eemacs--server-said)
               (ignore-errors (make-directory (eemacs--server-dir) t)
                              (let ((inhibit-message t) (message-log-max nil))
                                (write-region (prin1-to-string eemacs--server-said) nil file nil 'silent)))
               nil))))

(defun eemacs--server-wanted ()
  "Called when a file opened whose language has no server installed: fetch it."
  (when (and eemacs-auto-install-servers buffer-file-name (or (not (file-remote-p default-directory)) (eemacs-remote-host))
             (bound-and-true-p eemacs-program)   ; a window someone is at, not a test or a batch run
             (not (bound-and-true-p eemacs-extensions-offline)))
    (pcase (eemacs--server-recipe)
      (`(nil ,language ,tool)
       (unless (eemacs--server-said-p language)
         (message "%s completions need %s on %s: eemacs fetches the rest itself" language tool
                  (if (eemacs-remote-host) (eemacs-remote--label (eemacs-remote-host)) "this computer"))))
      ((and recipe `(,program . ,_))
       (unless (member (cons (eemacs-remote-host) program) eemacs--server-tried)
         (push (cons (eemacs-remote-host) program) eemacs--server-tried)
         (setq eemacs--server-queue (append eemacs--server-queue (list (cons (or (file-remote-p default-directory) "") recipe))))
         (eemacs--server-next))))))

(defun eemacs--server-next ()
  "Install the next server asked for, one at a time (they share a folder)."
  (when (and eemacs--server-queue (not (process-live-p eemacs--server-process)))
    (let* ((next (pop eemacs--server-queue)) (recipe (cdr next)) (program (car recipe)) (language (nth 1 recipe))
           (default-directory (if (string-empty-p (car next)) default-directory (concat (car next) "/")))
           (place (concat (car next) (eemacs--server-place)))   ; (as it is called from here)
           (out (generate-new-buffer " *eemacs-server*")))
      (if (executable-find program t) (progn (kill-buffer out) (eemacs--server-ready recipe) (eemacs--server-next))
        (make-directory place t)
        (message "Getting %s support (%s), this once\u2026" language program)
        (condition-case err
            ;; (in its own folder: the file's may be one that is not made yet)
            (let ((default-directory (file-name-as-directory place)))
              (setq eemacs--server-process
                    (make-process
                     :name (concat "eemacs-server-" program) :file-handler t :buffer out :noquery t :connection-type 'pipe
                     :command (eemacs--server-command recipe)
                     :sentinel (lambda (proc _)
                                 (unless (process-live-p proc)
                                   (let ((said (with-current-buffer out (string-trim (buffer-string)))))
                                     (kill-buffer out)
                                     (if (and (zerop (process-exit-status proc)) (progn (when (eemacs-remote-host place) (eemacs-remote--forget-programs (eemacs-remote-host place)))
                                                                                        (let ((default-directory place)) (executable-find program t))))
                                         (progn (message "%s support is ready" language) (eemacs--server-ready recipe))
                                       (message "Couldn't get %s support: %s" language
                                                (if (string-empty-p said) (format "%s is not there" program)
                                                  (car (last (split-string said "\n" t)))))))
                                   (eemacs--server-next))))))
          (error (kill-buffer out)
                 (message "Couldn't get %s support: %s" language (error-message-string err))
                 (eemacs--server-next)))))))

(defun eemacs--server-ready (recipe)
  "RECIPE's server is installed: the open files of its language are taken up by it."
  (dolist (b (buffer-list))
    (with-current-buffer b
      (when (and buffer-file-name (apply #'derived-mode-p (nth 2 recipe))
                 (not (bound-and-true-p eglot--managed-mode)))
        (eemacs--maybe-eglot)))))

(defun eemacs--servers-at-start (&optional tries)
  "The files eemacs started with were opened before it knew it runs in a
window (`eemacs-program'), so nothing was fetched for them: now it is."
  (cond ((bound-and-true-p eemacs-program)
         (dolist (b (buffer-list))
           (with-current-buffer b
             (when (and buffer-file-name (not (bound-and-true-p eglot--managed-mode))) (eemacs--maybe-eglot)))))
        ((< (or tries 0) 6) (run-with-timer 1 nil #'eemacs--servers-at-start (1+ (or tries 0))))))
(unless noninteractive (run-with-timer 1 nil #'eemacs--servers-at-start))

;;; What the servers are told

;; A JSON server completes and checks a file against its schema, and knows of
;; none by itself; a YAML server asks the schema store only when told it may.
;; (A file that names its own "$schema" needs neither.)  A project's own
;; `eglot-workspace-configuration' (.dir-locals.el) takes the place of this.
(defconst eemacs--json-schemas
  (vconcat
   (mapcar (lambda (s) (list :fileMatch (vconcat (butlast s)) :url (car (last s))))
           '(("package.json" "https://json.schemastore.org/package.json")
             ("tsconfig.json" "tsconfig.*.json" "https://json.schemastore.org/tsconfig.json")
             ("jsconfig.json" "jsconfig.*.json" "https://json.schemastore.org/jsconfig.json")
             (".eslintrc" ".eslintrc.json" "https://json.schemastore.org/eslintrc.json")
             (".prettierrc" ".prettierrc.json" "https://json.schemastore.org/prettierrc.json")
             (".babelrc" "babel.config.json" "https://json.schemastore.org/babelrc.json")
             (".stylelintrc" ".stylelintrc.json" "https://json.schemastore.org/stylelintrc.json")
             ("lerna.json" "https://json.schemastore.org/lerna.json")
             ("nodemon.json" "https://json.schemastore.org/nodemon.json")
             ("composer.json" "https://getcomposer.org/schema.json")
             (".swcrc" "https://swc.rs/schema.json")
             ("turbo.json" "https://turbo.build/schema.json")
             ("vercel.json" "https://openapi.vercel.sh/vercel.json")
             ("renovate.json" "https://docs.renovatebot.com/renovate-schema.json")
             ("pyrightconfig.json"
              "https://raw.githubusercontent.com/microsoft/pyright/main/packages/vscode-pyright/schemas/pyrightconfig.schema.json"))))
  "Which schema a JSON file of a well-known name is written to.")

(defvar eglot-workspace-configuration)
(with-eval-after-load 'eglot
  (unless (default-value 'eglot-workspace-configuration)
    (setq-default eglot-workspace-configuration
                  (list :json (list :validate '(:enable t) :schemas eemacs--json-schemas)
                        :yaml '(:schemaStore (:enable t) :validate t :completion t :hover t)))))

(provide 'eemacs-servers)
;;; eemacs-servers.el ends here
