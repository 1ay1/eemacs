;;; eemacs-terminal.el --- the terminal panel  -*- lexical-binding: t -*-

;; Zed's terminal: real shells (term.el, a pty each) in a panel along the
;; bottom, started in the project, with tabs.  For a beginner its keys are a
;; terminal's: Ctrl+C interrupts, Ctrl+R searches the shell's history, Escape
;; and the function keys reach the program; Ctrl+Shift+C / V copy and paste.
;;
;; Also here: `eemacs--setting', how the Settings page tells Lisp a choice.

(require 'cl-lib)
(require 'seq)
(defvar eemacs-beginner) (defvar eemacs-zed-ctrl)
(defvar term-raw-map) (defvar term-mode-map) (defvar term-home-marker) (defvar term-width) (defvar term-height)
(defvar term-current-row) (defvar term-current-column) (defvar term-start-line-column) (defvar term-do-line-wrapping)
(defvar term-terminal-undecoded-bytes) (defvar term-pending-delete-marker) (defvar term-kill-echo-list)
(defvar term-pager-count) (defvar term-scroll-with-delete) (defvar term-current-face) (defvar term-buffer-maximum-size)
(defvar term-insert-mode) (defvar term-saved-home-marker) (defvar term-escape-char)
(declare-function term-send-raw-string "term") (declare-function term-ansi-make-term "term")
(declare-function term-mode "term") (declare-function term-char-mode "term") (declare-function term-emulate-terminal "term")

(defcustom eemacs-terminal-shell nil
  "The terminal panel's shell; nil means $SHELL (or /bin/sh)."
  :type '(choice (const :tag "Your login shell" nil) string) :group 'eemacs)
(defcustom eemacs-terminal-scrollback 10000
  "How many lines of output a terminal keeps to scroll back through."
  :type 'integer :group 'eemacs)
(defcustom eemacs-terminal-height 0.3
  "The terminal panel's height, as a part of the window's."
  :type 'number :group 'eemacs)
(defcustom eemacs-terminal-copy-on-select nil
  "Copy what is selected in a terminal as soon as it is selected."
  :type 'boolean :group 'eemacs)
(defcustom eemacs-terminal-close-on-exit t
  "Close a terminal's tab when its shell ends."
  :type 'boolean :group 'eemacs)
(defcustom eemacs-terminal-notify t
  "Say so on the desktop when a program in a terminal wants you (an agent has
a question, a build is done) and another application has the keyboard."
  :type 'boolean :group 'eemacs)

(defvar eemacs--terminals nil "The terminals, in the order they were opened: the panel's, and those moved to a pane.")
(defvar eemacs--terminal nil "The one the panel shows, or showed last.")
(defvar-local eemacs--terminal-keys nil "Non-nil in a beginner's terminal: its keys go to the shell.")

;;; ── A terminal the window runs itself ───────────────────────────────────
;;
;; The window frontend runs a beginner's terminals natively: the program's
;; output never passes through Lisp, and keys reach it without waiting for a
;; command to finish.  Lisp still owns the panel (its window, its tabs, which
;; one shows); the buffer is the terminal's name and nothing else.

(defvar eemacs-native-terminal nil
  "Non-nil when the frontend runs the panel's terminals itself (it says so).")
(defvar-local eemacs--terminal-native nil "Non-nil in a terminal the frontend runs.")
(defvar eemacs--shell-requests nil
  "((N . TEXT) ...), newest first: what the frontend's terminals were asked,
in order.  The frontend does each once, by its number.")
(defvar eemacs--shell-asked 0)
(defun eemacs--shell-ask (what name &rest more)
  "Ask the frontend to do WHAT to terminal NAME (MORE: tab-separated details)."
  (setq eemacs--shell-asked (1+ eemacs--shell-asked))
  (push (cons eemacs--shell-asked (mapconcat #'identity (append (list what name) more) "\t")) eemacs--shell-requests)
  (when-let* ((old (nthcdr 31 eemacs--shell-requests))) (setcdr old nil)))
(defun eemacs--terminal-native-p (&optional buffer)
  (buffer-local-value 'eemacs--terminal-native (or buffer (current-buffer))))

(defvar-local eemacs--terminal-token nil "What a terminal on a server is called there: it can be gone back to.")
(defvar eemacs--terminals-stay nil "Non-nil while terminals are closed only here: what runs in one on a server goes on.")
(defvar eemacs--terminals-made 0)

(defun eemacs--terminal-run-native (b dir &optional token)
  "Terminal B is a new shell in DIR, or the one called TOKEN that still runs there."
  (with-current-buffer b
    (let ((inhibit-read-only t)) (erase-buffer))
    (fundamental-mode)
    (setq-local eemacs--terminal-native t eemacs--terminal-keys t eemacs-zed-ctrl nil
                buffer-read-only t cursor-type nil default-directory dir
                eemacs--terminal-token
                (or token (format "%d.%d.%d" (emacs-pid) (setq eemacs--terminals-made (1+ eemacs--terminals-made)) (float-time))))
    (setq buffer-undo-list t)
    (add-hook 'kill-buffer-hook (lambda () (eemacs--shell-ask (if eemacs--terminals-stay "leave" "end") (buffer-name))) nil t)
    (eemacs--shell-ask "start" (buffer-name) dir (or eemacs-terminal-shell "") (number-to-string eemacs-terminal-scrollback)
                       eemacs--terminal-token (if token "again" ""))))

;;; `eemacs FILE', run in a terminal of a server (src/core/remote_hub.py)

(defvar eemacs--terminal-edits nil "((ID TERMINAL . BUFFERS)...): what `eemacs --wait' waits for.")
(defun eemacs--terminal-edit (name id wait &rest files)
  "Open FILES (FILE \"LINE:COL\" ...), asked for in terminal NAME; it WAITs until they are closed."
  (unless (assoc id eemacs--terminal-edits)   ; (asked again after the connection was lost)
    (let (buffers)
      (while files
        (let* ((file (car files)) (at (mapcar #'string-to-number (split-string (cadr files) ":" t))))
          (cond ((not (file-directory-p file))
                 (eemacs-terminal-open file (car at) (cadr at))
                 (cl-pushnew (current-buffer) buffers))
                ((file-equal-p file (eemacs-search--root)) (message "This is that folder"))
                (t (eemacs--switch-project file))))
        (setq files (cddr files)))
      (cond ((not wait))
            ((null buffers) (eemacs--shell-ask "edited" name id))
            (t (push (cons id (cons name buffers)) eemacs--terminal-edits)
               (dolist (b buffers) (with-current-buffer b (add-hook 'kill-buffer-hook #'eemacs--terminal-edited nil t)))
               (message "Close %s when you're done: the terminal waits for it" (if (cdr buffers) "these tabs" "this tab")))))))
(defun eemacs--terminal-edited ()
  "This buffer closes: a terminal that waited for it goes on."
  (dolist (e (copy-sequence eemacs--terminal-edits))
    (setf (cddr e) (delq (current-buffer) (cddr e)))
    (unless (cddr e)
      (setq eemacs--terminal-edits (delq e eemacs--terminal-edits))
      (eemacs--shell-ask "edited" (cadr e) (car e))
      ;; and so does the person: back to the terminal, if it is still in sight
      (let ((name (cadr e)))
        (run-with-timer 0 nil (lambda () (when-let* ((w (get-buffer-window name))) (select-window w))))))))

(defun eemacs--terminal-ended (name)
  "The frontend's terminal NAME ended: its program exited."
  (when-let* ((b (get-buffer name))) (eemacs--terminal-exited b)))
(defun eemacs--terminal-failed (name)
  "The frontend could not start terminal NAME: Lisp runs it after all."
  (when-let* ((b (get-buffer name)))
    (with-current-buffer b (kill-local-variable 'eemacs--terminal-native) (setq buffer-read-only nil))
    (let ((eemacs-native-terminal nil) (w (get-buffer-window b)))
      (if w (with-selected-window w (eemacs--terminal-run b)) (eemacs--terminal-run b)))))

(defun eemacs-terminal-open (file &optional line col)
  "Open FILE (at LINE and COL) in a pane of files: a Ctrl+click on its name in a terminal."
  (when-let* ((pane (seq-find (lambda (o) (not (window-parameter o 'window-side))) (window-list nil 'no-minibuf))))
    (select-window pane))
  (find-file file)
  (when line
    (goto-char (point-min))
    (forward-line (1- line))
    (when col (move-to-column (max 0 (1- col))))))
(defun eemacs-terminal-find ()
  "Find in what the terminal printed."
  (interactive)
  (if (eemacs--terminal-native-p) (eemacs--shell-ask "find" (buffer-name)) (call-interactively #'isearch-backward)))

(defun eemacs-terminal-menu (name)
  "A right click in terminal NAME."
  (when-let* ((b (get-buffer name)))
    (let* ((m (make-sparse-keymap)) (n 0)
           (add (lambda (label fn &optional keys)
                  (define-key-after m (vector (intern (format "i%d" (setq n (1+ n)))))
                    (if label (append (list 'menu-item label (lambda () (interactive) (with-current-buffer b (funcall fn))))
                                      (and keys (list :keys keys)))
                      '(menu-item "--"))))))
      (funcall add "Copy" #'eemacs-terminal-copy "C-S-c")
      (funcall add "Paste" #'eemacs-terminal-paste "C-S-v")
      (funcall add "Select All" #'eemacs-terminal-select-all)
      (funcall add "Find…" #'eemacs-terminal-find "C-S-f")
      (funcall add nil nil)
      (funcall add "Clear" #'eemacs-terminal-clear "C-S-l")
      (funcall add nil nil)
      (funcall add "New Terminal" #'eemacs-terminal-new "C-S-`")
      (funcall add "Close Terminal" #'eemacs-terminal-close "C-S-w")
      (setq eemacs--menu (list m nil (vconcat (eemacs--menu-items m)))))))

(defun eemacs-terminal-tab-menu (name)
  "A right click on terminal NAME's tab: what can be done to a terminal (a file's tab has other things)."
  (when-let* ((b (get-buffer name)))
    (let* ((m (make-sparse-keymap)) (n 0)
           (add (lambda (label fn &optional keys)
                  (define-key-after m (vector (intern (format "i%d" (setq n (1+ n)))))
                    (if label (append (list 'menu-item label (lambda () (interactive) (funcall fn))) (and keys (list :keys keys)))
                      '(menu-item "--")))))
           (panel (not (eemacs--terminal-pane b)))
           (others (lambda (keep) (dolist (o (eemacs--panel-terminals)) (unless (memq o keep) (eemacs--terminal-close o))))))
      (funcall add "Close Terminal" (lambda () (eemacs--terminal-close b)) "C-S-w")
      (when (and panel (cdr (eemacs--panel-terminals)))
        (funcall add "Close Other Terminals" (lambda () (funcall others (list b))))
        (funcall add "Close All Terminals" (lambda () (funcall others nil))))
      (funcall add nil nil)
      (funcall add "New Terminal" #'eemacs-terminal-new "C-S-`")
      (funcall add "Clear" (lambda () (with-current-buffer b (eemacs-terminal-clear))) "C-S-l")
      (funcall add nil nil)
      (if (not panel) (funcall add "Move to Panel" (lambda () (eemacs--terminal-dock b)))
        (funcall add "Move to a Pane" (lambda () (eemacs--terminal-undock b)))
        (funcall add "Hide Panel" (lambda () (when-let* ((w (eemacs--terminal-window))) (eemacs--terminal-hide w))) "C-j"))
      (setq eemacs--menu (list m nil (vconcat (eemacs--menu-items m)))))))

(defun eemacs--terminals () (setq eemacs--terminals (seq-filter #'buffer-live-p eemacs--terminals)))
(defun eemacs-terminal-p (&optional buffer) (and (memq (or buffer (current-buffer)) eemacs--terminals) t))
(defun eemacs--terminal-buffer ()
  "The terminal the panel shows or would show, or nil."
  (let ((all (eemacs--panel-terminals)))
    (if (memq eemacs--terminal all) eemacs--terminal (setq eemacs--terminal (car (last all))))))
(defun eemacs--terminal-window ()
  "The panel's window, or nil.  (A terminal moved to a pane is a tab there: that pane is no panel.)"
  (seq-find (lambda (w) (and (window-parameter w 'window-side) (eemacs-terminal-p (window-buffer w))))
            (window-list nil 'no-minibuf)))
(defun eemacs--terminal-pane (b)
  "The pane that has a tab for terminal B, or nil: it is the panel's."
  (seq-find (lambda (w) (memq b (window-parameter w 'eemacs-tabs))) (eemacs--panes)))
(defun eemacs--panel-terminals ()
  "The panel's own terminals: those with no tab in a pane."
  (seq-remove #'eemacs--terminal-pane (eemacs--terminals)))
(defun eemacs--terminal-panel-settle (w b next)
  "Terminal B left the panel's window W: it shows NEXT or another, or closes with the last."
  (when (and (window-live-p w) (eq (window-buffer w) b))
    (let ((all (eemacs--panel-terminals)))
      (if all (eemacs--terminal-show w (if (memq next all) next (car (last all))))
        (delete-window w)))))
(defun eemacs--terminal-dock (b &optional before)
  "Terminal B's tab goes to the panel, from a pane or along the panel's own
tabs: in front of BEFORE's (a buffer), else last."
  (let* ((from (eemacs--terminal-pane b)) (rest (remq b (eemacs--terminals)))
         (i (and (bufferp before) (seq-position rest before))))
    (setq eemacs--terminals (append (if i (seq-take rest i) rest) (list b) (and i (seq-drop rest i))))
    (when from
      (let ((next (eemacs--tab-beside (eemacs--pane-tabs from) b)))
        (set-window-parameter from 'eemacs-tabs (delq b (eemacs--pane-list from)))
        (when (eq (window-buffer from) b) (eemacs--pane-settle from next))))
    (let ((w (or (eemacs--terminal-window) (eemacs--terminal-display b))))
      (when w (eemacs--terminal-show w b) (select-window w)))))
(defun eemacs--terminal-undock (b)
  "Terminal B's tab goes from the panel to the pane of files used last."
  (when-let* ((pane (or (eemacs--recent-pane) (car (eemacs--panes)))))
    (eemacs--drop-tab (or (eemacs--terminal-window) pane) pane b nil 'end)))
(defun eemacs--terminal-split (w)
  "Pane W was split off one that shows a terminal: a terminal of its own goes there."
  (let ((dir default-directory) (b (eemacs--terminal-create)))
    (set-window-parameter w 'eemacs-pane w)
    (set-window-parameter w 'eemacs-tabs (list b))
    (set-window-buffer w b)
    (set-window-parameter w 'eemacs-tab-shown b)
    (eemacs--terminal-run b dir)))

(defun eemacs--terminal-create ()
  "A buffer for one more terminal: \"*Terminal*\", then \"*Terminal 2*\"..."
  (let ((k 1) name)
    (while (get-buffer (setq name (if (= k 1) "*Terminal*" (format "*Terminal %d*" k)))) (setq k (1+ k)))
    (let ((b (get-buffer-create name)))
      (setq eemacs--terminals (append (eemacs--terminals) (list b)) eemacs--terminal b)
      b)))

(defun eemacs--terminal-show (w b)
  "Show terminal B in the panel's window W."
  (set-window-dedicated-p w nil)
  (set-window-buffer w b)
  (set-window-dedicated-p w 'side)
  (setq eemacs--terminal b))

(defun eemacs--terminal-run (b &optional dir)
  "Start a shell in terminal B, shown in the selected window (it is told that
window's size), in DIR or the project's folder."
  (let* ((root (or dir (ignore-errors (eemacs-search--root)) default-directory))
         (default-directory (file-name-as-directory (expand-file-name root)))
         (shell (or eemacs-terminal-shell (getenv "SHELL") "/bin/sh"))
         ;; programs that ask may use every colour
         (process-environment (cons "COLORTERM=truecolor" process-environment)))
    (if (and eemacs-native-terminal eemacs-beginner) (eemacs--terminal-run-native b default-directory)
    (require 'term)
    (with-current-buffer b (let ((inhibit-read-only t)) (erase-buffer)))
    (let ((host (eemacs-remote-host)))
      (if (not host) (term-ansi-make-term (buffer-name b) shell)
        ;; a shell on the server: ssh is what runs here
        (let ((ssh (eemacs-remote--ssh host "-q" "-tt")) (path (file-remote-p default-directory 'localname)) (there default-directory)
              (default-directory temporary-file-directory))
          (apply #'term-ansi-make-term (buffer-name b) (car ssh) nil
                 (append (cdr ssh) (list (eemacs-remote--shell-command path '("COLORTERM=truecolor" "TERM_PROGRAM=eemacs")
                                                                       '("/bin/sh" "-c" "exec \"${SHELL:-/bin/sh}\" -l")))))
          (with-current-buffer b (setq default-directory there)))))
    (with-current-buffer b
      (term-mode)
      (term-char-mode)
      (setq term-buffer-maximum-size eemacs-terminal-scrollback)
      (if (not eemacs-beginner) (let (term-escape-char) (term-set-escape-char ?\C-x))
        ;; no key is the editor's prefix here: Ctrl+X leaves nano
        (dolist (k '("\C-x" "\C-c")) (define-key term-raw-map k 'term-send-raw))
        (setq-local eemacs--terminal-keys t eemacs-zed-ctrl nil)
        (add-hook 'pre-command-hook #'eemacs--terminal-pre nil t))
      (when-let* ((p (get-buffer-process b)))
        (set-process-query-on-exit-flag p nil)
        (let ((old (process-sentinel p)))
          (set-process-sentinel p (lambda (proc msg)
                                    (when (functionp old) (ignore-errors (funcall old proc msg)))
                                    (unless (process-live-p proc) (eemacs--terminal-exited b))))))))))

(defun eemacs--terminal-exited (b)
  (when (and eemacs-terminal-close-on-exit eemacs-beginner (buffer-live-p b)) (eemacs--terminal-close b)))

(defun eemacs--terminal-close (b)
  "End terminal B: the panel shows another, or closes with the last."
  (let* ((w (eemacs--terminal-window)) (w (and w (eq (window-buffer w) b) w)) (panel (not (eemacs--terminal-pane b)))
         (all (eemacs--panel-terminals)) (at (seq-position all b)) (rest (remq b all)))
    (setq eemacs--terminals (remq b eemacs--terminals))
    ;; the one that takes its place in the row of tabs (the one before, for the last)
    (when (eq eemacs--terminal b) (setq eemacs--terminal (or (and at (nth at rest)) (car (last rest)))))
    (when (and panel (window-live-p w))
      (if eemacs--terminal (eemacs--terminal-show w eemacs--terminal)
        (when (eq w (selected-window))
          (when-let* ((pane (seq-find (lambda (o) (not (window-parameter o 'window-side))) (window-list nil 'no-minibuf))))
            (select-window pane)))
        (ignore-errors (delete-window w))))
    (when (buffer-live-p b)
      (when-let* ((p (get-buffer-process b))) (set-process-sentinel p #'ignore) (ignore-errors (delete-process p)))
      ;; (a pane that showed it shows the tab beside, or closes)
      (let ((kill-buffer-query-functions nil)) (eemacs--close-buffer b)))))

(defvar eemacs--terminal-rows nil "The panel's height as it was last left (dragged to), in lines; nil: `eemacs-terminal-height'.")
(defun eemacs--terminal-display (b)
  (display-buffer b `((display-buffer-in-side-window) (side . bottom) (slot . 0)
                      (window-height . ,(if (and eemacs--terminal-rows (< (+ eemacs--terminal-rows 4) (frame-height))) eemacs--terminal-rows
                                          eemacs-terminal-height))
                      (preserve-size . (nil . t)))))
(defun eemacs--terminal-hide (w)
  "Hide the panel (the shells live on): it comes back as tall as it was, and the keys are a file's again."
  (setq eemacs--terminal-rows (window-total-height w))
  (when (eq w (selected-window))
    (when-let* ((pane (seq-find (lambda (o) (not (window-parameter o 'window-side))) (window-list nil 'no-minibuf))))
      (select-window pane)))
  (delete-window w))

(defun eemacs-terminal ()
  "Show the terminal panel, or hide it when it's what you're in."
  (interactive)
  (let ((w (eemacs--terminal-window)))
    (cond ((and w (eq w (selected-window))) (eemacs--terminal-hide w))   ; in it: hide it
          (w (select-window w))
          (t (let ((b (or (eemacs--terminal-buffer) (eemacs--terminal-create))))
               (when (setq w (eemacs--terminal-display b))
                 (select-window w)
                 (unless (or (get-buffer-process b) (eemacs--terminal-native-p b)) (eemacs--terminal-run b))))))))

(defun eemacs-terminal-run (command dir)
  "Run COMMAND in the terminal the panel shows (one opened in DIR when there is
none), as if typed there.  The keys stay where they are."
  (let* ((here (selected-window)) (w (eemacs--terminal-window))
         ;; no panel, but a pane shows one: there
         (pane (and (not w) (seq-find (lambda (o) (eemacs-terminal-p (window-buffer o))) (eemacs--panes)))))
    (unless (or w pane)
      (let ((default-directory dir) (b (eemacs--terminal-buffer)))
        (if (not b) (eemacs-terminal-new dir)
          (eemacs--terminal-display b))))
    (when-let* ((b (if pane (window-buffer pane) (eemacs--terminal-buffer))))
      (with-current-buffer b
        (if (eemacs--terminal-native-p) (eemacs--shell-ask "run" (buffer-name) (expand-file-name dir) command)
          (eemacs--terminal-raw (concat (if (file-equal-p dir default-directory) "" (format "cd %s && " (shell-quote-argument (or (file-remote-p dir 'localname) dir))))
                                        command "\n")))))
    (when (window-live-p here) (select-window here))))
(defun eemacs--terminal-run-new (command dir)
  "Run COMMAND in one more terminal: a program has the one that was there."
  (let ((here (selected-window)))
    (eemacs-terminal-new dir)
    (when-let* ((b (eemacs--terminal-buffer))) (with-current-buffer b (eemacs--shell-ask "send" (buffer-name) (concat command "\r"))))
    (when (window-live-p here) (select-window here))))

(defun eemacs-terminal-toggle ()
  "Show the terminal panel, or hide it: wherever the keys are (Ctrl+J, the status bar's button)."
  (interactive)
  (let ((w (eemacs--terminal-window)))
    (if w (eemacs--terminal-hide w) (eemacs-terminal))))

(defun eemacs-terminal-here (&optional dir)
  "Open a terminal in DIR: this file's folder, or the one clicked."
  (interactive)
  (eemacs-terminal-new (or dir (and buffer-file-name (file-name-directory buffer-file-name)) default-directory)))

(defun eemacs-terminal-new (&optional dir)
  "Open one more terminal in the panel (in DIR, or the project's folder)."
  (interactive)
  (let ((w (eemacs--terminal-window)) (b (eemacs--terminal-create)))
    (if w (eemacs--terminal-show w b) (setq w (eemacs--terminal-display b)))
    (when w
      (select-window w)
      (eemacs--terminal-run b dir))))

(defun eemacs-terminal-close ()
  "Close this terminal."
  (interactive)
  (if (eemacs-terminal-p) (eemacs--terminal-close (current-buffer)) (message "This isn't a terminal")))

(defun eemacs--terminal-cycle (step)
  (let* ((all (eemacs--panel-terminals)) (w (eemacs--terminal-window)) (i (seq-position all (eemacs--terminal-buffer))))
    (if (not (window-parameter (selected-window) 'window-side))   ; in a pane: its tabs are what there is to go through
        (if (> step 0) (eemacs-next-tab) (eemacs-previous-tab))
    (when (and w i (cdr all)) (eemacs--terminal-show w (nth (mod (+ i step) (length all)) all))))))
(defun eemacs-terminal-next () "Show the next terminal." (interactive) (eemacs--terminal-cycle 1))
(defun eemacs-terminal-previous () "Show the terminal before." (interactive) (eemacs--terminal-cycle -1))

;;; ── Working with what runs in it ───────────────────────────────────────
;;
;; eemacs has no AI of its own, by design: an agent is a program in a
;; terminal, whichever one likes.  What it needs of the editor is here: to be
;; heard when it wants the person, and to be told which lines are meant.

(defun eemacs--desktop-notify (title body)
  "Show TITLE and BODY as the desktop's own notification, where it has a way."
  (let ((mark (lambda (s) (replace-regexp-in-string "[&<>]" (lambda (c) (pcase c ("&" "&amp;") ("<" "&lt;") (_ "&gt;"))) s t t))))
    (ignore-errors
      (cond ((executable-find "notify-send")
             (call-process "notify-send" nil 0 nil "-a" "eemacs" "--" title (funcall mark body)))
            ((eq system-type 'darwin)
             (call-process "osascript" nil 0 nil "-e" (format "display notification %S with title %S" body title)))))))

(defun eemacs--terminal-wants-you (name program title body away)
  "PROGRAM in terminal NAME wants the person: it rang the bell (TITLE is empty)
or sent a notification, TITLE and BODY.  AWAY: another application has the
keyboard.  Its tab is marked till it is looked at; this says why."
  (let* ((who (if (string-empty-p program) (string-trim name "\\*" "\\*") program))
         (title (if (string-empty-p title) who title))
         (body (cond ((not (string-empty-p body)) body) ((equal title who) "Wants your attention") (t who))))
    (if away (when eemacs-terminal-notify (eemacs--desktop-notify title body))
      (message "%s: %s" title body))))

(defun eemacs-send-to-terminal ()
  "Name this file, or the lines selected, in the terminal: for the agent there.
It gets \"src/main.py:12-20 \", and the keyboard goes with it.  What is
selected in a buffer that is no file is sent as it is."
  (interactive)
  (let* ((file buffer-file-name) (region (use-region-p))
         (text (and region (buffer-substring-no-properties (region-beginning) (region-end))))
         (from (and region (line-number-at-pos (region-beginning) t)))
         ;; (whole lines: the start of the next one is not a line of them)
         (to (and region (line-number-at-pos (max (region-beginning) (if (eq (char-before (region-end)) ?\n) (1- (region-end)) (region-end))) t)))
         (lines (cond ((null region) "") ((= from to) (format ":%d" from)) (t (format ":%d-%d" from to)))))
    (cond
     ((eemacs-terminal-p) (message "Select something in a file first"))
     ((not (or file text)) (message "Select some text first"))
     (t
      (when region (deactivate-mark))
      (let ((b (or (seq-some (lambda (w) (and (eemacs-terminal-p (window-buffer w)) (window-buffer w))) (window-list nil 'no-minibuf))
                   (eemacs--terminal-buffer))))
        (cond ((null b) (eemacs-terminal-new) (setq b (eemacs--terminal-buffer)))
              ((get-buffer-window b) (select-window (get-buffer-window b)))
              (t (when-let* ((w (eemacs--terminal-display b))) (select-window w))))
        (with-current-buffer b
          (cond ((not (eemacs--terminal-native-p))
                 (eemacs--terminal-raw (if file (concat (let ((r (file-relative-name file))) (if (string-prefix-p ".." r) file r)) lines " ") text)))
                ;; (the frontend knows where the program is, to name the file from there)
                (file (eemacs--shell-ask "mention" (buffer-name) file lines))
                (t (eemacs--shell-ask "insert" (buffer-name) text)))))))))

(defun eemacs-drop-files (files id)
  "FILES were dropped from another application on window ID (nil: elsewhere):
a folder opens as the project, files each in a tab there."
  (eemacs--leave-prompt
    (when-let* ((w (and id (eemacs--window id)))) (select-window w))
    (when (fboundp 'eemacs--out-of-panel) (eemacs--out-of-panel))
    (if (and (null (cdr files)) (file-directory-p (car files))) (eemacs-open-folder (car files))
      (dolist (f files) (when (file-regular-p f) (find-file f))))))

;;; ── Its keys ────────────────────────────────────────────────────────────

(defvar term-using-alternate-sub-buffer)
(defun eemacs--terminal-fullscreen-p ()
  "Non-nil when a full-screen program has this terminal: more keys are its own.
\(A native one's keys never come here then: the frontend sees to it.)"
  (and (not (eemacs--terminal-native-p)) (bound-and-true-p term-using-alternate-sub-buffer)))
(defun eemacs-terminal-quick-open ()
  "Go to a file in the project, from a terminal."
  (interactive)
  (if (eemacs--terminal-fullscreen-p) (eemacs--terminal-raw "\C-p") (eemacs-quick-open)))
(defun eemacs-terminal-next-pane ()
  "Go to the next pane, from a terminal."
  (interactive)
  (if (eemacs--terminal-fullscreen-p) (eemacs--terminal-function-key) (other-window 1)))

(defun eemacs--terminal-to-prompt ()
  "Back to where the shell is: a click, or scrolling up, moved away."
  (when-let* ((p (get-buffer-process (current-buffer))))
    (deactivate-mark)
    (goto-char (process-mark p))))
(defun eemacs--terminal-pre ()
  (when (and (symbolp this-command) (string-prefix-p "term-send" (symbol-name this-command))) (eemacs--terminal-to-prompt)))
(defun eemacs--terminal-raw (s)
  (cond ((eemacs--terminal-native-p) (eemacs--shell-ask "send" (buffer-name) s))
        ((get-buffer-process (current-buffer))
         (eemacs--terminal-to-prompt)
         (term-send-raw-string s))))
(defun eemacs--terminal-sends (s) (lambda () (interactive) (eemacs--terminal-raw s)))

(defun eemacs-terminal-copy ()
  "Copy what is selected in the terminal."
  (interactive)
  (cond ((eemacs--terminal-native-p) (eemacs--shell-ask "copy" (buffer-name)))
        ((not (use-region-p)) (message "Select some text first"))
        (t (kill-ring-save (region-beginning) (region-end))
           (deactivate-mark)
           (message "Copied"))))
(defun eemacs-terminal-select-all ()
  "Select everything in the terminal, what scrolled away too."
  (interactive)
  (if (eemacs--terminal-native-p) (eemacs--shell-ask "select-all" (buffer-name)) (mark-whole-buffer)))
(defun eemacs-terminal-paste ()
  "Paste into the terminal."
  (interactive)
  (if (eemacs--terminal-native-p) (eemacs--shell-ask "paste" (buffer-name))
    (when-let* ((text (ignore-errors (current-kill 0))))
      (eemacs--terminal-raw (replace-regexp-in-string "\r?\n" "\r" (substring-no-properties text))))))
(defun eemacs-terminal-interrupt ()
  "Ctrl+C: copy what is selected, else interrupt the program."
  (interactive)
  (if (use-region-p) (eemacs-terminal-copy) (eemacs--terminal-raw "\C-c")))
(defun eemacs-terminal-clear ()
  "Clear the terminal, what scrolled away with it."
  (interactive)
  (if (eemacs--terminal-native-p) (eemacs--shell-ask "clear" (buffer-name))
    (when (markerp (bound-and-true-p term-home-marker))
      (let ((inhibit-read-only t)) (delete-region (point-min) (marker-position term-home-marker)))
      (setq term-current-row nil))
    (eemacs--terminal-raw "\C-l")))
(defun eemacs-terminal-top () "Scroll to the oldest output." (interactive)
       (if (eemacs--terminal-native-p) (eemacs--shell-ask "top" (buffer-name)) (goto-char (point-min))))
(defun eemacs-terminal-bottom () "Back to the prompt." (interactive)
       (if (eemacs--terminal-native-p) (eemacs--shell-ask "bottom" (buffer-name)) (eemacs--terminal-to-prompt)))
(defun eemacs--terminal-function-key ()
  "Send the function key just pressed (xterm's codes, which every program knows)."
  (interactive)
  (let* ((key (event-basic-type last-command-event))
         (n (and (symbolp key) (string-match "\\`f\\([0-9]+\\)\\'" (symbol-name key)) (string-to-number (match-string 1 (symbol-name key))))))
    (when n
      (eemacs--terminal-raw (if (<= n 4) (format "\eO%c" (+ ?P (1- n)))
                              (format "\e[%d~" (nth (- n 5) '(15 17 18 19 20 21 23 24))))))))

(defvar eemacs--terminal-map
  (let ((m (make-sparse-keymap)))
    (pcase-dolist
        (`(,k . ,c)
         `(("<escape>" . ,(eemacs--terminal-sends "\e")) ("<tab>" . ,(eemacs--terminal-sends "\t")) ("TAB" . ,(eemacs--terminal-sends "\t"))
           ("<backtab>" . ,(eemacs--terminal-sends "\e[Z")) ("S-<tab>" . ,(eemacs--terminal-sends "\e[Z"))
           ("C-c" . eemacs-terminal-interrupt) ("C-S-c" . eemacs-terminal-copy) ("C-<insert>" . eemacs-terminal-copy)
           ("C-v" . eemacs-terminal-paste) ("C-S-v" . eemacs-terminal-paste) ("S-<insert>" . eemacs-terminal-paste)
           ("M-<left>" . ,(eemacs--terminal-sends "\eb")) ("M-<right>" . ,(eemacs--terminal-sends "\ef"))
           ("C-<backspace>" . ,(eemacs--terminal-sends "\C-w")) ("M-<backspace>" . ,(eemacs--terminal-sends "\e\177"))
           ("C-<delete>" . ,(eemacs--terminal-sends "\ed"))
           ("S-<home>" . eemacs-terminal-top) ("S-<end>" . eemacs-terminal-bottom)
           ("S-<up>" . scroll-down-line) ("S-<down>" . scroll-up-line)
           ("C-S-l" . eemacs-terminal-clear) ("C-S-w" . eemacs-terminal-close) ("C-`" . eemacs-terminal) ("C-j" . eemacs-terminal-toggle)
           ("C-~" . eemacs-terminal-new) ("C-S-`" . eemacs-terminal-new)
           ("C-<next>" . eemacs-terminal-next) ("C-<prior>" . eemacs-terminal-previous)
           ("C-<tab>" . eemacs-terminal-next) ("C-S-<tab>" . eemacs-terminal-previous) ("C-S-<iso-lefttab>" . eemacs-terminal-previous)
           ;; the editor's own, from in here
           ("C-S-p" . execute-extended-command) ("C-S-e" . eemacs-files-panel) ("C-S-g" . eemacs-git)
           ("C-S-b" . eemacs-outline-panel)
           ("C-S-f" . eemacs-search-project) ("C-," . eemacs--settings)
           ("C-=" . eemacs-zoom-in) ("C-+" . eemacs-zoom-in) ("C--" . eemacs-zoom-out) ("C-0" . eemacs-zoom-reset)))
      (define-key m (kbd k) c))
    ;; Ctrl+1..9: to a pane of files, the panel left open
    (dotimes (i 9) (define-key m (kbd (format "C-%d" (1+ i))) (eemacs--focus-pane i)))
    (dotimes (i 12) (define-key m (kbd (format "<f%d>" (1+ i))) #'eemacs--terminal-function-key))
    (define-key m (kbd "C-p") #'eemacs-terminal-quick-open)
    (define-key m (kbd "<f6>") #'eemacs-terminal-next-pane)
    (define-key m (kbd "S-<f6>") #'eemacs-previous-pane)
    m)
  "A beginner's keys in a terminal, ahead of the editor's own.")
;; (this file loads last, so the entry is first: ahead of `eemacs-zed-map')
(add-to-list 'emulation-mode-map-alists `((eemacs--terminal-keys . ,eemacs--terminal-map)))

(defvar eemacs--terminal-copied nil)
(run-with-idle-timer
 0.2 t
 (lambda ()
   (when (and eemacs-terminal-copy-on-select (eemacs-terminal-p) (use-region-p))
     (let ((span (list (current-buffer) (region-beginning) (region-end))))
       (unless (equal span eemacs--terminal-copied)
         (setq eemacs--terminal-copied span)
         (kill-new (buffer-substring-no-properties (region-beginning) (region-end))))))))

;;; ── Output ──────────────────────────────────────────────────────────────

(defvar-local eemacs--dcs-pending nil)

(defun eemacs--terminal-flood (proc s)
  "Plain lines by the thousand (a build's log, `cat' of a file): put them in at
once.  term.el goes a character and a cursor movement at a time, which is
seconds for what a shell prints in a blink.  Nil when S isn't that, or the
screen isn't a plain one at its end: term.el does it then."
  (let ((b (process-buffer proc)))
    (when (and (> (length s) 256) (buffer-live-p b)
               (eq (aref s (1- (length s))) ?\n)
               (not (string-match-p "[^\n\r -~]" s)))
      (with-current-buffer b
        (when (and eemacs--terminal-keys (eq (current-local-map) term-raw-map)
                   (= (process-mark proc) (point-max))
                   (save-excursion (goto-char (point-max)) (bolp))
                   (not (or term-terminal-undecoded-bytes term-do-line-wrapping term-kill-echo-list term-pager-count
                            term-scroll-with-delete term-insert-mode term-saved-home-marker eemacs--dcs-pending
                            (marker-buffer term-pending-delete-marker))))
          (let ((text (string-replace "\r\n" "\n" (if (multibyte-string-p s) s (string-to-multibyte s)))))
            (unless (or (string-search "\r" text) (string-match-p (format "[^\n]\\{%d\\}" (max 2 term-width)) text))
              (let* ((inhibit-read-only t) (buffer-undo-list t) (was (marker-position (process-mark proc)))
                     (own (= (point) was))
                     (follow (seq-filter (lambda (w) (= (window-point w) was)) (get-buffer-window-list b nil t))))
                (save-excursion
                  (goto-char (point-max))
                  (let ((from (point)))
                    (insert text)
                    (when term-current-face (put-text-property from (point) 'font-lock-face term-current-face)))
                  (set-marker (process-mark proc) (point))
                  ;; the screen is the last rows; the rest scrolled away
                  (forward-line (- (1- term-height)))
                  (when (> (point) term-home-marker) (set-marker term-home-marker (point)))
                  (when (> term-buffer-maximum-size 0)
                    (goto-char (point-max))
                    (forward-line (- term-buffer-maximum-size))
                    (delete-region (point-min) (point))))
                (setq term-current-row nil term-current-column nil term-start-line-column 0)
                (when own (goto-char (process-mark proc)))
                (dolist (w follow) (set-window-point w (process-mark proc)))
                t))))))))

(with-eval-after-load 'term
  (dolist (m (list term-raw-map term-mode-map))
    (define-key m (kbd "C-`") #'eemacs-terminal)
    (define-key m (kbd "s-`") #'eemacs-terminal))
  ;; modern shells (fish, zsh plugins) ask the terminal what it can do with
  ;; DCS strings (ESC P ... ESC \\); term.el doesn't know them and prints them.
  ;; Drop them, across output chunks, as a terminal that doesn't answer does.
  (advice-add 'term-emulate-terminal :filter-args
              (lambda (args)
                (let* ((proc (car args))
                       (buf (process-buffer proc))
                       (s (concat (and (buffer-live-p buf) (buffer-local-value 'eemacs--dcs-pending buf))
                                  (cadr args)))
                       (pending nil)
                       ;; ESC [ c asks what the terminal is; ESC [ C moves the cursor
                       ;; right (a shell redrawing a long line): not the same thing
                       (case-fold-search nil))
                  (setq s (replace-regexp-in-string "\eP[^\e]*\e\\\\" "" s t t))
                  ;; Primary Device Attributes (ESC [ c / ESC [ 0 c): every terminal
                  ;; answers, and fish 4 waits for the answer before its prompt;
                  ;; term.el doesn't answer, so say "a VT100 with advanced video"
                  (while (string-match "\e\\[0?c" s)
                    (setq s (replace-match "" t t s))
                    (when (process-live-p proc) (process-send-string proc "\e[?1;2c")))
                  ;; what term.el prints instead of obeying: the keypad's modes
                  ;; (ESC = and ESC >, around every prompt of fish), and the
                  ;; control sequences newer terminals added -- those marked
                  ;; < = > (the kitty keyboard, modifyOtherKeys, XTVERSION) and
                  ;; the questions ESC [ ? u and ESC [ ? ... $ p
                  (setq s (replace-regexp-in-string
                           "\e[=>]\\|\e\\[[<=>][0-9;:]*[ -/]*[@-~]\\|\e\\[\\?[0-9;]*\\(?:u\\|\\$p\\)" "" s t t))
                  ;; cut off mid-sequence: keep the tail for next time, so the
                  ;; rest of it is recognised (and not printed) when it comes
                  (when (and (string-match "\e\\(?:P[^\e]*\\|\\[[<=>?]?[0-9;:]*\\)?\\'" s)
                             (< (- (length s) (match-beginning 0)) 4096))
                    (setq pending (match-string 0 s) s (substring s 0 (match-beginning 0))))
                  (when (buffer-live-p buf)
                    (with-current-buffer buf (setq eemacs--dcs-pending pending)))
                  (list proc s)))
              '((name . eemacs-strip-dcs)))
  (advice-add 'term-emulate-terminal :around
              (lambda (f proc s) (unless (ignore-errors (eemacs--terminal-flood proc s)) (funcall f proc s)))
              '((name . eemacs-flood) (depth . 90)))
  ;; a terminal is a program, not a file: nothing to undo
  (add-hook 'term-mode-hook (lambda () (setq buffer-undo-list t) (setq-local show-trailing-whitespace nil))))

(provide 'eemacs-terminal)
;;; eemacs-terminal.el ends here
