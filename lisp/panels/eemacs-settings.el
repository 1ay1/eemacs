;;; eemacs-settings.el --- the Settings page in a terminal  -*- lexical-binding: t -*-

;; The window frontend draws Settings itself.  A terminal draws text, so here
;; the page is a buffer: the same settings in the same tabs, each row a
;; switch or a choice.  Arrows move, Left/Right or a click change a value,
;; Tab changes tab.  A change applies at once and is kept in custom.el.

;;; Code:

(require 'cl-lib)
(defvar eemacs-beginner) (defvar eemacs-profile)
(declare-function eemacs--setting "eemacs-terminal")
(declare-function eemacs-ext--save "eemacs-extensions")
(declare-function eemacs-choose-theme "eemacs-frontend")
(declare-function eemacs-set-profile "eemacs-keys")

(defvar eemacs--tui-settings nil
  "The terminal frontend's settings, in page order; nil in the window one.
Each is (TAB GROUP TITLE SUMMARY SYMBOL OPTIONS VALUES FALLBACK LISP):
OPTIONS nil for a switch, VALUES the Lisp form of each option (of off and
on), LISP non-nil when `eemacs--setting' acts on it.")

(defvar-local eemacs-settings--here nil "Non-nil in the Settings buffer: its keys are the page's.")
(defvar eemacs-settings--tab nil "The open tab's name.")

(defconst eemacs-settings--frame-draws
  '(display-line-numbers-type global-hl-line-mode show-trailing-whitespace
    global-display-fill-column-indicator-mode fill-column scroll-bar-mode eemacs-inline-problems
    cursor-type eemacs-cursor-blink)
  "Settings the terminal frame draws itself (line numbers, the current line,
the guide, the cursor's shape ...): Lisp keeps the choice and tells the frame.")
(defvar eemacs-settings--chosen nil "((SYMBOL . INDEX) ...): those, as chosen this session.")

(defun eemacs-settings--publish ()
  "Tell the frame what it draws: \"display SYMBOL=INDEX ...\"."
  (when eemacs--tui-settings
    (eemacs--run-in-frontend
     (concat "display"
             (mapconcat (lambda (row)
                          (if (memq (nth 4 row) eemacs-settings--frame-draws)
                              (format " %s=%d" (nth 4 row) (eemacs-settings--now row))
                            ""))
                        eemacs--tui-settings "")))))

(defun eemacs-settings--tabs ()
  (delete-dups (mapcar #'car eemacs--tui-settings)))

(defun eemacs-settings--values (row) (mapcar (lambda (f) (eval f t)) (nth 6 row)))

(defun eemacs-settings--now (row)
  "Which of ROW's values is in force (an index)."
  (let* ((sym (nth 4 row)) (values (eemacs-settings--values row))
         (unset (make-symbol "unset"))
         (v (cond ((eq sym 'eemacs-profile) (if eemacs-beginner 'beginner 'emacs))
                  ;; the frame's own: what was chosen, else saved, else as it starts
                  ((memq sym eemacs-settings--frame-draws)
                   (cond ((assq sym eemacs-settings--chosen) (nth (cdr (assq sym eemacs-settings--chosen)) values))
                         ((get sym 'saved-value) (eval (car (get sym 'saved-value)) t))
                         (t unset)))
                  ((default-boundp sym) (default-value sym))
                  ((get sym 'saved-value) (eval (car (get sym 'saved-value)) t))
                  (t unset)))
         (i (cl-position v values :test #'equal)))
    (cond (i i)
          ((eq v unset) (nth 7 row))
          ((not (nth 5 row)) (if v 1 0))   ; a switch: anything non-nil is on
          (t (nth 7 row)))))

(defun eemacs-settings--set (row i)
  "Make option I of ROW the value: now, and for next time."
  (let* ((sym (nth 4 row)) (v (nth i (eemacs-settings--values row))))
    (cond ((eq sym 'eemacs-profile)
           (eemacs-set-profile v (if (eq system-type 'darwin) 'mac 'pc))
           (setq eemacs-profile v))
          ((nth 8 row) (eemacs--setting sym v))
          ((memq sym eemacs-settings--frame-draws)
           (setf (alist-get sym eemacs-settings--chosen) i)
           (eemacs-settings--publish))
          ((and (fboundp sym) (string-suffix-p "-mode" (symbol-name sym))) (funcall sym (if v 1 -1)))
          (t (funcall (or (get sym 'custom-set) #'set-default) sym v)))
    (when (fboundp 'eemacs-ext--save)
      (if (memq sym eemacs-settings--frame-draws)
          ;; kept for next time without switching Emacs's own mode on beside the frame's
          (let ((custom-file (bound-and-true-p custom-file)))
            (put sym 'saved-value (list (custom-quote v)))
            (when custom-file
              (require 'cus-edit)
              (let ((user-init-file (or user-init-file custom-file)))
                (with-demoted-errors "Couldn't save settings: %S" (custom-save-all)))))
        (eemacs-ext--save sym v)))
    (eemacs-settings--draw)
    (message "%s%s" (nth 2 row)
             (if (nth 5 row) (concat ": " (nth i (nth 5 row))) (if v " on" " off")))))

(defun eemacs-settings--draw ()
  "Write the page: the tabs, then the open tab's settings under their headings."
  (when-let* ((b (get-buffer "Settings")))
    (with-current-buffer b
      (let* ((inhibit-read-only t) (tabs (eemacs-settings--tabs))
             (tab (or (car (member eemacs-settings--tab tabs)) (car tabs)))
             (at (get-text-property (point) 'eemacs-row)) (group nil) (n -1))
        (setq eemacs-settings--tab tab)
        (erase-buffer)
        (insert "\n  " (propertize "Settings" 'face '(bold :height 1.0)) "\n  "
                (propertize "Changes apply right away and are remembered." 'face 'shadow) "\n\n  ")
        (dolist (tb tabs)
          (insert (propertize (concat " " tb " ") 'eemacs-tab tb 'mouse-face 'highlight
                              'face (if (equal tb tab) '(bold :inverse-video t) 'shadow))
                  " "))
        (insert "\n")
        (dolist (row eemacs--tui-settings)
          (setq n (1+ n))
          (when (equal (car row) tab)
            (unless (equal (nth 1 row) group)
              (setq group (nth 1 row))
              (insert "\n  " (propertize group 'face '(bold shadow)) "\n"))
            (let* ((start (point)) (options (nth 5 row)) (sym (nth 4 row))
                   (now (if (eq sym 'eemacs-theme) -1 (eemacs-settings--now row))))
              (insert "    " (propertize (nth 2 row) 'face 'bold) "  ")
              (insert (make-string (max 1 (- 34 (current-column))) ?\s))
              (cond ((eq sym 'eemacs-theme)
                     (insert (propertize (concat " " (if custom-enabled-themes
                                                         (or (car (rassoc (symbol-name (car custom-enabled-themes))
                                                                          (bound-and-true-p eemacs--tui-themes)))
                                                             (symbol-name (car custom-enabled-themes)))
                                                       "Choose")
                                                 "\u2026 ")
                                         'face '(bold :inverse-video t) 'eemacs-option 0 'mouse-face 'highlight)))
                    (options
                     (cl-loop for o in options for i from 0 do
                              (insert (propertize (concat " " o " ") 'eemacs-option i 'mouse-face 'highlight
                                                  'face (if (= i now) '(bold :inverse-video t) 'shadow))
                                      " ")))
                    (t (insert (propertize (if (= now 1) " \u25cf On " " \u25cb Off ") 'eemacs-option (- 1 now)
                                           'mouse-face 'highlight 'face (if (= now 1) 'success 'shadow)))))
              (insert "\n")
              (unless (string-empty-p (nth 3 row))
                (insert "    " (propertize (nth 3 row) 'face 'shadow) "\n"))
              (put-text-property start (point) 'eemacs-row n))))
        (insert "\n  " (propertize "\u2191\u2193 move   \u2190\u2192 change   Enter choose   Tab next tab" 'face 'shadow) "\n")
        (set-buffer-modified-p nil)
        ;; back on the row the cursor was on (its first line), else the first
        (goto-char (point-min))
        (let ((m (and at (text-property-any (point-min) (point-max) 'eemacs-row at))))
          (goto-char (or m (text-property-not-all (point-min) (point-max) 'eemacs-row nil) (point-min)))
          (when (get-text-property (point) 'eemacs-row) (forward-char 4)))))))

(defun eemacs-settings--row () (when-let* ((n (get-text-property (point) 'eemacs-row))) (nth n eemacs--tui-settings)))

(defun eemacs-settings-move (n)
  "To the next setting (N 1) or the one above (-1)."
  (let ((here (get-text-property (point) 'eemacs-row)) (pos (point)) found)
    (while (and (not found) (not (if (> n 0) (eobp) (bobp))))
      (forward-line n)
      (let ((r (get-text-property (point) 'eemacs-row)))
        (when (and r (not (eql r here))) (setq found r))))
    (if (not found) (goto-char pos)
      (goto-char (text-property-any (point-min) (point-max) 'eemacs-row found))
      (forward-char 4))))
(defun eemacs-settings-next () "The next setting." (interactive) (eemacs-settings-move 1))
(defun eemacs-settings-previous () "The setting above." (interactive) (eemacs-settings-move -1))

(defun eemacs-settings-change (by)
  "Move the setting under the cursor BY options (a switch flips)."
  (when-let* ((row (eemacs-settings--row)))
    (if (eq (nth 4 row) 'eemacs-theme) (eemacs-choose-theme)
      (let* ((count (length (nth 6 row))) (now (eemacs-settings--now row))
             (to (if (nth 5 row) (max 0 (min (1- count) (+ now by))) (- 1 now))))
        (unless (= to now) (eemacs-settings--set row to))))))
(defun eemacs-settings-right () "The next choice." (interactive) (eemacs-settings-change 1))
(defun eemacs-settings-left () "The choice before." (interactive) (eemacs-settings-change -1))

(defun eemacs-settings-tab (by)
  (let* ((tabs (or (eemacs-settings--tabs) (user-error "Open Settings first"))) (i (or (cl-position eemacs-settings--tab tabs :test #'equal) 0)))
    (setq eemacs-settings--tab (nth (mod (+ i by) (length tabs)) tabs))
    (eemacs-settings--draw)))
(defun eemacs-settings-next-tab () "The next tab." (interactive) (eemacs-settings-tab 1))
(defun eemacs-settings-previous-tab () "The tab before." (interactive) (eemacs-settings-tab -1))

(defun eemacs-settings-act (&optional event)
  "Choose what the cursor (or the click EVENT) is on: a tab, an option, a switch."
  (interactive (list last-nonmenu-event))
  (when (and (consp event) (posnp (event-start event)) (posn-point (event-start event)))
    (select-window (posn-window (event-start event)))
    (goto-char (posn-point (event-start event))))
  (let ((tab (get-text-property (point) 'eemacs-tab)) (opt (get-text-property (point) 'eemacs-option))
        (row (eemacs-settings--row)))
    (cond (tab (setq eemacs-settings--tab tab) (eemacs-settings--draw))
          ((and row (eq (nth 4 row) 'eemacs-theme)) (eemacs-choose-theme))
          ((and row opt) (eemacs-settings--set row opt))
          ((and row (not (nth 5 row))) (eemacs-settings--set row (- 1 (eemacs-settings--now row))))
          (row (eemacs-settings-change 1)))))

(defvar eemacs-settings-map
  (let ((m (make-sparse-keymap)))
    (dolist (b '(("<down>" . eemacs-settings-next) ("<up>" . eemacs-settings-previous)
                 ("<right>" . eemacs-settings-right) ("<left>" . eemacs-settings-left)
                 ("RET" . eemacs-settings-act) ("<return>" . eemacs-settings-act) ("SPC" . eemacs-settings-act)
                 ("<mouse-1>" . eemacs-settings-act)
                 ("TAB" . eemacs-settings-next-tab) ("<tab>" . eemacs-settings-next-tab)
                 ("<backtab>" . eemacs-settings-previous-tab) ("S-<tab>" . eemacs-settings-previous-tab)))
      (define-key m (kbd (car b)) (cdr b)))
    m)
  "The Settings page's keys in a terminal, ahead of the editor's own.")
(add-to-list 'emulation-mode-map-alists `((eemacs-settings--here . ,eemacs-settings-map)))

(defun eemacs-settings--page ()
  "Make the Settings buffer the terminal's page (the window frontend draws its own)."
  (when (and eemacs--tui-settings (equal (buffer-name) "Settings") (not eemacs-settings--here))
    (setq eemacs-settings--here t buffer-read-only t buffer-undo-list t truncate-lines t
          mode-name "Settings")
    ;; a row for what Lisp can act on, no others (the window frontend's own
    ;; chrome isn't a terminal's to change)
    (setq eemacs--tui-settings
          (cl-remove-if-not (lambda (row)
                              (let ((sym (nth 4 row)))
                                (or (nth 8 row) (memq sym '(eemacs-theme eemacs-profile)) (default-boundp sym)
                                    (memq sym eemacs-settings--frame-draws)
                                    (and (fboundp sym) (string-suffix-p "-mode" (symbol-name sym))))))
                            eemacs--tui-settings))
    (eemacs-settings--draw)))
(advice-add 'eemacs-show-page :after (lambda (&rest _) (eemacs-settings--page)) '((name . eemacs-settings)))
;; a theme picked from the page shows on it
(advice-add 'eemacs-load-theme :after
            (lambda (&rest _) (when (and eemacs--tui-settings (get-buffer "Settings")) (eemacs-settings--draw)))
            '((name . eemacs-settings)))

(provide 'eemacs-settings)
;;; eemacs-settings.el ends here
