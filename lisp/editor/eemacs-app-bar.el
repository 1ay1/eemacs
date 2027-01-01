;;; eemacs-app-bar.el --- buttons over Emacs's own apps  -*- lexical-binding: t -*-

;;; Mail, news, the calculator, the calendar, Info, a comparison of two files:
;;; each is worked with single letters and C-c keys its manual teaches.  In
;;; Beginner mode the window draws a bar over them with what one does there,
;;; in plain words; the letter each stands for is in its tooltip, and the
;;; letters go on working.  (Some had no way in at all: C-c is Copy here, so
;;; a mail could be written and never sent.)
;;;
;;; An app of an extension's gets one the same way:
;;;     (add-to-list 'eemacs-app-bars '(my-mode ("Refresh" refresh my-refresh)))

(require 'cl-lib)
(require 'seq)
(defvar eemacs-beginner) (defvar eemacs-has-panels)

(defvar eemacs-app-bars
  '((message-mode ("Send" check message-send-and-exit :primary t) ("Attach File…" link mml-attach-file)
                  ("Save Draft" file message-dont-send) ("Discard" trash message-kill-buffer))
    (gnus-group-mode ("New Mail" pencil gnus-group-mail) ("Check for New" refresh gnus-group-get-new-news)
                     ("All Groups" list_tree gnus-group-list-active) ("Accounts…" settings eemacs-mail-setup) ("Close" close gnus-group-exit))
    (gnus-summary-mode ("Next" chevron_down gnus-summary-next-article) ("Previous" chevron_up gnus-summary-prev-article)
                       ("Reply" undo gnus-summary-reply-with-original) ("Reply in Group" replace gnus-summary-followup-with-original)
                       ("Forward" external gnus-summary-mail-forward) ("Back to Groups" chevron_left gnus-summary-exit))
    (rmail-mode ("Next" chevron_down rmail-next-message) ("Reply" undo rmail-reply) ("Close" close rmail-quit))
    (calc-mode ("Formula…" pencil calc-algebraic-entry) ("Undo" undo calc-undo) ("Copy" copy calc-copy-as-kill)
               ("Drop" minus calc-pop) ("Clear" trash eemacs-calc-clear) ("Close" close calc-quit))
    (calendar-mode ("Earlier" chevron_left calendar-scroll-right-three-months) ("Today" clock calendar-goto-today)
                   ("Later" chevron_right calendar-scroll-left-three-months) ("Go to Date…" search calendar-goto-date)
                   ("Holidays" star calendar-list-holidays) ("Sunrise, Sunset" sparkles calendar-sunrise-sunset)
                   ("Moon" circle_alert calendar-lunar-phases) ("Close" close calendar-exit))
    (Info-mode ("Back" chevron_left Info-history-back :when Info-history) ("Forward" chevron_right Info-history-forward :when Info-history-forward)
               ("Up" chevron_up Info-up) ("Previous" arrow_up Info-prev) ("Next" arrow_down Info-next)
               ("Contents" list_tree Info-toc) ("Search…" search Info-search))
    (help-mode ("Back" chevron_left help-go-back :when help-xref-stack) ("Forward" chevron_right help-go-forward :when help-xref-forward-stack))
    (org-agenda-mode ("Earlier" chevron_left org-agenda-earlier) ("Today" clock org-agenda-goto-today) ("Later" chevron_right org-agenda-later)
                     ("Day" file org-agenda-day-view) ("Week" files org-agenda-week-view) ("Change State" check org-agenda-todo)
                     ("Refresh" refresh org-agenda-redo) ("Close" close org-agenda-quit))
    (dictionary-mode ("Back" chevron_left dictionary-previous) ("Look Up…" search dictionary-search) ("Close" close dictionary-close))
    (ediff-mode ("Previous" chevron_up ediff-previous-difference) ("Next" chevron_down ediff-next-difference)
                ("Copy Left to Right" chevron_right ediff-copy-A-to-B) ("Copy Right to Left" chevron_left ediff-copy-B-to-A)
                ("Done" check eemacs-compare-done :primary t))
    (dired-mode ("Up" chevron_up dired-up-directory) ("New Folder…" folder dired-create-directory) ("New File…" file dired-create-empty-file)
                ("Refresh" refresh revert-buffer))
    (proced-mode ("Refresh" refresh proced-update) ("End Process…" circle_x proced-send-signal))
    (picture-mode ("Done Drawing" check picture-mode-exit :primary t))
    (hexl-mode ("Back to Text" check hexl-mode-exit :primary t))
    (newsticker-treeview-mode ("Next" chevron_down newsticker-treeview-next-item) ("Check for New" refresh newsticker-get-all-news)
                              ("Close" close newsticker-treeview-quit))
    (tetris-mode ("New Game" refresh tetris-start-game) ("Pause" clock tetris-pause-game))
    (snake-mode ("New Game" refresh snake-start-game) ("Pause" clock snake-pause-game))
    (pong-mode ("Pause" clock pong-pause) ("Quit" close pong-quit)))
  "What the bar over an app offers: (MODE (LABEL ICON COMMAND . OPTIONS)...).
MODE is a major or a minor mode; ICON one of the window's icons.  OPTIONS:
`:primary t' for the one thing most come to do, `:when VARIABLE' for a button
that is there but can't be used while VARIABLE is nil.")

(defun eemacs--app-bar-of (b)
  "The buttons for buffer B: those whose command there is."
  (with-current-buffer b
    (let ((bar (or (seq-find (lambda (e) (and (not (eq (car e) major-mode)) (memq (car e) local-minor-modes))) eemacs-app-bars)
                   (seq-find (lambda (e) (derived-mode-p (car e))) eemacs-app-bars))))
      (seq-filter (lambda (x) (fboundp (nth 2 x))) (cdr bar)))))

(defun eemacs--app-keys (cmd)
  "The key CMD is on here, as a person writes it, or \"\"."
  (let ((k (where-is-internal cmd (list (current-local-map)) t)))
    (if (and k (< (length k) 3) (not (eq (aref k 0) 'menu-bar)))
        (let ((s (key-description k)))
          (if (string-match-p "\\`C-c\\|remap\\|mouse\\|tool-bar" s) "" s))   ; (C-c is Copy)
      "")))

(defvar-local eemacs--app-bar-seen nil
  "(MODE MINOR-MODES BARS ITEMS . KEYS): the bar, worked out once: this is asked at every key.")

(defun eemacs--app-state (ws)
  "(ID (LABEL ICON ENABLED PRIMARY KEYS)...) for each of the windows WS over an app."
  (when (and eemacs-beginner (bound-and-true-p eemacs-has-panels))
    (let (out)
      (dolist (w ws out)
        (with-current-buffer (window-buffer w)
          (let ((seen eemacs--app-bar-seen))
            (unless (and seen (eq (car seen) major-mode) (eq (cadr seen) local-minor-modes) (eq (nth 2 seen) eemacs-app-bars))
              (let ((bar (eemacs--app-bar-of (current-buffer))))
                (setq seen (cons major-mode (cons local-minor-modes (cons eemacs-app-bars (cons bar (mapcar (lambda (x) (eemacs--app-keys (nth 2 x))) bar)))))
                      eemacs--app-bar-seen seen)))
            (when-let* ((bar (nth 3 seen)))
              (push (cons (eemacs--window-id w)
                          (cl-mapcar (lambda (x keys)
                                       (let ((when (plist-get (nthcdr 3 x) :when)))
                                         (list (car x) (symbol-name (nth 1 x)) (or (null when) (and (boundp when) (symbol-value when) t))
                                               (plist-get (nthcdr 3 x) :primary) keys)))
                                     bar (nthcdr 4 seen)))
                    out))))))))

;; a file loaded brings commands a bar was waiting for (calc's Copy): the bars are worked out again
(add-hook 'after-load-functions
          (lambda (&rest _) (dolist (b (buffer-list)) (when (buffer-local-value 'eemacs--app-bar-seen b) (with-current-buffer b (setq eemacs--app-bar-seen nil))))))

(defun eemacs--app-run (cmd)
  (setq this-command cmd)
  (condition-case err (call-interactively cmd)
    (error (message "%s" (error-message-string err)))))

(defun eemacs-app-act (id i)
  "A click on button I of the bar over window ID; I past the last: all of them, as a menu."
  (eemacs--leave-prompt
    (when-let* ((w (eemacs--window id)))
      (select-window w)
      ;; (the bar as it is drawn: a command that came with a file loaded since isn't on it yet,
      ;; and counting it would run the button beside the one clicked)
      (let ((bar (or (nth 3 (buffer-local-value 'eemacs--app-bar-seen (window-buffer w))) (eemacs--app-bar-of (window-buffer w)))))
        (if (nth i bar) (eemacs--app-run (nth 2 (nth i bar)))
          (eemacs--menu-of (mapcar (lambda (x) (list (car x) (lambda () (eemacs--app-run (nth 2 x))) (eemacs--app-keys (nth 2 x)))) bar)))))))

(defun eemacs-calc-clear () "Take everything off the calculator." (interactive)
  (unless (derived-mode-p 'calc-mode) (user-error "Open the calculator first"))
  (calc-pop (calc-stack-size)))

;; the keys the editor has for the same thing do it in these too
(with-eval-after-load 'calc-ext
  (defvar calc-mode-map)
  (dolist (b '((eemacs-undo . calc-undo) (eemacs-redo . calc-redo) (eemacs-paste . calc-yank)))
    (define-key calc-mode-map (vector 'remap (car b)) (cdr b))))

;;; ── Tab ─────────────────────────────────────────────────────────────────

;;; Tab indents code.  In what isn't code it has a job of its own: it folds an
;;; Org heading, goes to the next field of a form or a table, the next link of
;;; a page, finishes an address or a shell's file name.

(defun eemacs--own-tab (key)
  "What this buffer's mode does with KEY (\"TAB\", \"<backtab>\"), or nil in code and plain text."
  (unless (derived-mode-p 'prog-mode)
    (let ((cmd (or (get-char-property (point) (if (equal key "TAB") 'eemacs-tab 'eemacs-backtab))
                   (let ((m (or (get-char-property (point) 'keymap) (get-char-property (point) 'local-map))))
                     (and (keymapp m) (let ((c (lookup-key m (kbd key)))) (and (commandp c) c))))
                   (let ((c (and (current-local-map) (lookup-key (current-local-map) (kbd key))))) (and (commandp c) c)))))
      (and cmd (not (memq cmd '(indent-for-tab-command eemacs-tab eemacs-backtab self-insert-command undefined))) cmd))))

(advice-add 'eemacs-tab :around
            (lambda (f) (let ((own (and (not (use-region-p)) (eemacs--own-tab "TAB")))) (if own (eemacs--app-run own) (funcall f))))
            '((name . eemacs-own-tab)))
(advice-add 'eemacs-backtab :around
            (lambda (f)
              (let ((own (and (not (use-region-p)) (or (eemacs--own-tab "<backtab>") (eemacs--own-tab "S-TAB") (eemacs--own-tab "S-<tab>")))))
                (cond (own (eemacs--app-run own)) (buffer-read-only nil) (t (funcall f)))))
            '((name . eemacs-own-tab)))

(provide 'eemacs-app-bar)
;;; eemacs-app-bar.el ends here
