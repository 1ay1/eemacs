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
  ;; (pyright itself leaves imports as they were when a module is renamed)
  '(("basedpyright-langserver" "Python" (python-mode python-ts-mode) npm "basedpyright")
    ("basedpyright-langserver" "Python" (python-mode python-ts-mode) pip "basedpyright")
    ("typescript-language-server" "JavaScript and TypeScript"
     (js-mode js-ts-mode typescript-ts-mode tsx-ts-mode eemacs-typescript-mode eemacs-typescriptreact-mode)
     ;; (TypeScript 7 is the compiler alone: the server still wants the one before it)
     npm "typescript-language-server" "typescript@<7")
    ("vscode-json-language-server" "JSON" (js-json-mode json-ts-mode) npm "vscode-langservers-extracted")
    ("vscode-css-language-server" "CSS" (css-mode css-ts-mode) npm "vscode-langservers-extracted")
    ("svelteserver" "Svelte" (eemacs-svelte-mode) npm "svelte-language-server")
    ;; (version 3 leaves the script to a second server that the editor must carry its questions to; 2 is whole)
    ("vue-language-server" "Vue" (eemacs-vue-mode vue-mode) vue "@vue/language-server@2")
    ("astro-ls" "Astro" (eemacs-astro-mode) npm "@astrojs/language-server" "typescript@<7")
    ;; (before HTML's: a HEEx template is HTML to Emacs)
    ("expert" "Elixir" (eemacs-elixir-mode elixir-mode elixir-ts-mode heex-ts-mode)
     github "elixir-lang/expert" "/expert_linux_%N$" "expert_linux_*")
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
    ("fish-lsp" "fish" (eemacs-fish-mode fish-mode) npm "fish-lsp")
    ("purescript-language-server" "PureScript" (eemacs-purescript-mode purescript-mode) npm "purescript-language-server")
    ("some-sass-language-server" "Sass" (eemacs-sass-mode) npm "some-sass-language-server")
    ("fortls" "Fortran" (f90-mode fortran-mode) pip "fortls")
    ("gopls" "Go" (go-ts-mode go-mod-ts-mode eemacs-go-mode) go "golang.org/x/tools/gopls@latest")
    ;; published as a download for each kind of computer: REPOSITORY, which file of its
    ;; latest release (%A is x86_64 or aarch64, %X x64 or arm64, %M amd64 or aarch64,
    ;; %B x86_64 or arm64, %N amd64 or arm64, %U x86_64 or aarch_64, %S nothing or
    ;; -aarch64, %O: made for x86_64 only), where the program is in it.  A file
    ;; that is not among the release's own is given as its address, {v} the version.
    ("clangd" "C and C++" (c-mode c++-mode c-ts-mode c++-ts-mode c-or-c++-mode c-or-c++-ts-mode objc-mode)
     github "clangd/clangd" "/clangd-linux-[0-9.]+\\.zip$%O" "clangd_*/bin/clangd")
    ("rust-analyzer" "Rust" (rust-ts-mode eemacs-rust-mode)
     github "rust-lang/rust-analyzer" "/rust-analyzer-%A-unknown-linux-gnu\\.gz$" "rust-analyzer-*")
    ("lua-language-server" "Lua" (lua-mode lua-ts-mode)
     github "LuaLS/lua-language-server" "/lua-language-server-[0-9.]+-linux-%X\\.tar\\.gz$" "bin/lua-language-server")
    ("tombi" "TOML" (conf-toml-mode toml-ts-mode)
     github "tombi-toml/tombi" "/tombi-cli-[0-9.]+-%A-unknown-linux-musl\\.tar\\.gz$" "tombi*/tombi tombi")
    ("texlab" "LaTeX" (tex-mode bibtex-mode) github "latex-lsp/texlab" "/texlab-%A-linux\\.tar\\.gz$" "texlab")
    ("tinymist" "Typst" (eemacs-typst-mode)
     github "Myriad-Dreamin/tinymist" "/tinymist-%A-unknown-linux-gnu\\.tar\\.gz$" "tinymist*/tinymist tinymist")
    ;; (zls reads only the Zig it was made for: its makers say which one goes with
    ;; the zig that is here; with none here, the latest)
    ("zls" "Zig" (eemacs-zig-mode zig-mode zig-ts-mode)
     zig "https://releases.zigtools.org/v1/zls/select-version?zig_version={zig}&compatibility=only-runtime"
     "/zls-(%A-linux|linux-%A)-[^/]*\\.tar\\.xz$" "zls")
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
     "terraform-ls")
    ;; (an address with no version in it is asked no release for)
    ("jdtls" "Java" (java-mode java-ts-mode)
     github "" "https://download.eclipse.org/jdtls/snapshots/jdt-language-server-latest.tar.gz" "bin/jdtls")
    ("kotlin-lsp" "Kotlin" (eemacs-kotlin-mode)
     github "Kotlin/kotlin-lsp" "https://download.jetbrains.com/language-server/kotlin-server/{v}/kotlin-server-{v}%S.tar.gz"
     "kotlin-server-*/bin/intellij-server")
    ("lemminx" "XML" (nxml-mode) github "redhat-developer/vscode-xml" "/lemminx-linux-%U\\.zip$" "lemminx-linux-*")
    ("sqls" "SQL" (sql-mode) github "sqls-server/sqls" "/sqls-linux-[0-9.]+\\.zip$%O" "sqls")
    ("marksman" "Markdown" (eemacs-markdown-mode markdown-mode)
     github "artempyanykh/marksman" "/marksman-linux-%X$" "marksman-linux-*")
    ;; (one for each Erlang; the oldest's, which is listed first, runs on the later ones too)
    ("elp" "Erlang" (eemacs-erlang-mode erlang-mode)
     github "WhatsApp/erlang-language-platform" "/elp-linux-%A-unknown-linux-gnu-otp-[0-9.]+\\.tar\\.gz$" "elp")
    ("jsonnet-language-server" "Jsonnet" (eemacs-jsonnet-mode jsonnet-mode)
     github "grafana/jsonnet-language-server" "/jsonnet-language-server_[0-9.]+_linux_%N$" "jsonnet-language-server_*")
    ("cue" "CUE" (eemacs-cue-mode) github "cue-lang/cue" "/cue_v[0-9.]+_linux_%N\\.tar\\.gz$" "cue")
    ("jq-lsp" "jq" (eemacs-jq-mode) github "wader/jq-lsp" "/jq-lsp_[0-9.]+_linux_%N\\.tar\\.gz$" "jq-lsp")
    ("regal" "Rego" (eemacs-rego-mode) github "open-policy-agent/regal" "/regal_Linux_%B$" "regal_Linux_*")
    ("beancount-language-server" "Beancount" (eemacs-beancount-mode)
     github "polarmutex/beancount-language-server" "/beancount-language-server-linux-%X\\.gz$" "beancount-language-server-*")
    ("dhall-lsp-server" "Dhall" (eemacs-dhall-mode)
     github "dhall-lang/dhall-haskell" "/dhall-lsp-server-[0-9.]+-%A-linux\\.tar\\.bz2$" "bin/dhall-lsp-server")
    ("slangd" "HLSL" (eemacs-hlsl-mode) github "shader-slang/slang" "/slang-[0-9.]+-linux-%A\\.tar\\.gz$" "bin/slangd")
    ("slang-server" "Verilog" (verilog-mode verilog-ts-mode)
     github "hudson-trading/slang-server" "/slang-server-linux-%X\\.tar\\.gz$" "slang-server */slang-server */bin/slang-server")
    ("vhdl_ls" "VHDL" (vhdl-mode vhdl-ts-mode)
     github "VHDL-LS/rust_hdl" "/vhdl_ls-%A-unknown-linux-musl\\.zip$" "vhdl_ls-*/bin/vhdl_ls")
    ("ada_language_server" "Ada" (eemacs-ada-mode ada-mode ada-ts-mode)
     github "AdaCore/ada_language_server" "/als-[0-9.]+-linux-%X\\.tar\\.gz$"
     "integration/vscode/ada/*/linux/ada_language_server */ada_language_server")
    ("mesonlsp" "Meson" (eemacs-meson-mode meson-mode)
     github "JCWasmx86/mesonlsp" "/mesonlsp-%A-unknown-linux-musl\\.zip$" "mesonlsp */mesonlsp")
    ("nimlangserver" "Nim" (eemacs-nim-mode nim-mode)
     github "nim-lang/langserver" "/nimlangserver-linux-%N\\.tar\\.gz$" "nimlangserver */nimlangserver")
    ("crystalline" "Crystal" (eemacs-crystal-mode)
     github "elbywan/crystalline" "/crystalline_%A-unknown-linux-musl\\.gz$" "crystalline_*")
    ("serve-d" "D" (eemacs-d-mode) github "Pure-D/serve-d" "/serve-d_[0-9.]+-linux-%A\\.tar\\.xz$" "serve-d")
    ("asm-lsp" "assembly" (asm-mode) github "bergercookie/asm-lsp" "/asm-lsp-%A-unknown-linux-gnu\\.tar\\.gz$" "asm-lsp */asm-lsp")
    ("thriftls" "Thrift" (eemacs-thrift-mode) github "joyme123/thrift-ls" "/thriftls-linux-%N$" "thriftls-linux-*")
    ("wat_server" "WebAssembly Text" (eemacs-wat-mode wat-mode)
     github "g-plane/wasm-language-tools" "/wat_server-%B-linux\\.zip$" "wat_server")
    ("millet-ls" "Standard ML" (eemacs-sml-mode) github "azdavis/millet" "/millet-ls-%A-unknown-linux-gnu\\.gz$" "millet-ls-*")
    ("slint-lsp" "Slint" (eemacs-slint-mode) github "slint-ui/slint" "/slint-lsp-%A-unknown-linux-gnu\\.tar\\.gz$" "slint-lsp/slint-lsp")
    ("scarb" "Cairo" (eemacs-cairo-mode)
     github "software-mansion/scarb" "/scarb-v[0-9.]+-%A-unknown-linux-gnu\\.tar\\.gz$" "scarb-*/bin/scarb")
    ("bicep-langserver" "Bicep" (eemacs-bicep-mode) github "Azure/bicep" "/bicep-langserver\\.zip$" "Bicep.LangServer.dll")
    ("powershell-editor-services" "PowerShell" (eemacs-powershell-mode)
     github "PowerShell/PowerShellEditorServices" "/PowerShellEditorServices\\.zip$"
     "PowerShellEditorServices/Start-EditorServices.ps1")
    ;; made by the language's own package manager, in eemacs's folder
    ("csharp-ls" "C#" (csharp-mode csharp-ts-mode) dotnet "csharp-ls" "0.28.*")
    ("fsautocomplete" "F#" (eemacs-fsharp-mode) dotnet "fsautocomplete")
    ("ruby-lsp" "Ruby" (ruby-mode ruby-ts-mode) gem "ruby-lsp")
    ("metals" "Scala" (eemacs-scala-mode scala-mode) coursier "org.scalameta:metals_2.13:latest.release")
    ("julia-language-server" "Julia" (eemacs-julia-mode) julia "LanguageServer")
    ("r-language-server" "R" (eemacs-r-mode) r "languageserver")
    ("racket-langserver" "Racket" (eemacs-racket-mode) racket "racket-langserver")
    ;; (these two go with one compiler, and into the place their manager keeps it)
    ("haskell-language-server-wrapper" "Haskell" (eemacs-haskell-mode haskell-mode) ghcup "hls")
    ("ocamllsp" "OCaml" (eemacs-ocaml-mode) opam "ocaml-lsp-server")
    ;; part of the language's own tools: there with them, and nothing to fetch without
    ("dart" "Dart" (eemacs-dart-mode) sdk "the Dart SDK")
    ("sourcekit-lsp" "Swift" (eemacs-swift-mode) sdk "the Swift toolchain")
    ("nu" "Nushell" (eemacs-nushell-mode) sdk "Nushell")
    ("lake" "Lean" (eemacs-lean-mode) sdk "Lean (its installer is elan)")
    ("qmlls" "QML" (eemacs-qml-mode) sdk "Qt's development tools")
    ("bal" "Ballerina" (eemacs-ballerina-mode) sdk "Ballerina")
    ("nargo" "Noir" (eemacs-noir-mode) sdk "Noir's nargo")
    ;; published by no one as a program that runs anywhere
    ("nixd" "Nix" (eemacs-nix-mode nix-mode) sdk "nixd or nil" "they are among Nix's own packages")
    ("vala-language-server" "Vala" (eemacs-vala-mode) sdk "vala-language-server" "it is among your system's packages"))
  "The servers eemacs can fetch: (PROGRAM LANGUAGE MODES TOOL WHAT...).
A TOOL of `sdk' is one it can't: WHAT is then what to install, and why.")

(defconst eemacs--server-tools
  '((npm "npm" "Node.js") (vue "npm" "Node.js") (go "go" "Go") (pip "python3" "Python") (github "curl" "curl") (zig "zig" "Zig")
    (dotnet "dotnet" "the .NET SDK") (gem "gem" "Ruby") (coursier "curl" "curl") (julia "julia" "Julia") (r "R" "R")
    (racket "raco" "Racket") (ghcup "ghcup" "GHCup (Haskell's installer)") (opam "opam" "opam (OCaml's installer)"))
  "(TOOL PROGRAM NAME): what a recipe's TOOL needs on this computer.")

(defconst eemacs--server-needs
  '(("jdtls" "java" "Java (21 or newer)") ("jdtls" "python3" "Python") ("metals" "java" "Java (17 or newer)") ("expert" "elixir" "Elixir")
    ("elp" "erl" "Erlang") ("nimlangserver" "nim" "Nim") ("crystalline" "crystal" "Crystal")
    ("purescript-language-server" "purs" "PureScript") ("bicep-langserver" "dotnet" "the .NET runtime")
    ("powershell-editor-services" "pwsh" "PowerShell"))
  "(PROGRAM NEEDED NAME): servers that are of no use without another program.")

(defconst eemacs--server-download
  "set -e
dir=$0 repo=$1 want=$2 prog=$3 inner=$4
case \"$want\" in https://*{v}*|/*)
  case \"$repo\" in
    *{zig}*) repo=$(printf '%s' \"$repo\" | sed \"s/{zig}/$(zig version | sed 's/+/%2B/g')/\") ;;
    *) repo=https://api.github.com/repos/$repo/releases/latest ;;
  esac
  latest=$(curl -fsSL \"$repo\") ;;
esac
case \"$want\" in
  https://*{v}*) v=$(printf '%s' \"$latest\" | grep -o '\"tag_name\": *\"[^\"]*\"' | head -n 1 | cut -d'\"' -f4); v=${v##*/}; v=${v#v}
    [ -n \"$v\" ] && url=$(printf '%s' \"$want\" | sed \"s/{v}/$v/g\") ;;
  https://*) url=$want ;;
  *) url=$(printf '%s' \"$latest\" | grep -oE '\"(browser_download_url|tarball)\": *\"[^\"]*\"' | cut -d'\"' -f4 | grep -E \"$want\" | head -n 1) ;;
esac
[ -n \"$url\" ] || { echo \"there is no $prog to download for this kind of computer\"; exit 1; }
rm -rf \"$dir/$prog.d\"; mkdir -p \"$dir/bin\" \"$dir/$prog.d\"; cd \"$dir/$prog.d\"
f=${url##*/}
curl -fsSL -o \"$f\" \"$url\"
case \"$f\" in
  *.zip) unzip -qo \"$f\"; rm -f \"$f\" ;;
  *.tar.gz|*.tgz) tar -xzf \"$f\"; rm -f \"$f\" ;;
  *.tar.xz) tar -xJf \"$f\"; rm -f \"$f\" ;;
  *.tar.bz2) tar -xjf \"$f\"; rm -f \"$f\" ;;
  *.gz) gunzip -f \"$f\" ;;
esac
p=$(ls -d $inner 2>/dev/null | head -n 1)
[ -n \"$p\" ] || { echo \"$prog is not in what was downloaded\"; exit 1; }
chmod +x \"$p\"
case \"$p\" in
  *.dll) with='dotnet ' ;;
  *.ps1) with='pwsh -NoLogo -NoProfile -File ' ;;
  *) with= ;;
esac
printf '#!/bin/sh\\nexec %s\"%s\" \"$@\"\\n' \"$with\" \"$dir/$prog.d/$p\" > \"$dir/bin/$prog\"
chmod +x \"$dir/bin/$prog\"
"
  "sh: fetch the file of a repository's latest release that matches, unpack it
under the servers' folder, and leave a program of that name in its bin/.")

(defconst eemacs--server-scripts
  '(;; (it asks for a copy of one package straight from git, which npm refuses: the published one does)
    (vue . "cd \"$0\"; [ -f package.json ] || echo '{}' > package.json
npm pkg set 'overrides[@emmetio/css-parser]=^0.4.1'
npm install --prefix \"$0\" --ignore-scripts --no-audit --no-fund --loglevel=error \"$2\" 'typescript@<7'
ln -sf \"$0/node_modules/.bin/$1\" \"$0/bin/$1\"")
    (pip . "python3 -m venv \"$0/py\" && \"$0/py/bin/pip\" install --quiet --disable-pip-version-check \"$2\"
ln -sf \"$0/py/bin/$1\" \"$0/bin/$1\"")
    ;; (the newest may want a newer .NET than the one here: then the one made for it, $4)
    (dotnet . "dotnet tool update --tool-path \"$0/bin\" \"$2\" || { [ -n \"$4\" ] && dotnet tool update --tool-path \"$0/bin\" \"$2\" --version \"$4\"; }")
    ;; (a gem looks for the ones it uses where it was put, and the project's own where they are)
    (gem . "gem install --silent --no-document --install-dir \"$0/gems\" --bindir \"$0/gems/bin\" \"$2\"
printf '#!/bin/sh\\nGEM_PATH=\"%s:$(gem env gempath)\" GEM_HOME=\"%s\" exec \"%s\" \"$@\"\\n' \"$0/gems\" \"$0/gems\" \"$0/gems/bin/$1\" > \"$0/bin/$1\"")
    (coursier . "curl -fsSL \"https://github.com/coursier/coursier/releases/latest/download/cs-$3-pc-linux-static.gz\" | gunzip > \"$0/cs\"
chmod +x \"$0/cs\"
COURSIER_CACHE=\"$0/coursier\" \"$0/cs\" bootstrap --quiet --standalone --force --java-opt -Xss4m --java-opt -Xms100m \"$2\" -o \"$0/bin/$1\"
rm -rf \"$0/coursier\" \"$0/cs\"")
    (julia . "export JULIA_DEPOT_PATH=\"$0/julia:\"
julia --startup-file=no --project=\"$0/julia/server\" -e 'using Pkg; Pkg.add(ARGS[1])' \"$2\"
printf '#!/bin/sh\\nJULIA_DEPOT_PATH=\"%s:$JULIA_DEPOT_PATH\" exec julia --startup-file=no --history-file=no --project=\"%s\" -e \"using LanguageServer; runserver()\" \"$@\"\\n' \"$0/julia\" \"$0/julia/server\" > \"$0/bin/$1\"")
    (r . "mkdir -p \"$0/r\"
R --no-echo --no-save -e 'a <- commandArgs(TRUE); install.packages(a[2], lib = a[1], repos = \"https://cloud.r-project.org\")' --args \"$0/r\" \"$2\"
[ -d \"$0/r/$2\" ]
printf '#!/bin/sh\\nR_LIBS=\"%s:$R_LIBS\" exec R --no-echo --no-save -e \"languageserver::run()\"\\n' \"$0/r\" > \"$0/bin/$1\"")
    (racket . "export PLTADDONDIR=\"$0/racket\"
raco pkg install --auto --skip-installed --scope user \"$2\"
printf '#!/bin/sh\\nPLTADDONDIR=\"%s\" exec racket -l racket-langserver\\n' \"$0/racket\" > \"$0/bin/$1\"")
    (ghcup . "ghcup install \"$2\"
ln -sf \"$(ghcup whereis \"$2\")\" \"$0/bin/$1\"")
    (opam . "opam install --yes \"$2\"
ln -sf \"$(opam var bin)/$1\" \"$0/bin/$1\""))
  "(TOOL . SH): how a TOOL that is not one command leaves the program in the servers' bin/.
$0 is the servers' folder, $1 the program, $2 the package, $3 x86_64 or aarch64,
$4 an older version of it, or nothing.")

(defun eemacs--server-dir ()
  (expand-file-name "servers" (or (bound-and-true-p eemacs-data-directory) (locate-user-emacs-file ""))))

;; what was fetched is found like any program, after the system's own (a
;; server someone installed themselves is the one they want)
(defun eemacs--servers-on-path ()
  (let ((dir (eemacs--server-dir)))
    (dolist (d (list (expand-file-name "node_modules/.bin" dir) (expand-file-name "bin" dir)))
      (add-to-list 'exec-path d t)
      (unless (member d (split-string (or (getenv "PATH") "") path-separator))
        (setenv "PATH" (concat (getenv "PATH") path-separator d))))))
(add-hook 'eemacs--at-start-hook #'eemacs--servers-on-path)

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
      ((or 'github 'zig)
       (let* ((arm (eemacs--server-arm-p))
              (want (nth 1 what)))
         (pcase-dolist (`(,sign ,on-arm ,else) '(("%A" "aarch64" "x86_64") ("%X" "arm64" "x64") ("%M" "aarch64" "amd64")
                                                 ("%B" "arm64" "x86_64") ("%N" "arm64" "amd64")
                                                 ("%U" "aarch_64" "x86_64") ("%S" "-aarch64" "") ("%O" "(no)" "")))
           (setq want (string-replace sign (if arm on-arm else) want)))
         `("sh" "-c" ,eemacs--server-download ,dir ,(nth 0 what)
           ,want ,program ,(nth 2 what))))
      ('sdk nil)
      (_ (let ((sh (alist-get tool eemacs--server-scripts)))
           `("sh" "-c" ,(concat "set -e\nmkdir -p \"$0/bin\"\n" sh (unless (string-search "ln -sf" sh) "\nchmod +x \"$0/bin/$1\""))
             ,dir ,program ,(car what) ,(if (eemacs--server-arm-p) "aarch64" "x86_64") ,(or (nth 1 what) "")))))))

(defun eemacs--server-recipe ()
  "The recipe for this buffer's language that this computer can follow; or
\(nil LANGUAGE NAME WHY) when it has one but not what it needs, which is NAME."
  (let* ((here (lambda (r) (or (not (memq (nth 3 r) '(github zig coursier))) (eemacs--server-linux-p))))   ; (the downloads listed are Linux's)
         (lacks (lambda (r)
                  (if (eq (nth 3 r) 'sdk) (list (nth 4 r) (or (nth 5 r) "its server comes with it"))
                    (when-let* ((no (cl-find-if-not (lambda (need) (executable-find (nth 1 need) t))
                                                    (cons (assq (nth 3 r) eemacs--server-tools)
                                                          (cl-remove (car r) eemacs--server-needs :key #'car :test-not #'equal)))))
                      (list (nth 2 no) "eemacs fetches the rest itself")))))
         (mine (cl-remove-if-not (lambda (r) (and (funcall here r)
                                                  (or (memq major-mode (nth 2 r)) (apply #'derived-mode-p (nth 2 r)))))
                                 eemacs--server-recipes)))
    (or (cl-find-if-not lacks mine)
        (and mine `(nil ,(nth 1 (car mine)) ,@(funcall lacks (car mine)))))))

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
      (`(nil ,language ,tool ,why)
       (unless (eemacs--server-said-p language)
         (message "%s completions need %s on %s: %s" language tool
                  (if (eemacs-remote-host) (eemacs-remote--label (eemacs-remote-host)) "this computer") why)))
      ((and recipe `(,program . ,_))
       (unless (member (cons (eemacs-remote-host) program) eemacs--server-tried)
         (push (cons (eemacs-remote-host) program) eemacs--server-tried)
         (setq eemacs--server-queue (append eemacs--server-queue (list (cons (or (file-remote-p default-directory) "") recipe))))
         (eemacs--server-next))))))

(defun eemacs--server-outgrown-p (program)
  "Is PROGRAM one eemacs fetched itself, and would fetch no more?  (Another is got beside it, for the next time.)"
  (and program (equal (file-name-nondirectory program) "pyright-langserver") (not (eemacs-remote-host))
       (string-prefix-p (file-name-as-directory (eemacs--server-dir)) (or (executable-find program) ""))))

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
             (cond ((null buffer-file-name))
                   ((not (bound-and-true-p eglot--managed-mode)) (eemacs--maybe-eglot))
                   ((eemacs--server-outgrown-p (eemacs--eglot-program)) (eemacs--server-wanted))))))
        ((< (or tries 0) 6) (run-with-timer 1 nil #'eemacs--servers-at-start (1+ (or tries 0))))))
(add-hook 'eemacs--at-start-hook (lambda () (run-with-timer 1 nil #'eemacs--servers-at-start)))

;;; How some of them are started

(defun eemacs--project-file (name)
  "NAME in this buffer's folder or the nearest one above that has it, as its computer calls it."
  (when-let* ((dir (locate-dominating-file default-directory (lambda (d) (file-exists-p (expand-file-name name d))))))
    (file-local-name (expand-file-name name dir))))

(defun eemacs--typescript-lib ()
  "The TypeScript a server is to use: the project's own, else the one fetched with the server.
\(The project's may be 7, the compiler alone: no server can use that.)"
  (if-let* ((own (eemacs--project-file "node_modules/typescript/lib/typescript.js"))) (directory-file-name (file-name-directory own))
    (concat (eemacs--server-place) "/node_modules/typescript/lib")))

(defun eemacs--vue-contact (&optional _interactive _project)
  "Vue's server, which reads the script of a component too when it is told to do it alone."
  `("vue-language-server" "--stdio"
    :initializationOptions (:typescript (:tsdk ,(eemacs--typescript-lib)) :vue (:hybridMode :json-false))))
(defun eemacs--astro-contact (&optional _interactive _project)
  `("astro-ls" "--stdio" :initializationOptions (:typescript (:tsdk ,(eemacs--typescript-lib)))))

(defun eemacs--java-contact (&optional _interactive project)
  "Java's server, with a folder of its own for each project (by itself it names
that after the project's last folder: two called app shared one)."
  (let ((root (file-local-name (expand-file-name (if project (project-root project) default-directory)))))
    (list "jdtls" "-data" (format "%s/java/%s-%s" (eemacs--server-place) (file-name-nondirectory (directory-file-name root))
                                  (substring (sha1 root) 0 8)))))

(defun eemacs--powershell-contact (&optional _interactive _project)
  (let ((dir (concat (eemacs--server-place) "/powershell-editor-services.d")))
    (list "powershell-editor-services" "-HostName" "eemacs" "-HostProfileId" "eemacs" "-HostVersion" "1.0.0" "-Stdio"
          "-BundledModulesPath" dir "-LogPath" (concat dir "/log") "-SessionDetailsPath" (concat dir "/session.json"))))

(defun eemacs--own-contact (guess)
  "GUESS (`eglot--guess-contact') with the server the project itself has, when it
has one: it is the version its code is written to.  A Deno project's is Deno."
  (let ((contact (nth 3 guess)))
    (when (and (consp contact) (stringp (car contact)))
      (let* ((name (file-name-nondirectory (car contact))) (own (eemacs--project-file (concat "node_modules/.bin/" name))))
        (cond ((and (equal name "typescript-language-server") (or (eemacs--project-file "deno.json") (eemacs--project-file "deno.jsonc"))
                    (executable-find "deno" t))
               (setf (nth 3 guess) '("deno" "lsp" :initializationOptions (:enable t :lint t))))
              (own (setf (nth 3 guess) (cons own (cdr contact)))))))
    guess))

(defun eemacs--guess-contact (f &rest args)
  "Around `eglot--guess-contact': the project's own programs are looked at too."
  (let ((exec-path (if-let* (((not (file-remote-p default-directory))) (bin (eemacs--project-file "node_modules/.bin"))) (cons bin exec-path) exec-path)))
    (eemacs--own-contact (apply f args))))

(defun eemacs--project-python ()
  "The Python of the project's own environment (.venv or venv), if it has one."
  (or (eemacs--project-file ".venv/bin/python") (eemacs--project-file "venv/bin/python")))

(defun eemacs--server-settings (f server &optional path)
  "Around `eglot--workspace-configuration-plist': Python's server is told of the
project's own Python, or every package installed there is one it can't find."
  (let* ((said (funcall f server path)) (python (and (listp said) (plist-get said :python))))
    (if-let* (((provided-mode-derived-p (car (eglot--major-modes server)) 'python-base-mode))
              ((listp said))
              ((not (or (plist-get python :pythonPath) (plist-get python :venvPath))))
              (own (let ((default-directory (if path (file-name-as-directory (if (file-directory-p path) path (file-name-directory path)))
                                              (project-root (eglot--project server)))))
                     (eemacs--project-python))))
        (plist-put (copy-sequence said) :python (append (list :pythonPath own) python))
      said)))

(with-eval-after-load 'eglot
  (advice-add 'eglot--guess-contact :around #'eemacs--guess-contact)
  (advice-add 'eglot--workspace-configuration-plist :around #'eemacs--server-settings))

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
                        ;; (its own level marks nearly every line of a program without types; told
                        ;; anything, it looks in src/ only when told that too, and a rename finds no import)
                        :basedpyright '(:analysis (:typeCheckingMode "standard" :autoSearchPaths t))
                        :yaml '(:schemaStore (:enable t) :validate t :completion t :hover t)
                        :prisma '(:enableDiagnostics t)))))   ; (Prisma's server ends when it is told nothing)

(provide 'eemacs-servers)
;;; eemacs-servers.el ends here
