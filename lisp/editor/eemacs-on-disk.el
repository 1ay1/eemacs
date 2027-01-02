;;; eemacs-on-disk.el --- a file another program writes while it is open  -*- lexical-binding: t -*-

;;; ── Changed on disk ──────────────────────────────────────────────────────

(declare-function eemacs--choose "eemacs-keys-maps")
(declare-function eemacs--yes-or-no "eemacs-keys-maps")

;;; The place in it.  Reading a file again keeps the text that is the same at
;;; its start and at its end; a change above the cursor and one below it (a
;;; formatter's, git's) leave the cursor somewhere in between, in proportion.
;;; It goes back to the line it was on, as far down the window as it was.

(defvar-local eemacs--places nil "((WINDOW-OR-nil COLUMN ROWS LINE ABOVE BELOW)...) while the file is read again.")

(defun eemacs--place-here (w)
  (let ((start (and w (window-start w))))
    (list w (- (point) (pos-bol))
          (and start (<= start (point)) (pos-visible-in-window-p (point) w) (count-lines start (pos-bol)))
          (buffer-substring-no-properties (pos-bol) (pos-eol))
          (buffer-substring-no-properties (pos-bol 0) (pos-bol)) (buffer-substring-no-properties (pos-eol) (pos-eol 2)))))

(defun eemacs--places-note ()
  (setq eemacs--places
        (and buffer-file-name (< 0 (buffer-size) 50000000)
             (save-excursion
               (cons (unless (eobp) (eemacs--place-here nil))
                     (mapcar (lambda (w) (goto-char (window-point w)) (unless (eobp) (eemacs--place-here w)))
                             (get-buffer-window-list nil 'no-mini t)))))))

(defun eemacs--place-find (place)
  "Where PLACE's line is now, the one nearest to point: with both its neighbours, one, or none."
  (let* ((line (nth 3 place)) (above (nth 4 place)) (below (nth 5 place)) (case-fold-search nil))
    (let ((nearest (lambda (text back)
                     (let* ((next (save-excursion (goto-char (max (point-min) (- (pos-bol) back)))
                                                  (and (search-forward text nil t) (match-beginning 0))))
                            (last (save-excursion (goto-char (min (point-max) (+ (point) (length text))))
                                                  (and (search-backward text nil t) (point))))
                            (at (cond ((and next last) (if (< (abs (- next (point))) (abs (- last (point)))) next last)) (next) (last))))
                       (and at (+ at back))))))
      (or (funcall nearest (concat above line below) (length above))
          (and (> (length (string-trim line)) 2)
               (or (funcall nearest (concat above line) (length above))
                   (funcall nearest (concat line below) 0)
                   (funcall nearest line 0)))))))

(defun eemacs--places-back ()
  (when-let* ((places (prog1 eemacs--places (setq eemacs--places nil))))
    (let ((mine nil))
      (dolist (p places)
        (when p
          (save-excursion
            (let ((w (car p)))
              (when w (goto-char (window-point w)))
              ;; (the line it is on is the one it was on: nothing to look for)
              (let ((at (if (equal (buffer-substring-no-properties (pos-bol) (pos-eol)) (nth 3 p)) (pos-bol) (eemacs--place-find p))))
                (when at
                  (goto-char at) (goto-char (min (pos-eol) (+ (pos-bol) (nth 1 p))))
                  (if (null w) (setq mine (point))
                    (when (window-live-p w)
                      (set-window-point w (point))
                      (when (nth 2 p) (forward-line (- (nth 2 p))) (set-window-start w (point) t)))
                    (when (eq w (selected-window)) (setq mine (window-point w))))))))))
      (when mine (goto-char mine)))))
(add-hook 'before-revert-hook #'eemacs--places-note)
(add-hook 'after-revert-hook #'eemacs--places-back -50)

;;; Typing in it before the editor has seen that it changed: a file with no
;;; changes of one's own is read again first, and the key goes in what it has now.
(defun eemacs--read-before-edit ()
  (when (and eemacs-beginner buffer-file-name (not (buffer-modified-p)) (not (minibufferp)) global-auto-revert-mode
             (not (file-remote-p buffer-file-name)) (not (verify-visited-file-modtime)) (file-exists-p buffer-file-name))
    (let ((inhibit-message t)) (ignore-errors (revert-buffer 'ignore-auto 'dont-ask 'preserve-modes)))))
(add-hook 'pre-command-hook #'eemacs--read-before-edit)

;;; Saving over what another program wrote is asked about once.  Emacs asks as
;;; the save begins and, with no lock file, again in its own words as it writes.
(defvar eemacs--saving nil "Non-nil while a file is written: what there was to ask has been answered.")
(defun eemacs--save-asked (f &rest args) (let ((eemacs--saving t)) (apply f args)))
(advice-add 'basic-save-buffer-1 :around #'eemacs--save-asked '((name . eemacs)))
(defun eemacs--supersession (ask file &rest more)
  (cond (eemacs--saving nil)
        ((not eemacs-beginner) (apply ask file more))
        ((equal "Edit mine" (eemacs--choose (format "%s was changed on disk since you opened it." (file-name-nondirectory file)) "Read it again" "Edit mine")))
        (t (revert-buffer 'ignore-auto 'dont-ask 'preserve-modes)
           (signal 'file-supersession (list "Read again" file)))))
(advice-add 'ask-user-about-supersession-threat :around #'eemacs--supersession '((name . eemacs)))

(defun eemacs--save-over (ask prompt)
  "The question a save asks when its file was changed on disk, with what there is to do about it."
  (if (not (and eemacs-beginner (not noninteractive) (not executing-kbd-macro) (string-match "\\`\\(.*\\) has changed since visited or saved" prompt)))
      (funcall ask prompt)
    (pcase (eemacs--choose (format "%s was changed on disk since you opened it." (file-name-nondirectory (match-string 1 prompt)))
                           "Show what differs" "Save mine over it" "Take the one on disk" "Keep editing")
      ("Save mine over it" t)
      ("Show what differs" (diff-buffer-with-file (current-buffer)) (user-error "Not saved: - is what is on disk, + is what you have"))
      ("Take the one on disk" (revert-buffer 'ignore-auto 'dont-ask 'preserve-modes) (user-error "This is what is on disk now (Undo brings yours back)"))
      (_ (user-error "Not saved")))))
(advice-add 'yes-or-no-p :around #'eemacs--save-over '((name . eemacs-save-over) (depth . -50)))

(provide 'eemacs-on-disk)
;;; eemacs-on-disk.el ends here
