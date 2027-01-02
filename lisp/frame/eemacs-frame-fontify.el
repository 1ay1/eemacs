;;; eemacs-frame-fontify.el --- colouring what is on screen without holding up a key  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar-local eemacs--fontify-cost nil
  "How long fontifying a few characters took the last two times here, in seconds.")
(defun eemacs--slow-to-parse-p ()
  "Does this buffer's parser need a good part of a frame for one more letter?  Twice in
a row: once is a busy machine."
  (or (and (bound-and-true-p treesit-primary-parser) (> (buffer-size) 200000))
      (assq (current-buffer) eemacs--parses)
      (eemacs--slow-to-colour-p)))
(defvar eemacs--parses nil "(BUFFER . PARSER)s at work on other threads.")
(defun eemacs--slow-to-colour-p ()
  (and (cdr eemacs--fontify-cost) (> (min (car eemacs--fontify-cost) (cdr eemacs--fontify-cost)) 0.004)))
(defvar eemacs--fontify-timer nil)

(defun eemacs--fontify-later-p (start end)
  "Whether what isn't fontified between START and END can wait.  In a big file
a parser may need longer than a frame for one more letter: a few characters
just typed show at once, and get their colours at the next pause."
  (and (eemacs--slow-to-colour-p)
       (let ((p (text-property-any start end 'fontified nil)))
         (and p (> p start)   ; a screen just scrolled to is done now
              (let ((q (or (text-property-not-all p end 'fontified nil) end)))
                (and (< (- q p) 1000) (or (>= q end) (not (text-property-any q end 'fontified nil)))))))))

(defvar eemacs--parse-timer nil)
(defvar eemacs--parses)
(defun eemacs--parsing-elsewhere-p ()
  "Is this buffer being parsed on another thread?  Started here when it is big:
the text shows at once, its colours a moment later, and nobody waits."
  (when-let* (((fboundp 'treesit-parse-in-background))
              (parser (bound-and-true-p treesit-primary-parser))
              ((> (buffer-size) (if (eq eemacs--parsed-once parser) 200000 60000)))
              ;; one that is done is taken; what was typed since starts the next
              ((progn (when (and (assq (current-buffer) eemacs--parses) (not (treesit-background-busy-p parser)))
                        (eemacs--parse-taken parser))
                      (ignore-errors (treesit-parse-in-background parser)))))
    (progn
      (unless (timerp eemacs--parse-timer)
        (setq eemacs--parse-timer (run-with-timer 0.008 0.008 #'eemacs--parse-poll)))
      (cl-pushnew (cons (current-buffer) parser) eemacs--parses :test #'equal)
      t)))

(defvar-local eemacs--parsed-once nil "The parser that has parsed this buffer whole.")
(defvar treesit-range-settings)
(defun eemacs--parse-taken (parser)
  (let ((changed (treesit-take-background parser)))
    ;; (what strings and comments were taken for by `eemacs--fontify-head', too)
    (unless eemacs--parsed-once (syntax-ppss-flush-cache (point-min)))
    (when changed   ; what to colour again
      ;; The languages in its comments and strings are looked for in a stretch when
      ;; that is coloured, too: looking in all of a file just opened, or changed from
      ;; end to end, held the keys for a third of a second.
      (let ((treesit-range-settings
             (if (> (apply #'+ (mapcar (lambda (r) (- (cdr r) (car r))) changed)) 100000)
                 (seq-remove (lambda (s) (and (not (functionp (car s))) (nth 2 s))) treesit-range-settings)
               treesit-range-settings)))
        (treesit--font-lock-mark-ranges-to-fontify changed))))
  ;; how to query it, which treesit.el would walk the whole tree to tell
  (when-let* (((eq (bound-and-true-p treesit--font-lock-fast-mode) 'unspecified))
              (shape (treesit-background-shape parser)))
    (setq treesit--font-lock-fast-mode (or (> (car shape) 100) (> (cdr shape) 4000))))
  (setq eemacs--parsed-once parser))

(defun eemacs--unless-parsing (f &rest args)
  "Idle work that would wait for this buffer's parser comes at the next pause."
  (unless (assq (window-buffer (selected-window)) eemacs--parses) (apply f args)))
(dolist (f '(show-paren-function eemacs--signature-update))
  (advice-add f :around #'eemacs--unless-parsing '((name . eemacs-parsing))))

(defun eemacs--parse-poll ()
  "Take the trees that are done."
  (let ((were (length eemacs--parses)))
    (setq eemacs--parses
          (seq-filter (lambda (p)
                        (when (buffer-live-p (car p))
                          (condition-case nil
                              (or (treesit-background-busy-p (cdr p))
                                  (with-current-buffer (car p) (eemacs--parse-taken (cdr p)) nil))
                            (error nil))))
                      eemacs--parses))
    ;; (the window was drawn again at each look, a hundred times a second, for as long as the parser took)
    (when (and (= were (length eemacs--parses)) (fboundp 'eemacs--nothing-to-show)) (eemacs--nothing-to-show)))
  (unless eemacs--parses
    (when (timerp eemacs--parse-timer) (cancel-timer eemacs--parse-timer))
    (setq eemacs--parse-timer nil)))

(defun eemacs--fontify-stretch (p end)
  "Colour what has no colours yet from P to END; how many characters that were."
  (let ((did 0))
    (save-excursion
      (save-restriction
        (widen)
        (with-demoted-errors "eemacs fontification: %S"
          (while (and p (< p end))
            (setq p (text-property-any p end 'fontified nil))
            (when p
              (setq did (+ did (- (or (text-property-not-all p end 'fontified nil) end) p)))
              (run-hook-with-args 'fontification-functions p)
              (let ((n (next-single-property-change p 'fontified nil end)))
                (setq p (if (and n (> n p)) n (1+ p)))))))))
    did))

(defvar treesit-defer-slow-parses) (defvar treesit--font-lock-fast-mode) (defvar treesit-font-lock-settings)
(defun eemacs--fontify-head (w)
  "Colour what window W shows of a file whose parser is still at work, when that is its
opening: parsed by itself that takes a few ms, and the first picture has its colours."
  (when-let* (((not eemacs--parsed-once))
              ((fboundp 'treesit-background-head))
              (head (treesit-background-head treesit-primary-parser))
              (start (window-start w))
              (end (eemacs--visible-lines-end start (+ 2 (window-body-height w))))
              ((<= end head))
              ((text-property-any start end 'fontified nil)))
    (let ((treesit-defer-slow-parses 'all) (fast (bound-and-true-p treesit--font-lock-fast-mode))
          ;; (what is open where the opening was cut is no mistake)
          (treesit-font-lock-settings (seq-remove (lambda (s) (eq (nth 2 s) 'error)) (bound-and-true-p treesit-font-lock-settings))))
      (eemacs--fontify-stretch start end)
      (when (eq fast 'unspecified) (setq treesit--font-lock-fast-mode fast)))))   ; (to be told of all of it)

(defun eemacs--fontify-window (w &optional now)
  "Run `fontification-functions' on window W's unfontified visible text,
as Emacs's redisplay does (jit-lock fontifies on demand).  When all of it
is fontified this is one property scan.  Unless NOW, slow work for a few
characters waits for a pause (`eemacs--fontify-later-p')."
  (with-current-buffer (window-buffer w)
    (when fontification-functions
     (cond
      ((eemacs--parsing-elsewhere-p) (eemacs--fontify-head w))
      ((and (not now)
              (eemacs--fontify-later-p (window-start w)
                                       (eemacs--visible-lines-end (window-start w) (+ 2 (window-body-height w)))))
       (when (timerp eemacs--fontify-timer) (cancel-timer eemacs--fontify-timer))
       (setq eemacs--fontify-timer
             (run-with-idle-timer 0.08 nil (lambda () (when (window-live-p w) (eemacs--fontify-window w t))))))
      (t
       (let* ((start (window-start w)) (t0 (float-time))
              (did (eemacs--fontify-stretch start (eemacs--visible-lines-end start (+ 2 (window-body-height w))))))
         (when (< 0 did 1000)
           (setq eemacs--fontify-cost (cons (- (float-time) t0) (car eemacs--fontify-cost))))))))))

;; a change among lines that have no colours yet takes none from them: a hundred
;; thousand replacements marked as many lines uncoloured that were, each in 2 µs
(defvar jit-lock-mode) (defvar jit-lock-context-unfontify-pos)
(defun eemacs--uncolour-p (start end _len)
  "Has the text changed between START and END, or its lines, colours to lose?"
  (save-excursion
    ;; (of a line of a million characters, what is near)
    (let ((b (progn (goto-char start) (max (- start 2000) (pos-bol)))) (e (progn (goto-char end) (min (point-max) (+ end 2000) (1+ (pos-eol))))))
      (or (not jit-lock-mode) (text-property-not-all b e 'fontified nil)
          (progn (when jit-lock-context-unfontify-pos (setq jit-lock-context-unfontify-pos (min jit-lock-context-unfontify-pos b)))
                 nil)))))
(advice-add 'jit-lock-after-change :before-while #'eemacs--uncolour-p '((name . eemacs)))

(defun eemacs--fontify-lines (buffer starts)
  "Colour the lines of BUFFER that begin at STARTS now: the lines pinned over a
window's text (sticky scroll) are drawn though they aren't on screen.  Nil
when that must wait (its parser is at work on another thread), so it is asked
again."
  (with-current-buffer buffer
    (cond ((not fontification-functions) t)
          ((assq buffer eemacs--parses) nil)
          (t (save-excursion
               (save-restriction
                 (widen)
                 (dolist (b starts)
                   (when (<= (point-min) b (point-max))
                     (goto-char b)
                     (let ((e (line-end-position)))
                       (when (and (< b e) (text-property-any b e 'fontified nil))
                         (with-demoted-errors "eemacs fontification: %S"
                           (run-hook-with-args 'fontification-functions b))))))))
             t))))

(provide 'eemacs-frame-fontify)
;;; eemacs-frame-fontify.el ends here
