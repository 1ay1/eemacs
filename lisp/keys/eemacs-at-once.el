;;; eemacs-at-once.el --- thousands of changes, told of as one  -*- lexical-binding: t -*-

;;; What listens to a buffer (its colours, its language server, its marks) is
;;; called before and after every change.  For one command that makes a hundred
;;; thousand of them, it is told of the stretch they are all in instead, once:
;;; what Emacs does when it comments a region out (`combine-change-calls').

(defvar eemacs--many-changes 500 "As many changes as this by one command are told of as one.")

(defvar eemacs--at-once-p nil "Is what the change hooks are told of many changes?")

(defun eemacs--at-once (beg end f)
  "Call F, which changes nothing outside BEG..END; the change hooks run once, for all of it."
  (if inhibit-modification-hooks (funcall f)
    (barf-if-buffer-read-only)
    ;; (what the first change of a file does besides: each change asks for it, but not with its hooks held)
    (unless (buffer-modified-p)
      (when (and buffer-file-name (not (verify-visited-file-modtime (current-buffer)))) (ask-user-about-supersession-threat buffer-file-name))
      (lock-buffer)
      (let ((inhibit-modification-hooks t)) (run-hooks 'first-change-hook)))
    (let ((after (- (1+ (buffer-size)) end)))
      (let ((inhibit-modification-hooks t)) (run-hook-with-args 'before-change-functions beg end))
      (unwind-protect (let ((inhibit-modification-hooks t)) (funcall f))
        (syntax-ppss-flush-cache beg)   ; (F may have asked about the syntax between its changes)
        (let ((inhibit-modification-hooks t) (eemacs--at-once-p t)) (run-hook-with-args 'after-change-functions beg (- (1+ (buffer-size)) after) (- end beg)))))))

(defun eemacs--at-lines (r f)
  "Call F, which changes each of the lines R (BEG . END); what listens is told once when they are many."
  (if (> (count-lines (car r) (cdr r)) eemacs--many-changes) (eemacs--at-once (car r) (cdr r) f) (funcall f)))
(defun eemacs--indent-by (r n)
  "Indent the lines R (BEG . END) by N columns more."
  (eemacs--at-lines r (lambda () (indent-rigidly (car r) (cdr r) n))))

(defun eemacs--undo-span (n list)
  "(BEG . END): what the first N changes of LIST, an undo list, are all in, when they are many; nil: few, or not known."
  (let* ((here (1+ (buffer-size))) (size here) (beg here) (after here) (count 0) e)
    (catch 'unknown
      (while (> n 0)
        (while (setq e (pop list))
          (let ((a (car-safe e)) from to)
            (cond ((integerp e))
                  ((stringp a) (setq from (abs (cdr e)) to from))
                  ((integerp a) (setq from a to (cdr e)))
                  ((and (null a) (consp (cdr e))) (setq from (nth 3 e) to (nthcdr 4 e)))
                  ((or (eq a t) (markerp a)))
                  (t (throw 'unknown nil)))
            (when from
              (setq count (1+ count) beg (min beg from) after (min after (- size to))
                    size (cond ((stringp a) (+ size (length a))) ((integerp a) (- size (- to from))) (t size))))))
        (setq n (1- n)))
      (and (> count eemacs--many-changes) (<= (point-min) beg) (<= (- here after) (point-max)) (cons beg (- here after))))))

(defun eemacs--undo-at-once (f n list)
  (let ((span (and (not inhibit-modification-hooks) (nthcdr eemacs--many-changes list) (eemacs--undo-span n list))))
    (if (null span) (funcall f n list)
      (let ((left list))
        (eemacs--at-once (car span) (cdr span)
                         (lambda ()
                           ;; (made in one pass over the text, as far as they are plain ones; the rest one by one)
                           (when (fboundp 'elispp-undo-run)
                             (let (was) (while (not (eq was left)) (setq was left left (elispp-undo-run left)))))
                           (setq left (funcall f n left))))
        left))))
(advice-add 'primitive-undo :around #'eemacs--undo-at-once '((name . eemacs-at-once)))

(provide 'eemacs-at-once)
;;; eemacs-at-once.el ends here
