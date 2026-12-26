;;; eemacs-eglot.el --- language servers with no setup  -*- lexical-binding: t -*-

;; Emacs's own eglot (LSP) and flymake, configured so a newcomer gets what
;; Zed gives them with no setup, and an Emacs user gets exactly eglot:
;;
;;  * a file whose language has a server installed (clangd, rust-analyzer,
;;    pyright, gopls, typescript-language-server...) starts eglot by itself;
;;    no server, no prompt, nothing happens.  `eemacs-auto-eglot' turns it off.
;;  * diagnostics (flymake, from eglot or any backend) go to the frontends,
;;    which underline them, mark the gutter, show the message at the line's
;;    end and count them in the mode line.
;;  * completion at point is a popup (corfu's shape): it opens as you type a
;;    word (`eemacs-auto-complete') or on M-/ / C-M-i, C-n/C-p or the arrows
;;    move, RET/TAB insert, C-g/Escape close.  Its candidates are
;;    `completion-at-point-functions' (eglot's when a server runs).
;;  * M-. / M-, are xref's, as always; C-h . shows the doc at point.

(require 'cl-lib)

(defgroup eemacs-code nil "Code intelligence." :group 'tools)

(defcustom eemacs-auto-eglot t
  "Start eglot for a file when a language server for it is installed."
  :type 'boolean)

;;; Zero-config eglot

(defun eemacs--eglot-program ()
  "The server program eglot would run for this buffer, if it is installed."
  (when (and buffer-file-name (require 'eglot nil t))
    (let ((contact (ignore-errors (nth 3 (eglot--guess-contact)))))
      (when (and (consp contact) (stringp (car contact)) (executable-find (car contact)))
        (car contact)))))

(defvar eglot-sync-connect)
(defvar eglot-autoshutdown)
(defvar eemacs--eglot-starting nil
  "Servers on their way up: (PROJECT MODES TIME) each.")

(defun eemacs--eglot-starting-p (guess)
  "Non-nil if the server for GUESS (`eglot--guess-contact') is already starting.
It takes on every open buffer of its modes once it answers."
  (cl-some (lambda (s) (and (equal (car s) (nth 1 guess)) (equal (nth 1 s) (car guess))
                            (< (- (float-time) (nth 2 s)) 30)))
           eemacs--eglot-starting))

(defconst eemacs--long-line 20000)
(define-derived-mode eemacs-plain-mode fundamental-mode "Plain Text"
  "For a file whose lines are too long to colour (minified code): just its text."
  (font-lock-mode -1)
  (setq-local font-lock-defaults nil bidi-inhibit-bpa t bidi-paragraph-direction 'left-to-right
              show-trailing-whitespace nil))

(defun eemacs--long-lines-p ()
  "Is one of the first lines longer than any mode can handle?"
  (save-excursion
    (save-restriction
      (widen)
      (goto-char (point-min))
      (let ((n 0) (long nil))
        (while (and (not long) (< n 300) (not (eobp)))
          (let ((beg (point)))
            (setq long (not (search-forward "\n" (min (point-max) (+ beg eemacs--long-line)) t)))
            (when (and long (<= (- (point-max) beg) eemacs--long-line)) (setq long nil) (goto-char (point-max)))
            (setq n (1+ n))))
        long))))
(advice-add 'set-auto-mode :around
            (lambda (f &rest args)
              (if (and (bound-and-true-p eemacs-beginner) buffer-file-name (eemacs--long-lines-p))
                  (eemacs-plain-mode)
                (apply f args)))
            '((name . eemacs-long-lines)))

(defvar eemacs--eglot-idle nil "Servers with no file open: (SERVER . SINCE).")
(defun eemacs--eglot-reap ()
  "Ask servers that have had no file open for a minute to quit, without
waiting for it (closing a file must not), and so that the next file of that
language opens on a server already up."
  (when (bound-and-true-p eglot--servers-by-project)
    (let (idle)
      (maphash (lambda (_ servers)
                 (dolist (s servers)
                   (unless (seq-some #'buffer-live-p (eglot--managed-buffers s))
                     (let ((since (or (cdr (assq s eemacs--eglot-idle)) (float-time))))
                       (if (< (- (float-time) since) 60) (push (cons s since) idle)
                         (ignore-errors
                           (setf (slot-value s 'shutdown-requested) t)
                           (jsonrpc-async-request s :shutdown nil :error-fn #'ignore :timeout-fn #'ignore
                                                  :success-fn (lambda (_) (ignore-errors (jsonrpc-notify s :exit nil))))))))))
               eglot--servers-by-project)
      (setq eemacs--eglot-idle idle)
      (setq eemacs--eglot-timer (and idle (run-with-timer 20 nil #'eemacs--eglot-reap))))))
(defvar eemacs--eglot-timer nil)
;; nothing ticks while every server has a file open
(add-hook 'kill-buffer-hook
          (lambda () (when (and (bound-and-true-p eglot--managed-mode) (not eemacs--eglot-timer))
                       (setq eemacs--eglot-timer (run-with-timer 5 nil #'eemacs--eglot-reap)))))
;; "[jsonrpc] Server exited with status 9" is for the log, not a newcomer
(with-eval-after-load 'jsonrpc
  (advice-add 'jsonrpc--message :around
              (lambda (f &rest args) (let ((inhibit-message (or inhibit-message (bound-and-true-p eemacs-beginner)))) (apply f args)))
              '((name . eemacs-quiet))))

(defun eemacs--maybe-eglot ()
  ;; not `eglot-ensure': it waits for the next command in the buffer, so a
  ;; file opened from the shell or a click showed no problems until a key
  (when (and eemacs-auto-eglot (not (file-remote-p default-directory))
             (derived-mode-p 'prog-mode))
    (let ((b (current-buffer)))
      (run-at-time 0 nil
                   (lambda ()
                     (when (and (buffer-live-p b) (not (and (boundp 'eglot--managed-mode) (buffer-local-value 'eglot--managed-mode b))))
                       (with-current-buffer b
                         ;; asked here: loading eglot is time the file isn't on screen yet
                         (when (eemacs--eglot-program)
                         (condition-case err
                             (let ((inhibit-message t)
                                   ;; in the background: waiting for the server's
                                   ;; first answer left every click and key dead
                                   (eglot-sync-connect nil))
                               (if (eglot-current-server)
                                   (eglot--maybe-activate-editing-mode)   ; the project's server: join it
                                 (let ((guess (eglot--guess-contact)))
                                   (unless (eemacs--eglot-starting-p guess)
                                     (push (list (nth 1 guess) (car guess) (float-time)) eemacs--eglot-starting)
                                     (apply #'eglot guess)))))
                           (error (message "Couldn't start the language server: %s"
                                           (error-message-string err))))))))))))

(eemacs--hook-safely 'find-file-hook #'eemacs--maybe-eglot)

(defconst eemacs--eglot-jumps
  '(:textDocument/definition :textDocument/declaration :textDocument/implementation
    :textDocument/typeDefinition :textDocument/references)
  "Requests a person makes and may lose interest in.")

(defun eemacs--eglot-bounded (f server method params &rest keys)
  "Around `eglot--request': no request waits forever.
eglot passes jsonrpc a timeout of nil, which means none at all, so a server
that stopped answering froze the editor for good.  In Beginner mode a jump
also gives way to the next click or key."
  (unless (plist-member keys :timeout)
    (setq keys (plist-put keys :timeout jsonrpc-default-request-timeout)))
  (when (and (bound-and-true-p eemacs-beginner) (memq method eemacs--eglot-jumps)
             (not (plist-member keys :cancel-on-input)))
    (setq keys (plist-put keys :cancel-on-input t)))
  (condition-case err
      (apply f server method params keys)
    ;; eglot reads an error code a timeout doesn't have
    (wrong-type-argument (if (equal (cdr err) '(number-or-marker-p nil))
                             (user-error "The language server is busy; try again in a moment")
                           (signal (car err) (cdr err))))))

(with-eval-after-load 'eglot
  (advice-add 'eglot--request :around #'eemacs--eglot-bounded)
  ;; a completion comes with its brackets and its places to fill in: eglot
  ;; asks servers for that only with yasnippet installed; ours needs nothing
  (advice-add 'eglot--snippet-expansion-fn :around
              (lambda (f &rest args)
                (or (apply f args)
                    (and (fboundp 'eemacs-snippet-expand) #'eemacs-snippet-expand)))
              '((name . eemacs-snippets)))
  (add-hook 'eglot-connect-hook
            (lambda (server)
              (setq eemacs--eglot-starting
                    (seq-remove (lambda (s) (cl-intersection (nth 1 s) (eglot--major-modes server)))
                                eemacs--eglot-starting))))
  ;; quieter by default: the frontends show progress and problems themselves
  (setq eglot-report-progress nil
        eglot-autoshutdown nil   ; `eemacs--eglot-reap' does it, without waiting
        eglot-events-buffer-config '(:size 0 :format full))
  ;; typing must never wait on the server: on-type formatting is a
  ;; synchronous request after newline, braces, semicolons
  (add-to-list 'eglot-ignored-server-capabilities :documentOnTypeFormattingProvider)
  ;; a newcomer isn't told "[eglot] Connected! Server `clangd' now managing
  ;; `(c-mode c-ts-mode ...)'": it's logged, not shown (Zed says nothing)
  (advice-add 'eglot--message :around
              (lambda (f &rest args)
                (if (bound-and-true-p eemacs-beginner)
                    (let ((inhibit-message t)) (apply f args))
                  (apply f args)))
              '((name . eemacs-quiet-for-beginners)))
  ;; nor "[eglot] applying 1 edits to `demo.cpp'...done" after a completion or a fix
  (advice-add 'eglot--apply-text-edits :around
              (lambda (f &rest args)
                (let ((inhibit-message (or inhibit-message (bound-and-true-p eemacs-beginner)))) (apply f args)))
              '((name . eemacs-quiet-for-beginners)))
  ;; A file whose mode changes (its grammar was just installed, Choose Language, a revert
  ;; that re-reads the mode) leaves the server and joins it again. eglot says it is open
  ;; again without having said it was closed: the server, which thinks it never left,
  ;; says nothing new, and the file's problems are gone until the next letter is typed.
  (add-hook 'eglot-managed-mode-hook
            (lambda ()
              (when (eglot-managed-p)
                (add-hook 'change-major-mode-hook
                          (lambda () (when (eglot-managed-p) (ignore-errors (eglot--signal-textDocument/didClose))))
                          -90 t))))
  ;; flymake defers its first check to the next command in the buffer; a file
  ;; just opened (and only looked at) should show its problems anyway
  (add-hook 'eglot-managed-mode-hook
            (lambda ()
              (when (eglot-managed-p)
                (let ((b (current-buffer)))
                  (run-at-time 0 nil (lambda ()
                                       (when (and (buffer-live-p b) (buffer-local-value 'flymake-mode b))
                                         (with-current-buffer b (flymake-start))))))))))

(defvar jsonrpc-default-request-timeout)
(defcustom eemacs-format-on-save 'beginner
  "Format a file with its language server when it's saved.
`beginner' (the default) does it in Beginner mode, as Zed does, and
leaves an Emacs user's saves alone; t always; nil never."
  :type '(choice (const :tag "In Beginner mode" beginner) (const :tag "Always" t) (const :tag "Never" nil))
  :group 'eemacs-code)

(defun eemacs--format-style-p ()
  "Non-nil if the file's formatter has a style to follow.
clangd without a .clang-format rewrites the whole file in LLVM's style:
nobody who pressed Save asked for that."
  (or (not (derived-mode-p 'c-mode 'c++-mode 'objc-mode 'c-ts-base-mode))
      (locate-dominating-file default-directory
                              (lambda (d) (or (file-exists-p (expand-file-name ".clang-format" d))
                                              (file-exists-p (expand-file-name "_clang-format" d)))))))

(defun eemacs--format-before-save ()
  "Format the buffer with its server before it's written (bounded: a slow
server never holds up the save)."
  (when (and (pcase eemacs-format-on-save ('beginner (bound-and-true-p eemacs-beginner)) (v v))
             (fboundp 'eglot-managed-p) (eglot-managed-p)
             (eglot-server-capable :documentFormattingProvider)
             (eemacs--format-style-p))
    (condition-case err
        (let ((jsonrpc-default-request-timeout 0.5))
          (eglot-format-buffer))
      (user-error (message "Saved without formatting: the language server is busy"))
      (error (message "Saved without formatting: %s" (error-message-string err))))))

(add-hook 'eglot-managed-mode-hook
          (lambda ()
            (if (eglot-managed-p)
                (add-hook 'before-save-hook #'eemacs--format-before-save nil t)
              (remove-hook 'before-save-hook #'eemacs--format-before-save t))))

(provide 'eemacs-eglot)
;;; eemacs-eglot.el ends here
