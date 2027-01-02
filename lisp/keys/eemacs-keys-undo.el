;;; eemacs-keys-undo.el --- typing over a selection is one change  -*- lexical-binding: t -*-

;;; Typing over a selection is one change: one Ctrl+Z puts the selection back.
;;; (delete-selection-mode deletes in pre-command-hook, before the command
;;; loop's undo boundary, so the deleted text would join the previous
;;; command's undo group and the typing would be a group of its own.)

(defvar-local eemacs--undo-stop nil
  "(t . buffer-undo-list) when the command began over a selection, or nil.")

(defun eemacs--undo-pre ()
  (setq eemacs--undo-stop nil)
  (when (and (use-region-p) (listp buffer-undo-list) (not (minibufferp)))
    (undo-boundary)                    ; the previous command ends here
    (setq eemacs--undo-stop (cons t buffer-undo-list))))   ; the list may be empty: hence the cons

(defun eemacs--undo-post ()
  (when (and eemacs--undo-stop (listp buffer-undo-list))
    ;; drop boundaries between the deletion and the typing
    ;; (only what this command added, which is what lies before where the list was: a
    ;; command that changed nothing (Escape, a copy, an arrow key over a selection) has
    ;; added nothing, and walking on from there took every boundary out of the file's
    ;; history: the next Ctrl+Z undid all of it at once)
    (let ((l buffer-undo-list) (stop (cdr eemacs--undo-stop)))
      (when (and (not (eq l stop)) (let ((p l) (n 0)) (while (and (consp p) (not (eq p stop)) (< n 100000)) (setq p (cdr p) n (1+ n))) (eq p stop)))
        (while (and (consp l) (consp (cdr l)) (not (eq (cdr l) stop)))
          (if (null (cadr l)) (setcdr l (cddr l)) (setq l (cdr l)))))))
  (setq eemacs--undo-stop nil))

;;; Ctrl+Z takes typing back a word at a time, as VS Code does: a space after
;;; a word begins the next change.  (Emacs cuts every 20 characters, in the
;;; middle of a word as often as not.)  A run of deletions is one change.
(defun eemacs--undo-by-word (f &rest args)
  (if (not (bound-and-true-p eemacs-beginner)) (apply f args)
    (let ((amalgamating-undo-limit
           (if (and (eq this-command 'self-insert-command) (memq last-command-event '(?\s ?\t))
                    (not (memq (char-before) '(nil ?\s ?\t ?\n))))
               0 most-positive-fixnum)))
      (apply f args))))
(advice-add 'undo-auto-amalgamate :around #'eemacs--undo-by-word '((name . eemacs-by-word)))

;;; Ctrl+Z takes back the last change, with a selection as without.  (Emacs's
;;; undo with one takes back only what changed inside it, "Undo in region":
;;; after moving or indenting selected lines, which stay selected, that was
;;; other text, and the change itself could no longer be undone.)
(defun eemacs--undo-whole (&rest _)
  (when (and (bound-and-true-p eemacs-beginner) (use-region-p)) (deactivate-mark)))
(advice-add 'undo :before #'eemacs--undo-whole '((name . eemacs-whole)))

;;; Ctrl+Y puts the cursor after what it brings back: typing goes on from
;;; there.  (Emacs leaves it before, so the next word went in front.)
;;; (A number, not markers: one a change made redoing a big replace take minutes.)
(defvar eemacs--at-once-p)
(defun eemacs--redo-after (f &rest args)
  (if (not (bound-and-true-p eemacs-beginner)) (apply f args)
    (let* ((at nil) (note (lambda (beg end len)
                            (cond (eemacs--at-once-p (setq at beg))   ; (thousands, all through the text: to the first)
                                  ((< beg end) (setq at end))
                                  ((and at (< beg at)) (setq at (max beg (- at len))))))))
      (add-hook 'after-change-functions note nil t)
      (unwind-protect (apply f args)
        (remove-hook 'after-change-functions note t))
      (when at (goto-char at)))))
(advice-add 'undo-redo :around #'eemacs--redo-after '((name . eemacs-after)))

(provide 'eemacs-keys-undo)
;;; eemacs-keys-undo.el ends here
