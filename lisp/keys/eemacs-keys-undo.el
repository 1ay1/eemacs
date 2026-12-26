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

(provide 'eemacs-keys-undo)
;;; eemacs-keys-undo.el ends here
