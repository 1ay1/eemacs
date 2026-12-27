;;; eemacs-frame-mouse.el --- clicks in the text  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defun eemacs--window (id)
  "The live window the frontends call ID, or nil."
  (catch 'found
    (maphash (lambda (w i) (when (and (= i id) (window-live-p w)) (throw 'found w)))
             eemacs--window-ids)
    nil))

(defun eemacs--no-focus-p (w)
  "Is W in a child frame that doesn't take focus (posframe, corfu)?"
  (let ((f (window-frame w)))
    (and (frame-parent f) (frame-parameter f 'no-accept-focus))))

(defun eemacs--goto-line (line)
  "Go to the start of LINE (0-based) as the window counts them: in the whole
buffer, also while it is narrowed."
  (goto-char (save-restriction (widen) (goto-char (point-min)) (forward-line line) (point))))

(defun eemacs-click (id line col &optional drag)
  "A click in window ID at LINE and COL (0-based): select it, move point.
With DRAG, extend the region from where the press set the mark.  In a
child frame that doesn't accept focus, the press does neither (the
release runs what the click is bound to there)."
  (let ((w (eemacs--window id)))
   (if (and eemacs-beginner w (not drag) (active-minibuffer-window) (not (window-minibuffer-p w)))
       ;; a question left open behind a click made every later one fail
       (eemacs--leave-prompt (eemacs-click id line col))
    (when (and w (not (eemacs--no-focus-p w)))
      (unless (window-minibuffer-p (selected-window)) (select-window w))
      (with-selected-window w
        (let ((target (save-excursion
                        (eemacs--goto-line line)
                        (eemacs--goto-col col)
                        (point))))
          (if drag
              (progn (unless (region-active-p) (push-mark (point) t t))
                     (goto-char target))
            (deactivate-mark)
            (goto-char target))))))))

(defun eemacs--posn (w pos line col)
  "A mouse position in window W's text at POS, shaped as Emacs makes them."
  (list w pos '(0 . 0) 0 nil pos (cons col line) nil '(0 . 0) '(0 . 0)))

(defun eemacs-click-follow (id line col &optional button)
  "A click released in window ID at LINE and COL: if the text there is a
link (`mouse-on-link-p': buttons, help cross-references, dired, org
links), run what the keymaps at that position bind to the click, as
Emacs does with `mouse-1-click-follows-link' (mouse-1 on a link acts as
mouse-2).  Returns non-nil if something ran."
  (let ((w (eemacs--window id)) (button (or button 'mouse-1)))
    (when w
      ;; a click selects its window (the command may select another one);
      ;; a no-focus child frame's click runs its binding and leaves focus be
      (let ((child (eemacs--no-focus-p w)))
      (unless (or child (window-minibuffer-p (selected-window))) (select-window w))
      (progn
        (let* ((pos (with-current-buffer (window-buffer w)
                      (save-excursion (eemacs--goto-line line) (eemacs--goto-col col) (point))))
               (posn (eemacs--posn w pos line col))
               (link (and (eq button 'mouse-1) mouse-1-click-follows-link (mouse-on-link-p posn)))
               (ev (cond ((or (stringp link) (vectorp link))
                          ;; `follow-link' names the event to send instead
                          (let ((k (aref link 0))) (if (symbolp k) (list k posn) k)))
                         (link (list 'mouse-2 posn))
                         (t (list button posn))))
               (cmd (and (consp ev) (key-binding (vector (car ev)) nil nil posn))))
          (when (and cmd (commandp cmd)
                     ;; a plain mouse-1 only moves point (done on press)
                     (or link (not (memq cmd '(mouse-set-point mouse-drag-region ignore)))))
            (let ((last-input-event ev) (last-command-event ev) (this-command cmd))
              (call-interactively cmd nil (vector ev)))
            t)))))))

(defun eemacs-middle-click (id line col)
  "The middle button in window ID: yank there (at point when
`mouse-yank-at-point'), as `mouse-yank-primary' does."
  (unless mouse-yank-at-point (eemacs-click id line col))
  (let ((w (eemacs--window id)))
    (when w (with-selected-window w (yank)))))

(defun eemacs-select-word-or-line (id line col count)
  "A double (COUNT 2: the word) or triple click (the line) in window ID."
  (eemacs-click id line col)
  (let ((w (eemacs--window id)))
    (when w
      (with-selected-window w
        (if (= count 2)
            (let ((b (or (bounds-of-thing-at-point 'symbol)
                         ;; not on a word: the run of spaces, or of the same punctuation, as other editors select
                         (and (not (eolp))
                              (let ((set (if (memq (char-after) '(?\s ?\t)) " \t" (regexp-quote (string (char-after))))))
                                (cons (save-excursion (skip-chars-backward set (line-beginning-position)) (point))
                                      (save-excursion (skip-chars-forward set (line-end-position)) (point))))))))
              (when b (push-mark (car b) t t) (goto-char (cdr b))))
          (push-mark (line-beginning-position) t t)
          (forward-line 1))))))

(defun eemacs-scroll-to (id line)
  "The frontend scrolled window ID to show LINE (0-based) at the top.
Point stays where it is when it is still on screen, as with the wheel."
  (let ((w (eemacs--window id)))
    (when w
      (with-selected-window w
        (set-window-start w (save-excursion (eemacs--goto-line line) (point)) t)))))

(defun eemacs-pane-sizes (side-by-side sizes)
  "A divider was dragged.  SIZES is ((ID . CELLS) ...): a window of each
pane it parts, in their order, and the columns (SIDE-BY-SIDE) or lines that
pane has now.  The windows take those sizes: what counts in them (a page
down, the lines on screen to highlight a match in) counts what is there."
  (let* ((leaves (mapcar (lambda (s) (eemacs--window (car s))) sizes))
         (parent (and (cdr leaves) (not (memq nil leaves))
                      (let ((up nil) (w (car leaves)) (p (cadr leaves)))
                        (while (setq w (window-parent w)) (push w up))
                        (while (and p (not (memq (window-parent p) up))) (setq p (window-parent p)))
                        (and p (window-parent p)))))
         (kids (and parent
                    (mapcar (lambda (w)
                              (while (and w (not (eq (window-parent w) parent))) (setq w (window-parent w)))
                              w)
                            leaves)))
         (window-size-fixed nil))
    (unless (or (null kids) (memq nil kids))
      (cl-loop for w in (butlast kids) for s in sizes
               for by = (- (cdr s) (window-total-size w side-by-side))
               unless (zerop by) do (ignore-errors (adjust-window-trailing-edge w by side-by-side))))))

(provide 'eemacs-frame-mouse)
;;; eemacs-frame-mouse.el ends here
