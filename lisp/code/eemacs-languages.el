;;; eemacs-languages.el --- the languages Emacs has no mode for  -*- lexical-binding: t -*-

;;; Kotlin, Swift, Zig, Haskell and some hundred more have no mode in Emacs.
;;; Their files opened in `fundamental-mode': Ctrl+/ had no comment to write,
;;; Enter lined the new line up with a word above, and no language server
;;; started.  Each gets a small mode here: its comments and brackets, new
;;; lines indented by the brackets around them, an outline of its functions
;;; and classes, and its server when one is installed.  The colours are the
;;; frontend's: src/core/languages.cpp has each language's words, and knows
;;; it by the id and the file names given here (a test holds the two lists
;;; together).  A package for the language (kotlin-mode, from the Extensions
;;; page) takes over when it is installed: its files are listed before these.

(require 'cl-lib)

(defconst eemacs--code-languages
  '(;; NAME ID FILES COMMENT SERVER...
    ;; FILES: endings, or "/Name" for a whole file name.  COMMENT: // # -- ; % (*
    ("Kotlin" kotlin ("kt" "kts") "//" ("kotlin-language-server") ("kotlin-lsp" "--stdio"))
    ("Swift" swift ("swift") "//" ("sourcekit-lsp"))
    ("PHP" php ("php" "phtml") "//" ("phpactor" "language-server") ("intelephense" "--stdio"))
    ("Zig" zig ("zig" "zon") "//" ("zls"))
    ("Scala" scala ("scala" "sc" "sbt") "//" ("metals"))
    ("Dart" dart ("dart") "//" ("dart" "language-server" "--client-id" "eemacs"))
    ("Groovy" groovy ("groovy" "gradle" "gvy" "nf" "/Jenkinsfile") "//")
    ("Protocol Buffers" proto ("proto") "//" ("buf" "beta" "lsp"))
    ("GLSL" glsl ("glsl" "vert" "frag" "comp" "geom" "tesc" "tese" "vsh" "fsh" "rgen" "rchit" "rmiss") "//" ("glsl_analyzer"))
    ("WGSL" wgsl ("wgsl") "//" ("wgsl-analyzer"))
    ("HLSL" hlsl ("hlsl" "hlsli" "fx" "fxh") "//")
    ("Solidity" solidity ("sol") "//" ("nomicfoundation-solidity-language-server" "--stdio"))
    ("F#" fsharp ("fs" "fsx" "fsi") "//" ("fsautocomplete"))
    ("D" d ("d" "di") "//" ("serve-d"))
    ("Odin" odin ("odin") "//" ("ols"))
    ("Thrift" thrift ("thrift") "//")
    ("Haxe" haxe ("hx") "//")
    ("Jsonnet" jsonnet ("jsonnet" "libsonnet") "//" ("jsonnet-language-server"))
    ("QML" qml ("qml") "//" ("qmlls"))
    ("CUE" cue ("cue") "//")
    ("Vala" vala ("vala") "//" ("vala-language-server"))
    ("Gleam" gleam ("gleam") "//" ("gleam" "lsp"))
    ("Prisma" prisma ("prisma") "//" ("prisma-language-server" "--stdio"))
    ("Typst" typst ("typ") "//" ("tinymist") ("typst-lsp"))
    ("KDL" kdl ("kdl") "//")
    ("RON" ron ("ron") "//")
    ("Sass" sass ("sass") "//")
    ("Stylus" stylus ("styl") "//")
    ("Carbon" carbon ("carbon") "//")
    ("Go Module" gomod ("/go.mod" "/go.work") "//")
    ("Bicep" bicep ("bicep") "//")
    ("Pkl" pkl ("pkl") "//")
    ("Hare" hare ("ha") "//")
    ("ReScript" rescript ("res" "resi") "//" ("rescript-language-server" "--stdio"))
    ("Reason" reason ("re" "rei") "//")
    ("Move" move ("move") "//" ("move-analyzer"))
    ("Cairo" cairo ("cairo") "//")
    ("Circom" circom ("circom") "//")
    ("Noir" noir ("nr") "//" ("nargo" "lsp"))
    ("Slint" slint ("slint") "//" ("slint-lsp"))
    ("Smithy" smithy ("smithy") "//")
    ("FlatBuffers" flatbuffers ("fbs") "//")
    ("Avro IDL" avro ("avdl") "//")
    ("TableGen" tablegen ("td") "//")
    ("Device Tree" devicetree ("dts" "dtsi") "//")
    ("Koka" koka ("kk") "//")
    ("Pony" pony ("pony") "//")
    ("Chapel" chapel ("chpl") "//")
    ("Ballerina" ballerina ("bal") "//" ("bal" "start-language-server"))
    ("Apex" apex ("apex" "trigger") "//")
    ("Cypher" cypher ("cypher") "//")
    ("Graphviz" dot ("dot" "gv") "//" ("dot-language-server" "--stdio"))
    ;; (these have a tree-sitter mode once their grammar is built, eemacs-treesit.el:
    ;; until then, or with no compiler to build it, they are edited as the rest are)
    ("TypeScript" typescript ("ts" "mts" "cts") "//" ("typescript-language-server" "--stdio"))
    ("TSX" typescriptreact ("tsx") "//" ("typescript-language-server" "--stdio"))
    ("Go" go ("go") "//" ("gopls"))
    ("Rust" rust ("rs") "//" ("rust-analyzer"))
    ("YAML" yaml ("yaml" "yml") "#" ("yaml-language-server" "--stdio"))
    ("Dockerfile" dockerfile ("dockerfile" "/Dockerfile" "/Containerfile") "#" ("docker-langserver" "--stdio"))
    ("CMake" cmake ("cmake" "/CMakeLists.txt") "#" ("cmake-language-server") ("neocmakelsp" "stdio"))
    ("Elixir" elixir ("ex" "exs") "#" ("elixir-ls") ("language_server.sh"))
    ("Nix" nix ("nix") "#" ("nil") ("nixd"))
    ("Terraform" terraform ("tf" "tfvars" "hcl" "nomad") "#" ("terraform-ls" "serve"))
    ("R" r ("r" "R") "#")
    ("Julia" julia ("jl") "#")
    ("Nim" nim ("nim" "nims" "nimble") "#" ("nimlangserver") ("nimlsp"))
    ("Crystal" crystal ("cr") "#" ("crystalline"))
    ("PowerShell" powershell ("ps1" "psm1" "psd1") "#")
    ("fish" fish ("fish") "#" ("fish-lsp" "start"))
    ("GraphQL" graphql ("graphql" "gql" "graphqls") "#" ("graphql-lsp" "server" "-m" "stream"))
    ("GDScript" gdscript ("gd") "#")
    ("Just" just ("just" "/justfile" "/Justfile" "/.justfile") "#" ("just-lsp"))
    ("Starlark" starlark ("bzl" "star" "bazel" "/BUILD" "/WORKSPACE" "/Tiltfile") "#" ("starpls" "server"))
    ("Meson" meson ("/meson.build" "/meson_options.txt" "/meson.options") "#" ("mesonlsp" "--lsp"))
    ("CoffeeScript" coffeescript ("coffee") "#")
    ("Nushell" nushell ("nu") "#" ("nu" "--lsp"))
    ("Cython" cython ("pyx" "pxd") "#")
    ("Mojo" mojo ("mojo") "#")
    ("Ignore List" ignore ("gitignore" "dockerignore" "npmignore" "eslintignore" "prettierignore" "hgignore" "ignore" "/CODEOWNERS") "#")
    ("Requirements" requirements ("/requirements.txt" "/requirements-dev.txt" "/constraints.txt") "#")
    ("Cap'n Proto" capnp ("capnp") "#")
    ("Ninja" ninja ("ninja") "#")
    ("jq" jq ("jq") "#" ("jq-lsp"))
    ("Rego" rego ("rego") "#" ("regols"))
    ("Puppet" puppet ("pp") "#" ("puppet-languageserver" "--stdio"))
    ("WDL" wdl ("wdl") "#")
    ("Roc" roc ("roc") "#" ("roc_language_server"))
    ("Raku" raku ("raku" "rakumod" "rakutest") "#")
    ("Janet" janet ("janet") "#")
    ("HTTP Request" http ("http" "rest") "#")
    ("Hurl" hurl ("hurl") "#")
    ("Gnuplot" gnuplot ("gp" "plt" "gnuplot") "#")
    ("Kconfig" kconfig ("/Kconfig") "#")
    ("Haskell" haskell ("hs" "hsc") "--" ("haskell-language-server-wrapper" "--lsp"))
    ("Cabal" cabal ("cabal") "--")
    ("Elm" elm ("elm") "--" ("elm-language-server"))
    ("PureScript" purescript ("purs") "--" ("purescript-language-server" "--stdio"))
    ("Lean" lean ("lean") "--")
    ("Idris" idris ("idr") "--")
    ("Agda" agda ("agda") "--")
    ("Ada" ada ("adb" "ads" "ada" "gpr") "--" ("ada_language_server"))
    ("Dhall" dhall ("dhall") "--" ("dhall-lsp-server"))
    ("Unison" unison ("u") "--")
    ("Clojure" clojure ("clj" "cljs" "cljc" "cljd" "edn") ";" ("clojure-lsp"))
    ("Racket" racket ("rkt") ";")
    ("Fennel" fennel ("fnl") ";" ("fennel-ls"))
    ("Hy" hy ("hy") ";")
    ("LLVM IR" llvm ("ll") ";")
    ("WebAssembly Text" wat ("wat" "wast") ";")
    ("Beancount" beancount ("beancount") ";" ("beancount-language-server" "--stdio"))
    ("Ledger" ledger ("ledger") ";")
    ("AutoHotkey" autohotkey ("ahk") ";")
    ("Erlang" erlang ("erl" "hrl" "escript" "/rebar.config") "%" ("elp" "server") ("erlang_ls"))
    ("Mermaid" mermaid ("mmd" "mermaid") "%")
    ("OCaml" ocaml ("ml" "mli" "mll" "mly") "(*" ("ocamllsp"))
    ("Standard ML" sml ("sml") "(*" ("millet-ls")))
  "The languages Emacs has no mode for: (NAME ID FILES COMMENT SERVER...).")

(defun eemacs--code-mode-of (id) (intern (format "eemacs-%s-mode" id)))
(defun eemacs--code-language-modes ()
  "((NAME MODE)...) of `eemacs--code-languages': what Choose Language offers too."
  (mapcar (lambda (l) (list (car l) (eemacs--code-mode-of (nth 1 l)))) eemacs--code-languages))

;;; What a comment, a string and a bracket are

(defvar eemacs--code-syntax-tables nil "Comment sign -> its syntax table.")
(defun eemacs--code-syntax (comment)
  (or (cdr (assoc comment eemacs--code-syntax-tables))
      (let ((st (make-syntax-table)))
        (modify-syntax-entry ?_ "_" st)
        (modify-syntax-entry ?\" "\"" st)
        (modify-syntax-entry ?\\ "\\" st)
        ;; 'text' is a string where that is how strings (or characters) are
        ;; written; an apostrophe on its own (a Haskell x', a Lisp quote, a
        ;; Julia transpose) must not open one that swallows the file
        (modify-syntax-entry ?' (if (member comment '("//" "#")) "\"" ".") st)
        (pcase comment
          ("//" (modify-syntax-entry ?/ ". 124b" st) (modify-syntax-entry ?* ". 23" st) (modify-syntax-entry ?\n "> b" st))
          ("--" (modify-syntax-entry ?- ". 12" st) (modify-syntax-entry ?\n ">" st))
          ("(*" (modify-syntax-entry ?\( "()1n" st) (modify-syntax-entry ?* ". 23n" st) (modify-syntax-entry ?\) ")(4n" st))
          (_ (modify-syntax-entry (aref comment 0) "<" st) (modify-syntax-entry ?\n ">" st)))
        (push (cons comment st) eemacs--code-syntax-tables)
        st)))

;;; Indentation: by the brackets

(defvar-local eemacs--code-comment "//" "How this buffer's language begins a comment.")
(defvar-local eemacs--code-language nil
  "The id of this buffer's language in `eemacs--code-languages', a string:
what the frontend colours it as, whatever its file is called.")

(defun eemacs--code-anchor ()
  "The indentation of the line that begins what this line ends: its own, or
that of the line whose bracket it closes (`b);' under `foo(a,')."
  (let* ((before (nth 9 (syntax-ppss (line-beginning-position))))
         (after (nth 9 (syntax-ppss (line-end-position))))
         (closed (cl-find-if-not (lambda (o) (memq o after)) before)))
    (save-excursion
      (when closed (goto-char closed))
      (current-indentation))))

(defun eemacs--code-indentation ()
  "The column this line belongs at, or nil to leave it where it is.
A line that closes a bracket goes under the line that opened it.  A new
line goes a level in from the line above when that opened a bracket, else
level with what the line above belongs to.  A line with text on it stays:
how a statement is continued, or a block that has no brackets (Haskell,
Elixir) is laid out, is the writer's.  (Enter in `f(a,|)' makes a new
line too: the bracket after the cursor closed itself as `(' was typed.)"
  (let ((at (point)))
  (save-excursion
    (beginning-of-line)
    (let* ((state (syntax-ppss)) (open (nth 1 state)) (lisp (equal eemacs--code-comment ";"))
           (above (lambda () (skip-chars-backward " \t\n") (if (bobp) 0 (current-indentation))))
           (new (and open (memq last-command-event '(?\n ?\r)) (looking-at-p "[ \t]*\\s)+[ \t;,]*$")
                     (<= at (save-excursion (skip-chars-forward " \t") (point)))
                     (save-excursion (skip-chars-backward " \t\n") (> (point) (1+ open))))))
      (cond ((nth 3 state) nil)                      ; in a string
            ((nth 4 state) (and (looking-at-p "[ \t]*$") (funcall above)))   ; in a comment: as it goes on
            ((progn (skip-chars-forward " \t") (and open (not lisp) (not new) (looking-at-p "\\s)")))
             (goto-char open) (current-indentation))
            ((not (or new (eolp))) nil)
            ((progn (skip-chars-backward " \t\n") (bobp)) 0)
            ((and open (>= open (line-beginning-position)))   ; the line above opened it
             (goto-char open)
             (if lisp (+ (current-column) (if (eq (char-after) ?\() 2 1))
               (+ (current-indentation) standard-indent)))
            (t (eemacs--code-anchor)))))))

(defun eemacs--code-indent-line ()
  (let ((col (eemacs--code-indentation)))
    (cond ((null col) 'noindent)
          ((<= (current-column) (current-indentation)) (indent-line-to col))
          (t (save-excursion (indent-line-to col))))))

;;; The outline: what most languages call a function, a type, a module

(defconst eemacs--code-imenu
  `((nil ,(concat "^[ \t]*\\(?:\\(?:pub\\(?:([a-z]+)\\)?\\|public\\|private\\|protected\\|internal\\|export\\|default\\|static"
                  "\\|final\\|abstract\\|open\\|override\\|async\\|suspend\\|inline\\|extern\\|data\\|sealed\\|case\\|local\\)[ \t]+\\)*"
                  "\\(?:fn\\|fun\\|func\\|function\\|def\\|defp\\|defn\\|defmacro\\|defmodule\\|class\\|struct\\|enum\\|interface"
                  "\\|trait\\|impl\\|object\\|module\\|protocol\\|extension\\|type\\|typealias\\|record\\|union\\|namespace"
                  "\\|proc\\|sub\\|message\\|service\\|resource\\|let rec\\)[ \t]+"
                  ;; fun <T> name, func (r *T) Name
                  "\\(?:<[^>\n]*>[ \t]*\\|([^)\n]*)[ \t]*\\)?"
                  "\\([[:alpha:]_][[:alnum:]_.:!?]*\\)")
         1)))

(define-derived-mode eemacs-code-mode prog-mode "Code"
  "A language Emacs has no mode of its own for (see `eemacs--code-languages')."
  (setq-local indent-line-function #'eemacs--code-indent-line)
  ;; (nothing here reformats a file: a continued statement, or a block that
  ;; has no brackets, is laid out by its writer)
  (setq-local indent-region-function #'ignore)
  (setq-local imenu-generic-expression eemacs--code-imenu)
  (setq-local parse-sexp-ignore-comments t))

(defun eemacs--code-setup (comment id)
  "The buffer's language is ID, and begins a comment with COMMENT."
  (setq eemacs--code-comment comment eemacs--code-language id)
  (set-syntax-table (eemacs--code-syntax comment))
  (setq-local comment-use-syntax t)
  (pcase comment
    ("//" (setq-local comment-start "// " comment-end "" comment-start-skip "\\(?://+\\|/\\*+\\)[ \t]*"))
    ("(*" (setq-local comment-start "(* " comment-end " *)" comment-start-skip "(\\*+[ \t]*" comment-end-skip "[ \t]*\\*+)"))
    (_ (setq-local comment-start (concat comment " ") comment-end ""
                   comment-start-skip (concat (regexp-quote comment) "+[ \t]*"))
       ;; a line of Lisp or Erlang is commented with two (;; %%)
       (when (member comment '(";" "%")) (setq-local comment-add 1))))
  ;; a closing bracket typed first on its line goes under what it closes
  (setq-local electric-indent-chars (if (member comment '("//" "#")) '(?\n ?\} ?\) ?\]) '(?\n))))

;; OCaml's comments are none of the frontend's five kinds: its colours are made here
(defconst eemacs--ocaml-font-lock
  `((,(regexp-opt '("and" "as" "assert" "begin" "class" "constraint" "do" "done" "downto" "else" "end" "exception"
                    "external" "for" "fun" "function" "functor" "if" "in" "include" "inherit" "initializer" "lazy"
                    "let" "match" "method" "module" "mutable" "new" "nonrec" "object" "of" "open" "private" "rec"
                    "sig" "struct" "then" "to" "try" "type" "val" "virtual" "when" "while" "with")
                  'symbols)
     . font-lock-keyword-face)
    (,(regexp-opt '("true" "false") 'symbols) . font-lock-constant-face)
    (,(regexp-opt '("int" "float" "bool" "char" "string" "unit" "list" "array" "option" "bytes" "exn" "ref") 'symbols)
     . font-lock-type-face)
    ("\\_<let\\(?:[ \t]+rec\\)?[ \t]+\\([a-z_][[:alnum:]_']*\\)" 1 font-lock-function-name-face)
    ("\\_<[A-Z][[:alnum:]_']*" . font-lock-type-face)
    ("\\_<[0-9][0-9_]*\\(?:\\.[0-9_]*\\)?\\(?:[eE][-+]?[0-9]+\\)?\\_>" . font-lock-number-face)))

(pcase-dolist (`(,name ,id ,files ,comment . ,servers) eemacs--code-languages)
  (let ((mode (eemacs--code-mode-of id)))
    (eval `(define-derived-mode ,mode eemacs-code-mode ,name
             ,(format "%s: its comments and brackets, indentation by them, an outline, and its language server." name)
             (eemacs--code-setup ,comment ,(symbol-name id))
             ,@(and (eq id 'ocaml) '((setq-local font-lock-defaults '(eemacs--ocaml-font-lock)))))
          t)
    ;; listed last: a package's own mode for the language, when installed, is found first
    ;; (but meson_options.txt before every .txt is `text-mode')
    (dolist (f files)
      (add-to-list 'auto-mode-alist
                   (cons (if (string-prefix-p "/" f) (concat (regexp-quote f) "\\'") (concat "\\." (regexp-quote f) "\\'")) mode)
                   (not (and (string-prefix-p "/" f) (string-suffix-p ".txt" f) (not (equal f "/CMakeLists.txt"))))))
    (when servers
      (with-eval-after-load 'eglot
        (defvar eglot-server-programs)
        (add-to-list 'eglot-server-programs
                     (cons (list mode :language-id (symbol-name id))
                           (if (cdr servers) (eglot-alternatives servers) (car servers)))
                     t)))))

;;; Files Emacs knows the language of, but not by these names

(defun eemacs--code-forget (regexp mode)
  "Emacs opens files matching REGEXP in MODE, which they are not: no more."
  (setq auto-mode-alist (delete (cons regexp mode) auto-mode-alist)))
(eemacs--code-forget "\\.ml\\'" 'lisp-mode)    ; OCaml, not Lisp
(eemacs--code-forget "\\.m[mes]\\'" 'nroff-mode)   ; .mm is Objective-C++; .me and .ms stay troff's, below

(define-derived-mode eemacs-vue-mode mhtml-mode "Vue" "A Vue component: HTML with its script and style.")
(define-derived-mode eemacs-svelte-mode mhtml-mode "Svelte" "A Svelte component: HTML with its script and style.")
(define-derived-mode eemacs-astro-mode mhtml-mode "Astro" "An Astro page: HTML with its script and style.")
;; `mhtml-mode' marks a script or a style sheet with `set-text-properties', which also takes
;; the text's colours and its `fontified' mark when that runs in the pass that colours it: the
;; script was then coloured a second time alone, from the middle of its first line, and the
;; <style> or <script> before it on that line lost its colour.  The mark keeps what is not its.
;; And a <script type="application/ld+json"> (or an import map, or speculation rules) holds
;; JSON: `mhtml-mode' knows one kind of script, and read it as JavaScript.
(defvar eemacs--mhtml-json nil "`mhtml-mode's submode for a script of JSON (made when the first is met).")
(defvar js-mode-syntax-table)
(defvar js-mode-map)
(defvar mhtml--js-submode)
(declare-function mhtml--construct-submode "mhtml-mode")
(define-advice mhtml--syntax-propertize-submode (:around (mark submode end) eemacs-keep-colours)
  (when (and (eq submode mhtml--js-submode)
             (save-excursion
               (and (search-backward "<script" (max (point-min) (- (point) 400)) t)
                    (let ((case-fold-search t))
                      (looking-at-p "<script\\b[^>]*\\btype=[\"']?[^\"'> ]*\\(?:json\\|importmap\\|speculationrules\\)")))))
    (setq submode (or eemacs--mhtml-json
                      (setq eemacs--mhtml-json
                            (mhtml--construct-submode 'js-json-mode :name "JSON" :end-tag "</script>"
                                                      :syntax-table js-mode-syntax-table :propertize #'ignore
                                                      :keymap js-mode-map)))))
  (cl-letf (((symbol-function 'set-text-properties) #'add-text-properties))
    (funcall mark submode end)))
;; Each part of a page is coloured alone, and font-lock widens what it is asked for to whole
;; lines: on a line that holds a whole script (<script>let a = 1;</script>) the HTML before it
;; took the line, and the script was never coloured as a script.  Each part keeps to itself.
(define-advice mhtml--submode-fontify-one-region (:around (colour submode beg end &optional loudly) eemacs-within)
  (save-restriction
    (narrow-to-region (or (previous-single-property-change (min (1+ beg) (point-max)) 'mhtml-submode) (point-min))
                      (or (next-single-property-change beg 'mhtml-submode) (point-max)))
    (let ((font-lock-dont-widen t))
      (funcall colour submode beg end loudly))))
(defvar eemacs--perl-module 'unknown "Whether this computer's perl has Perl::LanguageServer.")
(defun eemacs--perl-contact (&optional _interactive)
  "The server for Perl: PerlNavigator (eemacs can fetch it), or
Perl::LanguageServer, the one eglot knows, where someone built that CPAN
module and PerlNavigator is not here."
  (if (or (executable-find "perlnavigator")
          (not (progn (when (eq eemacs--perl-module 'unknown)
                        (setq eemacs--perl-module
                              (eql 0 (ignore-errors (call-process "perl" nil nil nil "-MPerl::LanguageServer" "-e" "1")))))
                      eemacs--perl-module)))
      '("perlnavigator" "--stdio")
    '("perl" "-MPerl::LanguageServer" "-e" "Perl::LanguageServer::run")))
(with-eval-after-load 'eglot
  (add-to-list 'eglot-server-programs '((eemacs-svelte-mode :language-id "svelte") . ("svelteserver" "--stdio")))   ; before HTML's, which it derives from
  (add-to-list 'eglot-server-programs '((perl-mode cperl-mode) . eemacs--perl-contact))
  (add-to-list 'eglot-server-programs '((awk-mode :language-id "awk") . ("awk-language-server")) t))   ; (eglot names none for AWK)

(dolist (e '(("\\.[cm]js\\'" . js-mode)
             ("\\.\\(?:jsonc\\|json5\\|jsonl\\|ndjson\\|geojson\\|jsonld\\|ipynb\\|code-workspace\\|webmanifest\\|har\\|avsc\\|tsbuildinfo\\|gltf\\)\\'"
              . js-json-mode)
             ("/\\.\\(?:prettier\\|eslint\\|babel\\|swc\\|stylelint\\)rc\\'\\|/\\(?:flake\\|composer\\)\\.lock\\'" . js-json-mode)
             ("\\.mm\\'" . objc-mode) ("\\.m[es]\\'" . nroff-mode)
             ("\\.\\(?:inl\\|ixx\\|cppm\\|ccm\\|cxxm\\|mpp\\|tpp\\|ipp\\|txx\\|ino\\|cuh?\\|metal\\|ispc\\)\\'" . c++-mode)
             ("\\.\\(?:service\\|socket\\|timer\\|mount\\|automount\\|target\\|path\\|slice\\|network\\|netdev\\|link\\)\\'"
              . conf-unix-mode)
             ("\\.env\\(?:\\.[[:alnum:]_.-]+\\)?\\'\\|/Caddyfile\\'\\|/\\.\\(?:npmrc\\|yarnrc\\|tool-versions\\|gitattributes\\|pylintrc\\|flake8\\|coveragerc\\|curlrc\\|wgetrc\\|hgrc\\|inputrc\\)\\'"
              . conf-unix-mode)
             ("/\\(?:Cargo\\|poetry\\|uv\\|pdm\\)\\.lock\\'\\|/Pipfile\\'" . conf-toml-mode)
             ("\\.\\(?:csproj\\|vbproj\\|fsproj\\|vcxproj\\|props\\|targets\\|xaml\\|plist\\|storyboard\\|xib\\|resx\\|nuspec\\|xslt?\\|wsdl\\|atom\\|kml\\|gpx\\|ui\\|qrc\\|glade\\|iml\\|xlf\\|xliff\\|urdf\\|launch\\|fxml\\|wxs\\)\\'"
              . nxml-mode)
             ("/\\(?:Podfile\\|Brewfile\\|Fastfile\\|Appfile\\|Dangerfile\\|Guardfile\\|Berksfile\\)\\'" . ruby-mode)
             ("\\.\\(?:psql\\|pgsql\\|plsql\\|ddl\\|dml\\|hql\\|mysql\\)\\'" . sql-mode)
             ("\\.\\(?:smk\\|vy\\|xsh\\)\\'\\|/\\(?:wscript\\|Snakefile\\|BUCK\\)\\'" . python-mode)
             ("\\.\\(?:ebuild\\|eclass\\|bats\\)\\'\\|/\\(?:APKBUILD\\|\\.envrc\\)\\'" . sh-mode)
             ("\\.\\(?:luau\\|rockspec\\|nse\\|wlua\\)\\'" . lua-mode) ("\\.psgi\\'" . perl-mode)
             ("\\.\\(?:sls\\|cff\\)\\'\\|/\\.\\(?:clang-format\\|clang-tidy\\|clangd\\|condarc\\|gemrc\\)\\'\\|/pubspec\\.lock\\'"
              . eemacs--yaml-ts-mode-or-small)
             ("\\.vue\\'" . eemacs-vue-mode) ("\\.svelte\\'" . eemacs-svelte-mode) ("\\.astro\\'" . eemacs-astro-mode)
             ("\\.\\(?:erb\\|hbs\\|handlebars\\|mustache\\|njk\\|twig\\|liquid\\|ejs\\|cshtml\\|razor\\|jsp\\)\\'" . mhtml-mode)
             ;; a template of a file is that kind of file: nginx.conf.j2, config.yaml.example
             ("\\.\\(?:j2\\|jinja2?\\|tmpl\\|tpl\\|template\\|example\\|sample\\|dist\\)\\'" nil t)))
  (add-to-list 'auto-mode-alist e t))

;; Emacs's own modes for these need a grammar: until it is built (and where
;; it can't be) Emacs opens the file in `fundamental-mode'.  The small mode
;; here stands in.
(pcase-dolist (`(,ts ,lang ,generic)
               '((php-ts-mode php eemacs-php-mode) (elixir-ts-mode elixir eemacs-elixir-mode) (heex-ts-mode heex mhtml-mode)
                 (typescript-ts-mode typescript eemacs-typescript-mode) (tsx-ts-mode tsx eemacs-typescriptreact-mode)
                 (rust-ts-mode rust eemacs-rust-mode) (go-ts-mode go eemacs-go-mode) (yaml-ts-mode yaml eemacs-yaml-mode)
                 (go-mod-ts-mode gomod eemacs-gomod-mode) (go-work-ts-mode gowork eemacs-gomod-mode)
                 (dockerfile-ts-mode dockerfile eemacs-dockerfile-mode) (cmake-ts-mode cmake eemacs-cmake-mode)))
  (let ((either (intern (format "eemacs--%s-or-small" ts))))
    (defalias either
      (lambda ()
        (if (and (fboundp 'treesit-available-p) (treesit-available-p) (treesit-language-available-p lang) (fboundp ts))
            (funcall ts)
          (funcall generic)))
      (format "`%s' when its grammar is installed, else `%s'." ts generic))
    (add-to-list 'major-mode-remap-alist (cons (intern (format "%s-maybe" ts)) either))))

;; the window shows a colour under its text, in every language (colour_literals.cpp);
;; css-mode would lay it behind the text too
(defvar css-fontify-colors)
(with-eval-after-load 'css-mode
  (when (and (bound-and-true-p eemacs-beginner) (bound-and-true-p eemacs-has-panels)) (setq css-fontify-colors nil)))

(provide 'eemacs-languages)
;;; eemacs-languages.el ends here
