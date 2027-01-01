;;; eemacs-shortcuts.el --- shortcuts of one's own  -*- lexical-binding: t -*-

;; Keyboard Shortcuts lists every command with its keys; a click on one (or
;; "Change Keyboard Shortcut" in the palette) asks for other keys by having
;; them pressed.  They are kept in custom.el, win over what the keys did
;; before, and the menus show them (core::set_own_keys).

(require 'cl-lib)
(require 'seq)
(defvar eemacs-beginner) (defvar eemacs-command-titles) (defvar eemacs--preview-acts) (defvar eemacs--more-shortcuts)
(declare-function eemacs--key-name "eemacs-zed-keys") (declare-function eemacs--plain-title "eemacs-key-hints")
(declare-function eemacs--choose "eemacs-keys-maps") (declare-function eemacs--bind "eemacs-keys-maps")
(declare-function eemacs--run-in-frontend "eemacs-frame-requests") (declare-function eemacs-mail--save "eemacs-mail")

(defvar eemacs-shortcuts-map (make-sparse-keymap) "The keys of `eemacs-shortcuts'.")

(defun eemacs--shortcuts-spec ()
  "`eemacs-shortcuts' for the frontend: \"COMMAND KEYS\" each, a unit separator between."
  (mapconcat (lambda (s) (format "%s %s" (cdr s) (car s))) (bound-and-true-p eemacs-shortcuts) "\x1f"))

(defun eemacs--shortcuts-set (var value)
  (set-default var value)
  (setcdr eemacs-shortcuts-map nil)
  (dolist (s value)
    ;; one that can't be read, or is in another's way, costs itself only
    (ignore-errors (eemacs--bind eemacs-shortcuts-map (car s) (cdr s))))
  (when after-init-time   ; (before: the frontend asks, startup.hpp)
    (eemacs--run-in-frontend (concat "keys " (eemacs--shortcuts-spec)))))

(defcustom eemacs-shortcuts nil
  "Your own shortcuts: (KEYS . COMMAND) each, KEYS as `kbd' reads them (\"C-M-j\")."
  :type '(alist :key-type string :value-type function) :set #'eemacs--shortcuts-set :initialize #'custom-initialize-default :group 'eemacs)

(add-to-list 'emulation-mode-map-alists `((eemacs-zed-mode . ,eemacs-shortcuts-map)))

(defun eemacs--shortcut-refused (key)
  "Why KEY, a key sequence, can't be a shortcut; nil if it can."
  (let* ((first (aref key 0)) (mods (and (not (consp first)) (remq 'shift (event-modifiers first)))) (base (and (not (consp first)) (event-basic-type first))))
    (cond ((consp first) "Press keys, not the mouse")
          ((or mods (and (symbolp base) (string-match-p "\\`f[0-9]+\\'" (symbol-name base)))) nil)
          (t "A shortcut needs Ctrl, Alt or a function key"))))

(defun eemacs--shortcut-read (title)
  "The keys pressed for TITLE, or nil (Escape)."
  (let* ((echo-keystrokes 0) (inhibit-quit t)
         (key (read-key-sequence-vector (format "Press the new keys for %s (Esc: leave it)" title) nil t)))
    (setq quit-flag nil)
    (message nil)
    (and (> (length key) 0) (not (memq (aref key 0) '(escape ?\e))) key)))

(defun eemacs-change-shortcut (&optional command)
  "Choose COMMAND (asked for in the palette) and press the keys that are to run it."
  (interactive)
  (let* ((titles (append (mapcar (lambda (e) (cons (cadr e) (car e))) eemacs-command-titles)
                         (mapcan (lambda (g) (copy-sequence (cdr g))) eemacs--more-shortcuts)))
         (titles (seq-filter (lambda (e) (commandp (cdr e))) titles))
         (command (or command (cdr (assoc (apply #'eemacs--choose "Change the shortcut of: " (mapcar #'car titles)) titles)))))
    (when command
      (let* ((title (or (car (rassq command titles)) (eemacs--plain-title (symbol-name command))))
             (key (eemacs--shortcut-read title)))
        (if (not key) (message "%s keeps its shortcut" title)
          (let* ((why (eemacs--shortcut-refused key)) (name (key-description key)) (shown (eemacs--key-name key))
                 (now (key-binding key)) (now (and (not (numberp now)) now)))
            (cond
             (why (message "%s" why))
             ((eq now command) (message "%s runs %s already" shown title))
             ((or (memq now '(nil undefined eemacs-no-shortcut))
                  (equal "Use it here" (eemacs--choose
                                        (if (or (keymapp now) (not (symbolp now))) (format "%s begins other shortcuts. " shown)
                                          (format "%s runs %s now. " shown (or (car (rassq now titles)) (eemacs--plain-title (symbol-name now)))))
                                        "Use it here" "Leave it")))
              ;; one of one's own for each command, and one command for each
              (eemacs-mail--save 'eemacs-shortcuts
                                 (cons (cons name command)
                                       (seq-remove (lambda (s) (or (eq (cdr s) command) (equal (car s) name))) eemacs-shortcuts)))
              (message "%s runs %s" shown title))
             (t (message "%s keeps its shortcut" title)))))))))

(defun eemacs-reset-shortcuts ()
  "Give every command the keys it came with."
  (interactive)
  (cond ((null eemacs-shortcuts) (message "No shortcut was changed"))
        ((equal "Reset them" (eemacs--choose (format "%d %s changed. " (length eemacs-shortcuts) (if (cdr eemacs-shortcuts) "shortcuts were" "shortcut was"))
                                             "Reset them" "Keep them"))
         (eemacs-mail--save 'eemacs-shortcuts nil)
         (message "Every shortcut is as it came"))))

(defun eemacs--shortcuts-acts (symbols again)
  "What the links of the Keyboard Shortcuts page do: SYMBOLS are its commands; AGAIN draws it once more."
  (append (list (cons "change" (lambda () (eemacs-change-shortcut) (funcall again)))
                (cons "reset" (lambda () (eemacs-reset-shortcuts) (funcall again))))
          (mapcar (lambda (s) (cons (symbol-name s) (lambda () (eemacs-change-shortcut s) (funcall again)))) symbols)))

(provide 'eemacs-shortcuts)
;;; eemacs-shortcuts.el ends here
