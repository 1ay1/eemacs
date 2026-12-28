;;; eemacs-calm.el --- nothing moves under the typing  -*- lexical-binding: t -*-

;;; Half a line of code is wrong in a dozen ways, and a language server says
;;; so at every letter: labels came and went on three lines, an underline
;;; slid off its word, a hint pushed the cursor aside.  While a line is being
;;; typed the screen holds still instead:
;;;
;;;  * the problems shown are the ones there were, each staying with its text;
;;;    those on the line being typed go.  What the server says now shows once
;;;    typing pauses (`eemacs-problem-delay').
;;;  * hints between the words never come or go on the line the cursor is
;;;    typing: that line's are asked for when the cursor leaves it.  Elsewhere
;;;    they change at a pause, and only where they are different.
;;;  * what was about the text before the last key goes with that key: the
;;;    bulb, the uses of the name under the cursor, who changed the line.
;;;
;;; Both frontends draw from this: `eemacs--buffer-diagnostics' and
;;; `eemacs--window-overlays' ask it what to show.

(require 'cl-lib)
(require 'seq)

(defcustom eemacs-problem-delay 0.6
  "Seconds without typing before the problems of what was typed show."
  :type 'number :group 'eemacs)

(defvar-local eemacs--typing nil "Non-nil while the buffer is being typed in: the timer that ends it.")
(defvar-local eemacs--held nil
  "The problems as they were when typing began: (OVERLAY SEVERITY TEXT TAG) each.")
(defvar-local eemacs--typed-line nil "An overlay over the line being typed, until the cursor leaves it.")
(defvar eemacs--calm-before nil "(BUFFER . TICK) before the command.")

(defvar flymake-mode) (defvar eglot--suggestion-overlay)

(defun eemacs--diagnostic-place (d)
  "(BEG . END) of flymake diagnostic D now.  Its own numbers are where it was
when it was reported; its overlay went with the text since."
  (let ((o (and (fboundp 'flymake--diag-overlay) (ignore-errors (flymake--diag-overlay d)))))
    (if (and (overlayp o) (overlay-buffer o)) (cons (overlay-start o) (overlay-end o))
      (cons (flymake-diagnostic-beg d) (flymake-diagnostic-end d)))))

(defun eemacs--hold-problems ()
  "Keep the problems as they are now, whatever is reported next."
  (mapc (lambda (h) (delete-overlay (car h))) eemacs--held)
  (setq eemacs--held
        (and (bound-and-true-p flymake-mode) (fboundp 'flymake-diagnostics)
             (delq nil
                   (mapcar (lambda (d)
                             (pcase-let ((`(,b . ,e) (eemacs--diagnostic-place d)))
                               (when (and (integer-or-marker-p b) (integer-or-marker-p e) (< b e))
                                 (list (make-overlay b e) (eemacs--diagnostic-severity (flymake-diagnostic-type d))
                                       (eemacs--diagnostic-line d)
                                       (let ((o (ignore-errors (flymake--diag-overlay d))))
                                         (and (overlayp o) (car (memq (eemacs--overlay-kind (overlay-get o 'face)) '(unused deprecated)))))))))
                           (flymake-diagnostics))))))

(defun eemacs--typing-line-p (pos)
  "Is POS on the line being typed?"
  (and eemacs--typed-line (overlay-buffer eemacs--typed-line)
       (<= (overlay-start eemacs--typed-line) pos (overlay-end eemacs--typed-line))))

(defun eemacs--held-problems ()
  "The held problems still worth showing: the line being typed has none."
  (seq-filter (lambda (h)
                (let ((o (car h)))
                  (and (overlay-buffer o) (< (overlay-start o) (overlay-end o)) (not (eemacs--typing-line-p (overlay-start o))))))
              eemacs--held))

(defun eemacs--typing-over (b)
  "Typing in B paused: show what there is to say about it."
  (when (buffer-live-p b)
    (with-current-buffer b
      (setq eemacs--typing nil)
      (mapc (lambda (h) (delete-overlay (car h))) eemacs--held)
      (setq eemacs--held nil)
      (when (bound-and-true-p eglot-inlay-hints-mode) (eemacs--hints-ask)))))

(defun eemacs--calm-after-command ()
  "Note that the command typed something, or that the cursor left what was typed."
  (condition-case nil
      ;; (holding the problems back restyles text: without this the selection a command kept,
      ;; lines moved or indented, was dropped by what ran after it, the first time in a while)
      (let ((was eemacs--calm-before) (deactivate-mark nil))
        (when (and was (eq (car was) (current-buffer)))
          (cond
           ((and (/= (cdr was) (buffer-chars-modified-tick)) (not (minibufferp)))
            (if eemacs--typing (cancel-timer eemacs--typing) (eemacs--hold-problems))
            (setq eemacs--typing (run-with-timer eemacs-problem-delay nil #'eemacs--typing-over (current-buffer)))
            (let ((beg (line-beginning-position)) (end (line-end-position)))
              (if (and eemacs--typed-line (overlay-buffer eemacs--typed-line)) (move-overlay eemacs--typed-line beg end)
                (setq eemacs--typed-line (make-overlay beg end nil nil t))))
            (when (and (boundp 'eglot--suggestion-overlay) (overlayp eglot--suggestion-overlay)) (delete-overlay eglot--suggestion-overlay))
            (when (bound-and-true-p eemacs--blame) (setq eemacs--blame nil eemacs--blame-key nil)))
           (t
            (when (and eemacs--typed-line (overlay-buffer eemacs--typed-line) (not (eemacs--typing-line-p (point))))
              (let ((beg (overlay-start eemacs--typed-line)) (end (overlay-end eemacs--typed-line)))
                (delete-overlay eemacs--typed-line)
                (when (bound-and-true-p eglot-inlay-hints-mode) (eemacs--hints-want beg end))))
            ;; the bulb is about the cursor's line
            (when (and (boundp 'eglot--suggestion-overlay) (overlayp eglot--suggestion-overlay) (overlay-buffer eglot--suggestion-overlay)
                       (not (<= (line-beginning-position) (overlay-start eglot--suggestion-overlay) (line-end-position))))
              (delete-overlay eglot--suggestion-overlay)))))
        ;; the lit pair of brackets: the cursor's now, not where it was
        (when (and (bound-and-true-p show-paren-mode) (bound-and-true-p eemacs-beginner) (not (minibufferp))
                   (not (input-pending-p)) (fboundp 'show-paren-function))
          (if (< (buffer-size) 200000) (show-paren-function)
            (delete-overlay show-paren--overlay) (delete-overlay show-paren--overlay-1))))
    (error nil)))
(add-hook 'pre-command-hook (lambda () (setq eemacs--calm-before (cons (current-buffer) (buffer-chars-modified-tick)))))
(add-hook 'post-command-hook #'eemacs--calm-after-command 80)
;; saved: what is wrong with it shows now
(add-hook 'after-save-hook (lambda () (when eemacs--typing (cancel-timer eemacs--typing) (eemacs--typing-over (current-buffer)))))

(defvar show-paren--overlay) (defvar show-paren--overlay-1) (defvar eemacs--blame) (defvar eemacs--blame-key)

(defun eemacs--paren-far-is-not-wrong (r)
  "A bracket whose pair lies beyond `blink-matching-paren-distance' has one:
the search stopped there, which GNU's paints as a bracket without a pair."
  (unless (and (nth 4 r) (null (nth 2 r)) (integerp (car r)) (integerp blink-matching-paren-distance)
               (> (if (eq (syntax-class (syntax-after (car r))) 4) (- (point-max) (car r)) (- (car r) (point-min)))
                  blink-matching-paren-distance))
    r))
(advice-add 'show-paren--default :filter-return #'eemacs--paren-far-is-not-wrong)

;;; ── A language server's hints between the words ─────────────────────────

(defvar-local eemacs--hints-wanted nil "(FROM . TO), markers: where hints are to be asked for again.")
(defvar-local eemacs--hints-timer nil)

(defun eemacs--hints-want (from to)
  "In place of eglot's own: hints for FROM..TO, once typing pauses."
  (let ((old eemacs--hints-wanted))
    (setq eemacs--hints-wanted (cons (copy-marker (if old (min from (car old)) from)) (copy-marker (if old (max to (cdr old)) to) t)))
    (when old (set-marker (car old) nil) (set-marker (cdr old) nil)))
  (unless (or eemacs--typing eemacs--hints-timer)
    (let ((b (current-buffer)))
      (setq eemacs--hints-timer
            (run-with-timer 0.05 nil (lambda () (when (buffer-live-p b) (with-current-buffer b (setq eemacs--hints-timer nil) (eemacs--hints-ask)))))))))

(defun eemacs--hint-text (hint)
  "What HINT says, with its spaces."
  (let* ((label (plist-get hint :label))
         (text (if (stringp label) label (mapconcat (lambda (p) (plist-get p :value)) label "")))
         (true (lambda (k) (let ((v (plist-get hint k))) (and v (not (eq v :json-false)))))))
    (concat (and (funcall true :paddingLeft) (not (memq (char-before) '(?\s ?\t))) " ") text
            (and (funcall true :paddingRight) (not (memq (char-after) '(?\s ?\t))) " "))))

(defun eemacs--hints-ask ()
  "Ask the server for the hints wanted.  The answer is for the text as it is
now: one that comes after more was typed is dropped, and asked for again."
  (when (and eemacs--hints-wanted (not eemacs--typing) (fboundp 'eglot-current-server) (eglot-current-server))
    (let* ((b (current-buffer)) (from (marker-position (car eemacs--hints-wanted))) (to (marker-position (cdr eemacs--hints-wanted))))
      (setq eemacs--hints-wanted nil)
      (ignore-errors (eglot--signal-textDocument/didChange))
      (let ((tick (buffer-chars-modified-tick)))
        (ignore-errors
          (jsonrpc-async-request
           (eglot-current-server) :textDocument/inlayHint
           (list :textDocument (eglot--TextDocumentIdentifier) :range (eglot-region-range from to))
           :success-fn (lambda (hints)
                         (when (buffer-live-p b)
                           (with-current-buffer b
                             (if (/= tick (buffer-chars-modified-tick)) (eemacs--hints-want (min from (point-max)) (min to (point-max)))
                               (eemacs--hints-show from to hints)))))
           :error-fn #'ignore :timeout-fn #'ignore))))))

(defun eemacs--hints-show (from to hints)
  "Show HINTS in FROM..TO: those already there as they are stay as they are,
and the line being typed keeps the ones it has."
  (when (bound-and-true-p eglot-inlay-hints-mode)
    (save-excursion
      (save-restriction
        (widen)
        (let ((had (make-hash-table :test 'equal)) (busy (and eemacs--typed-line (overlay-buffer eemacs--typed-line))) (changed nil))
          (dolist (o (overlays-in (max (point-min) (1- from)) (min (point-max) (1+ to))))
            (when (and (overlay-get o 'eemacs-hint) (<= from (eemacs--hint-place o) to)
                       (not (and busy (eemacs--typing-line-p (eemacs--hint-place o)))))
              (puthash (list (eemacs--hint-place o) (overlay-get o 'eemacs-hint)) o had)))
          (seq-doseq (h hints)
            (goto-char (eglot--lsp-position-to-point (plist-get h :position)))
            (when (and (<= from (point) to) (not (and busy (eemacs--typing-line-p (point)))))
              (let* ((text (eemacs--hint-text h)) (key (list (point) text)) (type (eql (plist-get h :kind) 1)))
                (if (gethash key had) (remhash key had)
                  (setq changed t)
                  (let ((o (if (and (not type) (< (point) (point-max))) (make-overlay (point) (1+ (point)) nil t nil)
                             (make-overlay (max (point-min) (1- (point))) (point) nil nil nil))))
                    (overlay-put o (if (= (overlay-start o) (point)) 'before-string 'after-string)
                                 (propertize text 'face (pcase (plist-get h :kind) (1 'eglot-type-hint-face) (2 'eglot-parameter-hint-face)
                                                          (_ 'eglot-inlay-hint-face))))
                    (overlay-put o 'eemacs-hint text)
                    (overlay-put o 'eglot--inlay-hint t)
                    (overlay-put o 'eglot--overlay t)
                    (overlay-put o 'evaporate t))))))
          (maphash (lambda (_ o) (setq changed t) (delete-overlay o)) had)
          (when changed (run-with-timer 0 nil #'ignore)))))))

(defun eemacs--hint-place (o) "Where hint overlay O's hint is."
       (if (overlay-get o 'before-string) (overlay-start o) (overlay-end o)))

(with-eval-after-load 'eglot
  ;; the bulb belongs to the cursor's line; eglot puts it where the statement
  ;; its fixes are for begins, lines above in a loop or a function
  (add-variable-watcher
   'eglot--suggestion-overlay
   (lambda (_ new op _where)
     (when (and (eq op 'set) (bound-and-true-p eemacs-beginner) (overlayp new) (overlay-buffer new))
       (with-current-buffer (overlay-buffer new)
         (when-let* ((w (get-buffer-window)))
           (let ((bol (save-excursion (goto-char (window-point w)) (line-beginning-position)))) (move-overlay new bol bol)))))))
  (advice-add 'eglot--update-hints :around
              (lambda (f from to) (if (bound-and-true-p eemacs-beginner) (eemacs--hints-want from to) (funcall f from to)))
              '((name . eemacs-calm))))

(provide 'eemacs-calm)
;;; eemacs-calm.el ends here
