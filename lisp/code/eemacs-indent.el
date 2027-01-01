;;; eemacs-indent.el --- indentation as the file already does it  -*- lexical-binding: t -*-

;;; Indentation: as the file already does it, else as Zed does (GNU's
;;; defaults are 2 columns of GNU style in C, and tabs of 8).

(require 'cl-lib)

(defconst eemacs--indent-vars
  '(standard-indent c-ts-mode-indent-offset c-basic-offset java-ts-mode-indent-offset
    js-indent-level typescript-ts-mode-indent-offset json-ts-mode-indent-offset css-indent-offset
    sh-basic-offset rust-ts-mode-indent-offset go-ts-mode-indent-offset lua-ts-mode-indent-offset
    ruby-indent-level cmake-ts-mode-indent-offset yaml-indent-offset
    ;; (named here though the mode may not be loaded yet: one of its files is what loads it)
    sgml-basic-offset html-ts-mode-indent-offset nxml-child-indent csharp-ts-mode-indent-offset php-ts-mode-indent-offset
    perl-indent-level cperl-indent-level lua-indent-level tcl-indent-level octave-block-offset pascal-indent-level opascal-indent-level
    verilog-indent-level verilog-indent-level-module verilog-indent-level-declaration verilog-indent-level-behavioral verilog-case-indent
    vhdl-basic-offset prolog-indent-width elixir-ts-indent-offset heex-ts-indent-offset toml-ts-mode-indent-offset meta-indent-level
    f90-do-indent f90-if-indent f90-type-indent f90-program-indent f90-associate-indent f90-critical-indent icon-indent-level m2-indent)
  "What the major modes call the width of one level.")

(defun eemacs--guess-indent ()
  "How this file indents: `tabs', a number of spaces, or nil if it doesn't
say.  A level is the commonest step in from one line to the next."
  (save-excursion
    (save-restriction
      (widen)
      (goto-char (point-min))
      (let ((steps (make-vector 9 0)) (tabs 0) (spaces 0) (last 0) (n 0))
        (while (and (< n 600) (not (eobp)))
          (setq n (1+ n))
          (cond ((eq (char-after) ?\t) (setq tabs (1+ tabs)))
                ((looking-at " *[^ \t\n*]")   ; not a blank line, nor a /* * */ comment's
                 (let* ((ind (- (match-end 0) (match-beginning 0) 1)) (step (- ind last)))
                   (when (> ind 0) (setq spaces (1+ spaces)))
                   (when (<= 2 step 8) (aset steps step (1+ (aref steps step))))
                   (setq last ind))))
          (forward-line 1))
        (let ((best (max (aref steps 2) (aref steps 3) (aref steps 4) (aref steps 8))))
          (cond ((> tabs spaces) 'tabs)
                ((> best 0) (cl-find-if (lambda (w) (= (aref steps w) best)) '(4 2 8 3)))))))))

(declare-function eemacs--tool-config "eemacs-tools")
(defun eemacs--format-setting (files re)
  "Group 1 of RE in the first of FILES (a formatter's settings) in a folder above this file; t: there is one, but it doesn't say."
  (when-let* (((fboundp 'eemacs--tool-config)) (d (eemacs--tool-config files))
              (f (cl-find-if #'file-regular-p (mapcar (lambda (n) (expand-file-name n d)) files))))
    (with-temp-buffer
      (insert-file-contents f nil 0 100000)
      (let ((case-fold-search nil)) (if (re-search-forward re nil t) (match-string 1) t)))))
(defconst eemacs--clang-files '(".clang-format" "_clang-format"))
(defconst eemacs--prettier-files '(".prettierrc" ".prettierrc.json" ".prettierrc.yml" ".prettierrc.yaml" ".prettierrc.toml" ".prettierrc.js" ".prettierrc.cjs" ".prettierrc.mjs" "prettier.config.js" "prettier.config.mjs" "prettier.config.cjs" "prettier.config.ts"))
(defun eemacs--project-indent ()
  "How the project indents a file like this one, which doesn't say itself: by its formatter's settings, else as the files beside it.
`tabs', a number of spaces, or nil."
  (when (and buffer-file-name (not (file-remote-p buffer-file-name)))
    (or (cond ((derived-mode-p 'c-mode 'c++-mode 'objc-mode 'java-mode 'c-ts-base-mode 'java-ts-mode 'eemacs-proto-mode)
               (when-let* ((width (eemacs--format-setting eemacs--clang-files "^IndentWidth:[ \t]*\\([0-9]+\\)")))
                 (cond ((member (eemacs--format-setting eemacs--clang-files "^UseTab:[ \t]*\\([[:alpha:]]+\\)") '("Always" "ForIndentation" "ForContinuationAndIndentation" "true")) 'tabs)
                       ((stringp width) (string-to-number width))
                       ((member (eemacs--format-setting eemacs--clang-files "^BasedOnStyle:[ \t]*\\([[:alpha:]]+\\)") '("WebKit" "Microsoft")) 4)
                       (t 2))))
              ((derived-mode-p 'js-base-mode 'css-base-mode 'html-mode 'typescript-ts-base-mode 'json-ts-mode 'yaml-ts-mode 'eemacs-typescript-mode 'eemacs-typescriptreact-mode 'eemacs-yaml-mode 'eemacs-graphql-mode)
               (when-let* ((width (eemacs--format-setting eemacs--prettier-files "\\_<tabWidth\\_>[\"']?[ \t]*[:=][ \t]*\\([0-9]+\\)")))
                 (cond ((stringp (eemacs--format-setting eemacs--prettier-files "\\_<useTabs\\_>[\"']?[ \t]*[:=][ \t]*\\(true\\)")) 'tabs) ((stringp width) (string-to-number width)) (t 2)))))
        (when-let* ((ending (file-name-extension buffer-file-name)) (dir (file-name-directory buffer-file-name)) ((file-accessible-directory-p dir)))
          (cl-some (lambda (f)
                     (and (not (string= f buffer-file-name)) (file-regular-p f) (file-readable-p f)
                          (with-temp-buffer (insert-file-contents f nil 0 20000) (eemacs--guess-indent))))
                   (ignore-errors (directory-files dir t (concat "\\`[^.].*\\." (regexp-quote ending) "\\'") t 4)))))))

(defun eemacs--indent-like-file ()
  "Make new lines match the file, for a beginner; an .editorconfig wins."
  (when (and eemacs-beginner buffer-file-name (derived-mode-p 'prog-mode 'conf-mode 'text-mode)
             (not (and (bound-and-true-p editorconfig-mode) (locate-dominating-file buffer-file-name ".editorconfig"))))
    (let* ((guess (or (eemacs--guess-indent) (ignore-errors (eemacs--project-indent))))
           ;; (what is written with tabs.  gcc's and the kernel's .s is; what NASM reads isn't)
           (tabs (or (derived-mode-p 'go-ts-mode 'eemacs-go-mode 'eemacs-templ-mode 'eemacs-cue-mode 'eemacs-odin-mode 'eemacs-v-mode 'eemacs-gdscript-mode)
                     (and (derived-mode-p 'asm-mode) (string-match-p "\\.[sS]\\'" buffer-file-name))))
           (width (cond ((numberp guess) guess)
                        ((eq guess 'tabs) tab-width)
                        ((bound-and-true-p eemacs-indent-size))
                        ((derived-mode-p 'js-base-mode 'typescript-ts-base-mode 'css-base-mode 'json-ts-mode
                                         'yaml-ts-mode 'ruby-base-mode 'sgml-mode 'nxml-mode 'lua-ts-mode 'eemacs-elixir-mode 'eemacs-crystal-mode 'eemacs-haskell-mode
                                         'eemacs-ocaml-mode 'eemacs-nim-mode 'eemacs-dart-mode 'eemacs-scala-mode 'eemacs-yaml-mode 'eemacs-coffeescript-mode
                                         'eemacs-gleam-mode 'eemacs-terraform-mode 'eemacs-clojure-mode 'eemacs-proto-mode 'eemacs-graphql-mode
                                         'eemacs-typescript-mode 'eemacs-typescriptreact-mode 'eemacs-prisma-mode 'eemacs-nix-mode 'elixir-ts-mode
                                         'cmake-ts-mode 'toml-ts-mode 'conf-toml-mode 'mhtml-mode 'html-mode) 2)
                        ((member (bound-and-true-p eemacs--code-language)
                                 '("vue" "svelte" "astro" "handlebars" "json5" "bicep" "gherkin" "purescript" "rescript" "reason" "sml" "r" "cmake" "puppet" "vim-script" "vim9-script" "fennel" "thrift"
                                   "pug" "slim" "haml" "sass" "stylus" "less" "racket" "jsonnet" "wdl" "typst" "agda" "idris" "lean" "dhall" "unison" "capnp" "flatbuffers" "smithy" "kdl" "systemverilog"
                                   "crystal" "opal" "raml" "liquid" "mermaid" "dot" "applescript" "clean" "coq" "rocq-prover")) 2)
                        (t 4))))
      (unless (derived-mode-p 'makefile-mode)   ; its tabs are syntax
        (setq-local indent-tabs-mode (or (eq guess 'tabs)
                                         (and (not guess) (or (bound-and-true-p eemacs-indent-tabs) tabs) t)))
        (when (and tabs (not (numberp guess))) (setq width tab-width))
        (dolist (v eemacs--indent-vars) (when (boundp v) (set (make-local-variable v) width)))))))
(add-hook 'after-change-major-mode-hook #'eemacs--indent-like-file 90)

(provide 'eemacs-indent)
;;; eemacs-indent.el ends here
