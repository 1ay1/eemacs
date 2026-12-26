;;; eemacs-key-hints.el --- a chord's hints in plain words; a click ends a chord  -*- lexical-binding: t -*-

;; A chord (Ctrl+K, then a key) waits for its second key.  While it waits:
;;
;;   Key hints (Settings › Keyboard; which-key underneath) list what each
;;   next key does.  A beginner reads them as the menus say it — "Close
;;   Left", "Ctrl+Down" — never a Lisp symbol or `C-<down>'.
;;
;;   A click anywhere ends the chord, as Escape would: the key typed after
;;   the click is a key, not the chord's second half.

(require 'seq)
(require 'subr-x)
(defvar eemacs-beginner)
(defvar which-key-replacement-alist)
(declare-function which-key--maybe-replace "which-key")

(defvar eemacs-command-titles)

(defun eemacs--plain-title (name)
  "NAME, a command's symbol name, in plain words: as the menus and the
palette say it where they do (`eemacs-command-titles'), else from the name."
  (or (car-safe (cdr (assq (intern-soft name) (bound-and-true-p eemacs-command-titles))))
      (let ((words (split-string (replace-regexp-in-string "\\`eemacs-+" "" name) "-" t)))
        (mapconcat (lambda (w) (if (member w '("to" "of" "in" "the" "a" "and" "at")) w (capitalize w))) words " "))))

(defun eemacs--plain-key (keys)
  "KEYS as which-key writes a sequence (\"C-k C-<down>\", \"C-k TAB\"): its
last key as a keyboard says it (\"Ctrl+Down\", \"Tab\"); what led to it is
left as it is (which-key shows the last key only)."
  (let* ((case-fold-search nil)
         (all (split-string keys " " t))
         (mods "")
         (rest (or (car (last all)) keys)))
    (while (string-match "\\`\\([CMSs]\\)-\\(.+\\)\\'" rest)
      (setq mods (concat mods (pcase (match-string 1 rest) ("C" "Ctrl+") ("M" "Alt+") ("S" "Shift+") (_ "Super+")))
            rest (match-string 2 rest)))
    (setq rest (replace-regexp-in-string "\\`<\\(.+\\)>\\'" "\\1" rest))
    (mapconcat #'identity
               (append (butlast all)
                       (list (concat mods
                                     (pcase rest
                                       ("TAB" "Tab") ("RET" "Enter") ("SPC" "Space") ("DEL" "Backspace") ("ESC" "Esc")
                                       ("prior" "PageUp") ("next" "PageDown") ("escape" "Esc") ("return" "Enter")
                                       ("backspace" "Backspace")
                                       ((pred (lambda (s) (> (length s) 1))) (capitalize rest))
                                       ((guard (not (string-empty-p mods))) (upcase rest))   ; Ctrl+W, as on the key
                                       (_ rest)))))
               " ")))

(defun eemacs--key-hint (key-binding)
  "A which-key replacement: KEY-BINDING (KEY . DESCRIPTION) for a beginner."
  (if (not eemacs-beginner)
      ;; Emacs Mode: which-key's own replacements, as if this entry were not here
      (let ((which-key-replacement-alist
             (seq-remove (lambda (r) (eq (cdr-safe r) #'eemacs--key-hint)) which-key-replacement-alist)))
        (which-key--maybe-replace key-binding))
    (let ((key (car key-binding)) (what (cdr key-binding)))
      (cons (eemacs--plain-key key)
            (cond ((string-prefix-p "+" what) "More\u2026")                       ; a chord goes on
                  ((member what '("function" "lambda" "closure" "anonymous")) "\u2026")
                  (t (eemacs--plain-title what)))))))

(with-eval-after-load 'which-key
  (add-to-list 'which-key-replacement-alist '((nil . nil) . eemacs--key-hint))
  ;; "C-k- eemacs-ctrl-k (1 of 2) [C-h paging/help]" under the hints: Lisp, to a beginner
  (advice-add 'which-key--echo :around
              (lambda (say &rest args) (unless eemacs-beginner (apply say args)))
              '((name . eemacs-plain))))

(defvar eemacs--ctrl-k-map)
(defun eemacs--chord-ended () "A chord that a click ended: nothing to do, and nothing to say." (interactive))
(when (keymapp (bound-and-true-p eemacs--ctrl-k-map))
  (define-key eemacs--ctrl-k-map [eemacs-end-chord] #'eemacs--chord-ended)
  ;; Escape leaves a chord too, without "C-k ESC is undefined"
  (define-key eemacs--ctrl-k-map [escape] #'eemacs--chord-ended))

(defun eemacs--end-chord ()
  "A click while a chord waits for its next key ends the chord."
  (when (and eemacs-beginner (not (active-minibuffer-window))
             (> (length (this-single-command-keys)) 0))
    (setq unread-command-events (list 'eemacs-end-chord))))

(provide 'eemacs-key-hints)
;;; eemacs-key-hints.el ends here
