;;; eemacs-frame-lines.el --- mode, header and tab lines as Lisp formats them; child frames; mouse-face  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--stock-mode-line (default-value 'mode-line-format)
  "`mode-line-format' as Emacs ships it, before init.el: while a window's
format is this, the frontends draw their native status bar.")
(defvar eemacs--stock-mode-line-copy (copy-tree eemacs--stock-mode-line)
  "A copy of it: packages edit the shared list in place (evil splices its
state tag in with `setcdr'), which leaves it `eq' but no longer stock.")

(defun eemacs--stock-mode-line-p (ml)
  "Whether ML is the mode line as Emacs ships it, unedited."
  (and (eq ml eemacs--stock-mode-line) (equal ml eemacs--stock-mode-line-copy)))

(defun eemacs--format-lines (w)
  "(MODE-LINE HEADER-LINE TAB-LINE) of window W, each a string as
`format-mode-line' makes it, `none' for a nil format, or nil when the
frontend's own line stands in (the stock mode line, no header line)."
  (with-current-buffer (window-buffer w)
    (let ((ml mode-line-format) (hl header-line-format))
      (list (cond ((null ml) 'none)
                  ((eemacs--stock-mode-line-p ml) nil)
                  ;; Ediff and the calendar write Emacs's own terse line back with
                  ;; a word before it: the status bar says it in words
                  ((and (bound-and-true-p eemacs-beginner)
                        (or (bound-and-true-p ediff-this-buffer-ediff-sessions) (derived-mode-p 'calendar-mode 'calc-mode 'gnus-mode))) nil)
                  (t (with-demoted-errors "mode line: %S" (format-mode-line ml nil w))))
            (and hl (not (and (fboundp 'eemacs--web-bar-p) (eemacs--web-bar-p)))   ; the browser's own bar is drawn instead
                 (with-demoted-errors "header line: %S" (format-mode-line hl 'header-line w)))
            (and tab-line-format
                 ;; tab-line-mode's own format: the frontend's native tabs stand in
                 (not (equal tab-line-format '(:eval (tab-line-format))))
                 (with-demoted-errors "tab line: %S" (format-mode-line tab-line-format 'tab-line w)))))))

(defun eemacs--window-by-id (id)
  (let (found)
    (maphash (lambda (w i) (when (and (eql i id) (window-live-p w)) (setq found w))) eemacs--window-ids)
    found))

(defun eemacs-format-line-click (id area charpos &optional button)
  "A click on window ID's mode line or header line (AREA `mode-line' or
`header-line') at CHARPOS of its formatted string: run what the string's
`local-map' (or `keymap') binds to [AREA BUTTON], with a mouse event whose
position names the window, the area and the string, as Emacs would."
  (let ((w (eemacs--window-by-id id)) (button (or button 'mouse-1)))
    (when w
      (let* ((s (with-selected-window w
                  (format-mode-line (pcase area ('header-line header-line-format) ('tab-line tab-line-format)
                                      (_ mode-line-format))
                                    (and (memq area '(header-line tab-line)) area) w)))
             (map (and (< charpos (length s))
                       (or (get-text-property charpos 'local-map s) (get-text-property charpos 'keymap s))))
             (down (intern (concat "down-" (symbol-name button))))
             (cmd (and (keymapp map) (or (lookup-key map (vector area button))
                                         ;; tab-line, and many packages, bind the press
                                         (prog1 (lookup-key map (vector area down)) (setq button down)))))
             (posn (list w area '(0 . 0) 0 (cons s charpos) nil '(0 . 0) nil '(0 . 0) '(0 . 0)))
             (ev (list button posn)))
        (when (and cmd (commandp cmd))
          (let ((last-input-event ev) (last-command-event ev))
            (call-interactively cmd nil (vector ev)))
          t)))))

(defun eemacs--child-anchor (left top)
  "The ordinary window whose text area holds the parent-frame cell (LEFT .
TOP), as (WINDOW-ID DX DY): the cell's offset from that text area's
corner.  The frontend lays windows out in pixels its own way, so it places
the child frame relative to that window's text, where Lisp meant it."
  (let (best)
    (dolist (w (window-list nil 'never))
      (let ((e (window-inside-edges w)))
        ;; the popup's top-left cell, or the line above it (popups open below point)
        (when (and (<= (nth 0 e) left) (< left (max (1+ (nth 0 e)) (nth 2 e)))
                   (<= (nth 1 e) (max 0 (1- top))) (< (max 0 (1- top)) (nth 3 e)))
          (setq best (list (eemacs--window-id w) (- left (nth 0 e)) (- top (nth 1 e)))))))
    (or best
        (let ((e (window-inside-edges (frame-first-window))))
          (list (eemacs--window-id (frame-first-window)) (- left (nth 0 e)) (- top (nth 1 e)))))))

(defun eemacs--child-frames ()
  "Visible child frames of the selected frame, drawn over it: a list of
(ID LEFT TOP WIDTH HEIGHT WINDOW BORDER ANCHOR) in the parent's
columns/lines, WINDOW the child's root window (drawn like any window: its
buffer, point, faces), ANCHOR `eemacs--child-anchor'."
  (let ((root (selected-frame)) out)
    (while (frame-parent root) (setq root (frame-parent root)))
    (dolist (f (frame-list))
      (when (and (frame-parent f) (frame-live-p f) (eq (frame-visible-p f) t)
                 (eq (frame-parent f) root))
        (let ((pos (frame-position f)) (w (frame-root-window f)))
          (push (list (eemacs--window-id w) (car pos) (cdr pos) (frame-width f) (frame-height f) w
                      (let ((b (frame-parameter f 'child-frame-border-width))) (if (natnump b) b 1))
                      (with-selected-frame root (eemacs--child-anchor (car pos) (cdr pos))))
                out))))
    (nreverse out)))

(defun eemacs--window-hover (w)
  "Hover regions in window W's visible part: (BEG END MOUSE-FACE HELP) for
text with a `mouse-face' or a string `help-echo' (as char properties, so
overlays count).  MOUSE-FACE is the face value (`highlight' by default);
HELP a string or nil.  Cached like `eemacs--window-display'."
  (with-current-buffer (window-buffer w)
    (let* ((start (window-start w))
           (end (save-excursion (goto-char start) (forward-line (+ 4 (window-body-height w))) (point)))
           (key (list (current-buffer) (buffer-modified-tick) start end))
           (cached (window-parameter w 'eemacs--hover))
           (ovs (overlays-in start end)))
      (if (and (equal (car cached) key)
               (not (cl-some (lambda (o) (or (overlay-get o 'mouse-face) (overlay-get o 'help-echo))) ovs)))
          (cdr cached)
        (let ((p start) out)
          (while (< p end)
            (let* ((mf (get-char-property p 'mouse-face))
                   (he (get-char-property p 'help-echo))
                   (q (min (next-single-char-property-change p 'mouse-face nil end)
                           (next-single-char-property-change p 'help-echo nil end))))
              (when (or mf (stringp he))
                ;; one region per run of the same mouse-face (as redisplay highlights)
                (if (and out (eq (nth 2 (car out)) mf) (equal (nth 3 (car out)) (and (stringp he) he))
                         (= (nth 1 (car out)) p))
                    (setcar (cdr (car out)) q)
                  (push (list p q mf (and (stringp he) (substring-no-properties he))) out)))
              (setq p (if (> q p) q (1+ p)))))
          (setq out (nreverse out))
          (set-window-parameter w 'eemacs--hover (cons key out))
          out)))))

(provide 'eemacs-frame-lines)
;;; eemacs-frame-lines.el ends here
