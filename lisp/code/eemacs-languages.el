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

(defvar c-module-key)
(require 'cl-lib)

(defconst eemacs--code-languages
  '(;; NAME ID FILES COMMENT SERVER...
    ;; FILES: endings, or "/Name" for a whole file name.  COMMENT: // # -- ; % (*
    ("Kotlin" kotlin ("kt" "kts") "//" ("kotlin-lsp" "--stdio") ("kotlin-language-server"))
    ("Swift" swift ("swift") "//" ("sourcekit-lsp"))
    ("PHP" php ("php" "phtml") "//" ("phpactor" "language-server") ("intelephense" "--stdio"))
    ("Zig" zig ("zig" "zon") "//" ("zls"))
    ("Scala" scala ("scala" "sc" "sbt") "//" ("metals"))
    ("Dart" dart ("dart") "//" ("dart" "language-server" "--client-id" "eemacs"))
    ("Groovy" groovy ("groovy" "gradle" "gvy" "nf" "/Jenkinsfile") "//")
    ("Protocol Buffers" proto ("proto") "//" ("buf" "beta" "lsp"))
    ("GLSL" glsl ("glsl" "vert" "frag" "comp" "geom" "tesc" "tese" "vsh" "fsh" "rgen" "rchit" "rmiss") "//" ("glsl_analyzer"))
    ("WGSL" wgsl ("wgsl") "//" ("wgsl-analyzer"))
    ("HLSL" hlsl ("hlsl" "hlsli" "fx" "fxh") "//" ("slangd"))
    ("Solidity" solidity ("sol") "//" ("nomicfoundation-solidity-language-server" "--stdio"))
    ("F#" fsharp ("fs" "fsx" "fsi") "//" ("fsautocomplete" :initializationOptions (:AutomaticWorkspaceInit t)))
    ("D" d ("d" "di") "//" ("serve-d"))
    ("Odin" odin ("odin") "//" ("ols"))
    ("Thrift" thrift ("thrift") "//" ("thriftls"))
    ("Haxe" haxe ("hx") "//")
    ("Jsonnet" jsonnet ("jsonnet" "libsonnet") "//" ("jsonnet-language-server"))
    ("QML" qml ("qml" "qbs") "//" ("qmlls"))
    ("CUE" cue ("cue") "//" ("cue" "lsp"))
    ("Vala" vala ("vala") "//" ("vala-language-server"))
    ("Gleam" gleam ("gleam") "//" ("gleam" "lsp"))
    ("Prisma" prisma ("prisma") "//" ("prisma-language-server" "--stdio"))
    ("Typst" typst ("typ") "//" ("tinymist") ("typst-lsp"))
    ("KDL" kdl ("kdl") "//")
    ("RON" ron ("ron") "//")
    ("Sass" sass ("sass") "//" ("some-sass-language-server" "--stdio"))
    ("Stylus" stylus ("styl") "//")
    ("Carbon" carbon ("carbon") "//")
    ("Go Module" gomod ("/go.mod" "/go.work") "//")
    ("Bicep" bicep ("bicep") "//" ("bicep-langserver"))
    ("Pkl" pkl ("pkl") "//")
    ("Hare" hare ("ha") "//")
    ("ReScript" rescript ("res" "resi") "//" ("rescript-language-server" "--stdio"))
    ("Reason" reason ("re" "rei") "//")
    ("Move" move ("move") "//" ("move-analyzer"))
    ("Cairo" cairo ("cairo") "//" ("scarb" "cairo-language-server"))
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
    ("Elixir" elixir ("ex" "exs") "#" ("expert" "--stdio") ("elixir-ls") ("language_server.sh"))
    ("Nix" nix ("nix") "#" ("nil") ("nixd"))
    ("Terraform" terraform ("tf" "tfvars" "hcl" "nomad") "#" ("terraform-ls" "serve"))
    ("R" r ("r" "R") "#" ("r-language-server"))
    ("Julia" julia ("jl") "#" ("julia-language-server"))
    ("Nim" nim ("nim" "nims" "nimble") "#" ("nimlangserver") ("nimlsp"))
    ("Crystal" crystal ("cr") "#" ("crystalline"))
    ("PowerShell" powershell ("ps1" "psm1" "psd1") "#")
    ("fish" fish ("fish") "#" ("fish-lsp" "start"))
    ("GraphQL" graphql ("graphql" "gql" "graphqls") "#" ("graphql-lsp" "server" "-m" "stream"))
    ("GDScript" gdscript ("gd") "#")
    ("Just" just ("just" "/justfile" "/Justfile" "/.justfile") "#" ("just-lsp"))
    ("Snakemake" snakemake ("smk" "snakefile" "/Snakefile") "#")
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
    ("Rego" rego ("rego") "#" ("regal" "language-server") ("regols"))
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
    ("Lean" lean ("lean") "--" ("lake" "serve"))
    ("Idris" idris ("idr") "--")
    ("Agda" agda ("agda") "--")
    ("Ada" ada ("adb" "ads" "ada" "gpr") "--" ("ada_language_server"))
    ("Dhall" dhall ("dhall") "--" ("dhall-lsp-server"))
    ("Unison" unison ("u") "--")
    ("Clojure" clojure ("clj" "cljs" "cljc" "cljd" "edn") ";" ("clojure-lsp"))
    ("Racket" racket ("rkt") ";" ("racket-langserver"))
    ("Fennel" fennel ("fnl") ";" ("fennel-ls"))
    ("Hy" hy ("hy") ";")
    ("LLVM IR" llvm ("ll") ";")
    ("WebAssembly Text" wat ("wat" "wast") ";" ("wat_server"))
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
(defun eemacs--code-syntax (comment &optional open)
  "The syntax table of a language that begins a comment with COMMENT, or else with OPEN."
  (let ((key (if (member comment '("" nil)) open comment)))
  (or (cdr (assoc key eemacs--code-syntax-tables))
      (let ((st (make-syntax-table)))
        (modify-syntax-entry ?_ "_" st)
        (modify-syntax-entry ?\" "\"" st)
        (modify-syntax-entry ?\\ "\\" st)
        ;; 'text' is a string where that is how strings (or characters) are
        ;; written; an apostrophe on its own (a Haskell x', a Lisp quote, a
        ;; Julia transpose) must not open one that swallows the file
        (modify-syntax-entry ?' (if (member key '("//" "#" "/*")) "\"" ".") st)
        (pcase key
          ("//" (modify-syntax-entry ?/ ". 124b" st) (modify-syntax-entry ?* ". 23" st) (modify-syntax-entry ?\n "> b" st))
          ("--" (modify-syntax-entry ?- ". 12" st) (modify-syntax-entry ?\n ">" st))
          ("(*" (modify-syntax-entry ?\( "()1n" st) (modify-syntax-entry ?* ". 23n" st) (modify-syntax-entry ?\) ")(4n" st))
          ("{-" (modify-syntax-entry ?{ "(}1n" st) (modify-syntax-entry ?- ". 23n" st) (modify-syntax-entry ?} "){4n" st))
          ("/*" (modify-syntax-entry ?/ ". 14" st) (modify-syntax-entry ?* ". 23" st))
          ((or 'nil "") nil)
          ;; one sign, or the same one twice (## ::); a word (REM) or a pair of signs is no syntax: `comment-start' says it
          ((pred (lambda (k) (or (length= k 1) (and (length= k 2) (eq (aref k 0) (aref k 1))))))
           (unless (string-match-p "[[:alnum:]\\\"]" key)
             (modify-syntax-entry (aref key 0) (if (length= key 1) "<" ". 12") st) (modify-syntax-entry ?\n ">" st))))
        (push (cons key st) eemacs--code-syntax-tables)
        st))))

;;; Indentation: by the brackets, and by the words that open and close a block

(declare-function eemacs--tags-column "eemacs-pages")

(defvar-local eemacs--code-comment "//" "How this buffer's language begins a comment.")
(defvar-local eemacs--code-language nil
  "The id of this buffer's language in `eemacs--code-languages', a string:
what the frontend colours it as, whatever its file is called.")

;; What a block is where it is not in brackets.  Each row is (IDS PLIST):
;;   :ends    what a line ends with that has a block under it (a regexp)
;;   :begins  the word such a line begins with
;;   :unless  ... but not when the line is like this (it is whole: `if a then b end')
;;   :close   the words that close a block, and go under the line that opened it
;;   :between the words that close one part and open the next (`else'), likewise
;;   :soft    a line that opens only a part, a level in from the line that opened all of it
;;            (`a ->' in a `case', `Case 1'): what closes the block goes further out
;;   :leaves  a line after which the block is over (`return' in Python)
;;   :opener  the lines among those that open one that a word of :close closes (`struct' has an `end', a `let' has none)
;;   :align   what begins a line that goes under the last one that begins so (`| Some x ->')
;;   :leads   what begins a line that goes a level in from the one above (a first `| guard', a type's `=')
;;   :under   what begins a line under the bracket it is in (`, b' in a list)
;;   :over    what a line ends with that ends all of it: the next is at the margin
;;   :holds   a line with declarations under it, that have empty lines between them: after one, a new line is
;;            the next declaration, not more of the last
;;   :one     a line with one statement under it (`if a then'): the next after that is level with the line again
;;   :starts  the word that goes under such a line, not in it (its `begin')
;;   :section a line with declarations under it that nothing closes (`var'), and
;;   :heads   the words that end one, and go under it
;;   :chain   what a line ends with when the next goes on with it (a shell's \\)
;;   :dash    a list's item that begins a map: the rest of the map is under its first key
;;   :margin  what a line begins with that is at the margin, wherever it is typed
;;   :next    what a line ends with before the next part, level with this one (Erlang's ;)
;;   :comma   a line that ends in a comma, outside brackets, goes on: with what is under its first word
;;   :arms    the parts that begin with a word (`catch') close the `x ->' ones above them too
;;   :fold    case doesn't matter
(defconst eemacs--code-blocks
  (let ((python '(:ends ":" :between "else\\|elif\\|except\\|finally" :leaves "return\\|pass\\|break\\|continue\\|raise"))
        (basic '(:fold t :ends "\\_<then" :unless "\\_<\\(?:end\\|exit\\|declare\\)\\_>.*\\|.*\\_<\\(?:end\\|next\\|wend\\|loop\\)\\(?:[ \t]+\\w+\\)?\\'"
                 :begins "\\(?:\\(?:public\\|private\\|friend\\|protected\\|static\\|shared\\|overridable\\|overrides\\|default\\|global\\|method\\)[ \t]+\\)*\\(?:for\\|while\\|do\\|sub\\|function\\|select\\|case\\|with\\|class\\|module\\|property\\|structure\\|enum\\|type\\|try\\|catch\\|finally\\|else\\|repeat\\|namespace\\|interface\\|method\\)"
                 :close "end\\|endif\\|endfunction\\|next\\|wend\\|loop\\|until\\|forever" :between "else\\|elseif\\|catch\\|finally" :soft "case"))
        (oberon '(:ends "\\_<\\(?:BEGIN\\|THEN\\|DO\\|RECORD\\|OF\\|LOOP\\|REPEAT\\|ELSE\\|VAR\\|CONST\\|TYPE\\|TRY\\)" :close "END\\|UNTIL" :between "ELSE\\|ELSIF\\|EXCEPT\\|FINALLY\\|BEGIN"))
        (haskell '(:holds "\\(?:class\\|instance\\)\\_>.*\\|.*\\_<\\(?:where\\|let\\)" :align "|" :leads "[|={]" :under ","  :ends "\\_<\\(?:do\\|where\\|of\\|let\\|then\\|else\\|in\\|mdo\\|by\\)\\|[=\\]\\|:=\\|->\\|<-\\|=>")))
    `((("elixir") :comma t :arms t :ends "\\_<do\\|->" :begins "else\\|rescue\\|after\\|catch" :close "end" :between "else\\|rescue\\|after\\|catch" :soft ".*->")
      (("crystal" "ruby" "opal" "ring") :comma t :ends "\\_<\\(?:do\\|begin\\)\\(?:[ \t]*|[^|\n]*|\\)?" :unless ".*\\_<end\\|abstract\\_>.*"
       :begins "\\(?:\\(?:private\\|protected\\)[ \t]+\\)?\\(?:if\\|unless\\|while\\|until\\|def\\|class\\|module\\|struct\\|enum\\|case\\|begin\\|lib\\|macro\\|annotation\\|union\\|else\\|elsif\\|when\\|rescue\\|ensure\\|select\\)"
       :close "end" :between "else\\|elsif\\|rescue\\|ensure\\|when")
      (("julia") :ends "\\_<\\(?:begin\\|let\\|do\\(?:[ \t]+[^()\n]*\\)?\\)\\|=[ \t]*\\(?:if\\|for\\|try\\|quote\\)\\_>.*" :unless ".*\\_<end[]) \t;]*\\|[^\n]*\\_<for\\_>[^\n]*]"
       :begins "\\(?:@[[:alnum:]_.]+[ \t]+\\)*\\(?:if\\|elseif\\|else\\|for\\|while\\|function\\|macro\\|struct\\|mutable\\|let\\|begin\\|quote\\|try\\|catch\\|finally\\)"
       :close "end" :between "else\\|elseif\\|catch\\|finally")
      (("fish") :ends "\\_<begin" :unless ".*;[ \t]*end" :begins "if\\|else\\|while\\|for\\|function\\|switch\\|case\\|begin" :close "end" :between "else" :soft "case")
      (("nim" "nickel") :ends "[:=]" :begins "\\(?:type\\|const\\|let\\|var\\|import\\)[ \t]*\\'" :between "else\\|elif\\|except\\|finally" :leaves "return\\|break\\|continue\\|raise\\|discard")
      (("gdscript" "mojo" "cython" "starlark" "bend" "pyret" "overpy" "scenic" "skript" "berry" "kvlang" "talon") ,@python)
      (("snakemake") :section "\\(?:input\\|output\\|params\\|log\\|benchmark\\|threads\\|resources\\|conda\\|container\\|singularity\\|envmodules\\|message\\|priority\\|wildcard_constraints\\|group\\|retries\\|cache\\|shadow\\|wrapper\\|shell\\|script\\|notebook\\|run\\|cwl\\):" :heads "\\(?:input\\|output\\|params\\|log\\|benchmark\\|threads\\|resources\\|conda\\|container\\|singularity\\|envmodules\\|message\\|priority\\|wildcard_constraints\\|group\\|retries\\|cache\\|shadow\\|wrapper\\|shell\\|script\\|notebook\\|run\\|cwl\\):" ,@python)
      (("erlang") :arms t :ends "->\\|\\_<\\(?:of\\|begin\\|receive\\|if\\|try\\|catch\\|after\\)" :close "end" :between "of\\|after\\|catch" :soft ".*->" :over "\\." :next ";")
      (("applescript") :begins "\\(?:tell\\|on\\|to\\|repeat\\|try\\|considering\\|ignoring\\|with timeout\\|script\\)\\|\\(?:else[ \t]+\\)?if\\_>.*\\_<then\\'\\|else" :unless "tell\\_>.*\\_<to\\_>.*\\|on error_" :close "end" :between "else\\|on error")
      (("bluespec") :begins "\\(?:module\\|package\\|interface\\|rule\\|function\\|action\\|actionvalue\\|instance\\|typeclass\\|rules\\)\\_>.*;\\'" :ends "\\_<begin" :unless "function\\_>.*=.*\\|package\\_>.*" :close "end[a-z]*" :between "else")
      (("gap") :ends "\\_<\\(?:then\\|do\\|else\\|repeat\\|function[ \t]*(.*)\\)" :close "fi\\|od\\|end\\|until" :between "elif\\|else")
      (("livecode-script") :fold t :ends "\\_<then" :begins "\\(?:on\\|command\\|function\\|private\\|getProp\\|setProp\\|repeat\\|switch\\|else\\|try\\)" :unless "else[ \t]+[^i].*" :close "end" :between "else\\|catch")
      (("dm") :margin "/[[:alpha:]]" :begins "/\\(?:[^/*].*\\)?\\|\\(?:if\\|else\\|for\\|while\\|do\\|switch\\|spawn\\|try\\|catch\\|proc\\|verb\\|mob\\|obj\\|turf\\|area\\|world\\)\\(?:/[^/=]*\\|(.*)\\)?\\'" :unless ".*[=;{].*\\|/var/.*" :between "else\\|catch" :leaves "return\\|break\\|continue")
      (("nix") :ends "\\_<\\(?:let\\|then\\|else\\)\\|=" :close "in" :between "else" :opener "\\(?:.*\\_<\\)?let")
      (("just") :ends "\\`[^][ \t#:=][^:=\n]*:\\(?:[^=\n].*\\)?" )
      (("yaml") :align "-" :ends ":\\|[|>][-+]?" :dash "\\(\\(?:-[ \t]+\\)+\\)\\(?:[^\"'[{ \t][^:]*\\|\"[^\"]*\"\\|'[^']*'\\):\\(?:[ \t]\\|$\\)")
      (("haskell" "purescript" "elm" "idris" "agda" "lean" "unison" "roc" "curry" "frege" "clean" "bluespec-bh" "grammatical-framework") :unless "\\(?:module\\_>\\|)\\).*\\_<where" ,@haskell)
      (("ocaml" "sml") :align "|" :holds ".*\\_<\\(?:struct\\|sig\\|object\\)" :opener ".*\\_<\\(?:begin\\(?:[ \t]+match\\_>.*\\|[ \t]+try\\)?\\|struct\\|sig\\|object\\|do\\|let\\)" :ends "\\`\\(?:let\\_>\\|and\\_>\\|begin\\_>\\||\\).*\\_<match\\_>.*\\_<with\\|=\\|->\\|\\_<\\(?:begin\\|struct\\|sig\\|object\\|then\\|else\\|do\\|try\\|function\\|let\\)" :close "end\\|done" :between "else\\|with" :soft ".*->")
      (("rescript" "reason") :align "|")
      (("fsharp") :align "|" :holds "\\(?:module\\|type\\)\\_>.*=" :margin "#" :ends "\\`\\(?:let\\|and\\)\\_>.*\\_<match\\_>.*\\_<with\\|\\`\\(?:static[ \t]+\\)?member[ \t]+[^=]*[^=:, \t]\\|=\\|->\\|\\_<\\(?:begin\\|then\\|else\\|do\\|try\\|finally\\|function\\|struct\\|class\\)\\|<|\\|fun .*" :close "end" :between "else\\|elif\\|finally")
      (("coffeescript" "moonscript" "livescript" "emberscript" "imba") :ends "->\\|=>\\|=\\|:\\|\\_<\\(?:then\\|do\\)" :unless ".*\\_<then\\_>[^\n]+"
       :begins "if\\|unless\\|for\\|while\\|until\\|switch\\|when\\|class\\|else\\|elseif\\|try\\|catch\\|finally\\|loop\\|with" :between "else\\|elseif\\|catch\\|finally" :leaves "return\\|break\\|continue\\|throw")
      (("ada") :fold t :ends "\\_<\\(?:is\\|begin\\|then\\|loop\\|record\\|else\\|declare\\|exception\\|private\\|select\\|do\\|return\\)\\|=>" :unless ".*\\_<end\\_>.*"
       :close "end" :between "else\\|elsif\\|begin\\|exception\\|private" :soft "when")
      (("basic" "bbc-basic" "vba" "vbscript" "openvba" "visual-basic-net" "visual-basic-6-0" "freebasic" "quickbasic" "realbasic" "xojo" "monkey" "blitzmax" "blitzbasic"
        "purebasic" "brightscript" "brighterscript" "b4x" "autoit" "papyrus" "gambas") ,@basic)
      (("modula-3" "oberon" "component-pascal" "oxygene") ,@oberon)
      (("vim-script" "vim9-script") :begins "\\(?:if\\|else\\|elseif\\|for\\|while\\|try\\|catch\\|finally\\|\\(?:export[ \t]+\\)?\\(?:def\\|fu\\(?:nction\\)?\\)\\)!?" :unless ".*|[ \t]*end[a-z]*"
       :close "en\\(?:d[a-z]*\\)?" :between "else\\|elseif\\|catch\\|finally")
      (("eiffel") :ends "\\_<\\(?:do\\|then\\|else\\|loop\\|local\\|require\\|ensure\\|inherit\\|is\\|class\\|from\\|until\\|once\\|create\\|rename\\|redefine\\)"
       :begins "feature\\|class\\|inherit\\|create" :close "end" :between "else\\|elseif\\|do\\|local\\|ensure\\|loop\\|until")
      (("gherkin") :ends ":" :begins "\\(?:Feature\\|Background\\|Scenario\\|Scenario Outline\\|Scenario Template\\|Rule\\|Examples\\|Example\\|Scenarios\\):.*")
      (("cmake") :fold t :begins "if\\|elseif\\|else\\|foreach\\|while\\|function\\|macro\\|block" :close "end\\(?:if\\|foreach\\|while\\|function\\|macro\\|block\\)" :between "else\\|elseif")
      (("meson") :begins "if\\|elif\\|else\\|foreach" :close "endif\\|endforeach" :between "else\\|elif")
      (("pony") :ends "=>\\|\\_<\\(?:then\\|else\\|do\\|try\\|is\\|recover\\|of\\|with\\)" :begins "class\\|actor\\|primitive\\|trait\\|interface\\|struct\\|else\\|try\\|match" :unless ".*\\_<end"
       :close "end" :between "else\\|elseif\\|then" :soft "|.*=>")
      (("koka" "scala" "flix") :ends "=>\\|->\\|=\\|:\\|\\_<\\(?:then\\|else\\|do\\|match\\|try\\|with\\|yield\\)" :between "else\\|elif\\|catch\\|finally")
      (("sql") :fold t :begins "\\(?:select\\|from\\|set\\|values\\|group[ \t]+by\\|order[ \t]+by\\|returning\\|with\\)\\_>.*,\\'"
       :section "\\(?:select\\|from\\|where\\|set\\|values\\|group\\|order\\|having\\|returning\\|with\\)\\_>" :heads "from\\|where\\|group\\|order\\|having\\|limit\\|union\\|returning\\|set\\|values\\|window\\|offset"
       :ends "\\_<\\(?:begin\\|then\\|loop\\|else\\|as\\|is\\|declare\\|select\\|set\\|values\\|from\\|where\\)" :unless "\\_<\\(?:create\\|alter\\)\\_>.*\\_<as"
       :close "end" :between "else\\|elsif\\|elseif\\|exception\\|begin")
      (("pascal") :fold t :ends "\\_<\\(?:begin\\|then\\|do\\|else\\|record\\|repeat\\|try\\|except\\|finally\\|of\\|var\\|const\\|type\\|uses\\|class\\(?:(.*)\\)?\\|object\\|interface\\|private\\|public\\|protected\\|published\\|initialization\\)" :unless ".*\\_<end\\|interface"
       :close "end\\|until" :between "else\\|except\\|finally\\|private\\|public\\|protected\\|published"
       :one ".*\\_<\\(?:then\\|do\\|else\\)" :starts "begin" :section "uses\\|var\\|const\\|type\\|label\\|threadvar\\|resourcestring" :heads "begin\\|procedure\\|function\\|constructor\\|destructor\\|var\\|const\\|type\\|implementation\\|initialization\\|interface")
      (("verilog") :ends "\\_<\\(?:begin\\(?:[ \t]*:[ \t]*\\w+\\)?\\|else\\|fork\\|generate\\)" :begins "\\(?:module\\|macromodule\\|interface\\|package\\|program\\|class\\|virtual[ \t]+class\\|function\\|task\\|case[xz]?\\|unique[ \t]+case[xz]?\\|priority[ \t]+case[xz]?\\|covergroup\\|specify\\|table\\|clocking\\|property\\|sequence\\)\\_>.*[;)]\\'"
       :unless ".*\\_<end[a-z]*\\|.*[^;]*\\_<endfunction" :close "end[a-z]*\\|join[a-z_]*" :between "else"
       :one ".*\\_<else\\|\\(?:else[ \t]+\\)?\\(?:if\\|for\\|while\\|repeat\\|foreach\\)[ \t]*(.*)\\|always[a-z_]*\\(?:[ \t]*@[ \t]*\\(?:(.*)\\|\\*\\)\\)?\\|initial" :starts "begin")
      (("vhdl") :fold t :ends "\\_<\\(?:is\\|begin\\|then\\|loop\\|generate\\|record\\|else\\|port\\|=>\\)\\|=>" :begins "\\(?:[[:alnum:]_]+[ \t]*:[ \t]*\\)?\\(?:postponed[ \t]+\\)?process\\|component\\|architecture\\|entity\\|package" :unless ".*\\_<end\\_>.*\\|.*;"
       :close "end" :between "else\\|elsif\\|begin" :soft "when\\_>.*=>")
      (("fortran") :fold t :begins "\\(?:\\(?:recursive\\|pure\\|elemental\\|integer\\|real\\|logical\\)\\(?:([^)]*)\\)?[ \t]+\\)*\\(?:program\\|module\\|submodule\\|subroutine\\|function\\|interface\\|do\\|where\\|forall\\|associate\\|block\\|contains\\|select[ \t]*case\\|else\\|elseif\\|else[ \t]*if\\|type\\(?:[ \t]*,.*\\)?\\(?:[ \t]*::\\)?[ \t]+[[:alpha:]]\\)\\_>\\|\\(?:[[:alnum:]_]+[ \t]*:[ \t]*\\)?\\(?:if[ \t]*(.*)[ \t]*then\\|do\\_>\\)" :unless "\\(?:end\\|module[ \t]+procedure\\)\\_>.*"
       :ends "\\_<then" :close "end[a-z]*" :between "else\\|elseif\\|contains\\|case" )
      (("lua" "luau" "teal" "terra") :ends "\\_<\\(?:then\\|do\\|else\\|repeat\\|function[^()\n]*(.*)\\)" :unless ".*\\_<end[]}), ]*" :begins "\\(?:local[ \t]+\\|global[ \t]+\\)?\\(?:function\\|record\\|enum\\|interface\\)" :close "end\\|until" :between "else\\|elseif")
      (("asm") :ends ":")
      (("dockerfile" "makefile") :ends "\\\\" :chain "\\")
      (("gap" "euphoria" "lobster" "harbour" "xbase" "scilab" "openedge-abl" "turing" "genero-4gl" "gams" "maxscript" "rexx" "praat" "netlogo" "gdb" "autohotkey-1")
       :fold t :ends "\\_<\\(?:then\\|do\\|else\\|function\\|repeat\\|begin\\)" :unless ".*\\_<end[a-z]*" :begins "function\\|procedure\\|for\\|while\\|repeat\\|else\\|elseif\\|struct\\|if\\|local function\\|to\\|define"
       :close "end[a-z]*\\|until\\|fi\\|od" :between "else\\|elseif\\|elsif\\|elif")))
  "((ID...) PLIST...): how the languages that mark a block with words do (see above).")
(defvar-local eemacs--code-laid-out-as nil "The id its blocks are listed under, in a mode of Emacs's.")
(defvar eemacs--code-blocks-of (make-hash-table :test 'equal) "Language id -> its row's plist, or `none'.")
(defun eemacs--code-id () (or eemacs--code-laid-out-as eemacs--code-language))
(defun eemacs--code-is (&rest ids) (member (eemacs--code-id) ids))
(defun eemacs--code-blocks ()
  (let ((id (eemacs--code-id)))
    (let ((known (gethash id eemacs--code-blocks-of)))
      (cond ((eq known 'none) nil) (known)
            (t (let ((row (cdr (cl-find-if (lambda (r) (member id (car r))) eemacs--code-blocks))))
                 (puthash id (or row 'none) eemacs--code-blocks-of)
                 row))))))

(defun eemacs--code-line ()
  "This line without its indentation, its comment and the space around them."
  (let* ((beg (progn (back-to-indentation) (point))) (end (line-end-position)) (within (nth 4 (syntax-ppss beg))) (state (syntax-ppss end)))
    (if within ""   ; (the lines of a /* comment */ say nothing)
    (string-trim-right (buffer-substring-no-properties beg (if (nth 4 state) (max beg (min end (nth 8 state))) end))))))
(defun eemacs--code-opens-p (line blocks)
  "Has LINE a block under it, by BLOCKS?"
  (let ((case-fold-search (plist-get blocks :fold)) (ends (if (plist-get blocks :one) (concat (or (plist-get blocks :ends) "\\`x\\`") "\\|\\`\\(?:" (plist-get blocks :one) "\\)") (plist-get blocks :ends))) (begins (plist-get blocks :begins)) (unless (plist-get blocks :unless)))
    (and (or (and ends (string-match-p (concat "\\(?:" ends "\\)\\'") line))
             (and begins (string-match-p (concat "\\`\\(?:" begins "\\)\\(?:\\_>\\|\\'\\)") line)))
         (not (and unless (string-match-p (concat "\\`\\(?:" unless "\\)[;,) \t]*\\'") line))))))
(defun eemacs--code-word-p (line blocks &rest which)
  "Does LINE begin with a word that is one of WHICH (:close, :between, ...) in BLOCKS?"
  (let ((case-fold-search (plist-get blocks :fold)))
    (cl-some (lambda (w) (let ((re (plist-get blocks w))) (and re (string-match-p (concat "\\`\\(?:" re "\\)\\(?:\\_>\\|\\'\\)") line)))) which)))
(defun eemacs--code-above ()
  "Go to the line above that has something on it; nil at the top of the file."
  (beginning-of-line) (skip-chars-backward " \t\n") (and (not (bobp)) (progn (beginning-of-line) t)))
(defun eemacs--code-further-out (blocks whole)
  "The indentation of the line that opened the block this line closes.
WHOLE: it closes all of it, not a part (`end', where an `else' closes a part)."
  (save-excursion
    (when (eemacs--code-above)
      (let* ((line (save-excursion (eemacs--code-line))) (col (progn (eemacs--code-goto-anchor) (current-indentation))) (opens (or (eemacs--code-opens-p line blocks) (and (not whole) (or (string-match-p "\\`[]})]" line) (and (plist-get blocks :one) (eemacs--code-word-p line blocks :close)))))) (soft (lambda (l) (and (or whole (plist-get blocks :arms)) (eemacs--code-soft-here-p l blocks) (not (and (plist-get blocks :arms) (eemacs--code-word-p l blocks :between))))))
             (opener (lambda (l) (let ((re (and whole (plist-get blocks :opener)))) (and (or (null re) (string-match-p (concat "\\`\\(?:" re "\\)\\'") l))
                                                                                                             ;; (an `if' with one statement has no `end')
                                                                                                             (not (and whole (plist-get blocks :one) (let ((case-fold-search (plist-get blocks :fold))) (string-match-p (concat "\\`\\(?:" (plist-get blocks :one) "\\)\\'") l)))))))))
        (if (and opens (not (funcall soft line)) (funcall opener line)) col
          (let ((found nil))
            (while (and (not found) (eemacs--code-above))
              (when (and (< (current-indentation) col))
                (let ((l (eemacs--code-line)))
                  (if (or (funcall soft l) (not (funcall opener l))) (setq col (current-indentation)) (setq found (current-indentation))))))
            (or found 0)))))))

(defun eemacs--code-goto-if ()
  "From an `else' on this line to the line of its `if'."
  (let ((col (current-indentation)) (case-fold-search t) (at (point)) (found nil))
    (while (and (not found) (looking-at-p "[ \t]*\\(?:}[ \t]*\\)?else\\_>"))
      (while (and (not found) (eemacs--code-above) (>= (current-indentation) col))
        (when (and (= (current-indentation) col) (looking-at-p "[ \t]*\\(?:if\\|\\(?:}[ \t]*\\)?else[ \t]*if\\)\\_>")) (setq found (point))))
      (if (and found (looking-at-p "[ \t]*if")) nil
        (if found (setq at found found nil) (goto-char at) (setq found t))))))

(defun eemacs--code-level-of-parts (blocks)
  "The indentation of the part before the one that begins on this line; nil: this is the first."
  (save-excursion
    (let ((col (current-indentation)) (found nil))
      (while (and (not found) (eemacs--code-above))
        (when (< (current-indentation) col) (setq found (cons (current-indentation) (eemacs--code-word-p (eemacs--code-line) blocks :soft)))))
      (and (cdr found) (car found)))))

(defun eemacs--code-anchor ()
  "The indentation of the line that begins what this line ends: its own, or
that of the line whose bracket it closes (`b);' under `foo(a,')."
  (save-excursion (eemacs--code-goto-anchor) (current-indentation)))

(defvar-local eemacs--code-moved nil "(LINE-START . COLUMN): where a line was before the word typed on it moved it out.")
(defconst eemacs--lisp-bodies
  (concat "\\`\\(?:def.*\\|let.*\\|with-.*\\|if-.*\\|when.*\\|unless\\|while.*\\|do\\(?:seq\\|times\\|to\\|run\\|all\\)?\\|for\\(?:[*/].*\\|each\\|m\\)?\\|loop\\|fn\\*?\\|lambda\\|\u03bb\\|try\\|catch\\|finally\\|case.*\\|cond\\(?:p\\)?\\|ns\\|binding\\|reify\\|proxy"
          "\\|extend.*\\|begin.*\\|module[+*]?\\|struct\\|parameterize.*\\|syntax-.*\\|match.*\\|each\\|macro.*\\|class\\|comment\\|testing\\|are\\|go\\(?:-loop\\)?\\|thread\\|locking\\|delay\\|future\\|provide_\\)\\'")
  "The words of the Lisps with a body under them, two columns in.")
(defun eemacs--lisp-column (open)
  "The column of a line in the list that opens at OPEN: under its first argument, or two in where it has a body."
  (save-excursion
    (goto-char open)
    (let ((col (current-column)))
      (cond ((not (eq (char-after) ?\()) (1+ col))
            ;; (a Lisp only by its brackets: WebAssembly's text, a contract)
            ((not (eemacs--code-is "clojure" "racket" "fennel" "janet" "hy" "newlisp" "jank" "carp" "common-lisp" "phel")) (+ col 2))
            ((progn (forward-char 1) (looking-at "[^][ \t\n(){}\"]+"))
             (cond ((string-match-p eemacs--lisp-bodies (replace-regexp-in-string "\\`.*/" "" (match-string-no-properties 0))) (+ col 2))
                   ((progn (goto-char (match-end 0)) (looking-at "[ \t]+[^ \t\n;]")) (goto-char (1- (match-end 0))) (current-column))
                   (t (1+ col))))
            (t (1+ col))))))
(defun eemacs--code-indentation ()
  "The column this line belongs at, or nil to leave it where it is.
A line that closes a bracket goes under the line that opened it, one that
begins with a word that closes a block (`end', `else') likewise.  A new
line goes a level in from the line above when that opened a bracket or a
block, else level with what the line above belongs to.  Any other line with
text on it stays: how a statement is continued is the writer's.  (Enter in
`f(a,|)' makes a new line too: the bracket after the cursor closed itself as
`(' was typed.)"
  (let ((at (point)) (blocks (eemacs--code-blocks)))
  (save-excursion
    (beginning-of-line)
    (let* ((state (syntax-ppss)) (open (nth 1 state)) (lisp (equal eemacs--code-comment ";")) (bol (point)) line
           (above (lambda () (skip-chars-backward " \t\n") (if (bobp) 0 (current-indentation))))
           (new (and open (memq last-command-event '(?\n ?\r)) (looking-at-p "[ \t]*\\s)+[ \t;,]*$")
                     (<= at (save-excursion (skip-chars-forward " \t") (point)))
                     (save-excursion (skip-chars-backward " \t\n") (> (point) (1+ open))))))
      (cond ((and (eemacs--code-is "typescriptreact" "javascript" "templ") (not (eq 'other (setq line (eemacs--tags-column t))))) line)
            ((nth 3 state)                           ; in a string
             (cond ((not (eemacs--code-is "nix")) nil)
                   ((looking-at-p "[ \t]*''") (and (eq (car eemacs--code-moved) bol) (cdr eemacs--code-moved)))
                   ((looking-at-p "[ \t]*$") (funcall above) (beginning-of-line) (+ (current-indentation) (if (<= (point) (nth 8 state)) standard-indent 0)))))
            ((nth 4 state) (and (looking-at-p "[ \t]*$") (funcall above)))   ; in a comment: as it goes on
            ((progn (skip-chars-forward " \t") (and open (not lisp) (not new) (looking-at-p "\\s)")))
             (eemacs--code-open-column open))
            ((and blocks (not (eolp)) (not new) (setq line (save-excursion (eemacs--code-line)))
                  (or (eemacs--code-word-p line blocks :close) (and (eemacs--code-word-p line blocks :between) 'part)))
             (eemacs--code-further-out blocks (not (eemacs--code-word-p line blocks :between))))
            ((and line (eemacs--code-soft-here-p line blocks)) (eemacs--code-level-of-parts blocks))
            ((and (not (eolp)) (eq (car eemacs--code-moved) bol)) (cdr eemacs--code-moved))   ; (`end' went on to be `endpoint')
            ((not (or new (eolp))) nil)
            ((progn (skip-chars-backward " \t\n") (bobp)) 0)
            ((and open (>= open (line-beginning-position)))   ; the line above opened it
             (goto-char open)
             (cond (lisp (eemacs--lisp-column open))
                   ((eemacs--code-flat-namespace-p) (current-indentation))
                   (t (+ (eemacs--code-open-column open) (if (and (eq (char-after open) ?\() (equal eemacs--code-comment "//")) (eemacs--code-on) standard-indent)))))
            ((and blocks (setq line (save-excursion (eemacs--code-line))) (eemacs--code-opens-p line blocks)
                  ;; (a line that goes on, in a file of commands: only the first of them goes in)
                  (not (and (string-suffix-p "\\" line) (save-excursion (and (eemacs--code-above) (string-suffix-p "\\" (eemacs--code-line)))))))
             (+ (if (plist-get blocks :comma) (eemacs--code-anchor) (current-indentation)) standard-indent))
            ((and blocks (plist-get blocks :comma) (string-suffix-p "," line)) (eemacs--code-comma-column line))
            ((and lisp open)   ; level with the last line of the same list, else as its first line has it
             (let ((at (point)) found)
               (while (and (not found) (> (line-beginning-position) open))
                 (when (eq (nth 1 (save-excursion (syntax-ppss (line-beginning-position)))) open) (setq found (current-indentation)))
                 (forward-line -1))
               (goto-char at)
               (or found (eemacs--lisp-column open))))
            ((nth 4 (setq state (syntax-ppss (save-excursion (back-to-indentation) (point))))) (goto-char (nth 8 state)) (current-indentation))   ; the end of a comment
            ((and blocks (setq new (plist-get blocks :holds)) (save-excursion (goto-char bol) (forward-line -1) (looking-at-p "[ \t]*$")))
             (let ((col (current-indentation)) found)
               (when (and (string-match-p (concat "\\`\\(?:" new "\\)\\'") line) (eemacs--code-opens-p line blocks)) (setq found (+ col standard-indent)))
               (while (and (not found) (> col 0) (eemacs--code-above))
                 (when (< (current-indentation) col)
                   (setq col (current-indentation))
                   (when (string-match-p (concat "\\`\\(?:" new "\\)\\'") (save-excursion (eemacs--code-line))) (setq found (+ col standard-indent)))))
               (or found 0)))
            ((and blocks (setq new (plist-get blocks :one)) (string-suffix-p ";" line))
             (setq new (concat "\\`\\(?:" new "\\)\\'"))
             (let ((col (eemacs--code-anchor)))
               (eemacs--code-goto-anchor)
               (while (and (eemacs--code-above) (< (current-indentation) col) (string-match-p new (save-excursion (eemacs--code-line))))
                 (setq col (current-indentation)) (eemacs--code-goto-if))
               col))
            ;; the last of the lines that went on: the next is level with the first
            ((and blocks (setq new (plist-get blocks :chain)) (not (string-suffix-p new line)) (save-excursion (and (eemacs--code-above) (string-suffix-p new (eemacs--code-line)))))
             (while (save-excursion (and (eemacs--code-above) (string-suffix-p new (eemacs--code-line)))) (eemacs--code-above))
             (current-indentation))
            ((and blocks (setq new (plist-get blocks :dash)) (string-match (concat "\\`" new) line))   ; - a: 1
             (+ (current-indentation) (match-end 1) (if (eemacs--code-opens-p line blocks) standard-indent 0)))
            ((and blocks (setq new (plist-get blocks :over)) (string-match-p (concat "\\(?:" new "\\)\\'") line)) 0)
            ((and blocks (setq new (plist-get blocks :next)) (string-match-p (concat "\\(?:" new "\\)\\'") line))
             (if (eemacs--code-word-p line blocks :soft) (eemacs--code-anchor)
               (let ((col (eemacs--code-anchor))) (while (and (eemacs--code-above) (>= (current-indentation) col))) (current-indentation))))
            ((and blocks (eemacs--code-word-p line blocks :leaves)) (max 0 (- (current-indentation) standard-indent)))
            ((and (or (equal eemacs--code-comment "//") (eemacs--code-is "r" "powershell" "nushell" "terraform" "awk")) (not (plist-get blocks :ends))) (eemacs--code-after-statement))
            (t (eemacs--code-anchor)))))))
;; Where a block is in braces.  A line can end a statement, or go on with one: with what the
;; line above it ends with (an operator), or with what it begins with itself (.then, ? a, && b).
(defconst eemacs--code-goes-on "\\(?:[^=!<>+*/%&|^-]\\|\\`\\)\\(?:[-+*/%&|^]\\|<<\\|>>\\|??\\)?=\\'\\|[ \t]\\(?:[-+*%?|&^/~]\\|&&\\|||\\||>\\|%[^% \t]*%\\|<<\\|??\\|=>\\|->\\)\\'\\|[\"')][+.]\\'\\|\\_<\\(?:extends\\|implements\\)\\'" "What a line ends with that is not all of its statement.")
(defconst eemacs--code-goes-on-from "\\`\\(?:\\??\\.[[:alpha:]_]\\|&&\\|||\\||>\\|| \\|\\?\\?? \\|: \\)" "What a line begins with that goes on with the one above.")
(defconst eemacs--code-header "\\`\\(?:}[ \t]*\\)?\\(?:\\(?:else[ \t]+\\)?\\(?:if\\|for\\|foreach\\|while\\|using\\|lock\\|switch\\)\\_>.*)\\|else\\|do\\)\\'" "A line with a statement of its own under it, or a { one.")
(defconst eemacs--code-label "\\`\\(?:case\\_>.*[^:]\\|default[ \t]*\\)\\(?::\\|=>\\|->\\)\\'" "A part of a switch, with its statements under it.")
(defconst eemacs--code-access "\\`\\(?:public\\|private\\|protected\\|signals\\|Q_SIGNALS\\)\\(?:[ \t]+\\(?:slots\\|Q_SLOTS\\)\\)?[ \t]*:\\'")
(defun eemacs--code-c-family-p () (eemacs--code-is "c" "cpp" "objc" "glsl" "hlsl" "metal" "opencl" "devicetree"))
(defun eemacs--code-goto-anchor ()
  "Go to the line that begins what this line ends (see `eemacs--code-anchor'), and return its text."
  (eemacs--code-goto-opener)
  (cond ((equal eemacs--code-comment "//")
         (while (and (or (looking-at-p "[ \t]*\\(?:extends\\|implements\\|throws\\)\\_>") (save-excursion (and (eemacs--code-above-code) (looking-at-p ".*\\_<\\(?:extends\\|implements\\)[ \t]*$"))))
                     (eemacs--code-above-code))
           (eemacs--code-goto-opener))
         (when (and (eemacs--code-is "objc") (looking-at-p "[ \t]*[[:alnum:]_]+:("))   ; a method's name goes on
           (let ((at (point)))
             (while (and (looking-at-p "[ \t]*[[:alnum:]_]+:(") (eemacs--code-above)))
             (unless (looking-at-p "[-+][ \t]*(") (goto-char at)))))
        ((plist-get (eemacs--code-blocks) :comma) (let ((top (eemacs--code-comma-top))) (when top (goto-char top))))
        ((eemacs--code-is "nix")   ; (a binding goes on to its ;)
         (let* ((at (point)) (open (nth 1 (syntax-ppss))) (whole (string-suffix-p ";" (save-excursion (eemacs--code-line)))) (more whole))
           (while (and more (not (looking-at-p "[ \t]*\\(?:\\(?:inherit\\|with\\|assert\\)\\_>\\|[^][ \t\n(){};=]+[ \t]*=\\(?:[^=]\\|$\\)\\)")))
             (setq more (and (eemacs--code-above-code) (> (point) (or open -1)))))
           (unless more (goto-char at)))))
  (save-excursion (eemacs--code-line)))
(defun eemacs--code-comma-top ()
  "The start of the line that what is on this one goes on from (`with a <- b,'), nil where it begins here."
  (save-excursion
    (beginning-of-line)
    (let ((open (nth 1 (syntax-ppss))) (from (point)) (more 40))
      (while (> more 0)
        (let ((here (point)) (guard (and (eemacs--code-is "elixir") (looking-at-p "[ \t]*when[ \t]"))))
          (setq more (if (and (eemacs--code-above-code) (or guard (string-suffix-p "," (save-excursion (eemacs--code-line))))
                              (progn (eemacs--code-goto-opener) (eq (nth 1 (syntax-ppss)) open)))
                         (1- more)
                       (goto-char here) 0))))
      ;; (the lines of a list end in commas too)
      (and (/= (point) from) (or (null open) (looking-at-p "[ \t]*\\(?:with\\|for\\|def[a-z]*\\)\\_>")) (point)))))
(defun eemacs--code-comma-column (line)
  "The column of the line after this one, LINE, that ends in a comma."
  (let ((col (eemacs--code-anchor)))
    (cond ((or (eemacs--code-comma-top) (string-match-p "\\`when[ \t]" line)) (save-excursion (eemacs--code-goto-opener) (current-indentation)))
          ((and (eemacs--code-is "elixir") (string-match "\\`\\(?:with\\|for\\)[ \t]+" line)) (+ col (match-end 0)))
          ((nth 1 (save-excursion (syntax-ppss (line-beginning-position)))) (if (string-match-p "\\`def[a-z]*[ \t]" line) (+ col standard-indent) col))
          (t (+ col standard-indent)))))
(defun eemacs--code-goto-opener ()
  "Go to the start of the line whose bracket this one closes, else of this one."
  (let* ((before (nth 9 (syntax-ppss (line-beginning-position)))) (after (nth 9 (syntax-ppss (line-end-position))))
         (closed (cl-find-if-not (lambda (o) (memq o after)) before)))
    (while closed
      (goto-char closed)
      (let ((stays (nth 9 (syntax-ppss closed)))) (setq closed (cl-find-if-not (lambda (o) (memq o stays)) (nth 9 (syntax-ppss (line-beginning-position)))))))
    (beginning-of-line)))
(defun eemacs--code-header-p ()
  "Is this line the end of an `if (...)' or an `else' whose statement is still to come?"
  (and (not (eemacs--code-is "go" "swift" "rust" "gleam" "proto" "json"))
       (let ((line (save-excursion (eemacs--code-line))))
         (or (string-match-p "\\`\\(?:}[ \t]*\\)?\\(?:else\\|do\\)\\'" line)
             (and (string-suffix-p ")" line)
                  (save-excursion
                    (let* ((end (progn (back-to-indentation) (+ (point) (length line)))) (open (nth 9 (syntax-ppss (1- end)))) (stays (nth 9 (syntax-ppss end)))
                           (paren (cl-find-if-not (lambda (o) (memq o stays)) open)))
                      (when paren
                        (goto-char paren)
                        ;; the ( after the word is the one that closes at the end
                        (string-match-p "\\`\\(?:}[ \t]*\\)?\\(?:else[ \t]+\\)?\\(?:if\\|for\\|foreach\\|while\\|using\\|lock\\|switch\\)\\(?:[ \t]+constexpr\\)?[ \t]*\\'"
                                        (buffer-substring-no-properties (save-excursion (back-to-indentation) (point)) paren))))))))))
(defun eemacs--code-above-code ()
  "`eemacs--code-above', past the lines that are comments."
  (let (there) (while (and (setq there (eemacs--code-above)) (string-empty-p (save-excursion (eemacs--code-line))))) there))
(defun eemacs--code-open-column (open)
  "The indentation of what the bracket at OPEN belongs to: a function's first line, where its { is on its last."
  (save-excursion
    (goto-char open)
    (let ((stays (nth 9 (syntax-ppss open))) closed)
      (while (setq closed (cl-find-if-not (lambda (o) (memq o stays)) (nth 9 (syntax-ppss (line-beginning-position))))) (goto-char closed))
      (beginning-of-line)
      (when (and (eemacs--code-is "cpp") (save-excursion (back-to-indentation) (looking-at-p "[:,] ")))   ; A::A() : a_(1) {
        (while (and (eemacs--code-above-code) (looking-at-p "[ \t]*[:,] ")))
        (eemacs--code-goto-anchor))
      (eemacs--code-goto-anchor)
      (current-indentation))))
(defun eemacs--code-in-parentheses-p () (let ((open (nth 1 (save-excursion (syntax-ppss (line-beginning-position)))))) (and open (memq (char-after open) '(?\( ?\[)))))
(defun eemacs--code-flat-namespace-p ()
  "Does this line begin a C++ namespace whose lines aren't set in, as this file has them?"
  (and (eemacs--code-is "cpp")
       (save-excursion
         (beginning-of-line)
         (or (looking-at-p "extern[ \t]+\"C\"")
             (and (looking-at-p "\\(?:inline[ \t]+\\)?namespace\\_>")
                  (let ((here (point)) (found nil))
                    (goto-char (point-min))
                    (while (and (not found) (re-search-forward "^\\(?:inline[ \t]+\\)?namespace\\_>[^;\n]*{[ \t]*\n\\(?:[ \t]*\n\\)*\\([ \t]*\\)[^ \t\n}]" (min (point-max) (+ here 200000)) t))
                      (unless (<= (match-beginning 0) here (match-end 0)) (setq found (if (= (match-beginning 1) (match-end 1)) 'flat 'in))))
                    (eq found 'flat)))))))
(defun eemacs--code-on (&optional statement)
  "How far in what goes on with a line goes: as the nearest that does in this file, else a level, and two in Java.
STATEMENT: it is no argument (Dart's formatter has those a level in, and the rest two)."
  (save-excursion
    (let ((re "^\\([ \t]*\\)[^ \t\n].*(\n\\([ \t]*\\)[^] \t\n)}]") (at (line-beginning-position)) (two (* 2 standard-indent)) wide)
      (cl-flet ((look () (setq wide (- (string-width (match-string 2)) (string-width (match-string 1))))))
        (if (and (re-search-backward re (max (point-min) (- at 30000)) t) (< (match-end 0) at)) (look)
          (goto-char at) (forward-line 1)
          (when (re-search-forward re (min (point-max) (+ at 30000)) t) (look))))
      (cond ((and statement (eemacs--code-is "dart")) two) ((memq wide (list standard-indent two)) wide) ((eemacs--code-is "java") two)
            ((and (eemacs--code-c-family-p) (fboundp 'eemacs--format-setting) (when-let* ((set (eemacs--format-setting eemacs--clang-files "^ContinuationIndentWidth:[ \t]*\\([0-9]+\\)"))) (string-to-number set))))
            ((eemacs--code-c-family-p) (max 4 standard-indent))   ; (as clang-format does)
            (t standard-indent)))))
(defun eemacs--code-after-statement ()
  "Where the line after this one goes, in a language that writes blocks in braces."
  (let* ((line (save-excursion (eemacs--code-line))) (open (nth 1 (save-excursion (syntax-ppss (line-end-position))))) (inside (eemacs--code-in-parentheses-p)))
    (cond ((string-empty-p line)   ; a comment: level with it
           (let ((in (save-excursion (back-to-indentation) (syntax-ppss)))) (when (nth 4 in) (goto-char (nth 8 in)))) (current-indentation))
          ((string-match-p eemacs--code-label line) (+ (current-indentation) standard-indent))
          ((and open (string-match-p eemacs--code-access line) (eemacs--code-c-family-p)) (+ (save-excursion (goto-char open) (current-indentation)) standard-indent))
          ((and (string-prefix-p "#" line) (eemacs--code-c-family-p))   ; (#if says nothing of what is around it)
           (save-excursion (while (and (eemacs--code-above) (looking-at-p "[ \t]*#"))) (if (looking-at-p "[ \t]*#") 0 (if (string-suffix-p "{" (save-excursion (eemacs--code-line))) (+ (current-indentation) standard-indent) (current-indentation)))))
          ((eemacs--code-header-p) (+ (eemacs--code-anchor) standard-indent))
          ;; {name:
          ((and open (string-match-p "\\`[[:alnum:]_$\"']+:\\'" line) (eemacs--code-is "javascript" "typescript" "typescriptreact" "dart")) (+ (current-indentation) standard-indent))
          ;; it goes on: a level in, the first time
          ((and (string-match-p eemacs--code-goes-on line) (not (and inside (not (string-match-p "=\\'" line)))))
           (let ((col (eemacs--code-anchor)))
             (if (save-excursion (eemacs--code-goto-anchor) (and (eemacs--code-above-code) (<= (current-indentation) col) (string-match-p eemacs--code-goes-on (save-excursion (eemacs--code-line))))) col (+ col (eemacs--code-on t)))))
          (t (save-excursion
               ;; it is whole: the next is level with what this one belongs to
               (let ((begins (eemacs--code-goto-anchor)) (whole (or inside (string-match-p "[;}]\\'" line))) (more t))
                 (while more
                   (let* ((at (point)) (col (current-indentation)))
                     (setq more (and (eemacs--code-above-code)
                                     (or (and whole (not inside) (string-match-p eemacs--code-goes-on-from begins) (progn (setq begins (eemacs--code-goto-anchor)) t))
                                         (let ((above (save-excursion (eemacs--code-line))))
                                           (and (or (and (<= (current-indentation) col) (not inside) (string-match-p eemacs--code-goes-on above))
                                                    (and (< (current-indentation) col) (or (string-match-p "[^=!<>]=\\'\\|\\`[[:alnum:]_$]+:\\'" above) (and whole (eemacs--code-header-p)))))
                                                (progn (setq begins (eemacs--code-goto-anchor)) (eemacs--code-goto-if) t))))))
                     (unless more (goto-char at))))
                 (current-indentation)))))))

(defun eemacs--code-part-column ()
  "The column of a `case' on this line, or of a C++ `private:': as the one before it, else as such files have it; nil: it is in no switch."
  (save-excursion
    (let* ((bol (line-beginning-position)) (open (nth 1 (syntax-ppss bol))) (access (save-excursion (back-to-indentation) (not (looking-at-p "case\\_>\\|default\\_>")))) (re (if access "[ \t]*\\(?:public\\|private\\|protected\\|signals\\)\\_>[^;({=]*:" "[ \t]*\\(?:case\\|default\\)\\_>")) found)
      (when (and open (eq (char-after open) ?{))
        (save-excursion
          (while (and (not found) (zerop (forward-line -1)) (> (point) open))
            (when (and (looking-at-p re) (eq (nth 1 (syntax-ppss (point))) open)) (setq found (current-indentation)))))
        (or found
            (progn (goto-char open)
                   (and (or access (save-excursion (when (progn (skip-chars-backward " \t") (bolp)) (eemacs--code-above-code)) (string-match-p "\\_<\\(?:switch\\|match\\|select\\|when\\|if\\)\\_>" (buffer-substring-no-properties (line-beginning-position) (line-end-position)))))
                        (+ (current-indentation) (if access 0 (eemacs--code-case-level bol))))))))))
(defun eemacs--code-case-level (here)
  "How far in from its `switch' this file has a `case': as the one before HERE, else the one after it, else as its language's formatter does."
  (save-excursion
    (let ((found nil))
      (goto-char here)
      (goto-char (or (re-search-backward "^[ \t]*\\(?:case\\_>\\|default[ \t]*:\\)" (max (point-min) (- here 100000)) t) (point-min)))
      (goto-char (or (re-search-backward "^[ \t]*\\(?:switch\\|select\\)\\_>" (max (point-min) (- here 100000)) t) (point-min)))
      (while (and (setq found (re-search-forward "^\\([ \t]*\\)\\(?:switch\\|select\\)\\_>[^\n]*\n?[ \t]*{[ \t]*\n\\([ \t]*\\)case\\_>" (min (point-max) (+ (point) 200000)) t))
                  (= (line-beginning-position) here)))   ; (not the one that is being typed)
    (if found
        (max 0 (- (string-width (match-string 2)) (string-width (match-string 1))))
      (cond ((eemacs--code-is "go" "swift") 0)
            ((not (eemacs--code-is "c" "cpp" "objc")) standard-indent)
            ;; (clang-format's own default is level with it, Google's a level in)
            ((not (fboundp 'eemacs--format-setting)) 0)
            (t (pcase (eemacs--format-setting eemacs--clang-files "^IndentCaseLabels:[ \t]*\\([[:alpha:]]+\\)")
                 ("true" standard-indent) ("false" 0) ('nil 0)
                 (_ (if (member (eemacs--format-setting eemacs--clang-files "^BasedOnStyle:[ \t]*\\([[:alpha:]]+\\)") '("Google" "Chromium")) standard-indent 0)))))))))

(defun eemacs--code-brace-electric (char)
  "CHAR was typed in a language of braces: does the line go elsewhere now?  Its column is then in `eemacs--code-moved'."
  (let* ((bol (line-beginning-position)) (word (buffer-substring-no-properties (save-excursion (back-to-indentation) (min (point) (point-max))) (point)))
         (col (cond ((or (length> word 60) (and (string-prefix-p "|" word) (plist-get (eemacs--code-blocks) :align))) nil)
                    ((equal word "{")   ; (under an `if (...)', or what a => or an = goes on with)
                     (save-excursion (and (eemacs--code-above-code) (or (eemacs--code-header-p) (string-match-p "\\(?:=>\\|->\\|=\\)\\'" (save-excursion (eemacs--code-line)))) (eemacs--code-anchor))))
                    ;; (an `else' is of the last `if' without one)
                    ((equal word "else")
                     (save-excursion
                       (when (and (eemacs--code-above-code) (not (looking-at-p "[ \t]*}")))
                         (eemacs--code-goto-anchor)
                         (let ((col (current-indentation)) (more t) found)
                           (while (and more (not found) (eemacs--code-above-code))
                             (if (not (and (< (current-indentation) col) (eemacs--code-header-p))) (setq more nil)
                               (eemacs--code-goto-anchor)
                               (setq col (current-indentation))
                               (cond ((looking-at-p "[ \t]*\\(?:}[ \t]*\\)?\\(?:else[ \t]+\\)?if\\_>") (setq found col)) ((looking-at-p "[ \t]*\\(?:}[ \t]*\\)?else\\_>") (eemacs--code-goto-if)))))
                           found))))
                    ((and (memq char '(?\s ?:)) (string-match-p "\\`\\(?:case[ \t]\\|default[ \t]*[: ]\\)\\'" word)) (eemacs--code-part-column))
                    ((and (eq char ?:) (eemacs--code-c-family-p) (string-match-p eemacs--code-access word)) (eemacs--code-part-column))
                    ;; Objective-C: the parts of a message, or of a method's name, have their colons in a column
                    ((and (eq char ?:) (eemacs--code-is "objc") (string-match-p "\\`[[:alnum:]_]+:\\'" word))
                     (save-excursion
                       (let ((open (nth 1 (syntax-ppss bol))) colon)
                         (when (if open (and (eq (char-after open) ?\[) (goto-char open))
                                 (beginning-of-line)
                                 (while (and (eemacs--code-above) (not (looking-at-p "[ \t]*\\(?:[-+][ \t]*(\\|.*[;{}]\\)"))))
                                 (looking-at-p "[-+][ \t]*("))
                           (let ((least (+ (current-indentation) standard-indent)))
                             (while (and (not colon) (re-search-forward "[[:alnum:]_]:" (line-end-position) t))
                               (let ((in (syntax-ppss))) (when (and (eq (nth 1 in) open) (not (nth 8 in))) (setq colon (1- (current-column))))))
                             (and colon (max least (- colon (1- (length word))))))))))
                    ((and (equal word "#") (eemacs--code-c-family-p))   ; (as the one before it: a shader's are set in)
                     (save-excursion (beginning-of-line) (if (re-search-backward "^[ \t]*#[ \t]*[[:alpha:]]" (max (point-min) (- bol 20000)) t) (current-indentation) 0)))
                    ((and (memq char '(?\s)) (string-match-p "\\`\\(?:extends\\|implements\\|throws\\) \\'" word))
                     (save-excursion (and (eemacs--code-above-code) (not (string-match-p "[;{},(]\\'" (save-excursion (eemacs--code-line))))
                                          (if (or (looking-at-p "[ \t]*\\(?:extends\\|implements\\|throws\\)\\_>") (save-excursion (and (eemacs--code-above-code) (looking-at-p ".*\\_<\\(?:extends\\|implements\\)[ \t]*$")))) (current-indentation) (+ (eemacs--code-anchor) (eemacs--code-on))))))
                    ((and (<= (length word) 3) (not (and (plist-get (eemacs--code-blocks) :ends) (string-match-p "\\`[|:?]" word))) (string-match-p (concat eemacs--code-goes-on-from "\\'") word))
                     (save-excursion
                       (and (eemacs--code-above-code)
                            (let* ((line (save-excursion (eemacs--code-line))) (inside (eemacs--code-in-parentheses-p)) (begins (save-excursion (eemacs--code-goto-anchor))) (col (eemacs--code-anchor)))
                              (cond ((string-match-p "[;,{(]\\'\\|\\[\\'" line) nil)
                                    ((string-match-p eemacs--code-goes-on-from begins) col)
                                    ((and inside (memq char '(?& ?|))) nil)
                                    ((and (string-prefix-p ":" word) (not (string-match-p "\\`\\?" begins)) (not (and (eemacs--code-is "cpp") (string-suffix-p ")" line)))) nil)
                                    ((and (eemacs--code-is "gleam") (string-prefix-p "|>" word)) col)
                                    (t (+ col (eemacs--code-on t)))))))))))
    (when col (setq eemacs--code-moved (cons bol col)) t)))

(defun eemacs--code-indent-line ()
  (let ((col (eemacs--code-indentation)))
    (cond ((null col) 'noindent)
          ((<= (current-column) (current-indentation)) (indent-line-to col))
          (t (save-excursion (indent-line-to col))))))

(defun eemacs--code-aligned-column (sign)
  "The column of the last line above that begins with SIGN and holds what is on this one; the `switch' it is the first of; or nil."
  (save-excursion
    (let* ((bol (line-beginning-position)) (open (nth 1 (syntax-ppss bol))) (blocks (eemacs--code-blocks)) (re (concat "[ \t]*" (regexp-quote sign) "\\(?:[^|]\\|$\\)")) (from (and (eemacs--code-above) (not (looking-at-p ".*\\_<match\\_>.*\\_<with[ \t]*$")) (not (eemacs--code-opens-p (save-excursion (eemacs--code-line)) blocks)) (current-indentation))) found)
      (while (and from (not found) (> (point) (or open 0)))
        (cond ((and (<= (current-indentation) from) (looking-at-p re)) (setq found (current-indentation)))
              (t (setq from (min from (current-indentation))) (unless (eemacs--code-above) (setq from nil)))))
      (or found (and open (eq (char-after open) ?{) (progn (goto-char open) (looking-back "\\_<switch\\_>[^\n]*" (line-beginning-position))) (current-indentation))))))
(defun eemacs--code-soft-here-p (line blocks)
  "Is this line, LINE, a part of its block (`1 ->'), and no more: not what a bracket on it opens?"
  (and (eemacs--code-word-p line blocks :soft) (eq (nth 1 (save-excursion (syntax-ppss (line-beginning-position)))) (nth 1 (save-excursion (syntax-ppss (line-end-position)))))))
(defun eemacs--code-block-electric (blocks)
  "A character was typed: does the first word of its line close a block of BLOCKS now, or no longer?"
  (let* ((bol (line-beginning-position)) (word (buffer-substring-no-properties (save-excursion (back-to-indentation) (min (point) (point-max))) (point))) col)
    (cond ((and (eolp) (memq (char-before) '(?> ?\s)) (eemacs--code-soft-here-p (eemacs--code-line) blocks)) t)   ; `_ ->', `Case '
          ((setq col (cond ((string-empty-p word) nil)
                           ((and (eemacs--code-is "asm") (string-match-p "\\`[[:alnum:]_.$@%?]+:\\'" word)) 0)   ; a label
                           ((and (equal word "when ") (eemacs--code-is "elixir"))   ; (under the name, as mix format has it)
                            (save-excursion (and (eemacs--code-above) (looking-at "[ \t]*\\(def[a-z]*[ \t]+\\)") (+ (current-indentation) (length (match-string 1))))))
                           ((and (equal word "with") (eemacs--code-is "fsharp"))   ; (a `try', and no property's `with get')
                            (save-excursion (let ((col (current-indentation)) (more t))
                                              (while (and more (eemacs--code-above)) (when (< (current-indentation) col) (setq more nil)))
                                              (and (not more) (string-match-p "\\_<try\\'" (save-excursion (eemacs--code-line))) (current-indentation)))))
                           ((and (eemacs--code-is "nix") (member word '("++" "//" "&&" "||" "''")))
                            (save-excursion
                              (if (equal word "''")   ; the end of a string
                                  (let ((from (nth 8 (syntax-ppss bol)))) (and from (not (nth 3 (syntax-ppss (+ bol (current-indentation) 2)))) (progn (goto-char from) (current-indentation))))
                                (and (eemacs--code-above) (+ (current-indentation) (if (string-match-p "\\`[^][ \t(){};=]+[ \t]*=[ \t]*[^= \t]" (save-excursion (eemacs--code-line))) standard-indent 0))))))
                           ((and (plist-get blocks :starts) (string-match-p (concat "\\`\\(?:" (plist-get blocks :starts) "\\)\\'") word)
                                 (save-excursion (and (eemacs--code-above) (string-match-p (concat "\\`\\(?:" (plist-get blocks :one) "\\)\\'") (save-excursion (eemacs--code-line))) (current-indentation)))))
                           ((and (plist-get blocks :heads) (let ((case-fold-search t)) (string-match-p (concat "\\`\\(?:" (plist-get blocks :heads) "\\)\\'") word)))
                            (save-excursion (let ((col (current-indentation)) found)
                                              (while (and (not found) (> col 0) (eemacs--code-above))
                                                (when (< (current-indentation) col)
                                                  (setq col (current-indentation) found (if (eemacs--code-word-p (eemacs--code-line) blocks :section) col 'no))))
                                              (and (numberp found) found))))
                           ((and (plist-get blocks :margin) (string-match-p (concat "\\`\\(?:" (plist-get blocks :margin) "\\)\\'") word)) 0)
                           ((and (plist-get blocks :under) (string-match-p (concat "\\`\\(?:" (plist-get blocks :under) "\\|[]})]\\)\\'") word))
                            (save-excursion (when-let* ((open (nth 1 (syntax-ppss bol)))) (goto-char open) (and (string-match-p "[^ \t]" (buffer-substring (1+ open) (line-end-position))) (current-column)))))
                           ((and (equal word (plist-get blocks :align)) (eemacs--code-aligned-column word)))
                           ((and (plist-get blocks :leads) (string-match-p (concat "\\`" (plist-get blocks :leads) "\\'") word)) (save-excursion (and (eemacs--code-above) (+ (current-indentation) (if (string-match-p (concat "\\`" (plist-get blocks :leads)) (save-excursion (eemacs--code-line))) 0 standard-indent)))))))
           (setq eemacs--code-moved (cons bol col)) t)
          ((or (string-match-p "[ \t]" word) (string-empty-p word)) nil)
          ((eemacs--code-word-p word blocks :close :between)
           (unless (eq (car eemacs--code-moved) bol) (setq eemacs--code-moved (cons bol (current-indentation))))
           t)
          ;; (it was one a letter ago)
          ((and (eq (car eemacs--code-moved) bol) (> (length word) 1) (eemacs--code-word-p (substring word 0 -1) blocks :close :between)) t))))
(defun eemacs--code-electric (char)
  "CHAR was typed: does its line belong at another column now?"
  (let ((blocks (eemacs--code-blocks)))
    (or (and blocks (eemacs--code-block-electric blocks))
        (and (equal eemacs--code-comment "//") (eemacs--code-brace-electric char)))))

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
  (add-hook 'electric-indent-functions #'eemacs--code-electric nil t)
  ;; (nothing here reformats a file: a continued statement, or a block that
  ;; has no brackets, is laid out by its writer)
  (setq-local indent-region-function #'ignore)
  (setq-local imenu-generic-expression eemacs--code-imenu)
  (setq-local parse-sexp-ignore-comments t))

(defconst eemacs--one-character-ticks '("rust" "kotlin" "scala" "zig" "d" "go" "odin" "hare" "vala" "fsharp" "ron" "carbon" "koka" "reason" "cairo" "move" "noir" "julia" "nim" "crystal")
  "The languages that write a character in ticks, and no string: a Rust 'a is a lifetime.")
(defun eemacs--code-ticks (beg end)
  "Between BEG and END, a ' that opens nothing is no quote: don't, 'a, x'."
  (let ((one (member (eemacs--code-id) eemacs--one-character-ticks)))
    (goto-char beg)
    (while (search-forward "'" end t)
      (let ((at (1- (point))))
        (unless (nth 8 (save-excursion (syntax-ppss at)))
          (goto-char at)
          (if (and (or one (not (memq (char-syntax (or (char-before) ?\s)) '(?w ?_))) (eemacs--code-is "rexx") (looking-back "\\_<[[:alpha:]]\\{1,2\\}" (max (point-min) (- at 3))))   ; (r'...')
                   (looking-at (if one "'\\(?:[^'\\\n]\\|\\\\[^\n']+\\|\\\\'\\)'" "'\\(?:[^'\\\n]\\|\\\\.\\)*'")))
              (goto-char (match-end 0))
            (put-text-property at (1+ at) 'syntax-table '(1))
            (forward-char 1)))))))
(defun eemacs--code-nix-strings (beg end)
  "Between BEG and END, what is in Nix's ''...'' is a string: the brackets and quotes of the script in it are not Nix's."
  (goto-char beg)
  (let ((in (eq t (nth 3 (syntax-ppss beg)))))
    (while (search-forward "''" end t)
      (let ((at (- (point) 2)))
        (cond ((and in (memq (char-after) '(?\' ?$ ?\\))) (forward-char 1))   ; ''' ''${ ''\n
              ((and (not in) (or (nth 8 (save-excursion (syntax-ppss at))) (memq (char-syntax (or (char-before at) ?\s)) '(?w ?_)))))
              (t (setq at (if in (1+ at) at) in (not in))
                 (put-text-property at (1+ at) 'syntax-table '(15))))))))

(defun eemacs--code-setup (comment id &optional open close)
  "The buffer's language is ID, and begins a comment with COMMENT.
Where a line has none (\"\"), OPEN and CLOSE go around it."
  (setq eemacs--code-comment comment eemacs--code-language id)
  (set-syntax-table (eemacs--code-syntax comment open))
  (when (eq (char-syntax ?\') ?\") (setq-local syntax-propertize-function #'eemacs--code-ticks parse-sexp-lookup-properties t))
  (when (equal id "nix") (setq-local syntax-propertize-function #'eemacs--code-nix-strings parse-sexp-lookup-properties t))
  (setq-local comment-use-syntax (and (not (string-empty-p comment)) (or (member comment '("//" "--" "(*")) (and (length= comment 1) (not (equal comment "\"")))) t))
  (pcase comment
    ("" (when (and open (not (string-empty-p open)))
          (setq-local comment-start (concat open " ") comment-end (concat " " close)
                      comment-start-skip (concat (regexp-quote open) "+[ \t]*") comment-end-skip (concat "[ \t]*" (regexp-quote close)))))
    ("//" (setq-local comment-start "// " comment-end "" comment-start-skip "\\(?://+\\|/\\*+\\)[ \t]*"))
    ("(*" (setq-local comment-start "(* " comment-end " *)" comment-start-skip "(\\*+[ \t]*" comment-end-skip "[ \t]*\\*+)"))
    (_ (setq-local comment-start (concat comment " ") comment-end ""
                   comment-start-skip (concat (regexp-quote comment) "+[ \t]*"))
       ;; a line of Lisp or Erlang is commented with two (;; %%)
       (when (member comment '(";" "%")) (setq-local comment-add 1))))
  ;; a closing bracket typed first on its line goes under what it closes
  (setq-local electric-indent-chars (if (member comment '("//" "#")) '(?\n ?\} ?\) ?\]) '(?\n))))

;; Python's own sets what a `def' takes two levels in, and it and Perl's leave a ) that begins a line a
;; level in from what it closes: no formatter for them has either
(defvar python-indent-def-block-scale)
(defun eemacs--closer-electric (char)
  "CHAR closed a bracket, first on its line: the line goes under the one that opened it."
  (and (memq char '(?\) ?\] ?\})) (save-excursion (goto-char (1- (point))) (skip-chars-backward " \t") (bolp))))
(defun eemacs--closer-indent (indent &rest args)
  "Around the mode's INDENT: a line that begins with a closing bracket goes under the line that opened it."
  (let ((open (save-excursion (back-to-indentation) (and (looking-at-p "[])}]") (nth 1 (syntax-ppss))))))
    (if (and open (save-excursion (goto-char (1+ open)) (looking-at-p "[ \t]*\\(?:#.*\\)?$")))
        (let ((col (save-excursion (goto-char open) (current-indentation)))) (if (<= (current-column) (current-indentation)) (indent-line-to col) (save-excursion (indent-line-to col))))
      (apply indent args))))
(defun eemacs--closers-out ()
  (when (bound-and-true-p eemacs-beginner)
    (if (derived-mode-p 'python-base-mode)
        (progn (setq-local python-indent-def-block-scale 1)
               ;; (after Python's own look at each character, which puts it back)
               (add-hook 'post-self-insert-hook (lambda () (when (and electric-indent-mode (eemacs--closer-electric last-command-event)) (funcall indent-line-function))) 95 t))
      (add-hook 'electric-indent-functions #'eemacs--closer-electric nil t))
    (add-function :around (local 'indent-line-function) #'eemacs--closer-indent)))
(dolist (hook '(python-base-mode-hook perl-mode-hook cperl-mode-hook)) (add-hook hook #'eemacs--closers-out))

;; Laid out by their blocks as the languages here are, and what is typed is what is there
(defconst eemacs--laid-out-as
  '(;; those that read a tree-sitter grammar lay a line out by the tree, and the tree of what is still
    ;; being typed is mostly errors: until its } was there, a function's lines were at the margin
    (c-ts-mode "c" "//") (c++-ts-mode "cpp" "//") (java-ts-mode "java" "//") (csharp-ts-mode "csharp" "//") (js-ts-mode "javascript" "//") (typescript-ts-mode "typescript" "//")
    (tsx-ts-mode "typescriptreact" "//") (json-ts-mode "json" "//") (css-ts-mode "css" "/*") (go-ts-mode "go" "//") (go-mod-ts-mode "gomod" "//") (rust-ts-mode "rust" "//") (php-ts-mode "php" "//")
    (lua-ts-mode "lua" "--") (ruby-ts-mode "ruby" "#") (yaml-ts-mode "yaml" "#") (toml-ts-mode "toml" "#") (dockerfile-ts-mode "dockerfile" "#") (cmake-ts-mode "cmake" "#") (elixir-ts-mode "elixir" "#")
    ;; Emacs's older ones for C, C++, Java and C# are GNU's way: a { half a level in under its `if',
    ;; what a lambda does two levels in, an argument under the bracket
    (c-mode "c" "//") (c++-mode "cpp" "//") (java-mode "java" "//") (objc-mode "objc" "//") (csharp-mode "csharp" "//") (js-json-mode "json" "//") (js-mode "javascript" "//")
    ;; SQL's lines a new line up with a word of the line above; Pascal's, Verilog's and VHDL's
    ;; move a line, add one or ask for the parts of an `if' while it is typed
    ;; an assembler's puts a comment, and what follows one, at the eighth column
    (asm-mode "asm" "#") (sql-mode "sql" "--") (pascal-mode "pascal" "//") (opascal-mode "pascal" "//") (verilog-mode "verilog" "//") (vhdl-mode "vhdl" "--") (f90-mode "fortran" "!") (lua-mode "lua" "--") (awk-mode "awk" "#") (conf-toml-mode "toml" "#"))
  "Emacs's modes whose lines go where this file's go: (MODE ID COMMENT).")
(defun eemacs--lay-out ()
  "In a mode of `eemacs--laid-out-as'."
  (when-let* (((bound-and-true-p eemacs-beginner)) (row (cl-find-if #'derived-mode-p eemacs--laid-out-as :key #'car)))
    (setq-local indent-line-function #'eemacs--code-indent-line eemacs--code-comment (nth 2 row) eemacs--code-laid-out-as (nth 1 row)
                electric-indent-inhibit nil electric-indent-chars '(?\n ?\} ?\) ?\]))
    (when (boundp 'c-electric-flag) (setq-local c-electric-flag nil))
    ;; (an assembler's `;' went to the 32nd column as it was typed)
    (when (derived-mode-p 'asm-mode) (dolist (c '(?: ?\; ?#)) (local-set-key (vector c) #'self-insert-command)))
    ;; (the don't of a tag's text opened a string to the end of the file)
    (when (member (nth 1 row) '("typescriptreact" "javascript"))
      (let ((own syntax-propertize-function))
        (setq-local parse-sexp-lookup-properties t
                    syntax-propertize-function (if own (lambda (beg end) (funcall own beg end) (eemacs--code-ticks beg end)) #'eemacs--code-ticks))))
    (add-hook 'electric-indent-functions #'eemacs--code-electric nil t)
    (when (and (memq (car row) '(pascal-mode opascal-mode verilog-mode vhdl-mode)) (current-local-map))
      (let ((keys (make-sparse-keymap)))
        (set-keymap-parent keys (current-local-map))
        (dolist (c '(electric-pascal-semi-or-dot electric-pascal-colon electric-pascal-equal electric-pascal-hash electric-verilog-semi electric-verilog-colon electric-verilog-tick electric-verilog-star electric-verilog-pound
                     vhdl-electric-space vhdl-electric-comma vhdl-electric-dash vhdl-electric-open-bracket vhdl-electric-close-bracket vhdl-electric-quote vhdl-electric-semicolon vhdl-electric-period vhdl-electric-equal))
          (define-key keys (vector 'remap c) #'self-insert-command))
        (dolist (c '(electric-pascal-terminate-line electric-verilog-terminate-line vhdl-electric-return)) (define-key keys (vector 'remap c) #'newline))
        (use-local-map keys)))))
(dolist (row eemacs--laid-out-as) (add-hook (intern (format "%s-hook" (car row))) #'eemacs--lay-out))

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

;;; The rest of the languages, and the rest of the names

;; Every other language GitHub knows (COBOL, Gherkin, Motoko and 350 more) is a row in
;; src/core/more_languages.inc, as are the names the languages above go by that no mode is
;; told of (bashrc, cpanfile).  They are looked at when a file would else be plain text: not
;; one of them costs a file of another language anything.
(declare-function eemacs--file-language "engine.cpp") (declare-function eemacs--more-languages "engine.cpp")
(defun eemacs--more-mode (facts)
  "The mode of a language of the rest, FACTS its (NAME ID LINE OPEN CLOSE); made when it is first wanted."
  (pcase-let* ((`(,name ,id ,line ,open ,close) facts) (mode (intern (format "eemacs-%s-mode" id))))
    (unless (get mode 'eemacs-made)
      (put mode 'eemacs-made t)
      (eval `(define-derived-mode ,mode eemacs-code-mode ,name
               ,(format "%s: its comments, brackets and words." name)
               (eemacs--code-setup ,line ,id ,open ,close))
            t))
    mode))
(defun eemacs--mode-of-the-rest (&rest _)
  "After Emacs found no mode for the file: is it of a language of the rest?"
  (when (and (eq major-mode 'fundamental-mode) buffer-file-name (not (bound-and-true-p eemacs-plain-mode)) (fboundp 'eemacs--file-language))
    (pcase (eemacs--file-language (file-name-sans-versions buffer-file-name))
      ((and (pred stringp) mode) (let ((m (intern mode))) (when (fboundp m) (set-auto-mode-0 m))))
      ((and (pred consp) facts) (set-auto-mode-0 (eemacs--more-mode facts))))))
(advice-add 'set-auto-mode :after #'eemacs--mode-of-the-rest '((name . eemacs-the-rest)))

;;; Endings that more than one language has: what is in the file says which

(defconst eemacs--by-content
  ;; (ENDING (REGEXP . LANGUAGE)...): the first that is in the file's beginning.  LANGUAGE is a
  ;; mode, or the id of a language of the rest.  None: the ending's usual one.
  '(("m" ("^[ \t]*\\(?:@\\(?:interface\\|class\\|protocol\\|property\\|end\\|implementation\\|import\\)\\_>\\|#\\(?:import\\|include\\)\\_>\\)" . nil)
     ("^:-[ \t]*module" . "mercury") ("^[ \t]*\\(?:BeginPackage\\[\\|Needs\\[\\|(\\*\\)\\|[[:alnum:]]\\[[^]\n]*_[^]\n]*\\][ \t]*:=" . "wolfram-language")
     ("^[ \t]*\\(?:%\\|function\\_>\\|classdef\\_>\\|clear\\_>\\|clc\\_>\\)\\|[^;\n]=[^=\n]*;[ \t]*$" . octave-mode) ("^[ \t]*;" . "m"))
    ("h" ("^[ \t]*@\\(?:interface\\|protocol\\|property\\|class\\|import\\)\\_>\\|^#import\\_>" . objc-mode))
    ("pl" ("^[^#\n]*[[:alnum:])]?[ \t]*:-\\(?:[ \t]\\|$\\)" . prolog-mode) ("^[ \t]*\\(?:use[ \t]+v6\\|unit[ \t]+\\(?:module\\|class\\)\\)" . eemacs-raku-mode))
    ("pm" ("^[ \t]*\\(?:use[ \t]+v6\\|\\(?:unit[ \t]+\\)?\\(?:role\\|grammar\\)[ \t]\\)" . eemacs-raku-mode))
    ("v" ("^[ \t]*\\(?:Require\\|Theorem\\|Lemma\\|Definition\\|Inductive\\|Fixpoint\\|Section\\|Module\\|Proof\\|Qed\\|From\\|Notation\\)\\_>[^;\n]*\\.?[ \t]*$" . "rocq-prover")
     ("^\\(?:pub[ \t]+\\)?\\(?:fn\\|struct\\|enum\\|const\\)[ \t]+[^;\n]*[{(]\\|^module[ \t]+[[:lower:]_]+[ \t]*$\\|^import[ \t]+[[:lower:]_.]+[ \t]*$" . "v"))
    ("fs" ("^:[ \t]\\|^\\\\[ \t]" . "forth") ("^[ \t]*\\(?:#version\\|precision\\|uniform\\|varying\\|void main\\)\\_>" . eemacs-glsl-mode))
    ("fr" ("^:[ \t]\\|^\\\\[ \t]" . "forth")) ("f" ("^:[ \t]\\|^\\\\[ \t]" . "forth"))
    ("cls" ("^VERSION [0-9.]+ CLASS\\|^Attribute VB_\\|^[ \t]*Option Explicit" . "vba")
     ("^[ \t]*\\(?:public\\|private\\|global\\|@isTest\\|virtual\\|abstract\\)[^\n]*\\_<\\(?:class\\|interface\\|enum\\)\\_>" . eemacs-apex-mode)
     ("^[ \t]*\\(?:USING\\|CLASS\\)[ \t][^\n]*[.:][ \t]*$" . "openedge-abl"))
    ("ts" ("\\`[ \t\n]*<\\(?:\\?xml\\|!DOCTYPE TS\\|TS\\_>\\)" . nxml-mode))
    ("r" ("\\_<\\(?:REBOL\\|Rebol\\|rebol\\)[ \t]*\\[" . "rebol"))
    ("d" ("^[^ \t\n:]+\\.o[ \t]*:\\|\\\\$" . makefile-gmake-mode) ("^\\(?:#pragma[ \t]+D\\_>\\|BEGIN\\|END\\|[[:alnum:]$*]*:[[:alnum:]*]*:[[:alnum:]*]*:\\)" . "dtrace"))
    ("inc" ("<\\?\\(?:php\\|=\\)" . eemacs-php-mode) ("^[ \t]*\\(?:#include\\|#define\\|//\\|/\\*\\)" . c++-mode) ("^[ \t]*\\(?:SELECT\\|CREATE\\|INSERT\\)\\_>" . sql-mode)
     ("^[ \t]*[[:upper:]_]+\\(?:_[[:lower:]-]+\\)?[ \t]*[?:+]?=" . "bitbake") ("^[ \t]*;" . asm-mode) ("^[ \t]*\\(?:unit\\|procedure\\|{\\$\\)" . pascal-mode))
    ("l" ("^\\(?:%[{%xs]\\|<[[:upper:]*]+>\\)" . c-mode))
    ("sw" ("^[ \t]*\\(?:contract\\|script\\|predicate\\|library\\);" . "sway"))
    ("cs" ("![ \t]*$" . "smalltalk"))
    ("cl" ("^(\\(?:def\\|in-package\\|require\\|load\\|use-package\\)" . lisp-mode) ("^[ \t]*class[ \t][^\n]*\\(?:inherits\\|{\\)" . "cool"))
    ("e" ("^#![^\n]*rune\\|^pragma\\.\\|^def [[:alnum:]]+ :=" . "e") ("^[ \t]*\\(?:feature\\|class\\|note\\|indexing\\)\\_>" . "eiffel") ("^[ \t]*\\(?:include\\|global\\|public\\|procedure\\|function\\)\\_>" . "euphoria"))
    ("t" ("^[ \t]*\\(?:use\\|package\\|my\\|is(\\|ok(\\|plan\\)\\_>" . perl-mode) ("^[ \t]*\\(?:terra\\|local\\)\\_>" . "terra") ("^[ \t]*\\(?:var\\|proc\\|procedure\\|put\\)\\_>" . "turing") ("" . perl-mode))
    ("pro" ("^[^#%\n]*:-" . prolog-mode) ("^-\\(?:keep\\|dont\\|optimiz\\|repackage\\)" . "proguard") ("^[ \t]*\\(?:pro\\|function\\|PRO\\|FUNCTION\\)[ \t]+[[:alnum:]_:]+[ \t]*\\(?:,\\|$\\)" . "idl")
     ("^[ \t]*[[:upper:]]+[ \t]*[-+*]?=\\|^[ \t]*include(" . "qmake"))
    ("gs" ("^uses[ \t]+[[:alpha:].]+" . "gosu") ("" . js-mode))
    ("as" ("^[ \t]*\\(?:package\\_>\\|import[ \t][^\n]*;\\)\\|\\_<var[ \t]+[[:alnum:]_]+[ \t]*:" . "actionscript") ("" . "angelscript"))
    ("tpl" ("" . mhtml-mode))
    ("asc" ("^\\(?:=+[ \t]\\|:[[:alnum:]-]+:\\)" . eemacs-asciidoc-mode) ("^[ \t]*\\(?:function\\|import\\|export\\)\\_>" . "ags-script"))
    ("b" ("^implement[ \t]" . "limbo") ("\\`[^[:alnum:]]*[][<>+.,-]\\{8\\}" . "brainfuck") ("\\_<\\(?:extrn\\|auto\\)\\_>" . c-mode))
    ("w" ("^@[ *c]" . c-mode) ("^&\\(?:ANALYZE\\|Scoped\\|IF\\)\\|^[ \t]*\\(?:DEFINE\\|CREATE\\)[ \t]" . "openedge-abl"))
    ("n" ("^[ \t]*\\(?:using\\|namespace\\|module\\|class\\)[ \t]" . "nemerle") ("^\\.\\\\?[\"[:upper:]]" . nroff-mode))
    ("msg" ("^[ \t]*\\(?:message\\|packet\\|cplusplus\\|namespace\\|simple\\|module\\)\\_>[^\n]*[{;]?$" . c++-mode)
     ("^[ \t]*\\(?:#\\|[[:alnum:]_/]+\\(?:\\[[0-9]*\\]\\)?[ \t]+[[:alpha:]][[:alnum:]_]*[ \t]*\\(?:$\\|=\\|#\\)\\)" . "ros-interface"))
    ("toc" ("^##[ \t]*[[:alpha:]-]+:" . conf-unix-mode) ("^\\\\contentsline" . latex-mode)) ("rnw" ("\\\\documentclass\\|^<<" . latex-mode))
    ("dsc" ("^\\(?:Format\\|Source\\|Binary\\|Maintainer\\):" . conf-colon-mode) ("^[[:alpha:]_]+:[ \t]*$" . eemacs-yaml-mode))
    ("sls" ("^[^(; \t\n][^(\n]*:[ \t]*$\\|^{%" . eemacs-yaml-mode)) ("mc" ("^[ \t]*\\(?:using\\|import\\)[ \t]+Toybox\\|^[ \t]*\\(?:function\\|class\\)[ \t][^\n]*{" . "monkey-c"))
    ("moo" ("^@\\(?:verb\\|program\\|create\\|property\\|prop\\)\\_>" . "moocode")) ("ms" ("^[ \t]*\\.\\(?:macro\\|text\\|globl?\\|word\\|data\\|section\\)\\_>" . asm-mode) ("^[ \t]*\\(?:fn\\|function\\|local\\|global\\|rollout\\|utility\\)[ \t]\\|^--" . "maxscript"))
    ("mcr" ("" . "maxscript")) ("x" ("^%\\(?:hook\\|ctor\\|orig\\|group\\|new\\|init\\)\\_>" . objc-mode)) ("j" ("^\\.\\(?:class\\|method\\|super\\|source\\|bytecode\\)[ \t]" . "jasmin"))
    ("gd" ("^#[#WYA]\\|^Declare[[:alpha:]]+(" . "gap")) ("gi" ("^#[#WYA]\\|^Install[[:alpha:]]+(" . "gap")) ("tst" ("^gap>\\|^#[#@]" . "gap")) ("g" ("^#[#WYA]\\|^SetPackageInfo(\\|:=" . "gap"))
    ("ch" ("^data [[:upper:]]\\|^def [^\n]*=" . "charity") ("^[ \t]*#\\(?:x?command\\|x?translate\\|define\\|include\\)" . "xbase")) ("avs" ("^[ \t]*#\\|(" . "avisynth")) ("arc" ("^[ \t]*[(;]" . lisp-mode))
    ("xm" ("^%\\(?:hook\\|ctor\\|orig\\|group\\|init\\)" . objc-mode)) ("xi" ("^%\\(?:hook\\|ctor\\|orig\\|group\\|init\\)" . objc-mode)) ("svx" ("^\\*[[:lower:]]+" . "survex-data"))
    ("csd" ("<CsoundSynthesizer>" . "csound")) ("in" ("^AC_\\(?:INIT\\|PREREQ\\)\\|^[ \t]*\\(?:dnl\\_>\\|m4_\\)" . autoconf-mode))
    ("bf" ("^[ \t]*\\(?:using\\|namespace\\)\\_>" . "beef")) ("nl" ("(define\\_>" . "newlisp")) ("sc" ("^[ \t]*\\(?:SynthDef\\|+[ \t]\\)\\|{[ \t]*|" . "supercollider"))
    ("mod" ("^[ \t]*\\(?:NEURON\\|UNITS\\|PARAMETER\\)\\_>" . "nmodl") ("^module[ \t]" . eemacs-gomod-mode))
    ("rs" ("^#pragma[ \t]+\\(?:version\\|rs\\)" . c-mode)) ("bs" ("^[ \t]*\\(?:sub\\|function\\|import\\)\\_>" . "brighterscript"))))
(defvar eemacs--content-found nil "What `eemacs--by-content-p' found the file to be.")
(defun eemacs--by-content-p ()
  "Has the visited file an ending of several languages, and is it of one that isn't the usual one?"
  (when-let* ((name buffer-file-name) (ending (downcase (or (file-name-extension (file-name-sans-versions name)) ""))) (rows (cdr (assoc ending eemacs--by-content)))
              ((not (and (equal ending "tpl") (file-name-extension (file-name-base name))))))   ; (user_data.sh.tpl is a script)
    (save-excursion
      (let ((case-fold-search nil) (end (min (point-max) (+ (point-min) 12000))) (found 'none))
        (while (and rows (eq found 'none))
          (goto-char (point-min))
          (when (re-search-forward (caar rows) end t) (setq found (cdar rows)))
          (setq rows (cdr rows)))
        (and (not (memq found '(none nil))) (setq eemacs--content-found found) t)))))
(defun eemacs--by-content-mode ()
  "The mode of what `eemacs--by-content-p' found."
  (let ((found eemacs--content-found))
    (cond ((stringp found)
           (when-let* ((facts (cl-find found (eemacs--more-languages) :key #'cadr :test #'equal))) (funcall (eemacs--more-mode facts))))
          ((and found (fboundp found)) (set-auto-mode-0 found)))))
(add-to-list 'magic-mode-alist '(eemacs--by-content-p . eemacs--by-content-mode))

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
  (add-to-list 'eglot-server-programs '((eemacs-vue-mode :language-id "vue") . eemacs--vue-contact))   ; (these are HTML to Emacs too)
  (add-to-list 'eglot-server-programs '((eemacs-astro-mode :language-id "astro") . eemacs--astro-contact))
  (add-to-list 'eglot-server-programs '((java-mode java-ts-mode) . eemacs--java-contact))
  (add-to-list 'eglot-server-programs '((eemacs-powershell-mode :language-id "powershell") . eemacs--powershell-contact))
  ;; SCSS and Less are CSS to Emacs, and were read as it: every nested rule an error
  (add-to-list 'eglot-server-programs '(((scss-mode :language-id "scss") (less-css-mode :language-id "less") (css-mode :language-id "css")
                                         (css-ts-mode :language-id "css"))
                                        . ("vscode-css-language-server" "--stdio")))
  ;; one server for a project's JavaScript and TypeScript, with a grammar or without
  (when-let* ((js (seq-find (lambda (e) (and (consp (car e)) (member '(js-mode :language-id "javascript") (car e)))) eglot-server-programs)))
    (setq eglot-server-programs
          (cl-substitute (cons (append '((eemacs-typescriptreact-mode :language-id "typescriptreact")
                                         (eemacs-typescript-mode :language-id "typescript"))
                                       (car js))
                               (cdr js))
                         js eglot-server-programs)))
  ;; (eglot names none for these)
  (dolist (e '(((awk-mode :language-id "awk") . ("awk-language-server"))
               ((nxml-mode :language-id "xml") . ("lemminx"))
               (sql-mode . ("sqls"))
               ((asm-mode :language-id "asm") . ("asm-lsp"))
               (((verilog-mode :language-id "systemverilog") (verilog-ts-mode :language-id "systemverilog")) . ("slang-server"))
               ((vhdl-mode vhdl-ts-mode) . ("vhdl_ls"))
               ((eemacs-markdown-mode :language-id "markdown") . ("marksman" "server"))))
    (add-to-list 'eglot-server-programs e t)))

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
             ("\\.\\(?:vy\\|xsh\\)\\'\\|/\\(?:wscript\\|BUCK\\)\\'" . python-mode)
             ("/\\(?:web\\|app\\|packages\\|nuget\\)\\(?:\\.[[:alnum:]]+\\)?\\.config\\'" . nxml-mode)
             ("\\.\\(?:ebuild\\|eclass\\|bats\\)\\'\\|/\\(?:APKBUILD\\|\\.envrc\\)\\'" . sh-mode)
             ("\\.\\(?:luau\\|rockspec\\|nse\\|wlua\\)\\'" . lua-mode) ("\\.psgi\\'" . perl-mode)
             ("\\.\\(?:sls\\|cff\\)\\'\\|/\\.\\(?:clang-format\\|clang-tidy\\|clangd\\|condarc\\|gemrc\\)\\'\\|/pubspec\\.lock\\'"
              . eemacs--yaml-ts-mode-or-small)
             ("\\.vue\\'" . eemacs-vue-mode) ("\\.svelte\\'" . eemacs-svelte-mode) ("\\.astro\\'" . eemacs-astro-mode)
             ("\\.\\(?:erb\\|hbs\\|handlebars\\|mustache\\|njk\\|twig\\|liquid\\|ejs\\|cshtml\\|razor\\|jsp\\)\\'" . mhtml-mode)
             ;; a template of a file is that kind of file: nginx.conf.j2, config.yaml.example
             ("\\.\\(?:j2\\|jinja2?\\|tmpl\\|tpl\\|template\\|example\\|sample\\|dist\\)\\'" nil t)))
  (add-to-list 'auto-mode-alist e t))

(add-to-list 'auto-mode-alist '("\\.blade\\.php\\'" . mhtml-mode))   ; (before .php)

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

;; whatever is called config is settings to Emacs: config.fish, next.config.mjs and
;; tailwind.config.cjs too.  What the ending says goes before that
(add-to-list 'auto-mode-alist '("/\\(?:hosts\\|robots\\)\\.txt\\'" . conf-unix-mode))
(add-to-list 'auto-mode-alist '("/\\(?:[[:alnum:]_.-]*requirements\\(?:[._-][[:alnum:]_.-]*\\)?\\|constraints\\)\\.txt\\'" . eemacs-requirements-mode))
(when-let* ((config (cl-find-if (lambda (e) (and (eq (cdr e) 'conf-mode-maybe) (string-match-p (car e) "/config.x"))) auto-mode-alist)))
  (setq auto-mode-alist (append (delq config auto-mode-alist) (list config))))

;; cc-mode looks at the start of each statement it is told of for a C++20 module's words, by walking back over the
;; whole file as one opens, when a raw string with a bracket in it still trips that walk: half the time a file of
;; 100 kB took to open.  It does nothing where no statement of the file starts with such a word.
(defun eemacs--c++-modules-p ()
  "May a statement of this C++ file start with `import', `module' or `export'?"
  (save-excursion
    (goto-char (point-min))
    (let (found)
      (while (and (not found) (re-search-forward c-module-key nil t))
        (save-excursion
          (goto-char (match-beginning 0))
          (skip-chars-backward " \t")
          (setq found (or (bolp) (memq (char-before) '(?\; ?{ ?} ?\) ?: ?>)) (and (eq (char-before) ?/) (eq (char-before (1- (point))) ?*))))))
      (and found t))))
(with-eval-after-load 'cc-engine
  (advice-add 'c-before-after-change-check-c++-modules :around
              (lambda (f beg end &rest more)
                (when (or (< (- end beg) 5000) (eemacs--c++-modules-p)) (apply f beg end more)))
              '((name . eemacs-modules-there))))

(provide 'eemacs-languages)
;;; eemacs-languages.el ends here
