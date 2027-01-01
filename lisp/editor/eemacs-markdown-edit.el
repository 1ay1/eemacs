;;; eemacs-markdown-edit.el --- writing Markdown: lists, tables, marks, links  -*- lexical-binding: t -*-

;; What the keys do in a Markdown file.  Each acts only where it has something to
;; do (`eemacs--md-key's filters): elsewhere, and in code, the key is what it is
;; in every other file.  What is code and what is a heading eemacs-markdown.el says.

(require 'cl-lib)
(require 'seq)

(defvar eemacs-beginner) (defvar eemacs-zed-ctrl) (defvar eemacs-command-titles) (defvar eemacs-mc--each) (defvar eemacs--fold-column)
(defvar eemacs--project-replaced) (defvar eemacs--files-changed) (defvar xref-show-xrefs-function)

(defvar-local eemacs--md-on nil "Non-nil in a buffer of Markdown.")

(defun eemacs--md-prose-p (&optional pos)
  "Is POS (point) in a Markdown file's prose: not in code, front matter or maths?"
  (and eemacs--md-on (not buffer-read-only) (not (eemacs--md-block-at (or pos (point))))))

;;; ── Lists ───────────────────────────────────────────────────────────────

(defconst eemacs--md-item-re
  (concat "\\([ \t]*\\(?:>[ \t]?\\)*[ \t]*\\)\\([-*+]\\|\\([0-9]\\{1,9\\}\\)\\([.)]\\)\\)\\([ \t]+\\)"
          "\\(\\[[ xX]\\]\\(?:[ \t]+\\|$\\)\\)?")
  "A list item's line: what is before its marker, the marker, its number, the mark after that, spaces, a task's box.")

(cl-defstruct (eemacs--md-item (:constructor eemacs--md-item-make) (:copier nil))
  bol before marker number delim text box col inner quotes)

(defun eemacs--md-quotes (s) (cl-count ?> s))

(defun eemacs--md-item ()
  "The list item that starts on this line, or nil."
  (save-excursion
    (forward-line 0)
    (save-match-data
      (when (and (looking-at eemacs--md-item-re)
                 (not (save-match-data (looking-at "[ \t>]*\\([-*]\\)\\(?:[ \t]*\\1\\)\\{2,\\}[ \t]*$")))   ; a line across
                 (not (eemacs--md-block-at (point))))
        (let* ((before (match-string-no-properties 1)) (marker (match-string-no-properties 2)) (col (string-width before))
               (gap (length (match-string 5))))
          (eemacs--md-item-make
           :bol (point) :before before :marker marker :number (and (match-beginning 3) (string-to-number (match-string 3)))
           :delim (match-string-no-properties 4) :text (match-end 0) :box (match-string-no-properties 6)
           :col col :inner (+ col (length marker) (if (> gap 4) 1 gap)) :quotes (eemacs--md-quotes before)))))))

(defun eemacs--md-indentation ()
  "How far in this line's text starts, `>'s counted."
  (save-excursion (forward-line 0) (string-width (buffer-substring-no-properties (point) (progn (skip-chars-forward " \t>") (point))))))
(defun eemacs--md-blank-p () (save-excursion (forward-line 0) (looking-at-p "[ \t>]*$")))

(defun eemacs--md-item-end (item)
  "Where ITEM ends with all that is under it: the start of the line after."
  (save-excursion
    (goto-char (eemacs--md-item-bol item))
    (forward-line 1)
    (let ((end (point)))
      (while (and (not (eobp)) (or (eemacs--md-blank-p) (> (eemacs--md-indentation) (eemacs--md-item-col item))))
        (let ((blank (eemacs--md-blank-p))) (forward-line 1) (unless blank (setq end (point)))))
      end)))

(defun eemacs--md-above (item test)
  "The nearest item above ITEM, in the same list or one it is in, that TEST likes."
  (save-excursion
    (goto-char (eemacs--md-item-bol item))
    (let (found stop)
      (while (and (not found) (not stop) (zerop (forward-line -1)))
        (let ((i (eemacs--md-item)))
          (cond (i (cond ((/= (eemacs--md-item-quotes i) (eemacs--md-item-quotes item)) (setq stop t))
                         ((funcall test i) (setq found i))))
                ((eemacs--md-blank-p))
                ;; (a line of text no further in than the list ends it)
                ((and (<= (eemacs--md-indentation) (* 2 (eemacs--md-item-quotes item))) (not (eemacs--md-block-at (point)))) (setq stop t)))))
      found)))

(defun eemacs--md-alike-p (a b)
  "Are items A and B of one kind: both numbered the same way, or both with the same mark?"
  (if (eemacs--md-item-number a) (equal (eemacs--md-item-delim a) (eemacs--md-item-delim b))
    (equal (eemacs--md-item-marker a) (eemacs--md-item-marker b))))

(defun eemacs--md-siblings (item)
  "The items of ITEM's own list, in order."
  (let* ((col (eemacs--md-item-col item)) (out (list item)) (stop nil)
         (look (lambda ()
                 (let ((i (eemacs--md-item)))
                   (cond (i (cond ((/= (eemacs--md-item-quotes i) (eemacs--md-item-quotes item)) (setq stop t))
                                  ((< (eemacs--md-item-col i) col) (setq stop t))
                                  ((> (eemacs--md-item-col i) col))
                                  ((eemacs--md-alike-p i item) (push i out))
                                  (t (setq stop t))))
                         ((eemacs--md-blank-p))
                         ((<= (eemacs--md-indentation) col) (setq stop t)))))))
    (save-excursion
      (goto-char (eemacs--md-item-bol item))
      (while (and (not stop) (zerop (forward-line -1))) (funcall look))
      (setq out (nreverse out) stop nil)   ; the ones above came nearest first
      (goto-char (eemacs--md-item-bol item))
      (while (and (not stop) (zerop (forward-line 1)) (not (eobp))) (funcall look))
      (nreverse out))))

(defun eemacs--md-numbering (item)
  "How ITEM's list counts: (FIRST . SAME), SAME when every number is the same one; nil if it doesn't."
  (when (and item (eemacs--md-item-number item))
    (let ((ns (mapcar #'eemacs--md-item-number (eemacs--md-siblings item))))
      (cons (car ns) (and (cdr ns) (= (car ns) (cadr ns)))))))

(defun eemacs--md-shift (beg end n)
  "Move the text of the lines BEG..END N columns in (out if negative), after any `>'."
  (save-excursion
    (let ((end (copy-marker end)))
      (goto-char beg)
      (while (< (point) end)
        (unless (looking-at-p "[ \t]*$")
          (when (looking-at "\\(?:[ \t]*>[ \t]?\\)+") (goto-char (match-end 0)))
          (if (> n 0) (insert (make-string n ?\s))
            (let ((from (point)) (left (- n)))
              (while (and (> left 0) (memq (char-after) '(?\s ?\t)))
                (setq left (- left (if (eq (char-after) ?\t) tab-width 1))) (forward-char 1))
              (delete-region from (point))
              (when (< left 0) (insert (make-string (- left) ?\s))))))
        (forward-line 1))
      (set-marker end nil))))

(defun eemacs--md-set-marker (item marker)
  "Give ITEM another MARKER; what is under it stays under its text."
  (unless (equal marker (eemacs--md-item-marker item))
    (let* ((at (+ (eemacs--md-item-bol item) (length (eemacs--md-item-before item)))) (old (length (eemacs--md-item-marker item)))
           (wider (- (length marker) old)) (end (copy-marker (eemacs--md-item-end item))))
      ;; (put in before the old one goes: a cursor in the text after it isn't moved)
      (save-excursion
        (goto-char at) (insert marker) (delete-char old)
        (forward-line 1)
        (when (and (/= wider 0) (< (point) end)) (eemacs--md-shift (point) end wider)))
      (set-marker end nil))))

(defun eemacs--md-renumber (item &optional counts)
  "Number ITEM's list in order, from COUNTS (`eemacs--md-numbering's) or its own first number."
  (when-let* (((and item (eemacs--md-item-number item))) (counts (or counts (eemacs--md-numbering item))))
    (let ((n (car counts)) (at (mapcar (lambda (i) (copy-marker (eemacs--md-item-bol i))) (eemacs--md-siblings item))))
      (save-excursion
        (dolist (m at)
          (goto-char m)
          (when-let* ((i (eemacs--md-item)))
            (unless (eql n (eemacs--md-item-number i)) (eemacs--md-set-marker i (format "%d%s" n (eemacs--md-item-delim i)))))
          (unless (cdr counts) (setq n (1+ n)))
          (set-marker m nil))))))

(defun eemacs--md-item-at (pos) (save-excursion (goto-char pos) (eemacs--md-item)))

;;; Tab and Shift+Tab on an item

(defun eemacs--md-item-move (item in)
  "Put ITEM, with what is under it, under the item above it (IN), or beside the one it is under.
Nil if there is none.  It takes the kind of marker of the list it comes to."
  (let* ((col (eemacs--md-item-col item)) (child nil)
         (host (eemacs--md-above item (lambda (i) (let ((c (eemacs--md-item-col i)))
                                                   (when (and in (> c col)) (when (or (null child) (<= c (eemacs--md-item-col child))) (setq child i)))
                                                   (if in (<= c col) (< c col))))))
         (host (and host (or (not in) (= (eemacs--md-item-col host) col)) host))
         (base (* 2 (eemacs--md-item-quotes item)))
         (to (cond ((and in host) (if child (eemacs--md-item-col child) (eemacs--md-item-inner host)))
                   (in nil) (host (eemacs--md-item-col host)) ((> col base) base)))
         (model (if in child host)) (was (eemacs--md-numbering item)) (counts (eemacs--md-numbering model)))
    (when to
      (let* ((bol (copy-marker (eemacs--md-item-bol item))) (end (copy-marker (eemacs--md-item-end item))) (here (copy-marker (point) t))
             (after (copy-marker end)))
        (eemacs--md-shift bol end (- to col))
        (let ((now (eemacs--md-item-at bol)))
          (cond ((and model (not (eemacs--md-alike-p now model)))
                 (eemacs--md-set-marker now (if (eemacs--md-item-number model) (concat "1" (eemacs--md-item-delim model)) (eemacs--md-item-marker model))))
                ((and in (not model) (eemacs--md-item-number now)) (eemacs--md-set-marker now (concat "1" (eemacs--md-item-delim now))))))
        (eemacs--md-renumber (eemacs--md-item-at bol) counts)
        ;; the list it left closes up
        (when was
          (if in (eemacs--md-renumber (eemacs--md-item-at (eemacs--md-item-bol host)) was)
            (when-let* ((left (eemacs--md-item-at after)) ((= (eemacs--md-item-col left) col))) (eemacs--md-renumber left (cons 1 (cdr was))))))
        (goto-char here)
        (dolist (m (list bol end here after)) (set-marker m nil))
        t))))

(defun eemacs--md-items-move (in)
  "Move the item at point, or those selected, in or out."
  (if (not (use-region-p)) (let ((i (eemacs--md-item))) (and i (eemacs--md-item-move i in)))
    (let* ((a (copy-marker (region-beginning))) (z (copy-marker (region-end))) (did nil) tops)
      ;; those not under another one that is selected too: they bring what is theirs
      (save-excursion
        (goto-char a) (forward-line 0)
        (while (and (< (point) z) (not (eobp)))
          (let ((i (eemacs--md-item)))
            (if (not i) (forward-line 1)
              (push (copy-marker (point)) tops)
              (goto-char (max (eemacs--md-item-end i) (progn (forward-line 1) (point))))))))
      (save-excursion
        (dolist (m (nreverse tops))
          (when-let* ((i (eemacs--md-item-at m))) (goto-char m) (when (eemacs--md-item-move i in) (setq did t)))))
      (setq deactivate-mark nil)
      did)))

;;; Enter

(defconst eemacs--md-quote-re "[ \t]*\\(?:>[ \t]?\\)+" "What a line of a quote starts with.")

(defun eemacs--md-enter-item (item)
  "Enter in ITEM's line: another item, or out of the list from an empty one."
  (let ((counts (eemacs--md-numbering item)) (before (eemacs--md-item-before item)))
    (if (save-excursion (goto-char (eemacs--md-item-text item)) (looking-at-p "[ \t]*$"))
        (unless (and (> (eemacs--md-item-col item) (* 2 (eemacs--md-item-quotes item))) (eemacs--md-item-move item nil))
          (delete-region (+ (eemacs--md-item-bol item) (length before)) (line-end-position))
          (end-of-line))
      (let ((mark (if (eemacs--md-item-number item)
                      (format "%d%s" (+ (eemacs--md-item-number item) (if (cdr counts) 0 1)) (eemacs--md-item-delim item))
                    (eemacs--md-item-marker item)))
            (gap (make-string (max 1 (- (eemacs--md-item-inner item) (eemacs--md-item-col item) (length (eemacs--md-item-marker item)))) ?\s)))
        (delete-horizontal-space)
        (insert "\n" before mark gap (if (eemacs--md-item-box item) "[ ] " ""))
        (eemacs--md-renumber (eemacs--md-item) counts)))))

(defun eemacs--md-enter-does ()
  "What Enter goes on with here: `table', an item, `quote', or nil."
  (when (and (eemacs--md-prose-p) (not (use-region-p)))
    (let ((item (eemacs--md-item)))
      (cond ((and (not (bolp)) (eemacs--md-table-p)) 'table)
            (item (and (>= (point) (eemacs--md-item-text item)) item))
            ((save-excursion (forward-line 0) (looking-at eemacs--md-quote-re)) (and (>= (point) (match-end 0)) 'quote))))))

(defun eemacs-markdown-enter ()
  "A new line that goes on with the list, the quote or the table the cursor is in."
  (interactive "*")
  (pcase (eemacs--md-enter-does)
    ('nil (call-interactively #'newline))
    ('table (eemacs--md-table-enter))
    ('quote
     (let* ((pre (save-excursion (forward-line 0) (looking-at eemacs--md-quote-re) (match-string-no-properties 0)))
            (from (+ (line-beginning-position) (length pre))))
       (if (not (save-excursion (goto-char from) (looking-at-p "[ \t]*$")))
           (progn (delete-horizontal-space) (insert "\n" (string-trim-right pre) " "))
         ;; an empty line of it: out of the innermost quote
         (delete-region (line-beginning-position) (line-end-position))
         (insert (replace-regexp-in-string ">[ \t]*\\'" "" pre)))))
    (item (eemacs--md-enter-item item))))
(put 'eemacs-markdown-enter 'delete-selection t)

;;; Tab

(defun eemacs--md-tab-does ()
  "What Tab works on here: `table', `list' or nil."
  (and (eemacs--md-prose-p (if (use-region-p) (region-beginning) (point)))
       (cond ((and (not (use-region-p)) (eemacs--md-table-p)) 'table)
             ((save-excursion (when (use-region-p) (goto-char (region-beginning))) (eemacs--md-item)) 'list))))

(defun eemacs-markdown-tab ()
  "The next cell of a table; a list's item goes under the one above it."
  (interactive "*")
  (pcase (eemacs--md-tab-does)
    ('table (eemacs--md-table-step 1))
    ('list (unless (eemacs--md-items-move t) (message "There is no item above to put this one under")))
    (_ (call-interactively (if eemacs-beginner #'eemacs-tab #'indent-for-tab-command)))))

(defun eemacs-markdown-backtab ()
  "The cell before; a list's item comes out from under the one it is in."
  (interactive "*")
  (pcase (eemacs--md-tab-does)
    ('table (eemacs--md-table-step -1))
    ('list (eemacs--md-items-move nil))
    (_ (call-interactively #'eemacs-backtab))))

;;; Lines moved, deleted, pasted: the list they were in counts again

(defconst eemacs--md-line-commands
  '(eemacs-move-line-up eemacs-move-line-down eemacs-delete-line eemacs-cut eemacs-paste eemacs-duplicate-line-down
    eemacs-duplicate-line-up kill-region kill-whole-line yank delete-backward-char backward-delete-char-untabify delete-forward-char delete-char)
  "Commands that may leave a numbered list out of order.")
(defvar-local eemacs--md-counted nil "(TICK NUMBERING COLUMN) before the command.")

(defun eemacs--md-count-before ()
  (setq eemacs--md-counted nil)
  (when (and (memq this-command eemacs--md-line-commands) (eemacs--md-prose-p))
    ;; (a letter erased isn't a line)
    (when (or (use-region-p) (not (memq this-command '(delete-backward-char backward-delete-char-untabify delete-forward-char delete-char))))
      (when-let* ((item (eemacs--md-item-at (if (use-region-p) (region-beginning) (point)))) (n (eemacs--md-numbering item)))
        (setq eemacs--md-counted (list (buffer-chars-modified-tick) n (eemacs--md-item-col item)))))))

(defun eemacs--md-count-after ()
  (when-let* ((was eemacs--md-counted))
    (setq eemacs--md-counted nil)
    (condition-case nil   ; (an error would take the hook off for good)
        (unless (eql (car was) (buffer-chars-modified-tick))
          (let ((deactivate-mark nil))
            (dolist (d '(0 1 -1))
              (when-let* ((item (save-excursion (when (use-region-p) (goto-char (region-beginning))) (and (zerop (forward-line d)) (eemacs--md-item))))
                          ((eemacs--md-item-number item)))
                (eemacs--md-renumber
                 item (if (= (eemacs--md-item-col item) (nth 2 was)) (nth 1 was)
                        (cons (apply #'min (mapcar #'eemacs--md-item-number (eemacs--md-siblings item))) (cdr (nth 1 was)))))))))
      (error nil))))

;;; ── Tables ──────────────────────────────────────────────────────────────

(defconst eemacs--md-rule-re "[ \t>]*|?[ \t]*:?-+:?[ \t]*\\(?:|[ \t]*:?-+:?[ \t]*\\)*|?[ \t]*$" "The line under a table's head.")

(defun eemacs--md-rule-line-p ()
  (save-excursion (forward-line 0) (and (looking-at-p eemacs--md-rule-re) (search-forward "|" (line-end-position) t) t)))
(defun eemacs--md-pipe-line-p ()
  (save-excursion (forward-line 0) (and (not (eemacs--md-blank-p)) (search-forward "|" (line-end-position) t) t)))

(defun eemacs--md-table-p ()
  "The table point is in: (BEG . END), END the end of its last line; or nil."
  (save-match-data
    (when (eemacs--md-pipe-line-p)
      (save-excursion
        (forward-line 0)
        (let ((here (point)) beg)
          (while (and (not (bobp)) (save-excursion (forward-line -1) (eemacs--md-pipe-line-p))) (forward-line -1))
          ;; the head is the line over the first rule
          (while (and (not beg) (<= (point) here) (not (eobp)))
            (if (save-excursion (and (zerop (forward-line 1)) (eemacs--md-rule-line-p))) (setq beg (point)) (forward-line 1)))
          (when (and beg (not (eemacs--md-block-at beg)))
            (goto-char beg)
            (while (save-excursion (and (zerop (forward-line 1)) (not (eobp)) (eemacs--md-pipe-line-p))) (forward-line 1))
            (cons beg (line-end-position))))))))

(defun eemacs--md-cells ()
  "This line's cells: (BEG END) of what is between its lines, each.
A | after a \\ or in `code' is a letter like another."
  (save-excursion
    (forward-line 0)
    (skip-chars-forward " \t>")
    (when (eq (char-after) ?|) (forward-char 1))
    (let ((from (point)) (eol (line-end-position)) out)
      (while (< (point) eol)
        (pcase (char-after)
          (?\\ (forward-char (min 2 (- eol (point)))))
          (?` (let ((n (skip-chars-forward "`")) (at (point)) shut)
                (while (and (not shut) (re-search-forward "`+" eol t)) (setq shut (= n (- (match-end 0) (match-beginning 0)))))
                (unless shut (goto-char at))))
          (?| (push (list from (point)) out) (forward-char 1) (setq from (point)))
          (_ (forward-char 1))))
      (unless (string-blank-p (buffer-substring-no-properties from eol)) (push (list from eol) out))
      (nreverse out))))

(defun eemacs--md-table-read (tb)
  "Table TB's rows, lists of the text in their cells; the second is its rule."
  (save-excursion
    (goto-char (car tb))
    (let (rows)
      (while (progn (push (mapcar (lambda (c) (string-trim (apply #'buffer-substring-no-properties c))) (eemacs--md-cells)) rows)
                    (and (zerop (forward-line 1)) (< (point) (cdr tb)))))
      (nreverse rows))))

(defun eemacs--md-table-where (tb)
  "Where point is in TB: (ROW COLUMN . LETTERS into the cell's text)."
  (let ((row (count-lines (car tb) (line-beginning-position))) (col 0) (cells (eemacs--md-cells)) (p (point)))
    (while (and (cdr cells) (> p (cadr (car cells)))) (setq cells (cdr cells) col (1+ col)))
    (cons row (cons col (if (null cells) 0
                          (max 0 (- p (save-excursion (goto-char (caar cells)) (skip-chars-forward " \t" (cadr (car cells))) (point)))))))))

(defun eemacs--md-table-align-of (cell)
  (let ((l (string-prefix-p ":" cell)) (r (string-suffix-p ":" cell))) (cond ((and l r) 'center) (r 'right) (l 'left))))

(defun eemacs--md-table-text (rows pre)
  "ROWS as a table's text, its columns lined up, PRE before every line."
  (let* ((n (apply #'max 1 (mapcar #'length rows)))
         (rows (mapcar (lambda (r) (append r (make-list (- n (length r)) ""))) rows))
         (how (mapcar #'eemacs--md-table-align-of (nth 1 rows)))
         (wide (mapcar (lambda (c) (apply #'max 3 (cl-loop for r in rows for i from 0 unless (= i 1) collect (string-width (nth c r))))) (number-sequence 0 (1- n))))
         (i -1))
    (mapconcat
     (lambda (r)
       (setq i (1+ i))
       (concat pre "| "
               (mapconcat #'identity
                          (cl-mapcar (lambda (s w a)
                                       (if (= i 1) (concat (if (memq a '(left center)) ":" "-") (make-string (- w 2) ?-) (if (memq a '(right center)) ":" "-"))
                                         (let* ((room (- w (string-width s))) (left (pcase a ('right room) ('center (/ room 2)) (_ 0))))
                                           (concat (make-string left ?\s) s (make-string (- room left) ?\s)))))
                                     r wide how)
                          " | ")
               " |"))
     rows "\n")))

(defun eemacs--md-table-goto (tb row col &optional letters)
  "Go LETTERS into the text of the cell at ROW and COL of the table at TB."
  (goto-char (car tb))
  (forward-line row)
  (when-let* ((cells (eemacs--md-cells)) (c (nth (min col (1- (length cells))) cells)))
    (let ((end (save-excursion (goto-char (cadr c)) (skip-chars-backward " \t" (car c)) (point))))
      (goto-char (car c))
      (skip-chars-forward " \t" (cadr c))
      (if (> (point) end) (goto-char (min (cadr c) (1+ (car c))))   ; an empty one
        (goto-char (min end (+ (point) (or letters 0))))))))

(defun eemacs--md-table-put (tb rows &optional row col letters)
  "Table TB is ROWS now, the cursor in the cell at ROW and COL."
  (let* ((pre (save-excursion (goto-char (car tb)) (buffer-substring-no-properties (point) (progn (skip-chars-forward " \t>") (point)))))
         (text (eemacs--md-table-text rows pre)))
    (unless (equal text (buffer-substring-no-properties (car tb) (cdr tb)))
      (save-excursion (goto-char (car tb)) (delete-region (car tb) (cdr tb)) (insert text)))
    (when row (eemacs--md-table-goto tb row col letters))))

(defun eemacs--md-table-edit (f)
  "Line up the table at point after F, given its rows, the row and the column of the cursor.
F gives (ROWS ROW COLUMN [LETTERS])."
  (let ((tb (and eemacs--md-on (eemacs--md-table-p))))
    (if (not tb) (message "Put the cursor in a table first")
      (pcase-let ((`(,row ,col . ,letters) (eemacs--md-table-where tb)))
        (apply #'eemacs--md-table-put tb (funcall f (eemacs--md-table-read tb) row col letters))))))

(defun eemacs--md-table-wide (rows) (apply #'max 1 (mapcar #'length rows)))
(defun eemacs--md-table-add (rows at)
  "ROWS with an empty one before the one at AT."
  (append (seq-take rows at) (list (make-list (eemacs--md-table-wide rows) "")) (seq-drop rows at)))

(defun eemacs--md-table-step (n)
  "To the next cell (N 1) or the one before (-1); after the last, a new row."
  (eemacs--md-table-edit
   (lambda (rows row col _)
     (let ((wide (eemacs--md-table-wide rows)) (col (+ col n)))
       (cond ((= row 1) (setq col (if (> n 0) 0 (1- wide)) row (+ row n)))   ; the rule has no cells
             ((>= col wide) (setq col 0 row (+ row (if (= row 0) 2 1))))
             ((< col 0) (if (= row 0) (setq col 0) (setq col (1- wide) row (- row (if (= row 2) 2 1))))))
       (list (if (>= row (length rows)) (eemacs--md-table-add rows (length rows)) rows) row col)))))

(defun eemacs--md-table-enter ()
  "A row under this one; an empty last row goes, and the cursor leaves the table."
  (let* ((tb (eemacs--md-table-p)) (rows (eemacs--md-table-read tb)) (row (car (eemacs--md-table-where tb))))
    (if (and (> row 1) (= row (1- (length rows))) (cl-every #'string-empty-p (nth row rows)))
        (progn (delete-region (line-beginning-position) (line-end-position))
               (when (and (eobp) (not (bolp))) (insert "\n")))
      (eemacs--md-table-edit (lambda (rows row _col _)
                               (let ((at (max 2 (1+ row)))) (list (eemacs--md-table-add rows at) at 0)))))))

(defun eemacs-markdown-table-add-row ()
  "Add a row to the table, under the cursor's."
  (interactive "*")
  (eemacs--md-table-edit (lambda (rows row col _) (let ((at (max 2 (1+ row)))) (list (eemacs--md-table-add rows at) at col)))))
(defun eemacs-markdown-table-delete-row ()
  "Delete the table's row the cursor is in."
  (interactive "*")
  (eemacs--md-table-edit (lambda (rows row col letters)
                           (if (< row 2) (progn (message "A table keeps its first row: it is its head") (list rows row col letters))
                             (let ((rows (append (seq-take rows row) (seq-drop rows (1+ row)))))
                               (list rows (let ((r (min row (1- (length rows))))) (if (= r 1) 0 r)) col))))))
(defun eemacs-markdown-table-add-column ()
  "Add a column to the table, after the cursor's."
  (interactive "*")
  (eemacs--md-table-edit (lambda (rows row col _)
                           (let ((wide (eemacs--md-table-wide rows)) (i -1))
                             (list (mapcar (lambda (r) (setq i (1+ i))
                                             (let ((r (append r (make-list (- wide (length r)) ""))))
                                               (append (seq-take r (1+ col)) (list (if (= i 1) "---" "")) (seq-drop r (1+ col)))))
                                           rows)
                                   row (1+ col))))))
(defun eemacs-markdown-table-delete-column ()
  "Delete the table's column the cursor is in."
  (interactive "*")
  (eemacs--md-table-edit (lambda (rows row col letters)
                           (if (< (eemacs--md-table-wide rows) 2) (progn (message "This is the table's only column") (list rows row col letters))
                             (list (mapcar (lambda (r) (append (seq-take r col) (seq-drop r (1+ col)))) rows) row (max 0 (min col (- (eemacs--md-table-wide rows) 2))))))))

(defun eemacs--md-format ()
  "Line up every table of the file.  Nil when it has none."
  (let ((here (point-marker)) (in (eemacs--md-table-p)) any)
    (when in (setq in (cons (copy-marker (car in)) (eemacs--md-table-where in))))
    (goto-char (point-min))
    (while (re-search-forward "^[ \t>]*|?[ \t]*:?-+:?[ \t]*|" nil t)
      (let ((tb (and (eemacs--md-rule-line-p) (eemacs--md-table-p))))
        (if (not tb) (end-of-line)
          (setq any t)
          (goto-char (car tb))
          (eemacs--md-table-put tb (eemacs--md-table-read tb))
          (goto-char (cdr (or (eemacs--md-table-p) tb))))))
    (if in (eemacs--md-table-goto (list (marker-position (car in))) (nth 1 in) (nth 2 in) (nthcdr 3 in)) (goto-char here))
    any))
(advice-add 'eemacs-format :before-until
            (lambda (&rest _) (and eemacs--md-on (not buffer-read-only) (progn (unless (eemacs--md-format) (message "No tables here to line up")) t)))
            '((name . eemacs-markdown)))

;;; ── Bold, italic, code ──────────────────────────────────────────────────

(defun eemacs--md-span ()
  "What a mark goes around: (BEG . END) of the selection without the spaces at its ends, or the word at point."
  (if (use-region-p)
      (let ((a (region-beginning)) (z (region-end)))
        (cons (save-excursion (goto-char a) (skip-chars-forward " \t\n" z) (point))
              (save-excursion (goto-char z) (skip-chars-backward " \t\n" a) (point))))
    (let ((b (bounds-of-thing-at-point 'word))) (or b (cons (point) (point))))))

(defun eemacs--md-marked-p (beg end mark)
  "Is BEG..END between two MARKs?  (`*' beside `**' is bold's, unless there are three.)"
  (let* ((n (length mark)) (c (aref mark 0))
         (before (save-excursion (goto-char beg) (- (skip-chars-backward (string c)))))
         (after (save-excursion (goto-char end) (skip-chars-forward (string c)))) (have (min before after)))
    (if (memq c '(?* ?_)) (if (= n 1) (memq have '(1 3)) (>= have 2)) (>= have n))))

(defun eemacs--md-toggle (mark)
  "Put MARK on both sides of the selection or the word at point, or take it off."
  (let* ((s (eemacs--md-span)) (beg (car s)) (end (max (car s) (cdr s))) (n (length mark)) (rg (use-region-p)) (here (copy-marker (point) (= (point) beg)))
         (text (buffer-substring-no-properties beg end)))
    (cond
     ;; the marks are selected with the text
     ((and rg (> (length text) (* 2 n)) (string-prefix-p mark text) (string-suffix-p mark text)
           (or (/= n 1) (not (string-prefix-p (concat mark mark) text)) (string-prefix-p (concat mark mark mark) text)))
      (goto-char (- end n)) (delete-char n) (goto-char beg) (delete-char n)
      (setq end (- end (* 2 n))))
     ((eemacs--md-marked-p beg end mark)
      (goto-char end) (delete-char n) (goto-char (- beg n)) (delete-char n)
      (setq beg (- beg n) end (- end n)))
     (t (goto-char end) (insert mark) (goto-char beg) (insert mark)
        (setq beg (+ beg n) end (+ end n))))
    (cond (rg (set-mark beg) (goto-char end) (setq deactivate-mark nil))
          ((= beg end) (goto-char beg))
          (t (goto-char here)))
    (set-marker here nil)))

(defmacro eemacs--md-in-file (&rest body)
  "Do BODY in a Markdown file's text; elsewhere say what is the matter."
  `(cond ((not eemacs--md-on) (message "This is for Markdown files"))
         ((eemacs--md-block-at (point)) (message "This is code: nothing is marked up in it"))
         (t ,@body)))

(defun eemacs-markdown-bold () "Bold, or not." (interactive "*") (eemacs--md-in-file (eemacs--md-toggle "**")))
(defun eemacs-markdown-italic () "Italic, or not." (interactive "*") (eemacs--md-in-file (eemacs--md-toggle "*")))
(defun eemacs-markdown-code () "Code in a sentence, or not." (interactive "*") (eemacs--md-in-file (eemacs--md-toggle "`")))
(defun eemacs-markdown-strike () "Struck out, or not." (interactive "*") (eemacs--md-in-file (eemacs--md-toggle "~~")))

(defun eemacs-markdown-wrap ()
  "The mark typed goes around the selection, which stays selected."
  (interactive "*")
  (unless (use-region-p) (user-error "Select some text first"))
  (let ((mark (string last-command-event)) (beg (region-beginning)) (end (region-end)) (back (< (point) (mark))))
    (goto-char end) (insert mark) (goto-char beg) (insert mark)
    (set-mark (if back (1+ end) (1+ beg)))
    (goto-char (if back (1+ beg) (1+ end)))
    (setq deactivate-mark nil)))

(defun eemacs--md-heading-step (n)
  (save-excursion
    (forward-line 0)
    (let ((now (if (looking-at " \\{0,3\\}\\(#\\{1,6\\}\\)\\(?:[ \t]+\\|$\\)") (- (match-end 1) (match-beginning 1)) 0)))
      (let ((to (max 0 (min 6 (+ now n)))))
        (unless (= to now)
          (when (> now 0) (delete-region (point) (match-end 0)))
          (when (> to 0) (insert (make-string to ?#) " "))))))
  (when (and (bolp) (looking-at "#+ ")) (goto-char (match-end 0))))
(defun eemacs-markdown-heading-deeper () "Make the line a heading, or one a level further down." (interactive "*")
  (eemacs--md-in-file (eemacs--md-heading-step 1)))
(defun eemacs-markdown-heading-higher () "The heading goes a level up, the first one back to text." (interactive "*")
  (eemacs--md-in-file (eemacs--md-heading-step -1)))

(defun eemacs-markdown-toggle-task ()
  "Tick the task on this line, or those selected; again, clear them.  An item without a box gets one."
  (interactive "*")
  (eemacs--md-in-file
   (let* ((rg (use-region-p)) (a (if rg (region-beginning) (point))) (z (copy-marker (if rg (region-end) (line-end-position)))) items)
     (save-excursion
       (goto-char a) (forward-line 0)
       (while (and (or (< (point) z) (and (not rg) (= (point) z))) (progn (when-let* ((i (eemacs--md-item))) (push i items)) (zerop (forward-line 1))) (not (eobp)))))
     (if (null items)
         (if rg (message "There are no tasks in the selection") (save-excursion (back-to-indentation) (insert "- [ ] ")) (when (looking-at "- \\[ \\] ") (goto-char (match-end 0))))
       (let ((new (cond ((cl-some (lambda (i) (null (eemacs--md-item-box i))) items) nil)
                        ((cl-every (lambda (i) (string-match-p "x" (downcase (eemacs--md-item-box i)))) items) "[ ]") (t "[x]"))))
         (save-excursion
           (dolist (i items)   ; (the last line first: the places of the others hold)
             (let ((at (- (eemacs--md-item-text i) (length (eemacs--md-item-box i)))))
               (goto-char at)
               (cond (new (insert new) (delete-char 3))
                     ((null (eemacs--md-item-box i)) (insert "[ ] "))))))
         (when rg (setq deactivate-mark nil))))
     (set-marker z nil))))

;;; ── Links, pictures and files put in ────────────────────────────────────

(defun eemacs--md-url-p (s)
  (and s (string-match-p "\\`[ \t\n]*\\(?:https?://\\|ftp://\\|mailto:\\)[^ \t\n]+[ \t\n]*\\'" s)))
(defun eemacs--md-clipboard () (ignore-errors (substring-no-properties (current-kill 0 t))))

(defun eemacs--md-paste-link ()
  "An address pasted over selected text makes that text a link to it; nil if this is another paste."
  (when (and eemacs--md-on (use-region-p) (eemacs--md-prose-p (region-beginning)))
    (let ((s (eemacs--md-clipboard)) (beg (region-beginning)) (end (region-end)))
      (when (and (eemacs--md-url-p s)
                 (let ((text (buffer-substring-no-properties beg end))) (not (or (string-search "\n" text) (eemacs--md-url-p text))))
                 ;; (a selected address in a link: the new one takes its place)
                 (not (save-excursion (goto-char beg) (looking-back "](" (max (point-min) (- beg 2))))))
        (goto-char end) (insert "](" (string-trim s) ")")
        (save-excursion (goto-char beg) (insert "["))
        (deactivate-mark)
        t))))
(advice-add 'eemacs-paste :before-until (lambda (&rest _) (eemacs--md-paste-link)) '((name . eemacs-markdown)))

(defun eemacs-markdown-link ()
  "Make the selection or the word at point a link, or a link plain text again."
  (interactive "*")
  (eemacs--md-in-file
   (let ((l (eemacs--md-link-at)))
     (if (eq (car l) 'link)
         (let ((text (nth 4 l)))
           (goto-char (nth 2 l)) (delete-region (nth 2 l) (nth 3 l)) (insert text))
       (let* ((s (eemacs--md-span)) (url (eemacs--md-clipboard)) (url (if (eemacs--md-url-p url) (string-trim url) "")))
         (goto-char (cdr s)) (insert "](" url ")")
         (let ((at (copy-marker (1- (point)))))
           (goto-char (car s)) (insert "[")
           ;; no words yet: there; else where the address goes
           (unless (= (car s) (cdr s)) (goto-char (if (string-empty-p url) at (1+ at))))
           (set-marker at nil))
         (deactivate-mark))))))

(defun eemacs--md-encode (name)
  "NAME with what would end a link's address written as %20 is."
  (replace-regexp-in-string "[] \t()<>%#?[]" (lambda (c) (format "%%%02X" (aref c 0))) name t t))
(defun eemacs--md-path (file)
  "FILE as a link from this document writes it."
  (let ((rel (file-relative-name file (and buffer-file-name (file-name-directory buffer-file-name)))))
    (eemacs--md-encode rel)))
(defvar eemacs-picture-files)   ; eemacs-files.el
(defun eemacs--md-picture-p (file) (let ((case-fold-search t)) (string-match-p eemacs-picture-files file)))

(defun eemacs-markdown-insert-files (files)
  "Put links to FILES in at point: pictures as pictures, the others by their names."
  (barf-if-buffer-read-only)
  (when (use-region-p) (delete-region (region-beginning) (region-end)))
  (insert (mapconcat (lambda (f) (if (eemacs--md-picture-p f) (format "![%s](%s)" (file-name-base f) (eemacs--md-path f))
                                   (format "[%s](%s)" (file-name-nondirectory (directory-file-name f)) (eemacs--md-path f))))
                     files (if (cdr files) "\n" " ")))
  (undo-boundary))

(defun eemacs-markdown-insert-picture (picture)
  "Keep PICTURE beside the document and put it in the text at point.
PICTURE is a file's name, or the bytes of a PNG.  Its folder is images/ or
assets/ when the document has one."
  (barf-if-buffer-read-only)
  (unless buffer-file-name (user-error "Save the document first: the picture is kept beside it"))
  (let* ((bytes (string-prefix-p "\x89PNG" (if (multibyte-string-p picture) (encode-coding-string picture 'latin-1) picture)))
         (here (file-name-directory buffer-file-name))
         (dir (or (seq-find #'file-directory-p (list (expand-file-name "images/" here) (expand-file-name "assets/" here))) here))
         (ext (if bytes "png" (or (file-name-extension picture) "png"))) (n 1) file)
    (unless (or bytes (file-readable-p picture)) (user-error "There is no picture there"))
    (while (file-exists-p (setq file (expand-file-name (format "%s-%d.%s" (file-name-base buffer-file-name) n ext) dir))) (setq n (1+ n)))
    (if (not bytes) (copy-file picture file)
      (let ((coding-system-for-write 'no-conversion))
        (write-region (if (multibyte-string-p picture) (encode-coding-string picture 'latin-1) picture) nil file nil 'quiet)))
    (when (use-region-p) (delete-region (region-beginning) (region-end)))
    (insert "![](" (eemacs--md-path file) ")")
    (undo-boundary)
    file))

(defun eemacs-markdown-choose-picture ()
  "Put a picture in the text: choose its file."
  (interactive "*")
  (eemacs--md-in-file (eemacs-markdown-insert-files (list (expand-file-name (read-file-name "Picture: " nil nil t))))))

;;; ── Links: what is one, and where it goes ───────────────────────────────

(defconst eemacs--md-link-re
  (concat "!?\\[\\(\\(?:[^][\n]\\|\\[[^][\n]*\\]\\)*\\)\\]"
          "\\(?:(\\(<[^>\n]*>\\|[^ \t\n()]*\\(?:([^()\n]*)[^ \t()\n]*\\)*\\)\\(?:[ \t]+[\"'(][^\n]*?[\"')]\\)?[ \t]*)\\|\\[\\([^]\n]*\\)\\]\\)?")
  "[text](address \"title\"), [text][name] or [name]: the text, the address, the name.")

(defun eemacs--md-line-links ()
  "The links on this line: (KIND TARGET BEG END TEXT) each.
KIND is `link', `ref', `short' (a [name] alone: a link if the name is said
somewhere), `note', `def', `notedef' or `url'."
  (save-excursion
    (save-match-data
      (forward-line 0)
      (let ((eol (line-end-position)) (code nil) out)
        (while (re-search-forward "\\(`+\\)[^`\n]\\(?:.*?[^`\n]\\)?\\1\\(?:[^`]\\|$\\)" eol t) (push (cons (match-beginning 0) (match-end 0)) code))
        (forward-line 0)
        (when (looking-at " \\{0,3\\}\\[\\(\\^\\)?\\([^]\n]+\\)\\]:[ \t]*\\(<[^>\n]*>\\|[^ \t\r\n]*\\)")
          (push (list (if (match-beginning 1) 'notedef 'def) (match-string-no-properties (if (match-beginning 1) 2 3)) (match-beginning 0)
                      (if (match-beginning 1) (match-beginning 3) (match-end 0)) (match-string-no-properties 2))
                out)
          (goto-char (if (match-beginning 1) (match-beginning 3) eol)))
        (while (re-search-forward "[[<]\\|\\_<https?://" eol t)
          (let ((at (match-beginning 0)))
            (goto-char at)
            (cond
             ((or (eq (char-before) ?\\) (seq-some (lambda (c) (and (>= at (car c)) (< at (cdr c)))) code)) (goto-char (1+ at)))
             ((looking-at "\\[\\^\\([^] \n]+\\)\\]") (push (list 'note (match-string-no-properties 1) at (match-end 0) nil) out) (goto-char (match-end 0)))
             ((looking-at "<?\\(\\(?:https?://\\|mailto:\\)[^] \t\n<>)\"]+\\)>?") (push (list 'url (match-string-no-properties 1) at (match-end 0) nil) out) (goto-char (match-end 0)))
             ((and (eq (char-after) ?\[) (progn (when (eq (char-before) ?!) (backward-char 1)) (looking-at eemacs--md-link-re)))
              (let ((text (match-string-no-properties 1)) (to (match-string-no-properties 2)) (name (match-string-no-properties 3)) (in (match-beginning 1)))
                (push (list (cond (to 'link) (name 'ref) (t 'short)) (cond (to (string-trim to "<" ">")) ((member name '(nil "")) text) (t name)) (point) (match-end 0) text) out)
                ;; (a picture that is a link: both are)
                (goto-char (if (string-search "[" text) in (match-end 0)))))
             (t (goto-char (1+ at))))))
        (nreverse out)))))

(defun eemacs--md-link-at ()
  "The link point is on, or nil."
  (unless (eemacs--md-block-at (point))
    (seq-find (lambda (l) (<= (nth 2 l) (point) (nth 3 l))) (eemacs--md-line-links))))

(defun eemacs--md-links ()
  "Every link of the file."
  (let (out)
    (save-excursion
      (goto-char (point-min))
      (while (re-search-forward "\\[\\|<https?:" nil t)
        (let ((b (eemacs--md-block-at (point))))
          (if b (goto-char (max (point) (nth 1 b)))
            (setq out (nconc (nreverse (eemacs--md-line-links)) out))
            (forward-line 1)))))
    (nreverse out)))

(defun eemacs--md-name-key (name) (downcase (string-join (split-string name) " ")))
(defun eemacs--md-definition (kind name)
  "The definition of KIND (`def' or `notedef') that NAME has here, or nil."
  (seq-find (lambda (l) (and (eq (car l) kind) (equal (eemacs--md-name-key (nth 4 l)) (eemacs--md-name-key name)))) (eemacs--md-links)))

(defun eemacs--md-go-heading (name)
  "Go to the heading a link to #NAME means."
  (let ((at (eemacs--md-place name)))
    (if (not at) (message "No heading here is called #%s" name)
      (push-mark nil t) (goto-char at))))

(defun eemacs--md-open (target)
  "Go where a link to TARGET goes."
  (cond ((string-match-p "\\`[[:alpha:]][[:alnum:]+.-]+:" target) (browse-url target))
        ((string-prefix-p "#" target) (eemacs--md-go-heading (substring target 1)))
        (t (let* ((cut (string-search "#" target)) (name (and cut (substring target (1+ cut))))
                  (file (expand-file-name (decode-coding-string (url-unhex-string (substring target 0 cut)) 'utf-8))))
             (if (not (file-exists-p file)) (message "There is no file %s" (abbreviate-file-name file))
               (push-mark nil t)
               (find-file file)
               (when (and name eemacs--md-on) (eemacs--md-go-heading name)))))))

(defun eemacs-markdown-follow-link ()
  "Go where the link at the cursor goes; nil if there is none."
  (interactive)
  (when-let* ((l (and eemacs--md-on (eemacs--md-link-at))))
    (pcase-let ((`(,kind ,target) l))
      (pcase kind
        ((or 'ref 'short)
         (let ((d (eemacs--md-definition 'def target)))
           (if d (progn (push-mark nil t) (goto-char (nth 2 d))) (message "Nothing here says where [%s] goes" target))))
        ('note (let ((d (eemacs--md-definition 'notedef target)))
                 (if d (progn (push-mark nil t) (goto-char (nth 3 d))) (message "There is no note [^%s]" target))))
        ('notedef (let ((n (seq-find (lambda (l) (and (eq (car l) 'note) (equal (nth 1 l) target))) (eemacs--md-links))))
                    (if n (progn (push-mark nil t) (goto-char (nth 3 n))) (message "Nothing refers to this note"))))
        (_ (eemacs--md-open target))))
    t))
(advice-add 'eemacs-go-to-definition :before-until (lambda (&rest _) (eemacs-markdown-follow-link)) '((name . eemacs-markdown)))

;; Links to a heading, from this file and the project's others

(defun eemacs--md-names-used ()
  "The links here with a # in their address: (FILE NAME BEG END) each.
FILE is nil for this one; BEG to END is NAME as it is written."
  (let (out)
    (cl-flet ((add (target beg end)
                (when-let* ((cut (string-search "#" target)) (raw (substring target (1+ cut))) ((not (string-empty-p raw)))
                            ((not (string-match-p "\\`[[:alpha:]][[:alnum:]+.-]+:" target))))
                  (save-excursion
                    (goto-char end)
                    (when (search-backward (concat "#" raw) beg t)
                      (push (list (and (> cut 0) (eemacs--md-file-of (substring target 0 cut)))
                                  (downcase (decode-coding-string (url-unhex-string raw) 'utf-8)) (1+ (point)) (+ 1 (point) (length raw)))
                            out))))))
      (dolist (l (eemacs--md-links)) (when (memq (car l) '(link def)) (add (nth 1 l) (nth 2 l) (nth 3 l))))
      (save-excursion
        (goto-char (point-min))
        (while (re-search-forward "<a[ \t][^>\n]*?href=[\"']\\([^\"'\n]*#[^\"'\n]+\\)[\"']" nil t)
          (unless (eemacs--md-block-at (match-beginning 0)) (add (match-string-no-properties 1) (match-beginning 1) (match-end 1))))))
    (sort out (lambda (a b) (< (nth 2 a) (nth 2 b))))))

(defun eemacs--md-files-naming (file)
  "The project's other Markdown files with FILE's name in them."
  (when (and file (executable-find "rg" t))
    (let* ((root (and (project-current) (project-root (project-current)))) (default-directory (or root default-directory)) (name (file-name-nondirectory file)))
      (delete (expand-file-name file)
              (mapcar #'expand-file-name
                      (apply #'eemacs--process-lines "rg" "--files-with-matches" "--fixed-strings" "--type" "markdown" "--sort" "path"
                             `(,@(unless root '("--max-depth" "2")) "-e" ,name "-e" ,(eemacs--md-encode name) "--" ".")))))))

(defun eemacs--md-heading-here ()
  "The heading point is on, or nil."
  (and eemacs--md-on (not (eemacs--md-block-at (point)))
       (let ((bol (line-beginning-position))) (seq-find (lambda (h) (= (nth 2 h) bol)) (eemacs--md-headings)))))

(defun eemacs--md-rename ()
  "On a heading, give it other words, and have the links to it follow, in every file of the project."
  (when-let* ((h (eemacs--md-heading-here)))
    (let* ((file buffer-file-name) (was (eemacs--md-headings))
           (old (save-excursion (forward-line 0) (looking-at " \\{0,3\\}\\(?:#+[ \t]+\\)?\\(.*?\\)[ \t]*#*[ \t]*$") (match-string-no-properties 1)))
           (beg (match-beginning 1))
           (new (string-trim (minibuffer-with-setup-hook #'eemacs-select-all (read-string (format "Rename %s to: " old) old)))))
      (unless (member new (list "" old))
        (save-excursion (goto-char beg) (delete-char (length old)) (insert new))
        ;; (of two headings called Usage the second is #usage-1, until the first is called something else)
        (let* ((names (seq-filter (lambda (n) (not (equal (car n) (cdr n))))
                                  (cl-mapcar (lambda (a b) (cons (nth 3 a) (nth 3 b))) was (eemacs--md-headings))))
               (follow (lambda (ours)
                         (let ((n 0))
                           (save-excursion
                             (dolist (u (nreverse (eemacs--md-names-used)) n)
                               (when-let* (((funcall ours (car u))) (to (cdr (assoc (nth 1 u) names))))
                                 (goto-char (nth 2 u)) (delete-region (nth 2 u) (nth 3 u)) (insert to)
                                 (setq n (1+ n))))))))
               (n 0) (count (if names (funcall follow (lambda (f) (or (null f) (equal f file)))) 0)) done)
          (dolist (f (and names (eemacs--md-files-naming file)))
            (when-let* ((edit (ignore-errors
                                (eemacs--edit-file f (lambda ()
                                                       (let ((default-directory (file-name-directory f)))
                                                         (setq n (funcall follow (lambda (to) (equal to file))))
                                                         (> n 0)))))))
              (setq count (+ count n))
              (push edit done)))
          (when done (setq eemacs--project-replaced done) (cl-incf eemacs--files-changed))
          (message (cond ((= count 0) "Renamed")
                         (done "Renamed, and %d %s to it, in %d other %s too")
                         (t "Renamed, and %d %s to it"))
                   count (if (= count 1) "link" "links") (length done) (if (= (length done) 1) "file" "files")))))
    t))
(advice-add 'eemacs-rename :before-until (lambda (&rest _) (eemacs--md-rename)) '((name . eemacs-markdown)))

(defun eemacs--md-references ()
  "On a heading, or a link to one: pick from the links that go to it."
  (when-let* ((at (and eemacs--md-on
                       (if-let* ((h (eemacs--md-heading-here))) (list buffer-file-name (nth 3 h))
                         (when-let* ((u (seq-find (lambda (u) (<= (line-beginning-position) (nth 2 u) (line-end-position))) (eemacs--md-names-used)))
                                     (l (eemacs--md-link-at)) ((memq (car l) '(link def))))
                           (list (or (car u) buffer-file-name) (nth 1 u)))))))
    (pcase-let* ((`(,file ,name) at) (line (line-beginning-position)) (self buffer-file-name) (out nil)
                 (find (lambda (from)
                         (dolist (u (eemacs--md-names-used))
                           (when (and (equal (or (car u) from) file) (equal (nth 1 u) name))
                             (save-excursion
                               (goto-char (nth 2 u))
                               (unless (and (equal from self) (= line (line-beginning-position)))
                                 (push (xref-make (string-trim (buffer-substring-no-properties (line-beginning-position) (line-end-position)))
                                                  (if from (xref-make-file-location from (line-number-at-pos) (current-column)) (xref-make-buffer-location (current-buffer) (point))))
                                       out))))))))
      (require 'xref)
      (funcall find self)
      (dolist (f (delete self (cons (and file (file-exists-p file) file) (eemacs--md-files-naming file))))
        (when f
          (let ((open (find-buffer-visiting f)))
            (if open (with-current-buffer open (save-restriction (widen) (funcall find f)))
              (with-temp-buffer
                (insert-file-contents f)
                (let ((default-directory (file-name-directory f))) (funcall find f)))))))
      (if (null out) (message "Nothing links to #%s" name)
        (let ((uses (nreverse out))) (funcall xref-show-xrefs-function (lambda () uses) nil))))
    t))
(advice-add 'eemacs-find-references :before-until (lambda (&rest _) (eemacs--md-references)) '((name . eemacs-markdown)))

;;; ── Table of contents, footnotes, a new table ───────────────────────────

(defun eemacs--md-toc-place ()
  "Where the table of contents is: (BEG . END), its two comments included; or nil."
  (save-excursion
    (goto-char (point-min))
    (let (beg end)
      (while (and (not end) (re-search-forward "^<!-- *\\(/\\)?toc *-->" nil t))
        (unless (eemacs--md-block-at (match-beginning 0))
          (if (match-beginning 1) (when beg (setq end (match-end 0))) (setq beg (match-beginning 0)))))
      (and end (cons beg end)))))

(defun eemacs--md-toc (from)
  "The table of contents of the headings after FROM."
  (let* ((hs (seq-filter (lambda (h) (and (> (nth 2 h) from) (not (string-empty-p (nth 1 h))))) (eemacs--md-headings)))
         (top (if hs (apply #'min (mapcar #'car hs)) 1)))
    (concat "<!-- toc -->\n\n"
            (mapconcat (lambda (h) (format "%s- [%s](#%s)\n" (make-string (* 2 (- (car h) top)) ?\s)
                                           (replace-regexp-in-string "[][]" "\\\\\\&" (nth 1 h)) (nth 3 h)))
                       hs "")
            "\n<!-- /toc -->")))

(defun eemacs--md-toc-update ()
  "Bring the table of contents up to date, if there is one."
  (when-let* ((at (and eemacs--md-on (not buffer-read-only) (eemacs--md-toc-place))))
    (let ((new (eemacs--md-toc (cdr at))))
      (unless (equal new (buffer-substring-no-properties (car at) (cdr at)))
        (save-excursion (goto-char (car at)) (delete-region (car at) (cdr at)) (insert new))))
    t))

(defun eemacs-markdown-table-of-contents ()
  "Put a table of contents in at the cursor, or bring the one there is up to date.  Saving does too, from then on."
  (interactive "*")
  (eemacs--md-in-file
   (if (eemacs--md-toc-place) (progn (eemacs--md-toc-update) (message "The table of contents is up to date"))
     (eemacs--md-own-line)
     (insert (eemacs--md-toc (point)))
     (unless (looking-at-p "\n\n") (save-excursion (insert (if (eolp) "\n" "\n\n")))))))

(defun eemacs--md-own-line ()
  "Go to an empty line with one over it, for something that must stand alone."
  (unless (eemacs--md-blank-p) (end-of-line) (insert "\n"))
  (forward-line 0)
  (unless (or (bobp) (save-excursion (forward-line -1) (eemacs--md-blank-p))) (insert "\n")))

(defun eemacs-markdown-insert-table ()
  "Put an empty table in: Tab goes from cell to cell, and adds rows."
  (interactive "*")
  (eemacs--md-in-file
   (if (eemacs--md-table-p) (message "The cursor is in a table already")
     (eemacs--md-own-line)
     (let ((beg (point)))
       (insert (eemacs--md-table-text '(("" "" "") ("---" "---" "---") ("" "" "")) ""))
       (unless (eobp) (unless (looking-at-p "\n\n") (save-excursion (insert "\n"))))
       (eemacs--md-table-goto (list beg) 0 0)))))

(defun eemacs-markdown-insert-footnote ()
  "Put a footnote's mark in at the cursor and go to its text, at the end of the file."
  (interactive "*")
  (eemacs--md-in-file
   (let ((n 1) (names (mapcar (lambda (l) (nth 1 l)) (seq-filter (lambda (l) (memq (car l) '(note notedef))) (eemacs--md-links)))))
     (while (member (number-to-string n) names) (setq n (1+ n)))
     (insert (format "[^%d]" n))
     (push-mark nil t)
     (goto-char (point-max))
     (skip-chars-backward " \t\n")
     (delete-region (point) (point-max))
     (insert (if (save-excursion (forward-line 0) (looking-at-p " \\{0,3\\}\\[\\^")) "\n" "\n\n") (format "[^%d]: " n))
     (save-excursion (insert "\n")))))

;;; ── Completion ──────────────────────────────────────────────────────────

(defvar eemacs-popup-mode)
(declare-function eemacs-popup--ask "eemacs-popup")

(defconst eemacs--md-languages
  (split-string "bash c c++ clojure cmake cpp csharp css csv dart diff docker elixir elm erlang fish go graphql haskell html ini java javascript json jsx julia kotlin latex lisp lua make markdown math mermaid nix objc ocaml perl php powershell python r ruby rust scala scss sh sql swift text toml tsx typescript vim vue xml yaml zig")
  "What a block of code may say it is.")

(defconst eemacs--md-emoji
  (let ((words (split-string
    "+1 👍 -1 👎 100 💯 smile 😄 smiley 😃 grin 😁 laughing 😆 joy 😂 rofl 🤣 sweat_smile 😅 wink 😉 blush 😊 innocent 😇 heart_eyes 😍 kissing_heart 😘 yum 😋 stuck_out_tongue 😛 
     sunglasses 😎 smirk 😏 neutral_face 😐 expressionless 😑 unamused 😒 roll_eyes 🙄 thinking 🤔 flushed 😳 disappointed 😞 worried 😟 angry 😠 rage 😡 cry 😢 sob 😭 scream 😱 
     sleepy 😪 sleeping 😴 mask 😷 dizzy_face 😵 confused 😕 slightly_smiling_face 🙂 hugs 🤗 partying_face 🥳 star_struck 🤩 nerd_face 🤓 shushing_face 🤫 exploding_head 🤯 
     cold_sweat 😰 skull 💀 ghost 👻 alien 👽 robot 🤖 poop 💩 clown_face 🤡 heart ❤️ broken_heart 💔 yellow_heart 💛 green_heart 💚 blue_heart 💙 purple_heart 💜 black_heart 🖤 
     orange_heart 🧡 sparkling_heart 💖 two_hearts 💕 wave 👋 ok_hand 👌 v ✌️ crossed_fingers 🤞 metal 🤘 point_left 👈 point_right 👉 point_up ☝️ point_down 👇 raised_hand ✋ 
     clap 👏 raised_hands 🙌 pray 🙏 handshake 🤝 muscle 💪 writing_hand ✍️ eyes 👀 brain 🧠 facepalm 🤦 shrug 🤷 bow 🙇 raising_hand 🙋 detective 🕵️ construction_worker 👷 
     technologist 🧑‍💻 family 👪 dog 🐶 cat 🐱 mouse 🐭 rabbit 🐰 fox_face 🦊 bear 🐻 panda_face 🐼 koala 🐨 tiger 🐯 lion 🦁 cow 🐮 pig 🐷 frog 🐸 monkey 🐒 see_no_evil 🙈 
     hear_no_evil 🙉 speak_no_evil 🙊 chicken 🐔 penguin 🐧 bird 🐦 owl 🦉 bee 🐝 bug 🐛 butterfly 🦋 snail 🐌 turtle 🐢 snake 🐍 octopus 🐙 crab 🦀 whale 🐳 dolphin 🐬 fish 🐟 unicorn 🦄 
     dragon 🐉 horse 🐴 elephant 🐘 cactus 🌵 evergreen_tree 🌲 palm_tree 🌴 seedling 🌱 herb 🌿 four_leaf_clover 🍀 mushroom 🍄 rose 🌹 sunflower 🌻 tulip 🌷 cherry_blossom 🌸 
     maple_leaf 🍁 sunny ☀️ cloud ☁️ partly_sunny ⛅ rainbow 🌈 zap ⚡ snowflake ❄️ snowman ⛄ fire 🔥 droplet 💧 ocean 🌊 star ⭐ star2 🌟 sparkles ✨ dizzy 💫 boom 💥 
     sun_with_face 🌞 moon 🌔 earth_africa 🌍 earth_americas 🌎 globe_with_meridians 🌐 apple 🍎 green_apple 🍏 banana 🍌 lemon 🍋 strawberry 🍓 grapes 🍇 watermelon 🍉 peach 🍑 
     pineapple 🍍 avocado 🥑 tomato 🍅 carrot 🥕 bread 🍞 cheese 🧀 pizza 🍕 hamburger 🍔 fries 🍟 taco 🌮 sushi 🍣 ramen 🍜 cookie 🍪 cake 🍰 birthday 🎂 chocolate_bar 🍫 candy 🍬 
     doughnut 🍩 icecream 🍦 coffee ☕ tea 🍵 beer 🍺 beers 🍻 wine_glass 🍷 cocktail 🍸 champagne 🍾 fork_and_knife 🍴 soccer ⚽ basketball 🏀 football 🏈 tennis 🎾 trophy 🏆 
     medal_sports 🏅 1st_place_medal 🥇 dart 🎯 game_die 🎲 video_game 🎮 guitar 🎸 musical_note 🎵 art 🎨 microphone 🎤 headphones 🎧 movie_camera 🎥 car 🚗 bus 🚌 bike 🚲 
     airplane ✈️ rocket 🚀 ship 🚢 train 🚋 anchor ⚓ construction 🚧 traffic_light 🚥 house 🏠 office 🏢 hospital 🏥 school 🏫 computer 💻 keyboard ⌨️ desktop_computer 🖥️ iphone 📱 
     phone ☎️ battery 🔋 electric_plug 🔌 bulb 💡 flashlight 🔦 wrench 🔧 hammer 🔨 hammer_and_wrench 🛠️ gear ⚙️ nut_and_bolt 🔩 link 🔗 chains ⛓️ lock 🔒 unlock 🔓 key 🔑 
     shield 🛡️ mag 🔍 mag_right 🔎 bell 🔔 no_bell 🔕 loudspeaker 📢 mega 📣 email 📧 envelope ✉️ inbox_tray 📥 outbox_tray 📤 package 📦 mailbox 📫 memo 📝 pencil 📝 pencil2 ✏️ 
     book 📖 books 📚 bookmark 🔖 label 🏷️ notebook 📓 clipboard 📋 calendar 📆 date 📅 chart_with_upwards_trend 📈 chart_with_downwards_trend 📉 bar_chart 📊 file_folder 📁 
     open_file_folder 📂 page_facing_up 📄 paperclip 📎 pushpin 📌 round_pushpin 📍 scissors ✂️ wastebasket 🗑️ hourglass ⌛ watch ⌚ alarm_clock ⏰ stopwatch ⏱️ moneybag 💰 
     dollar 💵 credit_card 💳 gem 💎 gift 🎁 tada 🎉 balloon 🎈 confetti_ball 🎊 ribbon 🎀 crown 👑 warning ⚠️ no_entry ⛔ no_entry_sign 🚫 x ❌ heavy_check_mark ✔️ 
     white_check_mark ✅ ballot_box_with_check ☑️ question ❓ exclamation ❗ grey_question ❔ bangbang ‼️ information_source ℹ️ recycle ♻️ heavy_plus_sign ➕ 
     heavy_minus_sign ➖ arrow_right ➡️ arrow_left ⬅️ arrow_up ⬆️ arrow_down ⬇️ arrows_counterclockwise 🔄 back 🔙 new 🆕 free 🆓 up 🆙 cool 🆒 ok 🆗 sos 🆘 red_circle 🔴 
     green_circle 🟢 yellow_circle 🟡 checkered_flag 🏁 triangular_flag_on_post 🚩 test_tube 🧪 microscope 🔬 telescope 🔭 satellite 📡 dna 🧬 pill 💊 syringe 💉 adhesive_bandage 🩹 
     lipstick 💄 bricks 🧱 wheelchair ♿ whale2 🐋 card_file_box 🗃️ rotating_light 🚨 ambulance 🚑 truck 🚚 twisted_rightwards_arrows 🔀 rewind ⏪ alembic ⚗️ goal_net 🥅 
     children_crossing 🚸 building_construction 🏗️ speech_balloon 💬 thought_balloon 💭 zzz 💤"
                )) out)
    (while words (push (cons (concat ":" (car words) ":") (cadr words)) out) (setq words (cddr words)))
    (nreverse out))
  "The commonest of GitHub's names for emoji: (\":smile:\" . \"😄\") each.")

(defun eemacs--md-files (dir pictures)
  "The files of DIR as links write them, folders too; with PICTURES no other kind of file."
  (let (out)
    (dolist (f (ignore-errors (directory-files dir t "\\`[^.]" nil 2000)))
      (let ((folder (file-directory-p f)))
        (when (or folder (not pictures) (eemacs--md-picture-p f))
          (push (concat (eemacs--md-encode (file-name-nondirectory f)) (if folder "/" "")) out))))
    (nreverse out)))

(defun eemacs--md-complete ()
  "What could go at point in Markdown's own places, for `completion-at-point-functions'."
  (when eemacs--md-on
    (save-match-data
      (let ((bol (line-beginning-position)) (p (point)) (b (eemacs--md-block-at (point))))
        (cond
         (b (when (and (eq (nth 2 b) 'code) (= (car b) bol) (looking-back "^[ \t>]*\\(?:```+\\|~~~+\\)\\([[:alnum:]+#-]*\\)" bol))
              (list (match-beginning 1) p eemacs--md-languages :exclusive 'no)))
         ((looking-back "](\\([^]()# \t\n]*\\)#\\([^]() \t\n]*\\)" bol)
          (let* ((from (match-beginning 2)) (file (match-string-no-properties 1))
                 (names (if (string-empty-p file) (mapcar (lambda (h) (nth 3 h)) (eemacs--md-headings))
                          (eemacs--md-names-in (eemacs--md-file-of file)))))
            (list from p names :exclusive 'no)))
         ((looking-back "\\(!?\\)\\[[^]\n]*](\\([^]()# \t\n]*/\\)?\\([^]()#/ \t\n]*\\)" bol)
          (unless (eemacs--md-far-p)
            (let ((from (match-beginning 3)) (pictures (match-end 1)) (dir (match-string-no-properties 2)))
              (setq pictures (/= (match-beginning 1) pictures))
              (unless (and dir (string-match-p "\\`[[:alpha:]]+:" dir))
                (list from p (eemacs--md-files (eemacs--md-file-of (or dir "")) pictures) :exclusive 'no)))))
         ((looking-back "\\[^\\([^] \t\n]*\\)" bol)
          (let ((from (match-beginning 1)))
            (list from p (delete-dups (mapcar (lambda (l) (nth 1 l)) (seq-filter (lambda (l) (eq (car l) 'notedef)) (eemacs--md-links)))) :exclusive 'no)))
         ((looking-back "\\(?:^\\|[^]\\!]\\|\\]\\)\\[\\([^][^ \t\n][^][\n]*\\)?" bol)
          (let ((from (or (match-beginning 1) p)))
            (when-let* ((names (mapcar (lambda (l) (nth 4 l)) (seq-filter (lambda (l) (eq (car l) 'def)) (eemacs--md-links)))))
              (list from p names :exclusive 'no))))
         ((looking-back "\\(?:^\\|[ \t(]\\)\\(:[a-z0-9_+-]+\\)" bol)
          (list (match-beginning 1) p (mapcar #'car eemacs--md-emoji) :exclusive 'no
                :annotation-function (lambda (c) (concat " " (cdr (assoc c eemacs--md-emoji)))))))))))

(defun eemacs--md-popup ()
  "After a letter in one of those places: open the popup there."
  (when (and (bound-and-true-p eemacs-auto-complete) (not (bound-and-true-p eemacs-popup-mode)) (not (use-region-p))
             ;; a letter more or less (a bracket brings its other half: by the cursor, not the size)
             (pcase (bound-and-true-p eemacs-popup--before)
               (`(,b ,tick ,p . ,_) (and (eq b (current-buffer)) (/= tick (buffer-chars-modified-tick)) (= 1 (abs (- (point) p))))))
             (memq (char-syntax (or (char-before) ?\s)) '(?w ?_ ?. ?\( ?\")) (not (input-pending-p)))
    (when-let* ((c (ignore-errors (eemacs--md-complete))) ((nth 2 c)))
      ;; (after ``` or [ alone nothing opens: Enter there is a new line)
      (when (or (> (- (point) (car c)) (if (eq (char-after (car c)) ?:) 2 0)) (memq (char-before) '(?\( ?# ?/ ?^)))
        (eemacs-popup--ask)))))

;;; ── Problems ────────────────────────────────────────────────────────────

(defun eemacs--md-far-p ()
  "Is this file on another computer?  Its folder isn't asked while somebody types."
  (or (file-remote-p default-directory) (and (fboundp 'eemacs-remote-host) (eemacs-remote-host))))

(defun eemacs--md-file-of (target)
  "The file TARGET, a link's address without its #, is."
  (expand-file-name (decode-coding-string (url-unhex-string target) 'utf-8)))

(defvar eemacs--md-names (make-hash-table :test 'equal) "FILE -> (TIME . NAMES): what links to other files may name in them.")
(defun eemacs--md-names-here ()
  "What a link may name in this text: its headings, and the places its HTML names."
  (let ((out (mapcar (lambda (h) (nth 3 h)) (eemacs--md-headings))))
    (save-excursion
      (goto-char (point-min))
      (while (re-search-forward "<[^>\n]*[ \t]\\(?:id\\|name\\)=[\"']\\([^\"'\n]+\\)" nil t) (push (downcase (match-string-no-properties 1)) out)))
    out))
(defun eemacs--md-names-in (file)
  (let ((time (file-attribute-modification-time (file-attributes file))) (was (gethash file eemacs--md-names)))
    (cond ((null time) nil)
          ((and was (equal (car was) time)) (cdr was))
          (t (let ((names (with-temp-buffer (insert-file-contents file) (eemacs--md-names-here))))
               (puthash file (cons time names) eemacs--md-names)
               names)))))

(defun eemacs--md-problems ()
  "What is wrong here: (BEG END TEXT) each."
  (let* ((links (eemacs--md-links)) (names nil) (far (eemacs--md-far-p)) (files (make-hash-table :test 'equal))
         (defs (make-hash-table :test 'equal)) (notes (make-hash-table :test 'equal)) out)
    (seq-do (lambda (b) (when (and (eq (nth 2 b) 'code) (not (nth 6 b)))
                          (push (list (car b) (save-excursion (goto-char (car b)) (line-end-position)) "This block of code is never closed") out)))
            (eemacs--md-blocks))
    (dolist (l links)
      (when (memq (car l) '(def notedef))
        (let ((table (if (eq (car l) 'def) defs notes)) (key (eemacs--md-name-key (nth 4 l))))
          (when (gethash key table) (push (list (nth 2 l) (nth 3 l) (format "[%s] is defined already: the first one counts" (nth 4 l))) out))
          (puthash key t table))))
    (dolist (l links)
      (pcase-let ((`(,kind ,target ,beg ,end) l))
        (pcase kind
          ('ref (unless (or (gethash (eemacs--md-name-key target) defs) (memq (char-syntax (or (char-before beg) ?\s)) '(?w ?_)))
                  (push (list beg end (format "Nothing here says where [%s] goes" target)) out)))
          ('note (unless (gethash (eemacs--md-name-key target) notes) (push (list beg end (format "There is no note [^%s]" target)) out)))
          ((or 'link 'def)
           (let* ((cut (string-search "#" target)) (file (substring target 0 cut)) (name (and cut (downcase (decode-coding-string (url-unhex-string (substring target (1+ cut))) 'utf-8)))))
             (cond
              ((or (string-empty-p target) (string-match-p "\\`\\(?:[[:alpha:]][[:alnum:]+.-]*:\\|/\\)\\|[{}?]" target)))
              ((string-empty-p file)
               (unless names (setq names (or (eemacs--md-names-here) '(""))))
               (unless (or (member name names) (member name '("" "top"))) (push (list beg end (format "No heading here is called #%s" name)) out)))
              (far)
              (t (let* ((path (eemacs--md-file-of file)) (there (gethash path files 'new)))
                   (when (eq there 'new) (puthash path (setq there (file-exists-p path)) files))
                   (cond ((not there) (push (list beg end (format "There is no file %s" (url-unhex-string file))) out))
                         ((and name (not (string-empty-p name)) (string-match-p "\\.\\(?:md\\|markdown\\)\\'" path) (not (member name (eemacs--md-names-in path))))
                          (push (list beg end (format "No heading of %s is called #%s" (file-name-nondirectory path) name)) out)))))))))))
    (nreverse out)))

(defun eemacs--md-flymake (report &rest _)
  "Flymake's backend: tell REPORT what is wrong with the links here."
  (funcall report (mapcar (lambda (p) (flymake-make-diagnostic (current-buffer) (car p) (max (1+ (car p)) (cadr p)) :warning (nth 2 p))) (eemacs--md-problems))))

;;; ── Folding ─────────────────────────────────────────────────────────────

(defun eemacs--md-fold-column ()
  "How deep this line is: headings by their level, text under them, code under its fence."
  (let* ((bol (line-beginning-position)) (b (eemacs--md-block-at bol)))
    (cond ((and b (> bol (car b)) (>= bol (nth 4 b)) (< bol (nth 5 b))) (+ 1000 (current-column)))
          (b (+ 10 (current-column)))
          ((looking-at "\\(#\\{1,6\\}\\)\\(?:[ \t]\\|$\\)") (- (match-end 1) (match-beginning 1)))
          ((save-excursion (and (zerop (forward-line 1)) (looking-at-p "\\(?:==+\\|--+\\)[ \t]*$")
                                (seq-some (lambda (h) (and (= (nth 2 h) bol) (car h))) (eemacs--md-headings)))))
          (t (+ 10 (current-column))))))

;;; ── Commands by name, keys, and a buffer's setting up ───────────────────

(defconst eemacs--md-titles
  '((eemacs-markdown-bold "Bold" . "Markdown: the selection or the word in bold, or not")
    (eemacs-markdown-italic "Italic" . "Markdown: the selection or the word in italics, or not")
    (eemacs-markdown-code "Inline Code" . "Markdown: the selection or the word as code, or not")
    (eemacs-markdown-strike "Strikethrough" . "Markdown: the selection or the word struck out, or not")
    (eemacs-markdown-link "Insert Link" . "Markdown: make the selection a link, or plain text again")
    (eemacs-markdown-choose-picture "Insert Picture" . "Markdown: choose a picture's file")
    (eemacs-markdown-insert-table "Insert Table" . "Markdown: an empty table")
    (eemacs-markdown-insert-footnote "Insert Footnote" . "Markdown: a note at the end of the file")
    (eemacs-markdown-table-of-contents "Insert or Update Table of Contents" . "Markdown: links to the headings")
    (eemacs-markdown-toggle-task "Toggle Task" . "Markdown: tick the task, or those selected")
    (eemacs-markdown-heading-deeper "Heading Level Down" . "Markdown: # to ##")
    (eemacs-markdown-heading-higher "Heading Level Up" . "Markdown: ## to #")
    (eemacs-markdown-table-add-row "Table: Add Row" . "Markdown: a row under this one")
    (eemacs-markdown-table-delete-row "Table: Delete Row" . "Markdown: the cursor's row")
    (eemacs-markdown-table-add-column "Table: Add Column" . "Markdown: a column after this one")
    (eemacs-markdown-table-delete-column "Table: Delete Column" . "Markdown: the cursor's column"))
  "The plain names of the commands here, as `eemacs-command-titles' has them.")

(defvar eemacs--md-seen nil "Non-nil once a Markdown file was opened: the command list has its commands from then on.")
(defun eemacs--md-add-titles (&rest _)
  ;; (the frontend sets the list when it is ready, which may be after a file is open)
  (when (and eemacs--md-seen (bound-and-true-p eemacs-command-titles) (not (assq 'eemacs-markdown-bold eemacs-command-titles)))
    (setq eemacs-command-titles (append eemacs-command-titles eemacs--md-titles))))
(advice-add 'eemacs-complete--plain-first :before #'eemacs--md-add-titles '((name . eemacs-markdown)))

(defvar eemacs-markdown-keys-map (make-sparse-keymap) "The keys that do more in Markdown.")
;; (among those that win over the modes' own keys, as Beginner mode's Tab and Enter are)
(defvar-local eemacs--md-keys nil "Non-nil where `eemacs-markdown-keys-map' has its say.")
(add-to-list 'emulation-mode-map-alists `((eemacs--md-keys . ,eemacs-markdown-keys-map)))

(defun eemacs--md-busy-p ()
  "Has something else the keys now: the popup, a snippet's places, or Vim's commands?"
  (or (bound-and-true-p eemacs-vim--commands) (bound-and-true-p eemacs-popup-mode) (bound-and-true-p eemacs-snippet-mode)))
(defun eemacs--md-key (map key command when)
  "KEY in MAP runs COMMAND where WHEN says so, and is what it was elsewhere."
  (define-key map (kbd key) `(menu-item "" ,command :filter ,(lambda (c) (and eemacs--md-on (not (eemacs--md-busy-p)) (funcall when) c)))))

(let ((m eemacs-markdown-keys-map)
      (selected (lambda () (and (bound-and-true-p eemacs-beginner) (use-region-p) (eemacs--md-prose-p (region-beginning))))))
  (dolist (k '("RET" "<return>")) (eemacs--md-key m k 'eemacs-markdown-enter #'eemacs--md-enter-does))
  (dolist (k '("TAB" "<tab>")) (eemacs--md-key m k 'eemacs-markdown-tab #'eemacs--md-tab-does))
  (dolist (k '("<backtab>" "S-<tab>" "S-TAB" "S-<iso-lefttab>")) (eemacs--md-key m k 'eemacs-markdown-backtab #'eemacs--md-tab-does))
  (dolist (k '("*" "_" "`" "~")) (eemacs--md-key m k 'eemacs-markdown-wrap selected))
  (eemacs--md-key m "C-b" 'eemacs-markdown-bold selected))
;; after Ctrl+K (Ctrl+I is Tab to a terminal)
(with-eval-after-load 'eemacs-zed-keys
  (defvar eemacs--ctrl-k-map)
  (pcase-dolist (`(,k . ,c) '(("i" . eemacs-markdown-italic) ("=" . eemacs-markdown-heading-deeper) ("-" . eemacs-markdown-heading-higher)
                              ("x" . eemacs-markdown-toggle-task)))
    (unless (lookup-key eemacs--ctrl-k-map (kbd k)) (eemacs--md-key eemacs--ctrl-k-map k c #'always))))

(setq eemacs-mc--each
      (append eemacs-mc--each '(eemacs-markdown-enter eemacs-markdown-tab eemacs-markdown-backtab eemacs-markdown-wrap eemacs-markdown-bold
                                eemacs-markdown-italic eemacs-markdown-code eemacs-markdown-strike eemacs-markdown-heading-deeper eemacs-markdown-heading-higher)))

;; a picture dropped on a Markdown text goes in it; other files open, as anywhere
(advice-add 'eemacs-drop-files :before-until
            (lambda (files id)
              (when-let* ((w (and id (eemacs--window id))) ((buffer-local-value 'eemacs--md-on (window-buffer w))) ((cl-every #'eemacs--md-picture-p files)))
                (select-window w)
                (eemacs-markdown-insert-files files)
                t))
            '((name . eemacs-markdown)))

(defun eemacs--md-setup ()
  "What a buffer of Markdown has."
  (setq eemacs--md-on t eemacs--md-seen t)
  (eemacs--md-add-titles)
  (setq eemacs--md-keys t)
  (setq-local eemacs--fold-column #'eemacs--md-fold-column)
  (add-hook 'completion-at-point-functions #'eemacs--md-complete nil t)
  (add-hook 'before-change-functions #'eemacs--md-before-change nil t)
  (add-hook 'after-change-functions #'eemacs--md-after-change nil t)
  (add-hook 'pre-command-hook #'eemacs--md-count-before nil t)
  (add-hook 'post-command-hook #'eemacs--md-count-after nil t)
  (add-hook 'post-command-hook #'eemacs--md-popup 95 t)
  (add-hook 'before-save-hook #'eemacs--md-toc-update nil t)
  (when (and buffer-file-name (< (buffer-size) 800000) (require 'flymake nil t))
    (add-hook 'flymake-diagnostic-functions #'eemacs--md-flymake nil t)
    (flymake-mode 1)))
(dolist (h '(eemacs-markdown-mode-hook markdown-ts-mode-hook markdown-mode-hook)) (add-hook h #'eemacs--md-setup))

(provide 'eemacs-markdown-edit)
;;; eemacs-markdown-edit.el ends here
