;;; eemacs-keys-typing.el --- pairing and indenting at typing speed  -*- lexical-binding: t -*-

;;; Most characters never pair, and asking (`electric-pair-syntax-info') has a
;;; parser read the whole change first: longer than a frame in a big file.

(require 'cl-lib)
(defvar eemacs--parses)

;; A keyboard has both: Delete takes what is after the cursor.  (Emacs starts as
;; on a terminal that has one of them, and turns this on for a window.)
(dolist (k '([delete] [kp-delete])) (define-key local-function-key-map k [deletechar]))

(defun eemacs--apostrophe-p ()
  "Was the ' just typed one of a word (don't, x'), and no quote?  f'...' and b'x' are quotes, and so is one typed over."
  (and (eq last-command-event ?\') (not (eq (char-after) ?\')) (eq (char-before) ?\')
       (save-excursion
         (forward-char -1)
         (and (memq (char-syntax (or (char-before) ?\s)) '(?w ?_))
              (not (looking-back "\\(?:^\\|[^[:alnum:]_]\\)\\(?:[bBrRuUfFtTL]\\{1,2\\}\\|u8\\)" (max (point-min) (- (point) 3))))
              (not (nth 3 (syntax-ppss)))))))   ; (in a string it ends one)
(advice-add 'electric-pair-post-self-insert-function :around
            (lambda (f &rest args)
              (when (and (or (not (characterp last-command-event))
                             (memq (char-syntax last-command-event) '(?\( ?\) ?\" ?$))
                             (assq last-command-event electric-pair-pairs) (assq last-command-event electric-pair-text-pairs))
                         (not (eemacs--apostrophe-p)))
                (if (not (eemacs--parse-behind-p)) (apply f args)
                  ;; as the text was last parsed: near enough to pair a bracket
                  (let ((syntax-propertize--done most-positive-fixnum)) (apply f args)))))
            '((name . eemacs-quick)))

;;; What is read as one character is one to the cursor: a letter and its
;;; accents, a face and its skin tone, the people a joiner makes a family.  They
;;; are drawn as one (core's DisplayMap), so a cursor that stopped inside would
;;; stand still while the keys were counted, and a selection would end where
;;; nothing can be seen to end.

(defun eemacs--joins-before-p (c)
  "Is character C drawn on the one before it, with no place of its own?"
  (and c (>= c #x300)
       (or (memq c '(#x200d #xfe0f #xfe0e #x200c))
           (<= #x1f3fb c #x1f3ff) (<= #xe0020 c #xe007f)
           (memq (get-char-code-property c 'general-category) '(Mn Me)))))
(defun eemacs--inside-cluster-p (pos)
  (and (> pos (point-min)) (< pos (point-max))
       (or (eemacs--joins-before-p (char-after pos)) (eq (char-before pos) #x200d)
           ;; a flag is two letters
           (and (<= #x1f1e6 (char-after pos) #x1f1ff)
                (save-excursion (goto-char pos) (cl-oddp (skip-chars-backward "\U0001F1E6-\U0001F1FF")))))))
(defun eemacs--erase-cluster (f n &rest more)
  "Backspace after an emoji takes all of it: a family less its child is nothing anybody typed.
\(An accent is taken off its letter, as everywhere.)"
  (let ((c (char-before)) (to (point)))
    (if (not (and (eql n 1) c (>= c #x200d) (bound-and-true-p eemacs-zed-mode) (not (use-region-p))
                  (or (memq c '(#x200d #xfe0f #x20e3)) (>= c #x1f1e6))))
        (apply f n more)
      (let ((from (save-excursion
                    (forward-char -1)
                    (while (eemacs--inside-cluster-p (point)) (forward-char -1))
                    (point))))
        (if (= from (1- to)) (apply f n more) (delete-region from to))))))
(dolist (f '(delete-backward-char backward-delete-char-untabify))
  (advice-add f :around #'eemacs--erase-cluster '((name . eemacs-cluster))))
(advice-add 'delete-forward-char :around
            (lambda (f n &rest more)
              (let ((from (point)) (to (1+ (point))))
                (if (not (and (eql n 1) (bound-and-true-p eemacs-zed-mode) (not (use-region-p)) (eemacs--inside-cluster-p to)))
                    (apply f n more)
                  (while (eemacs--inside-cluster-p to) (setq to (1+ to)))
                  (delete-region from to))))
            '((name . eemacs-cluster)))
(defvar-local eemacs--cluster-was nil "Where the cursor was before the command that is running.")
(defun eemacs--cluster-note () (setq eemacs--cluster-was (point)))
(defun eemacs--cluster-snap ()
  "After a command: a cursor left inside such a character goes on to its end, or back to its start."
  (when (and (bound-and-true-p eemacs-zed-mode) (not (minibufferp))
             (let ((c (char-after))) (and c (or (>= c #x300) (eq (char-before) #x200d))))
             (eemacs--inside-cluster-p (point)))
    (let ((forward (and eemacs--cluster-was (> (point) eemacs--cluster-was))))
      (while (eemacs--inside-cluster-p (point)) (forward-char (if forward 1 -1))))))
(add-hook 'pre-command-hook #'eemacs--cluster-note)
(add-hook 'post-command-hook #'eemacs--cluster-snap)

;;; Indenting as you type asks the parser too.  In a file it can't keep up
;;; with, a new line is indented as the one above; Tab and Format Document
;;; still ask it.
(defun eemacs--parse-behind-p ()
  "Would asking this buffer's parser now make the key just typed wait?"
  (and (bound-and-true-p treesit-primary-parser)
       (or (assq (current-buffer) eemacs--parses) (> (buffer-size) 500000))))

(defun eemacs--indent-like-above ()
  "Indent the line from the one above and the brackets at their ends."
  (let* ((width (eemacs--indent-width)) (opened nil)
         (col (save-excursion
                (forward-line 0)
                (skip-chars-backward " \t\n")
                (if (bobp) 0
                  (setq opened (memq (char-before) (if (derived-mode-p 'python-base-mode) '(?\{ ?\( ?\[ ?:) '(?\{ ?\( ?\[))))
                  (+ (current-indentation) (if opened width 0)))))
         (closes (save-excursion (forward-line 0) (skip-chars-forward " \t") (memq (char-after) '(?\} ?\) ?\])))))
    (let ((col (max 0 (if closes (- col width) col))))
      (if (<= (current-column) (current-indentation)) (indent-line-to col)
        (save-excursion (indent-line-to col))))))

(progn
  (advice-add 'indent-according-to-mode :around
              (lambda (f &rest args)
                (cond ((not (and eemacs-beginner (eemacs--parse-behind-p)
                                 (memq this-command '(self-insert-command newline electric-newline-and-maybe-indent
                                                      eemacs-newline-below eemacs-newline-above))))
                       (apply f args))
                      ;; a `;' moves nothing; a closing bracket alone on its line does
                      ((and (eq this-command 'self-insert-command)
                            (not (save-excursion (forward-line 0) (skip-chars-forward " \t") (memq (char-after) '(?\} ?\) ?\])))))
                       nil)
                      (t (eemacs--indent-like-above))))
              '((name . eemacs-quick))))

(provide 'eemacs-keys-typing)
;;; eemacs-keys-typing.el ends here
