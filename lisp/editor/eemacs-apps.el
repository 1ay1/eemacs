;;; eemacs-apps.el --- Emacs's built-in apps and games, in this window  -*- lexical-binding: t -*-

;;; What comes with Emacs asks its display things a terminal can't answer:
;;; how many millimetres high it is, which colours it has a name for, for a
;;; window of its own.  The window eemacs draws can, and says so here.  The
;;; games built on gamegrid (Tetris, Snake, Pong) draw a board of pictures:
;;; theirs are made to fit the grid of the text, so a board has no gaps.

(require 'cl-lib)
(defvar eemacs-beginner)

(defun eemacs--display-mm (pixels)
  "PIXELS of this display in millimetres, at the 96 dots an inch toolkits mean."
  (and (eemacs--images-p) (/ (* pixels 25.4) 96.0)))
(advice-add 'display-mm-height :before-until (lambda (&rest _) (eemacs--display-mm (display-pixel-height))) '((name . eemacs)))
(advice-add 'display-mm-width :before-until (lambda (&rest _) (eemacs--display-mm (display-pixel-width))) '((name . eemacs)))

(defvar color-name-rgb-alist)
(advice-add 'defined-colors :around
            (lambda (f &rest args)   ; `list-colors-display' and colour prompts: every name, not a terminal's eight
              (if (and (eemacs--images-p) (boundp 'color-name-rgb-alist)) (mapcar #'car color-name-rgb-alist) (apply f args)))
            '((name . eemacs)))

;;; ── What an Emacs built for a window system has, that init files and packages call ──
;;; Fonts are the window's (Settings › Appearance, with every script's fallback chosen by
;;; mayag), so the calls that tune a fontset have nothing to do; they must still be there,
;;; or `(set-fontset-font t \='emoji ...)' ends an init.el at that line.

(dolist (f '(set-fontset-font set-font-encoding setup-default-fontset create-default-fontset set-fringe-bitmap-face
             destroy-fringe-bitmap set-mouse-position set-mouse-pixel-position send-string-to-terminal set-text-conversion-style
             font-setting-change-default-font toggle-use-system-font internal-handle-focus-in display--update-for-mouse-movement
             close-font open-dribble-file open-termscript))
  (unless (fboundp f) (defalias f #'ignore (format "Nothing to do in eemacs's window (`%s' is the display's own business here)." f))))
(dolist (f '(fontset-font fontset-info query-fontset font-info font-get-glyphs font-shape-gstring font-variation-glyphs
             font-has-char-p query-font open-font font-get-system-font font-get-system-normal-font fringe-bitmaps-at-pos
             lookup-image-map menu-or-popup-active-p bidi-resolved-levels remember-mouse-glyph menu-bar-menu-at-x-y))
  (unless (fboundp f) (defalias f (lambda (&rest _) nil) "Nothing to say in eemacs's window: nil.")))
(unless (fboundp 'fontset-list) (defalias 'fontset-list (lambda () (list "fontset-default"))))
(unless (fboundp 'fontset-name-p) (defalias 'fontset-name-p (lambda (name) (and (stringp name) (string-prefix-p "fontset-" name)))))
(unless (fboundp 'fontset-plain-name) (defalias 'fontset-plain-name #'identity))
(dolist (f '(new-fontset create-fontset-from-fontset-spec create-fontset-from-ascii-font create-fontset-from-x-resource))
  (unless (fboundp f) (defalias f (lambda (&rest _) "fontset-default") "There is one fontset in eemacs's window, the window's own.")))
(unless (fboundp 'suspend-emacs) (defalias 'suspend-emacs (lambda (&rest _) (interactive) (message "A window isn't suspended: minimise it instead"))))
;; native modules (vterm, jinx...) can't be loaded yet: packages ask `module-file-suffix' before they try
(defvar module-file-suffix)
(setq module-file-suffix nil)
(unless (fboundp 'module-load)
  (defalias 'module-load
    (lambda (file) (error "eemacs can't load native modules yet (%s)" (file-name-nondirectory file)))))

;; there is one window to a process: what opened a frame of its own opens in it
(defvar speedbar-prefer-window)
(setq speedbar-prefer-window t)
(advice-add 'make-frame-command :around
            (lambda (f &rest args)
              (if (bound-and-true-p eemacs-program) (eemacs-new-window) (apply f args)))
            '((name . eemacs)))

;;; ── Dictionary, sunrise, comparing files ────────────────────────────────

;; Emacs looks for a dictionary server on this machine and then asks whether
;; dict.org will do.  It will.
(defvar dictionary-server)
(with-eval-after-load 'dictionary
  (when (and (null dictionary-server) (bound-and-true-p eemacs-beginner)) (setq dictionary-server "dict.org")))

;; Where the sun rises depends on where you are, which Emacs asks for in
;; degrees.  The time zone says it well enough: its city's place is in the
;; system's own table.
(defvar calendar-latitude) (defvar calendar-longitude) (defvar calendar-location-name)
(defun eemacs--zone-name ()
  "The system's time zone (\"Europe/Warsaw\"), or nil."
  (let ((tz (getenv "TZ")) (link (file-symlink-p "/etc/localtime")))
    (cond ((and tz (string-match "\\`:?\\([A-Z][A-Za-z_]+/[A-Za-z_/+-]+\\)\\'" tz)) (match-string 1 tz))
          ((and link (string-match "zoneinfo/\\(.+\\)\\'" link)) (match-string 1 link)))))
(defun eemacs--zone-place (zone)
  "(LATITUDE LONGITUDE CITY) of time zone ZONE, from the system's table."
  (cl-flet ((degrees (s)   ; +DDMM, +DDDMM, with SS or not
              (let* ((n (substring s 1)) (long (memq (length n) '(5 7))) (d (if long 3 2)))
                (* (if (eq (aref s 0) ?-) -1 1)
                   (+ (string-to-number (substring n 0 d)) (/ (string-to-number (substring n d (+ d 2))) 60.0))))))
    (catch 'place
      (dolist (f '("/usr/share/zoneinfo/zone1970.tab" "/usr/share/zoneinfo/zone.tab"))
        (when (and zone (file-readable-p f))
          (with-temp-buffer
            (insert-file-contents f)
            (when (re-search-forward (concat "^[A-Z,]+\t\\([-+][0-9]+\\)\\([-+][0-9]+\\)\t" (regexp-quote zone) "\\(?:\t\\|$\\)") nil t)
              (throw 'place (list (degrees (match-string 1)) (degrees (match-string 2))
                                  (string-replace "_" " " (car (last (split-string zone "/")))))))))))))
(with-eval-after-load 'solar
  (unless (or calendar-latitude calendar-longitude)
    (when-let* ((place (eemacs--zone-place (eemacs--zone-name))))
      (setq calendar-latitude (/ (round (* 10 (car place))) 10.0) calendar-longitude (/ (round (* 10 (nth 1 place))) 10.0)
            calendar-location-name (nth 2 place)))))

;; Ediff: the files side by side, and its controls in a pane under them (it
;; would open a frame for those)
(defvar ediff-window-setup-function) (defvar ediff-split-window-function) (defvar ediff-keep-variants) (defvar ediff-control-buffer)
;; A connection that isn't safe (a certificate that doesn't check out, no
;; encryption): Emacs asks with letters to type.  The same question, as
;; choices in words; what Enter alone takes is the safe one.
(with-eval-after-load 'nsm
  (advice-add 'nsm-query-user :around
              (lambda (f message status)
                (if (not (bound-and-true-p eemacs-beginner)) (funcall f message status)
                  (pcase (eemacs--choose (concat (string-trim (replace-regexp-in-string "[ \n\t]+" " " message)) "  Connect anyway? ")
                                         "Don't Connect" "Connect This Time" "Always Connect" "Show Details…")
                    ("Connect This Time" "session only")
                    ("Always Connect" "always")
                    ("Show Details…" (funcall f message status))
                    (_ "no"))))
              '((name . eemacs))))

(defun eemacs--blend (over under part)
  "PART (0 to 1) of colour OVER on UNDER, as #rrggbb."
  (when-let* (((stringp over)) ((stringp under)) (a (color-values over)) (b (color-values under)))
    (apply #'format "#%02x%02x%02x" (cl-mapcar (lambda (x y) (ash (round (+ (* part x) (* (- 1 part) y))) -8)) a b))))
(defun eemacs--compare-colours (&rest _)
  "Differences as washes of the theme's own red and green, the text on them
in its own colours: what is compared stays readable.  (Ediff's defaults are
light grey, made for a white page.)"
  (when (facep 'ediff-current-diff-A)
    (let ((bg (face-attribute 'default :background nil t)) (fg (face-attribute 'default :foreground nil t))
          (red (face-attribute 'error :foreground nil t)) (green (face-attribute 'success :foreground nil t)))
      (cl-flet ((wash (face over part)
                  (when-let* (((facep face)) (c (eemacs--blend over bg part)))
                    (set-face-attribute face nil :background c :foreground 'unspecified :inherit 'unspecified :weight 'unspecified))))
        (wash 'ediff-current-diff-A red 0.20) (wash 'ediff-fine-diff-A red 0.42)
        (wash 'ediff-current-diff-B green 0.18) (wash 'ediff-fine-diff-B green 0.38)
        (wash 'ediff-current-diff-C (face-attribute 'warning :foreground nil t) 0.18) (wash 'ediff-fine-diff-C (face-attribute 'warning :foreground nil t) 0.38)
        (dolist (f '(ediff-even-diff-A ediff-even-diff-B ediff-even-diff-C ediff-odd-diff-A ediff-odd-diff-B ediff-odd-diff-C)) (wash f fg 0.09))))))
(with-eval-after-load 'ediff-init
  (when (bound-and-true-p eemacs-beginner) (eemacs--compare-colours))
  (add-hook 'enable-theme-functions (lambda (&rest _) (when (bound-and-true-p eemacs-beginner) (eemacs--compare-colours)))))

(defvar calc-display-trail)
(setq calc-display-trail nil)   ; the list of every step, in a pane of its own: `t d' shows it
(defvar eemacs--compare-before nil "The windows as they were before a comparison.")
(with-eval-after-load 'ediff-wind
  (setq ediff-window-setup-function #'ediff-setup-windows-plain ediff-split-window-function #'split-window-horizontally))
(defun eemacs-compare-files (other)
  "Show what differs between this file and OTHER, side by side."
  (interactive (list (progn (unless buffer-file-name (user-error "Open one of the two files first"))
                            (read-file-name (format "Compare %s with: " (file-name-nondirectory buffer-file-name)) nil nil t))))
  (cond ((not buffer-file-name) (message "Open one of the two files first"))
        ((file-directory-p other) (message "%s is a folder" (file-name-nondirectory (directory-file-name other))))
        ((file-equal-p other buffer-file-name) (message "That is the same file"))
        (t (setq eemacs--compare-before (current-window-configuration))
           (ediff-files buffer-file-name other
                        (list (lambda ()
                                (when (> ediff-number-of-differences 0) (run-with-timer 0 nil #'eemacs--compare-first ediff-control-buffer))))))))
(defun eemacs--compare-first (control)
  (when (buffer-live-p control)
    (with-current-buffer control (ignore-errors (ediff-next-difference)))
    (when-let* ((w (get-buffer-window control))) (select-window w))))
(defun eemacs-compare-done ()
  "End the comparison, the windows as they were before it."
  (interactive)
  (unless (derived-mode-p 'ediff-mode) (user-error "Nothing is being compared here"))
  (let ((before eemacs--compare-before))
    (cl-letf (((symbol-function 'y-or-n-p) (lambda (&rest _) t))) (ediff-quit nil))
    (setq eemacs--compare-before nil)
    (when (window-configuration-p before) (ignore-errors (set-window-configuration before)))))

;; the calculator's header line is a mode line in words ("--- Emacs Calculator Mode ---"):
;; a beginner's has a tab that says what it is, and a bar of buttons
(defun eemacs--calc-no-banner (&rest _)
  (when-let* (((bound-and-true-p eemacs-beginner)) (b (get-buffer "*Calculator*")))
    (with-current-buffer b (when header-line-format (setq header-line-format nil)))))
(dolist (f '(calc calc-refresh calc-mode)) (advice-add f :after #'eemacs--calc-no-banner '((name . eemacs))))

;;; ── Games ───────────────────────────────────────────────────────────────

(defun eemacs--cell-pixels ()
  "(WIDTH . HEIGHT) of a character of the text, in pixels, or nil."
  (when (eemacs--images-p)
    (let* ((im '(image :type svg :data "<svg xmlns='http://www.w3.org/2000/svg' width='100' height='100'/>")) (cells (image-size im)))
      (cons (/ 100.0 (car cells)) (/ 100.0 (cdr cells))))))

(defun eemacs--game-tile (color)
  "A square of a game's board in COLOR ([R G B], 0 to 1): a line high and
three characters wide (two on Pong's wide court)."
  (let* ((cell (eemacs--cell-pixels))
         (w (floor (* (if (equal (buffer-name) "*Pong*") 2 3) (car cell)))) (h (floor (cdr cell)))
         (empty (equal (append color nil) '(0 0 0)))
         (hex (apply #'format "#%02x%02x%02x" (mapcar (lambda (c) (floor (* 255 (+ 0.14 (* 0.78 c))))) (append color nil)))))
    (create-image
     (if empty
         (format "<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='%d'><rect x='0.5' y='0.5' width='%d' height='%d' rx='3' fill='%s' fill-opacity='0.06'/></svg>"
                 w h (1- w) (1- h) (or (eemacs--image-ink) "#808080"))
       (format "<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='%d'><rect x='0.5' y='0.5' width='%d' height='%d' rx='3.5' fill='%s'/><rect x='3' y='2.5' width='%d' height='%d' rx='2' fill='#ffffff' fill-opacity='0.25'/></svg>"
               w h (1- w) (1- h) hex (- w 6) (max 2 (/ h 5))))
     'svg t :ascent 'center)))

(with-eval-after-load 'gamegrid
  (advice-add 'gamegrid-colorize-glyph :around
              (lambda (f color) (if (eemacs--images-p) (eemacs--game-tile color) (funcall f color)))
              '((name . eemacs)))
  ;; (it makes the text's font as high as the squares, a face the window has one of)
  (defvar gamegrid-face)
  (advice-add 'gamegrid-setup-default-font :around
              (lambda (f) (if (eemacs--images-p) (setq gamegrid-face 'default) (funcall f))) '((name . eemacs)))
  (advice-add 'gamegrid-init :after
              (lambda (&rest _) (setq-local global-hl-line-mode nil) (when (fboundp 'hl-line-unhighlight) (hl-line-unhighlight)))
              '((name . eemacs))))

;;; ── Help on a mode (C-h m, a click on its name) ──────────────────────────
;;; It ends with the mode's commands that have no key, and looked for the keys of
;;; every command there is before asking which are the mode's: a third of a second.

(declare-function help-fns--list-local-commands "help-fns")
(with-eval-after-load 'help-fns
  (advice-add 'help-fns--list-local-commands :around
              (lambda (f)
                (let ((mine nil))
                  (mapatoms (lambda (s) (when (and (commandp s) (command-modes s) (derived-mode-p (command-modes s))) (push s mine))))
                  (if (not mine) ""
                    (cl-letf (((symbol-function 'mapatoms) (lambda (g &rest _) (mapc g mine)))) (funcall f)))))
              '((name . eemacs))))

(provide 'eemacs-apps)
;;; eemacs-apps.el ends here
