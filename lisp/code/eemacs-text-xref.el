;;; eemacs-text-xref.el --- definitions without a language server  -*- lexical-binding: t -*-

;;; Go to Definition asks a language server.  With none, Emacs falls back on a
;;; TAGS file and asks where it is, which nobody has.  Here the project is
;;; searched instead: a line that defines the name, as the languages write
;;; one.  A guess, but one that is nearly always right, and it needs nothing
;;; set up.  A server, a mode's own way (Emacs Lisp) or a TAGS file that was
;;; loaded goes first.

(require 'cl-lib)
(require 'seq)
(defvar tags-file-name) (defvar tags-table-list)

(defconst eemacs-text-xref--name "[[:alpha:]_$][[:alnum:]_$]*[?!]?")

(defun eemacs-text-xref--pattern (name)
  "A regexp (ripgrep's) for lines that define NAME, itself a regexp."
  (concat
   "^\\s*(?:"
   (mapconcat
    #'identity
    (list
     ;; a word that says what follows is being defined, and the name
     (concat "(?:[\\w@()\\[\\]]+\\s+){0,5}?(?:def|defp|defmacro|class|struct|enum|union|interface|trait|protocol|impl|type|typedef|using|module|namespace|package|object|record"
             "|fn|func|function|fun|sub|proc|method|const|let|var|val|static|macro|concept|local|constexpr|macro_rules!)\\s+(?:\\([^)]*\\)\\s*)?(?:[\\w.]+(?:::|\\.))?" name "\\b")
     (concat "#\\s*define\\s+" name "\\b")
     ;; Lisp
     (concat "\\((?:cl-)?def[\\w*-]*\\s+\\(?" name "[\\s)]")
     ;; C and its kin: a type, the name, its parameters, and no `;' after them
     (concat "(?:[\\w:<>,~*&\\[\\]]+\\s+)+[*&]*(?:[\\w<>]+::)*" name "\\s*\\([^;]*$")
     ;; a shell's function, a Makefile's target, an assignment on its own line
     (concat name "\\s*\\(\\)\\s*\\{")
     (concat name "\\s*(?::=|=)\\s*(?:function|async|lambda|\\(|class)"))
    "|")
   ")"))

(defun eemacs-text-xref--lines (pattern &rest args)
  "Lines of the project PATTERN matches, as (FILE LINE TEXT), files like this one first."
  (when (executable-find "rg")
    (let* ((root (expand-file-name (eemacs-search--root))) (default-directory (file-name-as-directory root))
           (ext (and buffer-file-name (file-name-extension buffer-file-name))) out)
      (dolist (l (seq-take (ignore-errors
                             (apply #'process-lines-ignore-status "rg"
                                    `("--line-number" "--no-heading" "--with-filename" "--color" "never" "--max-columns" "300" "--max-count" "200"
                                      "--sort" "path" ,@args "-e" ,pattern ".")))
                           2000))
        (when (string-match "\\`\\(?:\\./\\)?\\(.+?\\):\\([0-9]+\\):\\(.*\\)\\'" l)
          (push (list (expand-file-name (match-string 1 l) root) (string-to-number (match-string 2 l)) (match-string 3 l)) out)))
      (let ((all (nreverse out)))
        (append (seq-filter (lambda (x) (equal ext (file-name-extension (car x)))) all)
                (seq-remove (lambda (x) (equal ext (file-name-extension (car x)))) all))))))

(defun eemacs-text-xref--statement-p (text)
  "Does TEXT only look like C's `type name (': a `return f(x)', an `else f(x)'?"
  (string-match-p "\\`[ \t]*\\(?:return\\|else\\|new\\|throw\\|case\\|goto\\|delete\\|await\\|yield\\|and\\|or\\|not\\|if\\|while\\|for\\|foreach\\|do\\|switch\\|catch\\|elif\\|with\\|until\\|unless\\|assert\\|raise\\|import\\|from\\|print\\|//\\|/?\\*\\|#[^ \td]\\)\\_>" text))

(defun eemacs-text-xref--items (lines name)
  (mapcar (lambda (x)
            (xref-make (string-trim (nth 2 x))
                       (xref-make-file-location (car x) (nth 1 x) (or (string-match (regexp-quote name) (nth 2 x)) 0))))
          lines))

(defun eemacs-text-xref ()
  "An `xref-backend-functions' entry of last resort: the project's text."
  (and (not (bound-and-true-p tags-file-name)) (not (bound-and-true-p tags-table-list)) (executable-find "rg") 'eemacs-text))

(with-eval-after-load 'xref
  (add-hook 'xref-backend-functions #'eemacs-text-xref -10)   ; before the one that asks for a TAGS file
  (cl-defmethod xref-backend-identifier-at-point ((_ (eql 'eemacs-text))) (thing-at-point 'symbol t))
  (cl-defmethod xref-backend-identifier-completion-table ((_ (eql 'eemacs-text)))
    (completion-table-dynamic (lambda (start) (delete-dups (mapcar #'car (eemacs-text-symbols start))))))
  (cl-defmethod xref-backend-definitions ((_ (eql 'eemacs-text)) name)
    (let ((name (substring-no-properties name)))
      (eemacs-text-xref--items
       (seq-remove (lambda (x) (eemacs-text-xref--statement-p (nth 2 x))) (eemacs-text-xref--lines (eemacs-text-xref--pattern (regexp-quote name))))
       name)))
  (cl-defmethod xref-backend-references ((_ (eql 'eemacs-text)) name)
    (let ((name (substring-no-properties name)))
      (eemacs-text-xref--items (eemacs-text-xref--lines name "--fixed-strings" "--word-regexp") name)))
  (cl-defmethod xref-backend-apropos ((_ (eql 'eemacs-text)) pattern)
    (let ((text (if (consp pattern) (car pattern) pattern)))
      (mapcar (lambda (s) (xref-make (string-trim (nth 3 s)) (xref-make-file-location (nth 1 s) (nth 2 s) 0))) (eemacs-text-symbols text)))))

(defun eemacs-text-symbols (part)
  "What the project defines whose name has PART in it: (NAME FILE LINE TEXT)."
  (let* ((case-fold-search t) (part (regexp-quote part)) (re (if (string-empty-p part) "[A-Za-z_$][\\w$]*" (concat "[\\w$]*(?i:" part ")[\\w$]*"))) out)   ; (a name is never nothing: `for (' is no definition)
    (dolist (x (eemacs-text-xref--lines (eemacs-text-xref--pattern re)))
      (unless (or (eemacs-text-xref--statement-p (nth 2 x))
                  ;; a variable inside a function isn't the project's
                  (string-match-p "\\`[ \t]+\\(?:const\\|let\\|var\\|val\\|auto\\|static\\|local\\|constexpr\\)\\_>[^(]*\\(?:=\\|;\\|\\'\\)" (nth 2 x)))
        (let ((s (nth 2 x)) (at 0) name)
          ;; the name is the first on the line with PART in it that isn't its type
          (while (and (not name) (string-match eemacs-text-xref--name s at))
            (let ((w (match-string 0 s)) (e (match-end 0)))
              (setq at e)
              (when (and (string-match-p part w) (not (string-match-p "\\`[ \t]+[*&]*[[:alpha:]_]" (substring s e)))) (setq name w))))
          (when name (push (cons name x) out)))))
    (nreverse out)))

(defun eemacs--project-symbols-by-text ()
  "Go to Symbol in Project with no language server to ask."
  (let* ((root (expand-file-name (eemacs-search--root)))
         (all (mapcar (lambda (s) (cons (format "%s  %s:%d" (car s) (file-relative-name (nth 1 s) root) (nth 2 s)) s)) (eemacs-text-symbols ""))))
    (if (null all) (message "No functions or types found in this project")
      (when-let* ((pick (assoc (completing-read "Go to symbol in project: " all nil t) all)))
        (when (fboundp 'eemacs--nav-note) (eemacs--nav-note t))
        (find-file (nth 2 pick))
        (goto-char (point-min))
        (forward-line (1- (nth 3 pick)))
        (when (search-forward (nth 1 pick) (line-end-position) t) (goto-char (match-beginning 0)))))))

(advice-add 'eemacs-project-symbols :around
            (lambda (f)
              (if (or (and (fboundp 'eglot-managed-p) (eglot-managed-p) (eglot-server-capable :workspaceSymbolProvider)) (not (executable-find "rg")))
                  (funcall f)
                (eemacs--project-symbols-by-text)))
            '((name . eemacs-text)))

(provide 'eemacs-text-xref)
;;; eemacs-text-xref.el ends here
