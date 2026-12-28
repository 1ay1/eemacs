;;; eemacs-splits.el --- where things open; splitting, and moving between panes  -*- lexical-binding: t -*-

;;; ── Zed's keys for all this ─────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)

(defun eemacs--recent-pane ()
  "The pane of files used last."
  (let (best)
    (dolist (w (eemacs--panes) best)
      (when (or (null best) (> (window-use-time w) (window-use-time best))) (setq best w)))))

;;; ── Where things open ─────────────────────────────────────────────────────
;;
;; As in Zed, the window is never split unasked: what a command shows (help,
;; a list of results, a program's output) is a tab in the pane used last, and
;; only Split makes a pane.  Emacs's own rule depends on the window's size: a
;; wide one is cut in two, and the half stays.  The panel along the bottom
;; keeps its terminals: what is asked for from in there opens above it.

(defcustom eemacs-open-in-tabs t
  "In Beginner, what a command shows opens as a tab; nothing splits the window unasked."
  :type 'boolean :group 'eemacs)

(defun eemacs--places-itself-p (action)
  "Does ACTION (a `display-buffer' action) say where the buffer goes: an
edge of the frame, a popup, another window, nowhere?"
  (or (eq action t)
      (let* ((fns (car-safe action)) (alist (cdr-safe action))
             (fns (if (and fns (or (symbolp fns) (functionp fns))) (list fns) fns)))
        (or (assq 'side alist) (cdr (assq 'inhibit-same-window alist))
            (seq-some (lambda (f) (memq f '(display-buffer-in-side-window display-buffer-at-bottom display-buffer-no-window
                                           display-buffer-in-child-frame display-buffer-below-selected
                                           display-buffer-in-atom-window display-buffer-in-direction
                                           display-buffer-pop-up-frame display-buffer-use-some-frame
                                           display-buffer-in-tab display-buffer-in-new-tab)))
                      fns)))))

(defun eemacs--tab-it-p (buffer &optional action)
  "Is showing BUFFER with ACTION a tab's business?"
  (and eemacs-beginner eemacs-open-in-tabs
       (zerop (minibuffer-depth))   ; a prompt's helpers come and go as Emacs has them
       (not (eemacs--places-itself-p action))
       (let ((b (get-buffer buffer)))
         (and b (not (string-prefix-p " " (buffer-name b))) (not (equal (buffer-name b) "*Completions*"))
              (not (and (fboundp 'eemacs-terminal-p) (eemacs-terminal-p b)))))
       (eemacs--panes) t))

(defun eemacs--display-in-pane (buffer alist)
  "Show BUFFER as a tab: in the pane that shows it already, else the one in use."
  (let* ((sel (selected-window))
         (w (or (seq-find (lambda (p) (eq (window-buffer p) buffer)) (eemacs--panes))
                (and (not (window-parameter sel 'window-side)) (not (window-minibuffer-p sel)) sel)
                (eemacs--recent-pane))))
    (when (window-live-p w)
      (window--display-buffer buffer w 'reuse
                              (seq-remove (lambda (e) (memq (car-safe e) '(window-height window-width window-size preserve-size)))
                                          alist)))))
(add-to-list 'display-buffer-alist '(eemacs--tab-it-p eemacs--display-in-pane) t)

(defun eemacs--out-of-panel (&optional buffer)
  "With the keyboard in the bottom panel and BUFFER none of its own (a
terminal), go to the pane of files used last: `switch-to-buffer' would put
a file where the terminal is."
  (when (and eemacs-beginner (not (window-minibuffer-p)) (window-parameter (selected-window) 'window-side)
             (let ((b (and buffer (get-buffer buffer))))
               (not (and b (or (eq b (window-buffer)) (and (fboundp 'eemacs-terminal-p) (eemacs-terminal-p b))
                               (string-prefix-p "*Debug Console" (buffer-name b)))))))
    (when-let* ((pane (eemacs--recent-pane))) (select-window pane))))
(advice-add 'switch-to-buffer :before (lambda (buffer &rest _) (eemacs--out-of-panel buffer)) '((name . eemacs-panel)))

(defun eemacs--panes-even-p (&optional window)
  "Non-nil when no divider stands where a drag left it: the panes side by
side, and the stacked ones, are of one size."
  (let ((w (or window (window-main-window))) (even t))
    (unless (window-live-p w)
      (let* ((side-by-side (window-left-child w)) (kid (or side-by-side (window-top-child w))) sizes)
        (while kid
          (push (window-total-size kid side-by-side) sizes)
          (setq even (and even (eemacs--panes-even-p kid)) kid (window-next-sibling kid)))
        (setq even (and even sizes (<= (- (apply #'max sizes) (apply #'min sizes)) 1)))))
    even))

(defun eemacs--split (side)
  (eemacs--out-of-panel)
  ;; a new pane has its part of even panes; of ones that were sized by hand,
  ;; half the one it was split off (and their dividers stay)
  (let ((even (eemacs--panes-even-p)))
    (select-window (split-window nil nil side))
    ;; (one shell can't be two sizes at once)
    (when (and eemacs-beginner (fboundp 'eemacs-terminal-p) (eemacs-terminal-p)) (eemacs--terminal-split (selected-window)))
    (when even (balance-windows))))
(defun eemacs-split-down () "Show a second view below this one." (interactive) (eemacs--split 'below))
(defun eemacs-split-left () "Show a second view to the left of this one." (interactive) (eemacs--split 'left))
(defun eemacs-split-up () "Show a second view above this one." (interactive) (eemacs--split 'above))
(defun eemacs--split-to (side)
  (pcase side ('below #'eemacs-split-down) ('left #'eemacs-split-left) ('above #'eemacs-split-up)
    (_ (lambda () (interactive) (eemacs--split 'right)))))

(defun eemacs--pane-go (dir)
  (let ((w (window-in-direction dir))) (if w (select-window w) (message "No pane that way"))))
(defun eemacs-pane-left () "Go to the pane on the left." (interactive) (eemacs--pane-go 'left))
(defun eemacs-pane-right () "Go to the pane on the right." (interactive) (eemacs--pane-go 'right))
(defun eemacs-pane-up () "Go to the pane above." (interactive) (eemacs--pane-go 'above))
(defun eemacs-pane-down () "Go to the pane below." (interactive) (eemacs--pane-go 'below))
(defun eemacs--pane-toward (dir)
  (pcase dir ('left #'eemacs-pane-left) ('right #'eemacs-pane-right) ('above #'eemacs-pane-up) (_ #'eemacs-pane-down)))

(defun eemacs--pane-swap (dir)
  "This pane and the one toward DIR change places: files, tabs, where each was scrolled."
  (let ((a (selected-window)) (b (window-in-direction dir)))
    (if (or (null b) (window-minibuffer-p b) (window-parameter b 'window-side)) (message "No pane that way")
      (let ((sa (list (window-buffer a) (window-start a) (window-point a) (window-parameter a 'eemacs-tabs)))
            (sb (list (window-buffer b) (window-start b) (window-point b) (window-parameter b 'eemacs-tabs))))
        (pcase-dolist (`(,w ,s) (list (list a sb) (list b sa)))
          (set-window-buffer w (nth 0 s))
          (set-window-start w (nth 1 s))
          (set-window-point w (nth 2 s))
          (set-window-parameter w 'eemacs-tabs (nth 3 s)))
        (select-window b)))))
(defun eemacs-swap-pane-left () "Move this pane to the left, the one there here." (interactive) (eemacs--pane-swap 'left))
(defun eemacs-swap-pane-right () "Move this pane to the right, the one there here." (interactive) (eemacs--pane-swap 'right))
(defun eemacs-swap-pane-up () "Move this pane up, the one there here." (interactive) (eemacs--pane-swap 'above))
(defun eemacs-swap-pane-down () "Move this pane down, the one there here." (interactive) (eemacs--pane-swap 'below))

(defun eemacs-pane-menu (id)
  "The split button of window ID's tab line: where a second view can go."
  (when-let* ((w (eemacs--window id)))
    (let* ((m (make-sparse-keymap)) (n 0) (many (cdr (eemacs--panes)))
           (in (lambda (cmd) (lambda () (interactive) (select-window w) (call-interactively cmd))))
           (add (lambda (label cmd &optional keys)
                  (define-key-after m (vector (intern (format "i%d" (setq n (1+ n)))))
                    (if label (append (list 'menu-item label (funcall in cmd)) (and keys (list :keys keys))) '(menu-item "--"))))))
      (funcall add "Split Right" #'eemacs-split-right "C-\\")
      (funcall add "Split Down" #'eemacs-split-down "C-k <down>")
      (funcall add "Split Left" #'eemacs-split-left "C-k <left>")
      (funcall add "Split Up" #'eemacs-split-up "C-k <up>")
      (when many
        (funcall add nil nil)
        (funcall add "Next Pane" #'other-window "<f6>")
        (funcall add "Even Out Panes" #'eemacs-even-panes)
        (funcall add "Zoom Pane" #'eemacs-zoom-pane "S-<escape>")
        (funcall add "Close Pane" #'eemacs-close-pane))
      (setq eemacs--menu (list m nil (vconcat (eemacs--menu-items m)))))))

(provide 'eemacs-splits)
;;; eemacs-splits.el ends here
