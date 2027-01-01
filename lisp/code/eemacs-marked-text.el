;;; eemacs-marked-text.el --- AsciiDoc, Textile, wiki pages: text with marks in it  -*- lexical-binding: t -*-

;;; Text with marks in it that isn't Markdown opened as plain text.  Each kind has its
;;; headings, links, lists and code coloured, its headings in the outline, and Ctrl+/ where it
;;; has comments.  The files each one is: src/core/more_languages.inc.

(defconst eemacs--marked-text
  '(("AsciiDoc" asciidoc "// " "" "^=\\{1,6\\}[ \t]+\\(.+\\)$"
     ("^//.*$" 0 'font-lock-comment-face t) ("^=\\{1,6\\}[ \t].*$" 0 '(bold font-lock-keyword-face)) ("^\\.[^ \t.\n].*$" 0 'font-lock-type-face) ("^:[^:\n]+:" 0 'font-lock-variable-name-face)
     ("^\\[[^\n]*\\]$" 0 'font-lock-preprocessor-face) ("^\\(?:--+\\|=====*\\|\\*\\*\\*\\*+\\|____+\\|\\.\\.\\.\\.+\\|\\+\\+\\+\\++\\||===+\\)$" 0 'font-lock-comment-delimiter-face)
     ("^[ \t]*\\(\\*+\\|\\.+\\|-\\|[0-9]+\\.\\)[ \t]" 1 'font-lock-builtin-face) ("^\\(?:NOTE\\|TIP\\|IMPORTANT\\|WARNING\\|CAUTION\\):" 0 '(bold font-lock-warning-face))
     ("`[^`\n]+`\\|\\_<\\+[^+\n]+\\+" 0 'font-lock-string-face) ("\\(?:\\_<[[:alpha:]]+::?[^][ \t\n]*\\|https?://[^][ \t\n]+\\)\\[[^]\n]*\\]\\|<<[^>\n]+>>" 0 'font-lock-constant-face)
     ("\\(?:^\\|[^*[:alnum:]]\\)\\(\\*[^* \t\n][^*\n]*\\*\\)" 1 'bold prepend) ("\\(?:^\\|[^_[:alnum:]]\\)\\(_[^_ \t\n][^_\n]*_\\)" 1 'italic prepend))
    ("Textile" textile "###. " "" "^h[1-6][^ .\n]*\\.[ \t]+\\(.+\\)$"
     ("^###\\..*$" 0 'font-lock-comment-face t) ("^h[1-6][^ .\n]*\\..*$" 0 '(bold font-lock-keyword-face)) ("^\\(?:bq\\|bc\\|p\\|pre\\|notextile\\|table\\|fn[0-9]+\\)[^ .\n]*\\.\\{1,2\\}" 0 'font-lock-preprocessor-face)
     ("^[*#]+[ \t]" 0 'font-lock-builtin-face) ("@[^@\n]+@" 0 'font-lock-string-face) ("\"[^\"\n]+\":[^ \t\n]+\\|![^! \t\n]+!" 0 'font-lock-constant-face)
     ("\\(?:^\\|[ \t(]\\)\\(\\*[^* \t\n][^*\n]*\\*\\)" 1 'bold prepend) ("\\(?:^\\|[ \t(]\\)\\(_[^_ \t\n][^_\n]*_\\)" 1 'italic prepend))
    ("Wikitext" wikitext "<!-- " " -->" "^=+[ \t]*\\(.+?\\)[ \t]*=+[ \t]*$"
     ("^=+.*$" 0 '(bold font-lock-keyword-face)) ("\\[\\[[^]\n]+\\]\\]\\|\\[https?://[^]\n]+\\]\\|https?://[^] \t\n|}]+" 0 'font-lock-constant-face) ("{{[^}\n]*}*" 0 'font-lock-function-name-face)
     ("^\\(?:{|\\||}\\||-\\|[|!]\\)" 0 'font-lock-type-face) ("^[*#:;]+" 0 'font-lock-builtin-face) ("</?[[:alpha:]][^>\n]*>" 0 'font-lock-preprocessor-face)
     ("'''[^'\n]+'''" 0 'bold prepend) ("\\(?:^\\|[^']\\)\\(''[^'\n]+''\\)" 1 'italic prepend) ("<!--\\(?:.\\|\n\\)*?-->" 0 'font-lock-comment-face t))
    ("RDoc" rdoc nil nil "^=+[ \t]*\\(.+\\)$"
     ("^=+.*$" 0 '(bold font-lock-keyword-face)) ("^[ \t]*\\([-*]\\|[0-9]+\\.\\)[ \t]" 1 'font-lock-builtin-face) ("\\_<\\+[^+\n]+\\+\\|^:[[:alnum:]-]+:" 0 'font-lock-string-face)
     ("https?://[^] \t\n]+\\|{[^}\n]+}\\[[^]\n]+\\]" 0 'font-lock-constant-face) ("\\(?:^\\|[ \t(]\\)\\(\\*[^* \t\n][^*\n]*\\*\\)" 1 'bold prepend))
    ("Gemtext" gemtext nil nil "^#\\{1,3\\}[ \t]*\\(.+\\)$"
     ("^#\\{1,3\\}.*$" 0 '(bold font-lock-keyword-face)) ("^=>[ \t]*[^ \t\n]*" 0 'font-lock-constant-face) ("^>.*$" 0 'font-lock-comment-face) ("^\\*[ \t]" 0 'font-lock-builtin-face) ("^```.*$" 0 'font-lock-string-face)))
  "(NAME ID COMMENT-START COMMENT-END HEADING RULE...): a heading's text is HEADING's group 1, a RULE is font-lock's.")

(pcase-dolist (`(,name ,id ,start ,end ,heading . ,rules) eemacs--marked-text)
  (eval `(define-derived-mode ,(intern (format "eemacs-%s-mode" id)) text-mode ,name
           ,(format "%s: its headings, links and marks coloured, and an outline of its headings." name)
           (setq-local comment-start ,start comment-end ,(or end "") font-lock-defaults '(,rules t)
                       imenu-generic-expression '((nil ,heading 1))))
        t))

(provide 'eemacs-marked-text)
;;; eemacs-marked-text.el ends here
