;;; eemacs-frame-faces.el --- faces as a graphical Emacs resolves them  -*- lexical-binding: t -*-

;;; Faces.  The GUI is a 24-bit colour display, so `defface' specs and
;;; themes resolve as they would in a graphical Emacs.  The frontends draw
;;; with the realized colours `eemacs--face-state' reports; the engine asks
;;; only after a face changed (load-theme, set-face-attribute ...).

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defun eemacs--colour-display ()
  "Make the engine's frame a 24-bit colour display with a background mode."
  (defalias 'tty-display-color-p (lambda (&optional _) t))
  (defalias 'tty-display-color-cells (lambda (&optional _) 16777216))
  (frame-set-background-mode (selected-frame)))

(defun eemacs--sync-frame-colours (&rest _)
  "Give the frame the `default' face's colours, as a graphical Emacs does.
Lisp asks the frame for them (`frame-parameter' `background-color'): shr and
others to keep text readable on a page's colours, and Emacs itself to tell a
light theme from a dark one, which decides every face with a variant for each."
  (let* ((frame (selected-frame))
         (fg (face-attribute 'default :foreground nil t)) (bg (face-attribute 'default :background nil t))
         (fg (if (stringp fg) fg "unspecified-fg")) (bg (if (stringp bg) bg "unspecified-bg")))
    (unless (and (equal fg (frame-parameter frame 'foreground-color)) (equal bg (frame-parameter frame 'background-color)))
      (modify-frame-parameters frame (list (cons 'foreground-color fg) (cons 'background-color bg)))
      (frame-set-background-mode frame))))
(add-hook 'enable-theme-functions #'eemacs--sync-frame-colours)
(add-hook 'disable-theme-functions #'eemacs--sync-frame-colours)

(defconst eemacs--reported-faces
  '(default region hl-line cursor mode-line mode-line-inactive header-line fringe
    line-number line-number-current-line isearch lazy-highlight show-paren-match
    highlight minibuffer-prompt link error warning success shadow vertical-border
    trailing-whitespace fill-column-indicator
    font-lock-keyword-face font-lock-type-face font-lock-function-name-face
    font-lock-string-face font-lock-number-face font-lock-comment-face
    font-lock-constant-face font-lock-builtin-face font-lock-preprocessor-face
    font-lock-variable-name-face font-lock-property-name-face
    font-lock-operator-face font-lock-punctuation-face font-lock-doc-face)
  "Faces whose colours the frontends draw with.")

(defun eemacs--rgb (colour)
  "COLOUR (a name or #hex) as an integer 0xRRGGBB, or nil if unspecified."
  (and (stringp colour)
       (let ((v (ignore-errors (color-values colour))))
         (and v (logior (ash (ash (nth 0 v) -8) 16) (ash (ash (nth 1 v) -8) 8) (ash (nth 2 v) -8))))))

(defun eemacs--face-state ()
  "(THEME STOCK ((FACE FG BG) ...)): the enabled theme, whether faces are
Emacs's untouched defaults, and each reported face's realized colours."
  (eemacs--sync-frame-colours)   ; `default' may have been set without a theme
  (let ((faces nil))
    (dolist (f eemacs--reported-faces)
      (when (facep f)
        (let ((fg (eemacs--rgb (face-attribute f :foreground nil t)))
              (bg (eemacs--rgb (face-attribute f :background nil t))))
          (when (eq (face-attribute f :inverse-video nil t) t)
            (setq fg (prog1 (or bg (eemacs--rgb (face-attribute 'default :background nil t)))
                       (setq bg (or fg (eemacs--rgb (face-attribute 'default :foreground nil t)))))))
          (push (list f fg bg) faces))))
    (list (car custom-enabled-themes)
          (and (null custom-enabled-themes)
               (not (stringp (face-attribute 'default :background nil t))))
          (nreverse faces))))

(defun eemacs--face-style (face)
  "(FG BG BOLD ITALIC UNDERLINE STRIKE) of a `face' property value FACE:
a face, an anonymous face plist, or a list of those (earlier wins), with
:inherit followed, as redisplay merges them.  FG/BG are 0xRRGGBB or nil."
  (let ((fg nil) (bg nil) (bold nil) (italic nil) (ul nil) (st nil) (inv nil) (seen-w nil) (seen-s nil) (seen-u nil) (seen-x nil) (seen-i nil))
    (cl-labels
        ((attr (f a)
           (cond ((and (symbolp f) (facep f))
                  (let ((v (face-attribute f a nil t))) (if (eq v 'unspecified) nil v)))
                 ((and (consp f) (keywordp (car f)))
                  (let ((v (plist-get f a)))
                    (or (and v (not (eq v 'unspecified)) v)
                        (let ((inh (plist-get f :inherit)))
                          (and inh (attr inh a))))))
                 ((and (consp f) (eq (car f) 'foreground-color)) (and (eq a :foreground) (cdr f)))
                 ((and (consp f) (eq (car f) 'background-color)) (and (eq a :background) (cdr f)))
                 ((consp f) (let (r) (while (and f (not r)) (setq r (attr (car f) a) f (cdr f))) r))))
         (one (f)
           (unless fg (setq fg (eemacs--rgb (attr f :foreground))))
           (unless bg (setq bg (eemacs--rgb (attr f :background))))
           (unless seen-w (let ((w (attr f :weight))) (when w (setq seen-w t bold (memq w '(bold extra-bold ultra-bold semi-bold heavy black))))))
           (unless seen-s (let ((s (attr f :slant))) (when s (setq seen-s t italic (memq s '(italic oblique))))))
           (unless seen-u (let ((u (attr f :underline))) (when u (setq seen-u t ul t))))
           (unless seen-x (let ((x (attr f :strike-through))) (when x (setq seen-x t st t))))
           (unless seen-i (let ((i (attr f :inverse-video))) (when i (setq seen-i t inv t))))))
      (if (and (consp face) (not (keywordp (car face))) (not (memq (car face) '(foreground-color background-color))))
          (dolist (f face) (one f))
        (one face)))
    ;; inverse video (a terminal's status bars, a pager's prompt): the two change places
    (when inv
      (let ((dfg (eemacs--rgb (face-attribute 'default :foreground nil t))) (dbg (eemacs--rgb (face-attribute 'default :background nil t))))
        (cl-rotatef fg bg)
        (setq fg (or fg dbg) bg (or bg dfg))))
    ;; `default' colours are the text area's own: not a style
    (when (eql fg (eemacs--rgb (face-attribute 'default :foreground nil t))) (setq fg nil))
    (when (eql bg (eemacs--rgb (face-attribute 'default :background nil t))) (setq bg nil))
    (list fg bg (and bold t) (and italic t) ul st)))

(defun eemacs-load-theme (theme)
  "Make THEME the only enabled theme, as the theme picker does."
  (interactive (list (intern (completing-read "Load custom theme: "
                                              (mapcar #'symbol-name (custom-available-themes))))))
  (mapc #'disable-theme custom-enabled-themes)
  (load-theme theme t))

(provide 'eemacs-frame-faces)
;;; eemacs-frame-faces.el ends here
