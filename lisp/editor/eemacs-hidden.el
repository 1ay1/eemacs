;;; eemacs-hidden.el --- characters that aren't what they look like  -*- lexical-binding: t -*-

;;; ── Characters that aren't what they look like ───────────────────────────
;;;
;;; A space of no width pasted from a web page breaks a program and can't be
;;; seen; the ones that turn text around make code read as what it isn't (the
;;; "Trojan Source" attack); a Cyrillic a in a name is another name.  Each is
;;; drawn as its number, or marked, where the frame asks what a window shows
;;; that isn't its text (eemacs-frame-display.el): only what is on screen is
;;; looked at, and the text itself is never touched.

(require 'cl-lib)
(require 'seq)

(defcustom eemacs-show-hidden t
  "Draw characters that can't be seen, or look like another, so they can be told."
  :type 'boolean :group 'eemacs)
(defface eemacs-hidden-char '((t :inherit warning :inverse-video t)) "A character that can't be seen, drawn as its number." :group 'eemacs)
(defface eemacs-hidden-look '((t :inherit warning :underline t)) "A character that looks like another one." :group 'eemacs)

(defconst eemacs--hidden-names
  '((#xa0 . "no-break space: looks like a space, and isn't one to a program") (#x202f . "narrow no-break space: looks like a space, and isn't one to a program")
    (#xad . "soft hyphen: seen only where a line is broken") (#x200b . "zero width space") (#x200c . "zero width non-joiner") (#x200d . "zero width joiner")
    (#x200e . "left-to-right mark") (#x200f . "right-to-left mark") (#x2060 . "word joiner: takes no room") (#xfeff . "byte order mark, or a space of no width")
    (#x202a . "turns the text after it left to right") (#x202b . "turns the text after it right to left") (#x202c . "ends a turn of direction")
    (#x202d . "writes the text after it left to right, whatever it is") (#x202e . "writes the text after it right to left: it isn't in the order you see")
    (#x2066 . "turns the text after it left to right, apart from the rest") (#x2067 . "turns the text after it right to left, apart from the rest")
    (#x2068 . "sets the text after it apart, in its own direction") (#x2069 . "ends text set apart") (#x37e . "Greek question mark: looks like ;"))
  "What is said of each.")
(defconst eemacs--hidden-alike "аеорсухіјѕԁһԛԝАВЕКМНОРСТХІЈЅοΑΒΕΖΗΙΚΜΝΟΡΤΥΧ" "Cyrillic and Greek letters that look like Latin ones.")
(defconst eemacs--hidden-none "\u00ad\u200b-\u200f\u202a-\u202e\u2060-\u2069\ufeff\U000e0000-\U000e007f" "Those nothing is drawn for.")
(defconst eemacs--hidden-control "\0-\b\v\f\x0e-\x1f\x7f")
(defconst eemacs--hidden-re (concat "[" eemacs--hidden-none eemacs--hidden-control "\u00a0\u202f\u037e" eemacs--hidden-alike "]"))

(defun eemacs--hidden-kind (pos)
  "What is the matter with the character at POS: `none' (nothing is drawn for
it), `control', `look' (it looks like another), or nil."
  (let ((c (char-after pos)) (before (or (char-before pos) ?\s)) (code (derived-mode-p 'prog-mode 'conf-mode)))
    (cond ((null c) nil)
          ((or (< c 32) (= c 127)) (and (not (memq c '(?\t ?\n ?\r))) 'control))
          ((not (bound-and-true-p eemacs-beginner)) nil)   ; (GNU's own ways are Emacs Mode's)
          ;; a joiner belongs in an emoji, and in the scripts that join their letters
          ((memq c '(#x200c #x200d)) (and (< before #x300) 'none))
          ;; (and the marks of direction in a language written from the right)
          ((memq c '(#x200e #x200f)) (and code 'none))
          ((<= #xe0000 c #xe007f) (and (not (or (= before #x1f3f4) (<= #xe0000 before #xe007f))) 'none))
          ((memq c '(#xa0 #x202f)) (and code 'look))
          ((= c #x37e) (and code 'look))
          ((seq-position eemacs--hidden-alike c)
           (and code
                (save-excursion
                  (goto-char pos)
                  (string-match-p "[A-Za-z]" (buffer-substring-no-properties (progn (skip-chars-backward "[:alnum:]_" (max (point-min) (- pos 80))) (point))
                                                                             (progn (goto-char pos) (skip-chars-forward "[:alnum:]_" (min (point-max) (+ pos 80))) (point)))))
                'look))
          (t 'none))))

(defun eemacs--hidden-shown (start end)
  "What the window draws between START and END for such characters: (BEG END TEXT FACE)s."
  (when (and eemacs-show-hidden (or buffer-file-name (derived-mode-p 'prog-mode 'text-mode)) (not (derived-mode-p 'hexl-mode)))
    (let (out (case-fold-search nil) (end (min end (+ start 200000))))
      (save-excursion
        (goto-char start)
        (while (re-search-forward eemacs--hidden-re end t)
          (let* ((p (1- (point))) (c (char-after p)) (kind (eemacs--hidden-kind p)))
            (when (and kind (not (get-char-property p 'display)) (not (invisible-p p)))
              (push (pcase kind
                      ('control (list p (1+ p) (string ?^ (logxor c 64)) 'escape-glyph))
                      ('look (list p (1+ p) (string (if (memq c '(#xa0 #x202f)) ?\s c)) 'eemacs-hidden-look))
                      (_ (let ((n 1))   ; a run of one is said once
                           (while (and (< (point) end) (eq (char-after) c)) (forward-char 1) (setq n (1+ n)))
                           (list p (point) (format (if (> n 1) "U+%04X×%d" "U+%04X") c n) 'eemacs-hidden-char))))
                    out)))))
      out)))

(defun eemacs--hidden-say (&rest _)
  "What the character at point is, when it isn't what it looks like (for eldoc and the hover card)."
  (when (and eemacs-show-hidden (bound-and-true-p eemacs-beginner))
    (pcase (eemacs--hidden-kind (point))
      ((and kind (or 'none 'look))
       (let* ((c (char-after)) (name (get-char-code-property c 'name)))
         (format "U+%04X, %s.%s" c
                 (or (cdr (assq c eemacs--hidden-names)) (concat (downcase (or name "a character that isn't drawn")) (if (eq kind 'look) ": looks like a Latin letter, and isn't one" "")))
                 (if (seq-position eemacs--hidden-alike c) "" "  Remove Hidden Characters takes such ones out")))))))
(add-hook 'eldoc-documentation-functions #'eemacs--hidden-say -50)

(defun eemacs-remove-hidden ()
  "Take the characters that can't be seen out of the selection, or the file; a
no-break space in code becomes a space."
  (interactive "*")
  (let ((beg (if (use-region-p) (region-beginning) (point-min))) (end (copy-marker (if (use-region-p) (region-end) (point-max)))) (n 0) (case-fold-search nil))
    (save-excursion
      (goto-char beg)
      (while (re-search-forward (concat "[" eemacs--hidden-none "\u00a0\u202f\u037e]") end t)
        (let ((kind (eemacs--hidden-kind (1- (point)))))
          (when kind
            (setq n (1+ n))
            (let ((c (char-before))) (delete-char -1) (when (eq kind 'look) (insert (if (= c #x37e) ?\; ?\s))))))))
    (set-marker end nil)
    (message (pcase n (0 "There are no hidden characters here") (1 "1 hidden character taken out") (_ "%d hidden characters taken out")) n)))

(provide 'eemacs-hidden)
;;; eemacs-hidden.el ends here
