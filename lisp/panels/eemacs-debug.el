;;; eemacs-debug.el --- the debugger  -*- lexical-binding: t -*-

;; Zed's debugger: breakpoints in the gutter, a panel with the variables and
;; the call stack, values beside the code.  It speaks the Debug Adapter
;; Protocol to a program that does the work: GDB (14 or later) or lldb-dap for
;; C, C++ and Rust, debugpy for Python.  Everything is asynchronous.

(require 'cl-lib)
(require 'seq)
(defvar eemacs--panel) (defvar eemacs-has-panels) (defvar eemacs-beginner) (defvar eemacs--tabbed)
(defvar eemacs-zed-map)

(defvar eemacs-debug--proc nil "The adapter.")
(defvar eemacs-debug--status nil "nil, `starting', `running' or `stopped'.")
(defvar eemacs-debug--config nil "What is being debugged, or was last: (NAME COMMAND LAUNCH-ARGUMENTS ROOT).")
(defvar eemacs-debug--input "" "Bytes from the adapter not read yet.")
(defvar eemacs-debug--seq 0)
(defvar eemacs-debug--waiting nil "(SEQ . FUNCTION) of the requests out.")
(defvar eemacs-debug--thread nil)
(defvar eemacs-debug--why "" "Why it stopped.")
(defvar eemacs-debug--frames nil "(ID NAME FILE LINE) each, innermost first.")
(defvar eemacs-debug--frame nil "The one looked at.")
(defvar eemacs-debug--variables nil "(NAME VALUE REFERENCE OPEN CHILDREN SCOPE-P) each, of that frame.")
(defvar-local eemacs-debug--here nil "Non-nil once a breakpoint was put in this buffer.")
(put 'eemacs-debug--here 'permanent-local t)   ; the breakpoints outlive a change of mode
(defvar-local eemacs-debug--file nil "This file, as the debugger names it.")
(defvar eemacs-debug--inline nil "Overlays with values beside the code.")

;;; ── Breakpoints ─────────────────────────────────────────────────────────

(defvar eemacs-debug--closed nil "(FILE (LINE . CONDITION)...): breakpoints in files that aren't open.")

(defun eemacs-debug--overlays ()
  (sort (seq-filter (lambda (o) (overlay-get o 'eemacs-breakpoint)) (overlays-in (point-min) (1+ (point-max))))
        (lambda (a b) (< (overlay-start a) (overlay-start b)))))
(defun eemacs-debug--put (&optional condition)
  (let ((o (make-overlay (line-beginning-position) (line-beginning-position))))
    (overlay-put o 'eemacs-breakpoint t)
    (overlay-put o 'eemacs-condition condition)
    (setq eemacs-debug--here t)
    o))
(defun eemacs-debug--points (file)
  "FILE's breakpoints, now: (LINE . CONDITION) each, CONDITION nil to stop every time."
  (let ((b (find-buffer-visiting file)))
    (if b (with-current-buffer b
            (save-restriction (widen)
                              (seq-uniq (mapcar (lambda (o) (cons (line-number-at-pos (overlay-start o)) (overlay-get o 'eemacs-condition))) (eemacs-debug--overlays))
                                        (lambda (a b) (= (car a) (car b))))))
      (cdr (assoc file eemacs-debug--closed)))))
(defun eemacs-debug--files ()
  "Every file with a breakpoint."
  (delete-dups (append (delq nil (mapcar (lambda (b) (with-current-buffer b (and buffer-file-name (eemacs-debug--overlays) buffer-file-name)))
                                         (buffer-list)))
                       (mapcar #'car eemacs-debug--closed))))

(add-hook 'kill-buffer-hook
          (lambda ()
            (when-let* ((file buffer-file-name) (points (and (eemacs-debug--overlays) (eemacs-debug--points file))))
              (push (cons file points) eemacs-debug--closed))))
(add-hook 'find-file-hook
          (lambda ()
            (when-let* ((known (assoc buffer-file-name eemacs-debug--closed)))
              (setq eemacs-debug--closed (delq known eemacs-debug--closed))
              (save-excursion
                (pcase-dolist (`(,l . ,condition) (cdr known)) (goto-char (point-min)) (forward-line (1- l)) (eemacs-debug--put condition))))))

(defun eemacs-debug-breakpoint ()
  "Stop here when debugging, or don't any more."
  (interactive)
  (if (not buffer-file-name) (message "Save this in a file first")
    (let ((here (seq-filter (lambda (o) (= (line-number-at-pos (overlay-start o)) (line-number-at-pos))) (eemacs-debug--overlays))))
      (if here (mapc #'delete-overlay here) (eemacs-debug--put)))
    (when eemacs-debug--status (eemacs-debug--send-breakpoints buffer-file-name))))

(defun eemacs-debug-condition ()
  "Stop here only when an expression is true (\"i == 10\"); none: every time."
  (interactive)
  (if (not buffer-file-name) (message "Save this in a file first")
    (let* ((line (line-number-at-pos)) (b (current-buffer))
           (on-line (lambda () (seq-filter (lambda (o) (= (line-number-at-pos (overlay-start o)) line)) (eemacs-debug--overlays))))
           (old (seq-some (lambda (o) (overlay-get o 'eemacs-condition)) (funcall on-line)))
           (new (string-trim (read-string "Stop here only when this is true: " old)))
           (new (and (not (string-empty-p new)) new)))
      (with-current-buffer b
        (let ((here (funcall on-line)))
          (if here (dolist (o here) (overlay-put o 'eemacs-condition new)) (save-excursion (eemacs-debug--put new))))
        (when eemacs-debug--status (eemacs-debug--send-breakpoints buffer-file-name)))
      (message (if new "Stops at line %d when %s" "Stops at line %d every time") line new))))

(defun eemacs-debug-click (id line)
  "A click beside LINE's number (0-based) in window ID: runs the test that
begins there, else a breakpoint."
  (when-let* ((w (eemacs--window id)))
    (with-current-buffer (window-buffer w)
      (save-excursion
        (goto-char (point-min)) (forward-line line)
        (if-let* (((eql 4 (alist-get line (eemacs-debug--marks w)))) (task (eemacs--runnable-on line))) (eemacs--run-task task)
          (eemacs-debug-breakpoint))))))

(defun eemacs-debug-clear ()
  "Remove every breakpoint."
  (interactive)
  (let ((files (eemacs-debug--files)))
    (setq eemacs-debug--closed nil)
    (dolist (b (buffer-list)) (with-current-buffer b (mapc #'delete-overlay (eemacs-debug--overlays))))
    (when eemacs-debug--status (mapc #'eemacs-debug--send-breakpoints files))
    (message (if files "Removed every breakpoint" "There are no breakpoints"))))

(defun eemacs-debug--marks (w)
  "Window W's lines with a mark, (LINE . KIND): 1 a breakpoint, 2 where the
program is, 3 both, 4 something that runs begins here.  LINE is 0-based."
  (with-current-buffer (window-buffer w)
    (when (and buffer-file-name (or eemacs-debug--here eemacs-debug--status (bound-and-true-p eemacs--runnables-at)))   ; nothing to look for otherwise
      (let ((marks (mapcar (lambda (o) (cons (1- (line-number-at-pos (overlay-start o))) 1)) (eemacs-debug--overlays)))
            (f eemacs-debug--frame))
        (when (and f (eq eemacs-debug--status 'stopped) (nth 2 f) (equal (nth 2 f) eemacs-debug--file))
          (let ((at (assq (1- (nth 3 f)) marks)))
            (if at (setcdr at 3) (push (cons (1- (nth 3 f)) 2) marks))))
        (when (fboundp 'eemacs--runnable-lines)
          (dolist (l (eemacs--runnable-lines)) (unless (assq l marks) (push (cons l 4) marks))))
        marks))))

;;; ── The protocol ────────────────────────────────────────────────────────

(defun eemacs-debug--send (command args &optional then)
  "Ask the adapter for COMMAND; THEN is called with (OK BODY MESSAGE)."
  (when (process-live-p eemacs-debug--proc)
    (let* ((seq (cl-incf eemacs-debug--seq))
           (json (encode-coding-string (json-serialize (list :seq seq :type "request" :command command :arguments args)
                                                       :false-object :false :null-object :null)
                                       'utf-8)))
      (when then (push (cons seq then) eemacs-debug--waiting))
      (ignore-errors (process-send-string eemacs-debug--proc (format "Content-Length: %d\r\n\r\n%s" (length json) json))))))

(defun eemacs-debug--filter (p bytes)
  (when (eq p eemacs-debug--proc)
    (setq eemacs-debug--input (concat eemacs-debug--input bytes))
    (let (n end)
      (while (and (string-match "\\(?:\\`\\|\n\\)Content-Length: *\\([0-9]+\\)[^\0]*?\r\n\r\n" eemacs-debug--input)
                  (setq n (string-to-number (match-string 1 eemacs-debug--input)) end (match-end 0))
                  (>= (length eemacs-debug--input) (+ end n)))
        (let ((m (condition-case nil
                     (json-parse-string (decode-coding-string (substring eemacs-debug--input end (+ end n)) 'utf-8)
                                        :object-type 'plist :array-type 'list :null-object nil :false-object nil)
                   (error nil))))
          (setq eemacs-debug--input (substring eemacs-debug--input (+ end n)))
          (when m (with-demoted-errors "eemacs debugger: %S" (eemacs-debug--got m))))))))

(defun eemacs-debug--got (m)
  (pcase (plist-get m :type)
    ("response"
     (let ((w (assq (plist-get m :request_seq) eemacs-debug--waiting)))
       (when w
         (setq eemacs-debug--waiting (delq w eemacs-debug--waiting))
         (funcall (cdr w) (plist-get m :success) (plist-get m :body) (plist-get m :message)))))
    ("event" (eemacs-debug--event (plist-get m :event) (plist-get m :body)))))

(defun eemacs-debug--event (what body)
  (pcase what
    ("initialized"
     (mapc #'eemacs-debug--send-breakpoints (eemacs-debug--files))
     (when (equal (nth 0 eemacs-debug--config) "python")
       (eemacs-debug--send "setExceptionBreakpoints" (list :filters ["uncaught"])))
     (eemacs-debug--send "configurationDone" nil)
     (when (eq eemacs-debug--status 'starting) (setq eemacs-debug--status 'running)))
    ("stopped" (eemacs-debug--stopped body))
    ("continued" (eemacs-debug--running))
    ("output" (unless (equal (plist-get body :category) "telemetry") (eemacs-debug--print (plist-get body :output))))
    ("exited" (let ((code (or (plist-get body :exitCode) 0)))
                (eemacs-debug--print (format "\n[finished%s]\n" (if (zerop code) "" (format " with code %d" code))))
                (message (if (zerop code) "The program finished" "The program finished with code %d") code)))
    ("terminated" (eemacs-debug-stop))))

(defun eemacs-debug--send-breakpoints (file)
  (eemacs-debug--send "setBreakpoints"
                      (list :source (list :path (eemacs-debug--there file))
                            :breakpoints (vconcat (mapcar (lambda (p) (append (list :line (car p)) (and (cdr p) (list :condition (cdr p))))) (eemacs-debug--points file))))))

;;; ── Stopped somewhere ───────────────────────────────────────────────────

(defun eemacs-debug--running ()
  (setq eemacs-debug--status 'running eemacs-debug--frames nil eemacs-debug--frame nil eemacs-debug--variables nil)
  (eemacs-debug--inline-clear))

(defun eemacs-debug--stopped (body)
  (setq eemacs-debug--status 'stopped
        eemacs-debug--thread (or (plist-get body :threadId) eemacs-debug--thread 1)
        eemacs-debug--why (pcase (plist-get body :reason)
                            ("breakpoint" "at a breakpoint") ("step" "after a step") ("pause" "") ("entry" "at the start")
                            ("exception" (concat "on an error" (if (plist-get body :text) (concat ": " (plist-get body :text)) "")))
                            (r (or (plist-get body :description) r ""))))
  (when (equal (plist-get body :reason) "exception") (message "Stopped %s" eemacs-debug--why))
  (eemacs-debug--send
   "stackTrace" (list :threadId eemacs-debug--thread :startFrame 0 :levels 60)
   (lambda (ok body _)
     (when (and ok (eq eemacs-debug--status 'stopped))
       (setq eemacs-debug--frames
             (mapcar (lambda (f)
                       (let* ((path (plist-get (plist-get f :source) :path)) (path (and path (eemacs-debug--from-there path))))
                         (list (plist-get f :id) (or (plist-get f :name) "?")
                               (and path (file-exists-p path) (file-truename path)) (or (plist-get f :line) 0))))
                     (plist-get body :stackFrames)))
       (let ((f (or (seq-find (lambda (f) (nth 2 f)) eemacs-debug--frames) (car eemacs-debug--frames))))
         (when f (eemacs-debug--look-at f)))))))

(defun eemacs-debug--look-at (f)
  "Go to stack frame F, and read its variables."
  (setq eemacs-debug--frame f)
  (when (nth 2 f)
    (unless (active-minibuffer-window)
      (let ((w (selected-window)))
        (when (window-parameter w 'window-side)
          (setq w (seq-find (lambda (w) (not (window-parameter w 'window-side))) (window-list nil 'no-mini) w)))
        (select-window w)))
    (let ((b (find-file-noselect (nth 2 f))))
      (with-current-buffer b (setq eemacs-debug--file (nth 2 f)))
      (unless (active-minibuffer-window)
        (switch-to-buffer b nil t)
        (goto-char (point-min))
        (forward-line (1- (nth 3 f)))
        (back-to-indentation))))
  (let ((open (mapcar #'car (seq-filter (lambda (v) (nth 3 v)) eemacs-debug--variables))))   ; what was open stays so
    (setq eemacs-debug--variables nil)
    (eemacs-debug--send
     "scopes" (list :frameId (nth 0 f))
     (lambda (ok body _)
       (when ok
         (dolist (s (plist-get body :scopes))
           (unless (or (plist-get s :expensive) (string-match-p "register\\|global" (downcase (or (plist-get s :name) ""))))
             (eemacs-debug--read (plist-get s :variablesReference)
                                 (lambda (vars)
                                   (when (eq f eemacs-debug--frame)
                                     (setq eemacs-debug--variables (append eemacs-debug--variables vars))
                                     (dolist (v vars) (when (member (car v) open) (eemacs-debug--open v)))
                                     (eemacs-debug--inline-show)))))))))))

(defun eemacs-debug--read (ref then)
  "Call THEN with the variables REF stands for."
  (eemacs-debug--send
   "variables" (list :variablesReference ref)
   (lambda (ok body _)
     (when ok
       (funcall then
                (mapcar (lambda (v) (list (plist-get v :name) (replace-regexp-in-string "[ \t\n]+" " " (or (plist-get v :value) ""))
                                          (or (plist-get v :variablesReference) 0) nil nil))
                        (seq-remove (lambda (v) (string-match-p "\\`\\(?:special\\|function\\|class\\|protected\\) variables\\'"
                                                                (or (plist-get v :name) "")))
                                    (seq-take (plist-get body :variables) 300))))))))

(defun eemacs-debug--open (v)
  "Open variable V, or close it."
  (when (> (nth 2 v) 0)
    (setcar (nthcdr 3 v) (not (nth 3 v)))
    (when (and (nth 3 v) (not (nth 4 v)))
      (eemacs-debug--read (nth 2 v) (lambda (vars) (setcar (nthcdr 4 v) (or vars (list (list "(empty)" "" 0 nil nil)))))))))

(defun eemacs-debug--inline-clear () (mapc #'delete-overlay eemacs-debug--inline) (setq eemacs-debug--inline nil))
(defun eemacs-debug--inline-show ()
  "Say what the variables are at the end of the lines that last set or use them."
  (eemacs-debug--inline-clear)
  (when-let* ((f eemacs-debug--frame) (file (nth 2 f)) (b (find-buffer-visiting file)))
    (with-current-buffer b
      (save-excursion
        (goto-char (point-min))
        (forward-line (1- (nth 3 f)))
        (let* ((here (line-beginning-position)) (case-fold-search nil) (lines nil) (parse-sexp-lookup-properties nil)
               (from (save-excursion   ; the function's first line: the last one with nothing before it
                       (while (and (not (bobp)) (or (looking-at-p "[ \t}#]\\|$"))) (forward-line -1))
                       (point))))
          (dolist (v (seq-take eemacs-debug--variables 40))
            (goto-char here)
            (when (and (string-match-p "\\`[A-Za-z_][A-Za-z0-9_]*\\'" (car v))
                       (not (string-match-p "\\`@?0x[0-9a-f]+\\'" (nth 1 v)))   ; an address says nothing
                       (re-search-backward (concat "\\_<" (regexp-quote (car v)) "\\_>") from t))
              (push (format "%s: %s" (car v) (truncate-string-to-width (nth 1 v) 40 nil nil "…"))
                    (alist-get (line-end-position) lines))))
          (pcase-dolist (`(,eol . ,says) lines)
            (let ((o (make-overlay eol eol)))
              (overlay-put o 'after-string (propertize (concat "   " (string-join (nreverse says) "   ")) 'face 'shadow))
              (push o eemacs-debug--inline))))))))

(defun eemacs-debug--eldoc (say &rest _)
  "The value of what the pointer is on, while stopped."
  (when (and (eq eemacs-debug--status 'stopped) (nth 0 eemacs-debug--frame))
    (when-let* ((name (thing-at-point 'symbol t)))
      (eemacs-debug--send "evaluate" (list :expression name :frameId (nth 0 eemacs-debug--frame) :context "hover")
                          (lambda (ok body _) (funcall say (and ok (format "%s = %s" name (plist-get body :result))))))
      t)))
(add-hook 'eldoc-documentation-functions #'eemacs-debug--eldoc -50)

;;; ── The program's output ────────────────────────────────────────────────

(defconst eemacs-debug--console "*Debug Console*")
(defun eemacs-debug--print (text)
  ;; not the debugger's own remarks on a breakpoint in a program not loaded yet
  (when (and text (not (string-match-p "No source file named\\|Make breakpoint pending\\|\\`Breakpoint [0-9]+ .*pending" text)))
    (with-current-buffer (get-buffer-create eemacs-debug--console)
      (let ((inhibit-read-only t) (at-end (= (point) (point-max))))
        (save-excursion
          (goto-char (point-max))
          (insert (replace-regexp-in-string "\r\n?" "\n" text))
          (when (> (buffer-size) 500000) (delete-region (point-min) (+ (point-min) 100000))))
        (when at-end (goto-char (point-max))))
      (dolist (w (get-buffer-window-list nil nil t)) (set-window-point w (point-max))))))
(defun eemacs-debug-console ()
  "Show what the program being debugged prints."
  (interactive)
  (with-current-buffer (get-buffer-create eemacs-debug--console)
    (unless (derived-mode-p 'special-mode) (special-mode) (setq buffer-undo-list t mode-name "Console")))
  (display-buffer eemacs-debug--console '((display-buffer-in-side-window) (side . bottom) (slot . 0) (window-height . 0.25))))

;;; ── Starting and stopping ───────────────────────────────────────────────

(defun eemacs-debug--root () (expand-file-name (eemacs-search--root)))
;; a program on a server is debugged there: its debugger is asked with the names files have there
(defun eemacs-debug--there (path) (or (file-remote-p path 'localname) path))
(defun eemacs-debug--from-there (path)
  (concat (and eemacs-debug--config (file-remote-p (nth 3 eemacs-debug--config))) path))
(defun eemacs-debug--native ()
  "The debugger for compiled programs: a command, or nil."
  ;; (its version isn't asked: that takes a second; an old one says so itself)
  (cond ((executable-find "gdb" t) '("gdb" "-q" "-i" "dap"))
        ((executable-find "lldb-dap" t) '("lldb-dap"))
        ((and (eq system-type 'darwin) (car (ignore-errors (process-lines "xcrun" "-f" "lldb-dap")))) '("xcrun" "lldb-dap"))))

(defun eemacs-debug--python (root)
  (or (seq-find #'file-executable-p (mapcar (lambda (p) (expand-file-name p root)) '(".venv/bin/python" "venv/bin/python" "env/bin/python")))
      (executable-find "python3" t) (executable-find "python" t)))

(defun eemacs-debug--programs (root)
  "Programs built in ROOT, the newest first."
  (let (out)
    (dolist (d '("target/debug" "build/bin" "build" "bin" "out" "cmake-build-debug" "."))
      (let ((dir (expand-file-name d root)))
        (when (file-directory-p dir)
          (dolist (f (ignore-errors (directory-files dir t "\\`[^.]")))
            (when (and (file-regular-p f) (file-executable-p f)
                       (not (string-match-p "\\.\\(?:so[.0-9]*\\|a\\|o\\|dylib\\|sh\\|py\\|pl\\|rb\\|js\\|cmake\\|txt\\|md\\|json\\)\\'" f)))
              (push f out))))))
    (mapcar (lambda (f) (file-relative-name f root))
            (seq-take (sort (delete-dups out) (lambda (a b) (time-less-p (file-attribute-modification-time (file-attributes b))
                                                                         (file-attribute-modification-time (file-attributes a)))))
                      30))))

(defun eemacs-debug-start ()
  "Debug a program: this Python file, this C or C++ file, or one the project built."
  (interactive)
  (save-some-buffers t (lambda () (and buffer-file-name t)))
  (let* ((root (eemacs-debug--root)) (file buffer-file-name) (ext (and file (file-name-extension file)))
         (name (and file (file-name-nondirectory file)))
         (single (and (member ext '("c" "cc" "cpp" "cxx"))
                      (save-excursion (goto-char (point-min)) (re-search-forward "\\_<main *(" nil t))
                      (format "Build %s and debug it" name))))
    (if (equal ext "py") (eemacs-debug--start-python file root)
      (let ((debugger (eemacs-debug--native)))
        (if (not debugger) (message "Debugging a compiled program needs GDB 14 or later, or LLDB")
          (let* ((offered (append (and single (list single)) (eemacs-debug--programs root)))
                 (pick (string-trim (completing-read "Debug: " (lambda (s p a) (if (eq a 'metadata) '(metadata (category . task) (display-sort-function . identity))
                                                                                 (complete-with-action a offered s p)))))))
            (cond ((string-empty-p pick) (message "Nothing chosen"))
                  ((equal pick single) (eemacs-debug--build file root debugger))
                  (t (let ((words (split-string-and-unquote pick)))
                       (eemacs-debug--start-native debugger (expand-file-name (car words) root) (cdr words) root))))))))))

(defun eemacs-debug--build (file root debugger)
  "Compile FILE with debug information, then debug it."
  (let* ((c (string-suffix-p ".c" file))
         (cc (seq-find (lambda (p) (executable-find p t)) (if c '("cc" "gcc" "clang") '("c++" "g++" "clang++"))))
         (exe (expand-file-name (concat "eemacs-debug-" (file-name-base file)) (temporary-file-directory)))
         (out (generate-new-buffer " *eemacs-debug-build*"))
         (flags (let ((f (expand-file-name "compile_flags.txt" root)))
                  (and (file-exists-p f) (with-temp-buffer (insert-file-contents f) (split-string (buffer-string) "\n" t)))))
         (default-directory root))
    (if (not cc) (message "Building it needs a C or C++ compiler")
      (message "Building %s…" (file-name-nondirectory file))
      (make-process :name "eemacs-debug-build" :file-handler t :buffer out :noquery t :connection-type 'pipe
                    :command `(,cc "-g" "-O0" ,@flags ,file "-o" ,exe)
                    :sentinel (lambda (p _)
                                (unless (process-live-p p)
                                  (let ((said (with-current-buffer out (buffer-string))))
                                    (kill-buffer out)
                                    (if (zerop (process-exit-status p)) (eemacs-debug--start-native debugger exe nil root)
                                      (with-current-buffer (get-buffer-create eemacs-debug--console)
                                        (let ((inhibit-read-only t)) (erase-buffer)))
                                      (eemacs-debug--print said)
                                      (eemacs-debug-console)
                                      (message "It didn't build: the errors are below")))))))))

(defun eemacs-debug--start-native (debugger program args root)
  (if (not (file-executable-p program)) (message "%s isn't a program" (abbreviate-file-name program))
    (eemacs-debug--run (list "native" debugger
                             (list :program (eemacs-debug--there program) :args (vconcat args) :cwd (eemacs-debug--there (directory-file-name root))
                                   :stopAtBeginningOfMainSubprogram :false)
                             root))))
(defun eemacs-debug--start-python (file root)
  (let* ((python (eemacs-debug--python root)) (python (and python (eemacs-debug--there python))))
    (cond ((not python) (message "Debugging Python needs Python installed"))
          (t (eemacs-debug--run (list "python" (list python "-m" "debugpy.adapter")
                                      (list :type "python" :request "launch" :program (eemacs-debug--there file) :cwd (eemacs-debug--there (directory-file-name root))
                                            :python (vector python) :console "internalConsole" :justMyCode t :redirectOutput t)
                                      root))))))

(defun eemacs-debug--run (config)
  (eemacs-debug-stop t)
  (setq eemacs-debug--config config eemacs-debug--status 'starting eemacs-debug--input "" eemacs-debug--waiting nil eemacs-debug--seq 0
        eemacs-debug--thread nil)
  (message nil)
  (with-current-buffer (get-buffer-create eemacs-debug--console) (let ((inhibit-read-only t)) (erase-buffer)))
  (with-current-buffer (get-buffer-create " *eemacs-debug-stderr*") (erase-buffer))
  (eemacs-debug-console)
  (when (and eemacs-has-panels (not (eq eemacs--panel 'debug))) (eemacs--dock "debug"))
  (let ((default-directory (file-name-as-directory (nth 3 config))))
    (setq eemacs-debug--proc
          (make-process :name "eemacs-debug" :file-handler t :buffer nil :noquery t :connection-type 'pipe :coding 'no-conversion
                        :command (nth 1 config) :stderr (get-buffer-create " *eemacs-debug-stderr*")
                        :filter #'eemacs-debug--filter
                        :sentinel (lambda (p _) (when (and (eq p eemacs-debug--proc) (not (process-live-p p)))
                                                    (when (eq eemacs-debug--status 'starting) (eemacs-debug--explain))
                                                    (eemacs-debug--over))))))
  (eemacs-debug--send
   "initialize" (list :clientID "eemacs" :clientName "eemacs" :adapterID (nth 0 config) :pathFormat "path" :linesStartAt1 t :columnsStartAt1 t
                      :supportsVariableType t :supportsRunInTerminalRequest :false)
   (lambda (ok _ why)
     (if (not ok) (progn (message "The debugger didn't start: %s" why) (eemacs-debug-stop))
       (eemacs-debug--send "launch" (nth 2 config)
                           (lambda (ok _ why)
                             (unless ok (message "Couldn't run it: %s" (or why "the debugger refused")) (eemacs-debug-stop))))))))

(defun eemacs-debug--explain ()
  "The debugger ended before it began: say what it needs."
  (let ((said (with-current-buffer (get-buffer-create " *eemacs-debug-stderr*") (buffer-string))))
    (message "%s" (cond ((string-match-p "No module named .?debugpy" said)
                         (format "Debugging Python needs debugpy. In a terminal: %s -m pip install debugpy"
                                 (file-name-nondirectory (car (nth 1 eemacs-debug--config)))))
                        ((string-match-p "Interpreter .*unrecognized" said) "Debugging needs GDB 14 or later")
                        (t (concat "The debugger didn't start: " (or (car (last (split-string said "\n" t))) "it ended at once")))))))
(defun eemacs-debug--over ()
  (setq eemacs-debug--status nil eemacs-debug--proc nil eemacs-debug--frames nil eemacs-debug--frame nil eemacs-debug--variables nil
        eemacs-debug--waiting nil)
  (eemacs-debug--inline-clear))
(defun eemacs-debug-stop (&optional quiet)
  "Stop debugging, and the program with it."
  (interactive)
  (let ((p eemacs-debug--proc))
    (if (not p) (unless quiet (message "Nothing is being debugged"))
      (eemacs-debug--send "disconnect" (list :terminateDebuggee t))
      (eemacs-debug--over)
      ;; it ends the program and itself; one that doesn't is ended
      (run-with-timer 2 nil (lambda () (when (process-live-p p) (delete-process p)))))))

(defun eemacs-debug-restart () "Debug the same thing again." (interactive)
  (if eemacs-debug--config (eemacs-debug--run eemacs-debug--config) (eemacs-debug-start)))
(defun eemacs-debug--step (command)
  (if (not (eq eemacs-debug--status 'stopped))
      (message (if eemacs-debug--status "The program is running" "Nothing is being debugged"))
    (let ((thread eemacs-debug--thread))
      (setq eemacs-debug--status 'running)
      (eemacs-debug--inline-clear)
      (eemacs-debug--send command (list :threadId thread)
                          (lambda (ok _ why) (unless ok (setq eemacs-debug--status 'stopped) (message "%s" (or why "The debugger refused"))))))))
(defun eemacs-debug-go ()
  "Go on to the next breakpoint; start debugging when nothing is."
  (interactive)
  (if eemacs-debug--status (progn (eemacs-debug--step "continue") (when (eq eemacs-debug--status 'running) (eemacs-debug--running))) (eemacs-debug-start)))
(defun eemacs-debug-over () "Run this line." (interactive) (eemacs-debug--step "next"))
(defun eemacs-debug-into () "Go into the function this line calls." (interactive) (eemacs-debug--step "stepIn"))
(defun eemacs-debug-out () "Run to the end of this function." (interactive) (eemacs-debug--step "stepOut"))
(defun eemacs-debug-pause () "Stop the program where it is." (interactive)
  (if (eq eemacs-debug--status 'running) (eemacs-debug--send "pause" (list :threadId (or eemacs-debug--thread 1)))
    (message "The program isn't running")))
(defun eemacs-debug-evaluate ()
  "Work out an expression where the program is stopped."
  (interactive)
  (if (not (eq eemacs-debug--status 'stopped)) (message "Stop the program somewhere first")
    (let ((what (string-trim (read-string "Evaluate: " (or (and (use-region-p) (buffer-substring-no-properties (region-beginning) (region-end)))
                                                           (thing-at-point 'symbol t))))))
      (unless (string-empty-p what)
        (eemacs-debug--send "evaluate" (list :expression what :frameId (nth 0 eemacs-debug--frame) :context "repl")
                            (lambda (ok body why)
                              (let ((said (if ok (format "%s = %s" what (string-trim (or (plist-get body :result) ""))) (format "%s: %s" what (or why "no value")))))
                                (eemacs-debug--print (concat said "\n"))
                                (message "%s" said))))))))

;;; ── The panel ───────────────────────────────────────────────────────────

(defun eemacs-debug--variable-rows (vars depth)
  (mapcan (lambda (v)
            (cons (list (cond ((zerop (nth 2 v)) 'leaf) ((nth 3 v) 'open) (t 'closed)) depth (nth 0 v) (nth 1 v) nil (lambda () (eemacs-debug--open v)))
                  (and (nth 3 v) (eemacs-debug--variable-rows (nth 4 v) (1+ depth)))))
          vars))
(defun eemacs-debug--rows ()
  "(KIND DEPTH LABEL DETAIL CURRENT CLICK) each."
  (append
   (when (eq eemacs-debug--status 'stopped)
     (append (list (list 'header 0 "Variables" "" nil #'ignore))
             (or (eemacs-debug--variable-rows eemacs-debug--variables 0) (list (list 'leaf 0 "None yet" "" nil #'ignore)))
             (list (list 'header 0 "Call stack" "" nil #'ignore))
             (mapcar (lambda (f) (list 'leaf 0 (nth 1 f) (if (nth 2 f) (format "%s:%d" (file-name-nondirectory (nth 2 f)) (nth 3 f)) "")
                                       (eq f eemacs-debug--frame) (lambda () (eemacs-debug--look-at f))))
                     eemacs-debug--frames)))
   (when-let* ((files (eemacs-debug--files)))
     (cons (list 'header 0 "Breakpoints" "" nil #'ignore)
           (mapcan (lambda (file)
                     (mapcar (lambda (p) (list 'leaf 0 (format "%s:%d" (file-name-nondirectory file) (car p)) (if (cdr p) (concat "when " (cdr p)) "") nil
                                               (lambda () (find-file file) (goto-char (point-min)) (forward-line (1- (car p))))))
                             (eemacs-debug--points file)))
                   files)))))

(defun eemacs-debug--buttons ()
  (pcase eemacs-debug--status
    ('stopped '(("Continue" t eemacs-debug-go) ("Stop" nil eemacs-debug-stop) ("Over" nil eemacs-debug-over) ("Into" nil eemacs-debug-into)
                ("Out" nil eemacs-debug-out)))
    ('nil (append '(("Start Debugging…" t eemacs-debug-start)) (and eemacs-debug--config '(("Again" nil eemacs-debug-restart)))))
    (_ '(("Pause" t eemacs-debug-pause) ("Stop" nil eemacs-debug-stop)))))

(defun eemacs-debug--panel ()
  "What `eemacs--panel-state' sends, and (ROWS . BUTTONS) for the clicks."
  (let ((rows (eemacs-debug--rows)) (buttons (eemacs-debug--buttons)))
    (cons (list "debug"
                (pcase eemacs-debug--status ('stopped (upcase (string-trim (concat "Stopped " eemacs-debug--why)))) ('running "RUNNING") ('starting "STARTING…") (_ "DEBUG"))
                (if eemacs-debug--status "" "Click beside a line's number to stop there, then start.")
                (mapcar (lambda (r) (list (nth 0 r) (nth 1 r) (nth 2 r) (nth 3 r) "" nil (nth 4 r))) rows)
                (mapcar (lambda (b) (list (car b) (nth 1 b))) buttons))
          (cons rows buttons))))
(defun eemacs-debug-panel () "Show the debugger at the left: variables, the call stack, breakpoints." (interactive)
  (if eemacs-has-panels (eemacs--dock "debug") (message "The debugger's panel needs the window, not a terminal")))

;;; ── Who calls this ──────────────────────────────────────────────────────

(defun eemacs-find-callers ()
  "List what calls the function at the cursor; pick one to go there."
  (interactive)
  (if (not (and (fboundp 'eglot-managed-p) (eglot-managed-p) (eglot-server-capable :callHierarchyProvider)))
      (message "Finding callers needs a language server for this file")
    (let* ((server (eglot-current-server))
           (item (car (append (ignore-errors (jsonrpc-request server :textDocument/prepareCallHierarchy (eglot--TextDocumentPositionParams)
                                                                    :timeout 3))
                              nil)))
           (calls (and item (append (jsonrpc-request server :callHierarchy/incomingCalls (list :item item) :timeout 5) nil)))
           (rows (mapcan (lambda (c)
                           (let* ((from (plist-get c :from)) (file (eglot-uri-to-path (plist-get from :uri))))
                             (mapcar (lambda (r) (let ((l (1+ (plist-get (plist-get r :start) :line))))
                                                   (list (format "%s  %s:%d" (plist-get from :name) (file-name-nondirectory file) l) file r)))
                                     (append (plist-get c :fromRanges) nil))))
                         calls)))
      (cond ((not item) (message "Put the cursor on a function first"))
            ((null rows) (call-interactively #'eemacs-find-references))   ; no index of calls yet: every use of it
            (t (let ((r (assoc (apply #'eemacs--choose (format "Calls to %s: " (plist-get item :name)) (mapcar #'car rows)) rows)))
                 (when r (find-file (nth 1 r)) (goto-char (car (eglot-range-region (nth 2 r)))))))))))

;;; ── Keys ────────────────────────────────────────────────────────────────

(defun eemacs-debug--while (cmd)
  "A key for CMD only while something is being debugged."
  `(menu-item "" ,cmd :filter ,(lambda (c) (and eemacs-debug--status c))))
(pcase-dolist (`(,k ,c)
               `(("<f4>" eemacs-debug-start) ("<f5>" eemacs-debug-go) ("<f9>" eemacs-debug-breakpoint)
                 ("S-<f5>" ,(eemacs-debug--while #'eemacs-debug-stop)) ("C-S-<f5>" eemacs-debug-restart)
                 ("<f7>" ,(eemacs-debug--while #'eemacs-debug-over)) ("<f10>" ,(eemacs-debug--while #'eemacs-debug-over))
                 ("<f11>" ,(eemacs-debug--while #'eemacs-debug-into)) ("C-<f11>" ,(eemacs-debug--while #'eemacs-debug-into))
                 ("S-<f11>" ,(eemacs-debug--while #'eemacs-debug-out))))
  (define-key eemacs-zed-map (kbd k) c))
(define-key eemacs-zed-map (kbd "<f6>")
            `(menu-item "" other-window :filter ,(lambda (c) (if (eq eemacs-debug--status 'running) #'eemacs-debug-pause c))))
(define-key eemacs--ctrl-k-map (kbd "C-h") #'eemacs-find-callers)

(provide 'eemacs-debug)
;;; eemacs-debug.el ends here
