;;; eemacs-keys-plain.el --- the commands behind a beginner's menus and status bar, in plain words  -*- lexical-binding: t -*-

;;; The commands behind a beginner's menus and status bar: Emacs's, asking
;;; and answering in plain words.

(defun eemacs-switch-file ()
  "Go to another open file."
  (interactive)
  (let ((hidden (lambda (b) (string-match-p "\\`[ *]" (if (consp b) (car b) b)))))
    (switch-to-buffer (read-buffer "Go to open file: " nil t (lambda (b) (not (funcall hidden b)))))))

(defun eemacs-suggest ()
  "Finish the word being typed, or list what could follow."
  (interactive)
  (let ((tick (buffer-chars-modified-tick)))
    (ignore-errors (completion-at-point))
    (unless (or (/= tick (buffer-chars-modified-tick)) (bound-and-true-p eemacs-popup-mode)
                (bound-and-true-p completion-in-region-mode) (active-minibuffer-window))
      (message "Nothing to suggest here"))))

(defun eemacs-close-pane ()
  "Close this view (the file stays open)."
  (interactive)
  (if (one-window-p t) (message "This is the only pane") (delete-window)))
(defun eemacs-even-panes ()
  "Make every pane the same size."
  (interactive)
  (if (one-window-p t) (message "This is the only pane") (balance-windows)))

(defmacro eemacs--plainly (otherwise &rest body)
  "Run BODY; when it only has nothing to do (an error), say OTHERWISE."
  (declare (indent 1))
  `(condition-case nil (progn ,@body) (error (message "%s" ,otherwise))))

(defun eemacs--problems-p ()
  (and (bound-and-true-p flymake-mode) (flymake-diagnostics)))
(defun eemacs-problems ()
  "List what's wrong in this file; again, close the list."
  (interactive)
  (let ((open (seq-find (lambda (w) (string-prefix-p "*Flymake diagnostics" (buffer-name (window-buffer w)))) (window-list nil 'no-minibuf))))
    (cond (open (ignore-errors (delete-window open)))
          ((eemacs--problems-p) (flymake-show-buffer-diagnostics))
          (t (message "No problems in this file")))))
(defun eemacs-next-problem ()
  "Go to the next problem."
  (interactive)
  (if (eemacs--problems-p) (eemacs--plainly "No more problems below" (flymake-goto-next-error 1 nil t))
    (message "No problems in this file")))
(defun eemacs-previous-problem ()
  "Go to the problem before this one."
  (interactive)
  (if (eemacs--problems-p) (eemacs--plainly "No more problems above" (flymake-goto-prev-error 1 nil t))
    (message "No problems in this file")))

(defun eemacs-go-to-definition ()
  "Go to where the name under the cursor is defined."
  (interactive)
  (let ((name (thing-at-point 'symbol t)))
    (if (not name) (message "Put the cursor on a name first")
      (eemacs--plainly (format "No definition found for %s" name) (xref-find-definitions name)))))
(defun eemacs--text-uses (name)
  "Where NAME appears as a whole word in the project, other than on this line:
(LABEL FILE LINE) each.  For what a language server can't see (clangd, in a
header no open file has read)."
  (when (and name (executable-find "rg"))
    (let* ((root (expand-file-name (eemacs-search--root))) (default-directory root)
           (here (and buffer-file-name (cons (file-truename buffer-file-name) (line-number-at-pos)))) out)
      (dolist (l (seq-take (ignore-errors (process-lines-ignore-status "rg" "--line-number" "--no-heading" "--with-filename" "--word-regexp"
                                                                        "--fixed-strings" "--max-columns" "200" "--color" "never" "--" name "."))
                           300))
        (when (string-match "\\`\\(?:\\./\\)?\\(.+?\\):\\([0-9]+\\):\\(.*\\)\\'" l)
          (let ((file (expand-file-name (match-string 1 l) root)) (line (string-to-number (match-string 2 l)))
                (text (string-trim (match-string 3 l))))
            (unless (and here (= line (cdr here)) (equal (file-truename file) (car here)))
              (push (list (format "%s:%d  %s" (file-relative-name file root) line (truncate-string-to-width text 90 nil nil "…")) file line)
                    out)))))
      (nreverse out))))

(defun eemacs--pick-place (items prompt &optional alist)
  "Go to one of ITEMS (xref's), asked for with PROMPT: a file's together, in the order of its lines.
A lone one isn't asked about.  ALIST is as xref gives it."
  (let ((root (expand-file-name (eemacs-search--root))) (seen (make-hash-table :test 'equal)) (files nil) rows)
    (dolist (x items)
      (let* ((loc (xref-item-location x)) (group (or (xref-location-group loc) "")) (line (or (xref-location-line loc) 1))
             (file (if (file-in-directory-p (expand-file-name group) root) (file-relative-name (expand-file-name group) root) (abbreviate-file-name group))))
        (unless (gethash (cons file line) seen)   ; (twice on a line is one place to look at)
          (puthash (cons file line) t seen)
          (unless (member file files) (push file files))
          (push (list (format "%s:%d:%s" file line (string-trim (substring-no-properties (xref-item-summary x)))) (length (member file files)) line x) rows))))
    (setq rows (sort (nreverse rows) (lambda (a b) (or (< (nth 1 a) (nth 1 b)) (and (= (nth 1 a) (nth 1 b)) (< (nth 2 a) (nth 2 b)))))))
    (when-let* ((pick (if (cdr rows)
                          (let ((completion-styles '(basic substring)) (completion-ignore-case t))
                            (assoc (completing-read prompt
                                                    (lambda (text pred action)
                                                      (if (eq action 'metadata) '(metadata (category . uses) (display-sort-function . identity))
                                                        (complete-with-action action rows text pred)))
                                                    nil t)
                                   rows))
                        (car rows))))
      (xref-push-marker-stack)
      (xref-pop-to-location (nth 3 pick) (alist-get 'display-action alist)))))

(defun eemacs--show-uses (fetcher alist)
  "Pick one of the uses FETCHER finds.  When the language server knows of none
but this very line, the project is searched for the name as a word."
  (let* ((uses (funcall fetcher)) (at (and uses (null (cdr uses)) (xref-location-marker (xref-item-location (car uses))))))
    (if (not (and at (eq (marker-buffer at) (current-buffer)) (= (line-number-at-pos at) (line-number-at-pos))))
        (eemacs--pick-place uses (if eemacs-beginner "Where it is used: " "Choose reference: ") alist)
      (let* ((name (thing-at-point 'symbol t)) (found (and eemacs-beginner (eemacs--text-uses name))))
        (if (not found) (message "No other uses found")
          (let ((r (assoc (apply #'eemacs--choose (format "%s, by searching the project: " name) (mapcar #'car found)) found)))
            (when r
              (find-file (nth 1 r))
              (goto-char (point-min))
              (forward-line (1- (nth 2 r)))
              (when (search-forward name (line-end-position) t) (goto-char (match-beginning 0))))))))))
(defun eemacs-find-references ()
  "List where the name under the cursor is used."
  (interactive)
  (let ((name (thing-at-point 'symbol t)))
    (if (not name) (message "Put the cursor on a name first")
      (eemacs--plainly (format "No uses found for %s" name) (xref-find-references name)))))

(defun eemacs-go-to-symbol ()
  "Jump to a function or class in this file."
  (interactive)
  (require 'imenu)
  (cond ((not eemacs-beginner)
         (if (not (ignore-errors (cdr (imenu--make-index-alist t))))
             (message "No functions or classes found in this file")
           (call-interactively #'imenu)))
        (t
         ;; the outline as the panel shows it: in file order, nested, "def add"
         (let* ((seen nil)
                (rows (mapcar (lambda (r)
                                (let ((label (concat (make-string (* 2 (nth 2 r)) ?\s)
                                                     (if (nth 1 r) (concat (nth 1 r) " ") "") (car r))))
                                  (when (member label seen)
                                    (setq label (format "%s  (line %d)" label (line-number-at-pos (nth 3 r)))))
                                  (push label seen)
                                  (cons label (nth 3 r))))
                              (ignore-errors (eemacs--outline-read)))))
           (if (null rows) (message "No functions or classes found in this file")
             (let* ((completion-styles '(substring flex)) (completion-ignore-case t)
                    (pick (completing-read "Go to symbol: "
                                           (lambda (s p a)
                                             (if (eq a 'metadata) '(metadata (category . symbol) (display-sort-function . identity))
                                               (complete-with-action a rows s p)))
                                           nil t))
                    (pos (cdr (assoc pick rows))))
               (when pos
                 (push-mark nil t)
                 (eemacs--outline-go pos))))))))

(defun eemacs--doc-first-line (s)
  "The first line of documentation S that says something, without Markdown's marks."
  (let ((line (seq-find (lambda (l) (not (string-match-p "\\`\\(?:[ \t]*\\|```.*\\|-\\{3,\\}\\|\\*\\{3,\\}\\)\\'" l)))
                        (split-string s "\n"))))
    (and line
         (replace-regexp-in-string
          "\\\\\\([[:punct:]]\\)" "\\1"
          (replace-regexp-in-string
           "`\\|\\*\\*" ""
           (replace-regexp-in-string "\\`[ \t]*#+[ \t]*" "" (string-trim-right line)))))))

(defun eemacs-show-documentation ()
  "Explain the thing under the cursor."
  (interactive)
  (let ((name (thing-at-point 'symbol t)) (answered nil))
    (run-hook-wrapped 'eldoc-documentation-functions
                      (lambda (f)
                        (let ((show (lambda (s &rest _)
                                      (when (and (stringp s) (not answered) (not (string-empty-p s)))
                                        (when-let* ((line (eemacs--doc-first-line (substring-no-properties s))))
                                          (setq answered t)
                                          (message "%s" line))))))
                          (let ((r (ignore-errors (funcall f show))))
                            (when (stringp r) (funcall show r)))
                          nil)))
    (unless answered
      (message (if name (format "Looking up %s\u2026" name) "Nothing to explain here")))))

(defun eemacs-show-changes ()
  "Show what changed in this file since the last commit."
  (interactive)
  (cond ((not (and buffer-file-name (vc-backend buffer-file-name))) (message "This file isn't in version control"))
        ((and (not (buffer-modified-p)) (vc-up-to-date-p buffer-file-name)) (message "No changes since the last commit"))
        (t (call-interactively #'vc-diff))))

(defun eemacs-record-keys ()
  "Record keystrokes; run it again to stop."
  (interactive)
  (if defining-kbd-macro
      (progn (end-kbd-macro) (message "Recorded. Ctrl+Alt+P types it again"))
    (let ((inhibit-message t)) (start-kbd-macro nil))
    (message "Recording keystrokes\u2026 run Record Keystrokes again to stop")))

(defun eemacs-replay-keystrokes ()
  "Type again what Record Keystrokes recorded."
  (interactive)
  (cond (defining-kbd-macro (message "Still recording: run Record Keystrokes again to stop"))
        (last-kbd-macro (call-last-kbd-macro))
        (t (message "Nothing is recorded yet: Record Keystrokes, in the Tools menu, records"))))

(defconst eemacs--languages
  '(("Plain Text" text-mode) ("Bash" bash-ts-mode sh-mode) ("C" c-ts-mode c-mode) ("C++" c++-ts-mode c++-mode)
    ("CMake" cmake-ts-mode) ("CSS" css-ts-mode css-mode) ("Dockerfile" dockerfile-ts-mode)
    ("Emacs Lisp" emacs-lisp-mode) ("Fortran" f90-mode) ("Go" go-ts-mode) ("HTML" html-mode) ("INI" conf-mode)
    ("Java" java-ts-mode java-mode) ("JavaScript" js-ts-mode js-mode) ("JSON" json-ts-mode js-json-mode)
    ("LaTeX" latex-mode) ("Lua" lua-ts-mode lua-mode) ("Makefile" makefile-mode) ("Markdown" markdown-ts-mode markdown-mode)
    ("Org" org-mode) ("Perl" perl-mode) ("Python" python-ts-mode python-mode) ("Ruby" ruby-ts-mode ruby-mode)
    ("Rust" rust-ts-mode) ("SQL" sql-mode) ("TOML" toml-ts-mode conf-toml-mode) ("TSX" tsx-ts-mode)
    ("TypeScript" typescript-ts-mode) ("XML" nxml-mode) ("YAML" yaml-ts-mode)
    ("Assembly" asm-mode) ("AWK" awk-mode) ("Batch" bat-mode) ("BibTeX" bibtex-mode) ("C#" csharp-ts-mode csharp-mode) ("Common Lisp" lisp-mode)
    ("Diff" diff-mode) ("Less" less-css-mode) ("M4" m4-mode) ("MATLAB" octave-mode) ("Modula-2" m2-mode) ("Objective-C" objc-mode)
    ("Pascal" pascal-mode) ("PHP" php-ts-mode eemacs-php-mode) ("PostScript" ps-mode) ("Prolog" prolog-mode) ("reStructuredText" rst-mode)
    ("Scheme" scheme-mode) ("SCSS" scss-mode) ("Tcl" tcl-mode) ("Verilog" verilog-mode) ("VHDL" vhdl-mode)
    ("Vue" eemacs-vue-mode) ("Svelte" eemacs-svelte-mode) ("Astro" eemacs-astro-mode))
  "(NAME MODE...): the languages to choose from, each with its modes, best first.")

(defun eemacs--language-mode (modes)
  "The first of MODES that works here: a tree-sitter one needs its grammar."
  (seq-find (lambda (m)
              (and (fboundp m)
                   (or (not (string-suffix-p "-ts-mode" (symbol-name m)))
                       (let ((lang (nth 1 (or (assq m (mapcar #'cdr eemacs--ts-modes)) (assq m (mapcar #'cdr eemacs--ts-files))))))
                         (and lang (eemacs--ts-ready lang))))))
            modes))

(defun eemacs-choose-language ()
  "Choose the language this file is highlighted and checked as."
  (interactive)
  (let* ((rest (and (fboundp 'eemacs--more-languages) (eemacs--more-languages)))   ; (NAME ID ...) each: their modes are made when wanted
         (offered (append (seq-filter (lambda (l) (eemacs--language-mode (cdr l))) (append eemacs--languages (eemacs--code-language-modes)))
                          rest))
         (completion-ignore-case t)
         (names (sort (delete-dups (mapcar #'car offered)) #'string-collate-lessp))
         (name (completing-read "Language: "
                                (lambda (s p a) (if (eq a 'metadata) '(metadata (display-sort-function . identity))
                                                  (complete-with-action a names s p)))
                                nil t))
         (of (assoc name offered)) (mode (if (stringp (nth 1 of)) (eemacs--more-mode of) (eemacs--language-mode (cdr of)))))
    (when mode
      (funcall mode)
      (eemacs--maybe-eglot)
      (message "This file is now %s" name))))

(defun eemacs-status-click (segment)
  "A click on SEGMENT of the status bar; nil when it has no plain version."
  (pcase segment
    ('buffer (eemacs-switch-file) t)
    ((or 'major_mode 'minor_modes)
     (if (derived-mode-p 'special-mode 'dired-mode) (message "This isn't a file you edit") (eemacs-choose-language))
     t)
    ('vc (eemacs-git) t)
    ('position (call-interactively #'goto-line) t)
    ('problems (eemacs-problems) t)
    ('encoding
     (let ((s (symbol-name (or buffer-file-coding-system 'utf-8))))
       (message "Text encoding %s, %s line endings"
                (upcase (replace-regexp-in-string "\\`undecided\\|\\`prefer-utf-8" "utf-8" (replace-regexp-in-string "-\\(unix\\|dos\\|mac\\)\\'" "" s)))
                (if (string-suffix-p "-dos" s) "Windows" "Unix")))
     t)))

(provide 'eemacs-keys-plain)
;;; eemacs-keys-plain.el ends here
