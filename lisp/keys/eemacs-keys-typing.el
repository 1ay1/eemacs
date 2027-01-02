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
;; A bracket or a quote typed over a selection goes around it, and it stays
;; selected: the next one goes around that, and what is typed then takes its place.
(defun eemacs--wrap-selection ()
  "Put the opener just typed, and what closes it, around the selection; nil when it is no opener."
  (when-let* (((and (bound-and-true-p eemacs-beginner) electric-pair-mode (use-region-p) (characterp last-command-event)
                    (eq (char-before) last-command-event)))
              (info (electric-pair-syntax-info last-command-event))
              ((memq (car info) '(?\( ?\" ?$))) (close (cadr info)))
    (delete-char -1)
    (let ((beg (region-beginning)) (end (region-end)) (back (< (point) (mark))))
      (goto-char end) (insert close) (goto-char beg) (insert last-command-event)
      (set-mark (if back (1+ end) (1+ beg)))
      (goto-char (if back (1+ beg) (1+ end)))
      (setq deactivate-mark nil))
    t))
;; The third quote of a """ text brings the three that end it (Emacs's own way of
;; it waits for a pair that `electric-pair-inhibit-predicate' has refused by then)
(defun eemacs--triple-quoted-p ()
  (or (derived-mode-p 'python-base-mode 'julia-mode 'elixir-ts-mode 'java-ts-mode 'java-mode 'csharp-mode 'csharp-ts-mode 'kotlin-mode 'swift-mode 'scala-mode 'toml-ts-mode 'conf-toml-mode)
      (member (bound-and-true-p eemacs--code-language) '("kotlin" "swift" "scala" "julia" "elixir" "toml" "dart" "groovy" "gdscript" "java" "csharp"))))
(defun eemacs--triple-quote ()
  "Close the triple quote just begun; nil when none was."
  (let ((c last-command-event) (at (point)))
    (when (and (bound-and-true-p eemacs-beginner) electric-pair-mode (memq c '(?\" ?\')) (> at (+ (point-min) 2))
               (eq (char-before) c) (eq (char-before (- at 1)) c) (eq (char-before (- at 2)) c) (not (eq (char-before (- at 3)) c))
               (memq (char-after) '(nil ?\n ?\s ?\) ?, ?\] ?\}))
               (eemacs--triple-quoted-p)
               (not (nth 3 (save-excursion (syntax-ppss (- at 3))))))
      ;; (Python's own mode adds the last two where it finds the first)
      (save-excursion (insert (make-string (if (memq 'python-electric-pair-string-delimiter post-self-insert-hook) 1 3) c)))
      t)))
(advice-add 'electric-pair-post-self-insert-function :around
            (lambda (f &rest args)
              (when (and (not (eemacs--wrap-selection)) (not (eemacs--triple-quote)) (or (not (characterp last-command-event))
                             (memq (char-syntax last-command-event) '(?\( ?\) ?\" ?$))
                             (assq last-command-event electric-pair-pairs) (assq last-command-event electric-pair-text-pairs))
                         (not (eemacs--apostrophe-p)))
                (if (not (eemacs--parse-behind-p)) (apply f args)
                  ;; as the text was last parsed: near enough to pair a bracket
                  (let ((syntax-propertize--done most-positive-fixnum)) (apply f args)))))
            '((name . eemacs-quick)))
;; Backspace in a pair takes both of it, which `electric-pair-mode-map' finds out by
;; having the text parsed from its start (2.5 s at the end of a 280 MB log), before
;; anything else is asked.  Nothing closes where a line, a space or a word comes next.
(with-eval-after-load 'elec-pair
  (let* ((binding (cdr (assq ?\177 (cdr electric-pair-mode-map))))   ; (`lookup-key' would run the filter)
         (filter (and (eq (car-safe binding) 'menu-item) (plist-get (nthcdr 3 binding) :filter))))
    (when filter
      (define-key electric-pair-mode-map "\177"
                  `(menu-item "" ,(nth 2 binding)
                              :filter ,(lambda (cmd) (and (char-before) (char-after) (not (memq (char-after) '(?\n ?\s ?\t)))
                                                          (not (memq (char-syntax (char-after)) '(?w ?_)))
                                                          (funcall filter cmd))))))))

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

;; A shell's `fi', `done' and `esac' go under what they end as they are typed, not
;; only once the next line is begun; and back when the word goes on ("find")
(defun eemacs--shell-electric (_)
  (let ((line (buffer-substring-no-properties (pos-bol) (point))))
    (string-match-p "\\`[ \t]*\\(?:fi\\|done\\|esac\\|else\\|elif\\)\\(?:\\sw\\|\\s_\\)?\\'" line)))
(add-hook 'sh-base-mode-hook
          (lambda () (when (bound-and-true-p eemacs-beginner) (add-hook 'electric-indent-functions #'eemacs--shell-electric nil t))))

(provide 'eemacs-keys-typing)
;;; eemacs-keys-typing.el ends here
