;;; eemacs-tasks.el --- tasks and tests: run something in the terminal  -*- lexical-binding: t -*-

;; What a project offers to run is read from the project: its own list of
;; tasks (.zed/tasks.json, .vscode/tasks.json), its build files, and the file
;; that is open.  A test, and a program's start, has a mark beside its line: a
;; click runs that one alone.  All of it runs in the terminal, where the
;; project is (on its server, for one that is on a server).

(require 'cl-lib)
(require 'seq)
(require 'subr-x)
(declare-function eemacs-search--root "eemacs-project-search") (declare-function eemacs-terminal-run "eemacs-terminal")

(defvar eemacs--last-task nil "What was run last: (LABEL COMMAND DIR).")

(defun eemacs--word (s)
  "S as one word for a shell, as a person would write it: quoted only when it has to be."
  (if (string-match-p "\\`[A-Za-z0-9_./:@%+=,-]+\\'" s) s (shell-quote-argument s)))
(defun eemacs--q (path) "PATH as a shell there reads it." (eemacs--word (or (file-remote-p path 'localname) path)))

;;; ── The project's own list ──────────────────────────────────────────────

(defun eemacs--read-jsonc (file)
  "FILE's JSON, with the comments and trailing commas editors let people write; nil if it is broken."
  (ignore-errors
    (with-temp-buffer
      (insert-file-contents file)
      (goto-char (point-min))
      ;; outside strings only
      (while (re-search-forward "\"\\(?:[^\"\\\\]\\|\\\\.\\)*\"\\|//.*$\\|/\\*\\(?:[^*]\\|\\*[^/]\\)*\\*/" nil t)
        (unless (eq (char-after (match-beginning 0)) ?\") (replace-match "")))
      (goto-char (point-min))
      (while (re-search-forward "\"\\(?:[^\"\\\\]\\|\\\\.\\)*\"\\|,\\([ \t\n\r]*[]}]\\)" nil t)
        (when (match-beginning 1) (replace-match "\\1")))
      (goto-char (point-min))
      (json-parse-buffer :object-type 'alist :array-type 'list :null-object nil :false-object nil))))

(defun eemacs--task-variables (root)
  "What a task's $NAMES stand for here, by both editors' names for them."
  (let* ((there (lambda (f) (and f (or (file-remote-p f 'localname) f)))) (file buffer-file-name) (root (directory-file-name root))
         (name (and file (file-name-nondirectory file))) (rel (and file (file-relative-name file root)))
         (word (thing-at-point 'symbol t)) (text (and (use-region-p) (buffer-substring-no-properties (region-beginning) (region-end)))))
    `(("ZED_WORKTREE_ROOT" . ,(funcall there root)) ("workspaceFolder" . ,(funcall there root)) ("workspaceRoot" . ,(funcall there root))
      ("cwd" . ,(funcall there root)) ("workspaceFolderBasename" . ,(file-name-nondirectory root))
      ("ZED_FILE" . ,(funcall there file)) ("file" . ,(funcall there file))
      ("ZED_RELATIVE_FILE" . ,rel) ("relativeFile" . ,rel)
      ("ZED_FILENAME" . ,name) ("fileBasename" . ,name)
      ("ZED_STEM" . ,(and name (file-name-base name))) ("fileBasenameNoExtension" . ,(and name (file-name-base name)))
      ("fileExtname" . ,(and name (file-name-extension name t)))
      ("ZED_DIRNAME" . ,(and file (directory-file-name (file-name-directory (funcall there file)))))
      ("fileDirname" . ,(and file (directory-file-name (file-name-directory (funcall there file)))))
      ("ZED_RELATIVE_DIR" . ,(and rel (directory-file-name (or (file-name-directory rel) ".")))) ("relativeFileDirname" . ,(and rel (directory-file-name (or (file-name-directory rel) "."))))
      ("ZED_ROW" . ,(number-to-string (line-number-at-pos))) ("lineNumber" . ,(number-to-string (line-number-at-pos)))
      ("ZED_COLUMN" . ,(number-to-string (1+ (current-column)))) ("pathSeparator" . "/")
      ("ZED_SYMBOL" . ,word) ("ZED_SELECTED_TEXT" . ,text) ("selectedText" . ,text))))
(defun eemacs--task-fill (s variables)
  "S with its $NAME, ${NAME} and ${NAME:DEFAULT} filled in; nil when one it needs has no value here."
  (catch 'none
    (replace-regexp-in-string
     "\\$\\(?:{\\([A-Za-z_]+\\)\\(?::\\([^}]*\\)\\)?}\\|\\(ZED_[A-Z_]+\\)\\)"
     (lambda (m)
       (let* ((name (or (match-string 1 m) (match-string 3 m))) (rest (match-string 2 m)) (known (assoc name variables)))
         (cond ((equal name "env") (or (getenv (or rest "")) ""))
               ((cdr known) (cdr known))
               ((and rest (string-prefix-p "ZED_" name)) rest)
               (known (throw 'none nil))
               (t m))))   ; (not one of theirs: the shell's)
     s t t)))
(defun eemacs--own-tasks (root)
  "The tasks ROOT lists for its editors: (LABEL COMMAND DIR) each."
  (let ((variables (eemacs--task-variables root)) out)
    (dolist (f '(".zed/tasks.json" ".vscode/tasks.json" ".eemacs/tasks.json"))
      (let* ((file (expand-file-name f root)) (read (and (file-readable-p file) (eemacs--read-jsonc file))))
        (dolist (task (if (assq 'tasks read) (alist-get 'tasks read) (and (consp (car-safe (car-safe read))) read)))
          (let* ((command (alist-get 'command task)) (args (alist-get 'args task)) (options (alist-get 'options task))
                 (command (cond ((stringp command) command) ((alist-get 'script task) (concat "npm run " (alist-get 'script task)))))
                 (cwd (or (alist-get 'cwd task) (alist-get 'cwd options))) (env (or (alist-get 'env task) (alist-get 'env options)))
                 (whole (and command
                             (string-join
                              (append (mapcar (lambda (e) (format "%s=%s" (car e) (eemacs--word (format "%s" (cdr e))))) env)
                                      (list (eemacs--task-fill command variables))
                                      (mapcar (lambda (a) (let ((a (eemacs--task-fill (if (stringp a) a (format "%s" (alist-get 'value a ""))) variables)))
                                                            (if (and a (string-match-p "[][ \t\"'$&|;<>()*?]" a)) (eemacs--word a) a)))
                                              args))
                              " ")))
                 (dir (if cwd (eemacs--task-fill cwd variables) "")))
            (when (and whole dir (eemacs--task-fill command variables))
              (push (list (or (eemacs--task-fill (or (alist-get 'label task) (alist-get 'taskName task) whole) variables) whole)
                          whole (expand-file-name (concat (and (file-name-absolute-p dir) (file-remote-p root)) dir) root))
                    out))))))
    (nreverse out)))

;;; ── What the project and the file say themselves ────────────────────────

(defun eemacs--file-task (root)
  "The command that runs the file that is open, or nil."
  (when-let* ((file buffer-file-name) (f (eemacs--word (file-relative-name file root))) (at (lambda (f) (expand-file-name f root))))
    (pcase (file-name-extension file)
      ("py" (concat "python3 " f)) ("sh" (concat "sh " f)) ((or "js" "mjs" "cjs") (concat "node " f))
      ("rb" (concat "ruby " f)) ("lua" (concat "lua " f)) ("php" (concat "php " f))
      ("ts" (concat "npx tsx " f)) ("java" (concat "java " f)) ("pl" (concat "perl " f))
      ("go" (and (save-excursion (goto-char (point-min)) (re-search-forward "^func main *(" nil t)) (concat "go run ./" (or (file-name-directory (file-relative-name file root)) ""))))
      ((and ext (or "c" "cc" "cpp" "cxx" "rs") (let main (if (equal ext "rs") "\\_<fn +main *(" "\\_<main *(")))
       (cond ((not (save-excursion (goto-char (point-min)) (re-search-forward main nil t))) nil)
             ((and (equal ext "rs") (file-exists-p (funcall at "Cargo.toml"))) "cargo run")
             ;; one file that is a program of its own: built out of the way, and run
             (t (let ((exe (eemacs--q (expand-file-name (concat "eemacs-run-" (file-name-base file)) (temporary-file-directory)))))
                  (format "%s %s -o %s && %s" (pcase ext ("rs" "rustc") ("c" "cc") (_ "c++ -std=c++20")) f exe exe))))))))

(defun eemacs--tasks ()
  "What there is to run here, as (LABEL COMMAND DIR), the likeliest first."
  (let* ((root (eemacs-search--root)) (at (lambda (f) (expand-file-name f root))) (test (eemacs--runnable-near)) out)
    (when (file-exists-p (funcall at "package.json"))
      (ignore-errors
        (let ((run (cond ((file-exists-p (funcall at "pnpm-lock.yaml")) "pnpm run ") ((file-exists-p (funcall at "yarn.lock")) "yarn ")
                         ((file-exists-p (funcall at "bun.lock")) "bun run ") (t "npm run "))))
          (with-temp-buffer
            (insert-file-contents (funcall at "package.json"))
            (dolist (s (alist-get 'scripts (json-parse-buffer :object-type 'alist))) (push (concat run (symbol-name (car s))) out))))))
    (when (file-exists-p (funcall at "Cargo.toml")) (setq out (append '("cargo test" "cargo run" "cargo build") out)))
    (when (file-exists-p (funcall at "go.mod")) (setq out (append '("go test ./..." "go run ." "go build ./...") out)))
    (when-let* ((make (seq-find (lambda (f) (file-exists-p (funcall at f))) '("Makefile" "makefile" "GNUmakefile"))))
      (with-temp-buffer
        (insert-file-contents (funcall at make))
        (goto-char (point-min))
        (while (re-search-forward "^\\([A-Za-z0-9][A-Za-z0-9_-]*\\) *:\\(?:[^=]\\|$\\)" nil t) (push (concat "make " (match-string 1)) out))))
    (when-let* ((just (seq-find (lambda (f) (file-exists-p (funcall at f))) '("justfile" "Justfile" ".justfile"))))
      (with-temp-buffer
        (insert-file-contents (funcall at just))
        (goto-char (point-min))
        (while (re-search-forward "^@?\\([A-Za-z][A-Za-z0-9_-]*\\)[^:=\n]*:\\(?:[^=]\\|$\\)" nil t) (push (concat "just " (match-string 1)) out))))
    (when (file-directory-p (funcall at "build")) (when (file-exists-p (funcall at "CMakeLists.txt")) (push "cmake --build build" out)))
    (when-let* ((it (eemacs--file-task root))) (push it out))
    (seq-uniq (append (and eemacs--last-task (list eemacs--last-task)) (and test (list test)) (eemacs--own-tasks root)
                      (mapcar (lambda (c) (list c c root)) out))
              (lambda (a b) (equal (car a) (car b))))))

;;; ── Tests, one at a time ────────────────────────────────────────────────

(defconst eemacs--runnable-kinds
  ;; (FILE KIND REGEXP): a line that begins something that runs; group 1 its name
  '(("\\.py\\'" pytest "^[ \t]*\\(?:async +\\)?def +\\(test[A-Za-z0-9_]*\\) *(")
    ("\\.py\\'" pytest-class "^class +\\(Test[A-Za-z0-9_]*\\|[A-Za-z0-9_]+\\) *\\(?:([^)\n]*TestCase[^)\n]*)\\)? *:")
    ("\\.py\\'" file "^if +__name__ *== *['\"]__main__['\"]")
    ("\\.rs\\'" cargo "^[ \t]*#\\[\\(?:[a-z_0-9]+::\\)?\\(?:test\\|rstest\\)\\_>[^\n]*\n\\(?:[ \t]*\\(?:#\\[\\|//\\)[^\n]*\n\\)*[ \t]*\\(?:pub +\\)?\\(?:async +\\)?fn +\\([A-Za-z0-9_]+\\)")
    ("\\.rs\\'" file "^\\(?:async +\\)?fn +\\(main\\) *(")
    ("_test\\.go\\'" gotest "^func +\\(\\(?:Test\\|Benchmark\\|Fuzz\\|Example\\)[A-Z0-9_]?[A-Za-z0-9_]*\\) *(")
    ("\\.go\\'" file "^func +\\(main\\) *(")
    ("\\(?:[._-]\\(?:test\\|spec\\)\\.\\|/__tests__/.*\\.\\)[cm]?[jt]sx?\\'" js "^[ \t]*\\(?:it\\|test\\|describe\\|suite\\)\\(?:\\.[a-z]+\\)*([ \t\n]*\\(?:'\\([^'\n]+\\)'\\|\"\\([^\"\n]+\\)\"\\|`\\([^`$\n]+\\)`\\)")
    ("_spec\\.rb\\'" rspec "^[ \t]*\\(?:RSpec\\.\\)?\\(?:it\\|describe\\|context\\|specify\\|feature\\|scenario\\)\\_>.*?['\"]\\([^'\"\n]+\\)")
    ("_test\\.rb\\'\\|/test_[^/]*\\.rb\\'" minitest "^[ \t]*def +\\(test_[A-Za-z0-9_?!]+\\)")
    ("_test\\.exs\\'" mix "^[ \t]*\\(?:test\\|describe\\) +\"\\([^\"\n]+\\)\"")
    ("\\.php\\'" phpunit "^[ \t]*public +function +\\(test[A-Za-z0-9_]+\\)")
    ("\\.\\(?:java\\|kt\\)\\'" junit "^[ \t]*@\\(?:Parameterized\\)?Test\\_>[^\n]*\n\\(?:[ \t]*@[^\n]*\n\\)*[ \t]*\\(?:[a-z<>]+ +\\)*?\\(?:void\\|fun\\) +`?\\([A-Za-z0-9_ ]+\\)`? *(")
    ("\\.\\(?:cc\\|cpp\\|cxx\\|C\\)\\'" gtest "^\\(?:TYPED_\\)?TEST\\(?:_[FP]\\)? *( *\\([A-Za-z0-9_]+ *, *[A-Za-z0-9_]+\\) *)")
    ("\\.\\(?:cc\\|cpp\\|cxx\\|C\\)\\'" catch "^[ \t]*\\(?:TEST_CASE\\|SCENARIO\\)\\(?:_[A-Z_]+\\)? *([^\"\n]*\"\\([^\"\n]+\\)\"")
    ("\\.\\(?:c\\|cc\\|cpp\\|cxx\\)\\'" file "^\\(?:int\\|auto\\|void\\)[ \t\n]+\\(main\\) *(")
    ("\\.zig\\'" zig "^test +\"\\([^\"\n]+\\)\"")
    ("\\.swift\\'" swift "^[ \t]*func +\\(test[A-Za-z0-9_]+\\) *(")
    ("_test\\.dart\\'" dart "^[ \t]*\\(?:test\\|testWidgets\\|group\\) *( *['\"]\\([^'\"\n]+\\)")
    ("\\.sh\\'\\|\\.bash\\'" nil "\\`\\'")))

(defun eemacs--runnable-search (kind)
  "The next line of KIND, an entry of `eemacs--runnable-kinds': (POS NAME), point after it; nil when there is none."
  (let (found)
    (while (and (not found) (nth 2 kind) (re-search-forward (nth 2 kind) nil t))
      (let ((name (or (match-string-no-properties 1) (and (> (length (match-data)) 4) (or (match-string-no-properties 2) (match-string-no-properties 3))))) (at (match-beginning 0)))
        (unless (or (save-excursion (save-match-data (goto-char at) (skip-chars-forward " \t") (nth 8 (syntax-ppss))))   ; in a comment or a string
                    ;; any class matches: a test's is called so, or is a TestCase
                    (and (eq (nth 1 kind) 'pytest-class) (not (string-prefix-p "Test" name))
                         (not (string-search "TestCase" (match-string 0)))))
          (setq found (list at name)))))
    found))

(defun eemacs--up-to (name &rest dirs)
  "The nearest folder above this file with a file called NAME, or the project's."
  (ignore dirs)
  (expand-file-name (or (locate-dominating-file (or buffer-file-name default-directory) name) (eemacs-search--root))))

(defun eemacs--runnable (kind name at)
  "(LABEL COMMAND DIR) that runs the test NAME of KIND, whose line is at AT."
  (let* ((file buffer-file-name) (root (eemacs-search--root)) (rel (eemacs--word (file-relative-name file root)))
         (line (line-number-at-pos at)) (label (format "Test: %s" name)) (q #'eemacs--word))
    (pcase kind
      ('file (when-let* ((c (eemacs--file-task root))) (list (format "Run %s" (file-name-nondirectory file)) c root)))
      ((or 'pytest 'pytest-class)
       (let* ((class (and (eq kind 'pytest)
                          (save-excursion
                            (goto-char at)
                            (and (> (current-indentation) 0) (re-search-backward "^class +\\([A-Za-z0-9_]+\\)" nil t) (match-string-no-properties 1)))))
              (python (or (seq-find (lambda (p) (file-executable-p (expand-file-name p root))) '(".venv/bin/python" "venv/bin/python")) "python3"))
              (path (delq nil (list class name)))
              (pytest (or (not (save-excursion (goto-char (point-min)) (re-search-forward "\\_<TestCase\\_>" nil t))) (executable-find "pytest" t)
                          (file-exists-p (expand-file-name "conftest.py" root)) (file-exists-p (expand-file-name "pytest.ini" root))
                          (seq-some (lambda (b) (file-exists-p (expand-file-name (concat b "pytest") root))) '(".venv/bin/" "venv/bin/")))))
         (list label (if pytest (format "%s -m pytest %s" python (funcall q (concat (file-relative-name file root) "::" (string-join path "::"))))
                       (format "%s -m unittest %s.%s" python (replace-regexp-in-string "/" "." (file-name-sans-extension (file-relative-name file root))) (string-join path ".")))
               root)))
      ('cargo (list label (format "cargo test %s" name) (eemacs--up-to "Cargo.toml")))
      ('gotest (list label (format (if (string-prefix-p "Benchmark" name) "go test -run '^$' -bench '^%s$' ." "go test -v -run '^%s$' .") name) (file-name-directory file)))
      ('js
       (let* ((dir (eemacs--up-to "package.json")) (f (funcall q (file-relative-name file dir))) (name (funcall q name))
              (said (ignore-errors (with-temp-buffer (insert-file-contents (expand-file-name "package.json" dir)) (buffer-string))))
              (uses (lambda (p) (and said (string-search (concat "\"" p "\"") said)))))
         (list label (cond ((funcall uses "vitest") (format "npx vitest run %s -t %s" f name))
                           ((funcall uses "jest") (format "npx jest %s -t %s" f name))
                           ((funcall uses "@playwright/test") (format "npx playwright test %s:%d" f line))
                           ((funcall uses "mocha") (format "npx mocha %s -g %s" f name))
                           ((file-exists-p (expand-file-name "bun.lock" dir)) (format "bun test %s -t %s" f name))
                           (t (format "node --test --test-name-pattern %s %s" name f)))
               dir)))
      ('rspec (list label (format "%srspec %s:%d" (if (file-exists-p (expand-file-name "Gemfile" root)) "bundle exec " "") rel line) root))
      ('minitest (list label (format "ruby -Ilib -Itest %s -n %s" rel (funcall q name)) root))
      ('mix (let ((dir (eemacs--up-to "mix.exs"))) (list label (format "mix test %s:%d" (funcall q (file-relative-name file dir)) line) dir)))
      ('phpunit (list label (format "vendor/bin/phpunit --filter %s %s" (funcall q name) rel) root))
      ('junit
       (let* ((class (file-name-base file)) (gradle (locate-dominating-file file "gradlew")) (dir (expand-file-name (or gradle (locate-dominating-file file "pom.xml") root))))
         (list label (if gradle (format "./gradlew test --tests %s" (funcall q (concat "*" class "." name))) (format "mvn -q test -Dtest=%s" (funcall q (concat class "#" name)))) dir)))
      ('gtest (let ((n (replace-regexp-in-string " *, *" "." name))) (list (format "Test: %s" n) (format "cmake --build build && ctest --test-dir build --output-on-failure -R %s" (funcall q n)) root)))
      ('catch (list label (format "cmake --build build && ctest --test-dir build --output-on-failure -R %s" (funcall q (regexp-quote name))) root))
      ('zig (list label (format "zig test %s --test-filter %s" rel (funcall q name)) root))
      ('swift (list label (format "swift test --filter %s" name) root))
      ('dart (list label (format "dart test %s --plain-name %s" rel (funcall q name)) root)))))

(defvar-local eemacs--runnables-at nil "The text's tick when the marks beside its tests were last put.")
(defun eemacs--runnable-marks ()
  "This buffer's marks: overlays, so they stay with their lines as it is typed in."
  (when eemacs--runnables-at (seq-filter (lambda (o) (overlay-get o 'eemacs-runnable)) (overlays-in (point-min) (point-max)))))
(defvar-local eemacs--runnable-lines nil "(TICK LINE...): the marked lines, counted once a change.")
(defun eemacs--runnable-lines ()
  "The lines (0-based) with something that runs."
  (when eemacs--runnables-at
    (unless (equal (car eemacs--runnable-lines) (buffer-chars-modified-tick))
      (setq eemacs--runnable-lines
            (cons (buffer-chars-modified-tick)
                  (save-restriction (widen) (delete-dups (mapcar (lambda (o) (1- (line-number-at-pos (overlay-start o)))) (eemacs--runnable-marks)))))))
    (cdr eemacs--runnable-lines)))
(defun eemacs--runnables-put ()
  "Mark what runs in this buffer."
  (setq eemacs--runnables-at (buffer-chars-modified-tick) eemacs--runnable-lines nil)
  (save-match-data
    (save-excursion
      (save-restriction
        (widen)
        (remove-overlays (point-min) (point-max) 'eemacs-runnable t)
        (when (< (buffer-size) 1000000)
          (dolist (kind eemacs--runnable-kinds)
            (when (and (nth 1 kind) (string-match-p (nth 0 kind) buffer-file-name))
              (goto-char (point-min))
              (let (one)
                (while (setq one (eemacs--runnable-search kind))
                  (let ((o (save-excursion (goto-char (car one)) (make-overlay (line-beginning-position) (line-end-position)))))
                    (overlay-put o 'eemacs-runnable t) (overlay-put o 'evaporate t)
                    (overlay-put o 'eemacs-run (cons (nth 1 kind) (cadr one)))))))))))))
(defun eemacs--runnables-look ()
  "Idle: what is on screen has its marks as the text is now."
  (dolist (w (window-list nil 'no-minibuf))
    (with-current-buffer (window-buffer w)
      (when (and buffer-file-name (not (equal eemacs--runnables-at (buffer-chars-modified-tick)))
                 (seq-some (lambda (k) (and (nth 1 k) (string-match-p (car k) buffer-file-name))) eemacs--runnable-kinds))
        (ignore-errors (eemacs--runnables-put))
        (when (eemacs--runnable-marks) (force-window-update w))))))
(defvar eemacs--runnables-timer (run-with-idle-timer 0.4 t #'eemacs--runnables-look))

(defun eemacs--runnable-near ()
  "(LABEL COMMAND DIR) of the test the cursor is in: the last that begins at or above it; nil when it is in none."
  (when buffer-file-name
    (unless (equal eemacs--runnables-at (buffer-chars-modified-tick)) (ignore-errors (eemacs--runnables-put)))
    (let ((end (line-end-position)) best)
      (dolist (o (eemacs--runnable-marks))
        (when (and (<= (overlay-start o) end) (not (eq (car (overlay-get o 'eemacs-run)) 'file))
                   (or (not best) (> (overlay-start o) (overlay-start best))))
          (setq best o)))
      (when best (let ((r (overlay-get best 'eemacs-run))) (eemacs--runnable (car r) (cdr r) (overlay-start best)))))))
(defun eemacs--runnable-on (line)
  "(LABEL COMMAND DIR) of what is marked on LINE (0-based), or nil."
  (when-let* ((o (seq-find (lambda (o) (= line (1- (line-number-at-pos (overlay-start o))))) (eemacs--runnable-marks))) (r (overlay-get o 'eemacs-run)))
    (eemacs--runnable (car r) (cdr r) (overlay-start o))))

;;; ── Running ─────────────────────────────────────────────────────────────

(defun eemacs--run-task (task)
  "Run TASK, (LABEL COMMAND DIR), in the terminal."
  (let ((inhibit-message t)) (save-some-buffers t (lambda () (and buffer-file-name t))))
  (setq eemacs--last-task task)
  (eemacs-terminal-run (nth 1 task) (nth 2 task)))

(defun eemacs-run-task (&optional again)
  "Run one of the project's tasks, or any command, in the terminal."
  (interactive)
  (if (and again eemacs--last-task) (eemacs--run-task eemacs--last-task)
    (let* ((tasks (eemacs--tasks)) (names (mapcar #'car tasks))
           (pick (string-trim (completing-read "Run: " (lambda (s p a) (if (eq a 'metadata) '(metadata (category . task) (display-sort-function . identity))
                                                                        (complete-with-action a names s p)))))))
      (unless (string-empty-p pick)
        (eemacs--run-task (or (assoc pick tasks) (list pick pick (eemacs-search--root))))))))
(defun eemacs-run-again () "Run the last task again." (interactive) (eemacs-run-task t))
(defun eemacs-run-test ()
  "Run the test the cursor is in, that one alone."
  (interactive)
  (let ((test (eemacs--runnable-near)))
    (if test (eemacs--run-task test)
      (message (if buffer-file-name "The cursor isn't in a test" "Save this in a file first")))))

(provide 'eemacs-tasks)
;;; eemacs-tasks.el ends here
