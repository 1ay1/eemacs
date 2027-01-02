;;; eemacs-find-page.el --- Find in Project, a tab  -*- lexical-binding: t -*-

;;; Finding (and replacing) text in every file of a folder, in a tab of its
;;; own: what is looked for, what replaces it and which files, and under them
;;; the matches as they are found, a group a file.  ripgrep does the looking
;;; and the replacing, so what is replaced is exactly what is listed.  Its
;;; keys are ahead of the editor's: typing goes to the field that has the
;;; cursor, the arrows move in the results, Enter opens one.
;;;
;;; The window draws it (gui: find_page); it asks for nothing: the state below
;;; is sent when it changed (`eemacs-find-page--state').

(require 'cl-lib)
(require 'seq)
(defvar eemacs-beginner) (defvar eemacs-has-panels) (defvar eemacs--menu) (defvar eemacs--files-changed)
(defvar eemacs--project-replaced) (defvar eemacs--panel)

(defconst eemacs-find-page--buffer "Find in Project")
(defcustom eemacs-find-page-limit 2000
  "Most matches Find in Project lists."
  :type 'integer :group 'eemacs)

(defvar-local eemacs-find-page--here nil "Non-nil in the page's buffer: its keys are on.")
(put 'eemacs-find-page--here 'permanent-local t)

(defvar eemacs-find-page--fields (list (cons 'query "") (cons 'replace "") (cons 'files "")) "What is in each field.")
(defvar eemacs-find-page--field 'query "The field typing goes to.")
(defvar eemacs-find-page--at 0 "The cursor's place in it.")
(defvar eemacs-find-page--all nil "Non-nil: the field is selected whole, to type over.")
(defvar eemacs-find-page--case nil "Upper and lower case differ.")
(defvar eemacs-find-page--word nil "Whole words only.")
(defvar eemacs-find-page--regexp nil "What is looked for is a regular expression.")
(defvar eemacs-find-page--replacing nil "The field that replaces is out.")
(defvar eemacs-find-page--root nil "The project's folder.")
(defvar eemacs-find-page--dir nil "The folder looked in: the project's, or one in it.")

(defvar eemacs-find-page--found nil "((FILE MATCH...)...), sorted: MATCH is (LINE COL TEXT ((BEG END)...)).")
(defvar eemacs-find-page--count 0)
(defvar eemacs-find-page--more nil "Non-nil: there are more than the limit.")
(defvar eemacs-find-page--closed nil "The files whose matches are folded away.")
(defvar eemacs-find-page--rows nil "The rows shown, a vector: (FILE) or (FILE . MATCH).")
(defvar eemacs-find-page--selected -1)
(defvar eemacs-find-page--note "")
(defvar eemacs-find-page--proc nil)
(defvar eemacs-find-page--timer nil)
(defvar eemacs-find-page--tick 1)
(defvar eemacs-find-page--rows-tick 1 "Grows when the rows changed: they are sent only then.")
(defvar eemacs-find-page--sent '(0 . 0))

(defun eemacs-find-page--get (f) (alist-get f eemacs-find-page--fields))
(defun eemacs-find-page--changed () (cl-incf eemacs-find-page--tick))

;;; ── Looking ─────────────────────────────────────────────────────────────

(defun eemacs-find-page--globs ()
  "The files field (\"*.cpp, src/, !test\") as ripgrep's arguments."
  (mapcan (lambda (g)
            (let* ((not (string-prefix-p "!" g)) (g (if not (substring g 1) g))
                   ;; a bare word is a folder of that name, or a file with it in its name ("!test": neither)
                   (gs (cond ((string-suffix-p "/" g) (list (concat g "**")))
                             ((string-match-p "[*?[/.]" g) (list g))
                             (t (list (concat "**/" g "/**") (concat "**/*" g "*"))))))
              (mapcan (lambda (g) (list "--glob" (concat (if not "!" "") g))) gs)))
          (split-string (eemacs-find-page--get 'files) "[ ,]+" t)))

(defun eemacs-find-page--options ()
  (append (list (if eemacs-find-page--case "--case-sensitive" "--ignore-case"))
          (and eemacs-find-page--word '("--word-regexp"))
          (and (not eemacs-find-page--regexp) '("--fixed-strings"))))

(defun eemacs-find-page--chars (line bytes)
  "The character BYTES (UTF-8) into LINE is at."
  (if (= (length line) (string-bytes line)) bytes
    (length (decode-coding-string (substring (encode-coding-string line 'utf-8-unix) 0 bytes) 'utf-8-unix))))

(defun eemacs-find-page--match (line number spans)
  "A match for the list: LINE without its indentation, a long one from near its first span."
  (let* ((line (string-trim-right line "[\n\r]+"))
         (from (or (string-match "[^ \t]" line) 0))
         (first (caar spans))
         (from (if (> (- first from) 90) (- first 40) (min from first)))
         (cut (> from (or (string-match "[^ \t]" line) 0)))
         (text (substring line from (min (length line) (+ from 240))))
         (shift (- (if cut 1 0) from)))
    (list number first (replace-regexp-in-string "\t" " " (if cut (concat "…" text) text))
          (delq nil (mapcar (lambda (s) (let ((b (+ (car s) shift)) (e (+ (cadr s) shift)))
                                          (and (< b (+ 241 (if cut 1 0))) (> e b) (list b e))))
                            spans)))))

(defun eemacs-find-page--read-json (l found)
  "Line L of `rg --json', into the table FOUND.  Returns the matches it had."
  (let* ((o (ignore-errors (json-parse-string l :object-type 'plist :array-type 'list)))
         (d (plist-get o :data)))
    (if (not (equal (plist-get o :type) "match")) 0
      (let* ((file (plist-get (plist-get d :path) :text)) (line (plist-get (plist-get d :lines) :text))
             (subs (plist-get d :submatches)))
        (if (not (and file line subs)) 0   ; not text
          (push (eemacs-find-page--match
                 line (plist-get d :line_number)
                 (mapcar (lambda (s) (list (eemacs-find-page--chars line (plist-get s :start)) (eemacs-find-page--chars line (plist-get s :end)))) subs))
                (gethash (string-remove-prefix "./" file) found))
          (length subs))))))

(defun eemacs-find-page--read-grep (l found)
  "Line L of `grep -rnF', into FOUND."
  (if (not (string-match "\\`\\([^:]+\\):\\([0-9]+\\):" l)) 0
    (let* ((file (match-string 1 l)) (n (string-to-number (match-string 2 l))) (line (substring l (match-end 0)))
           (case-fold-search (not eemacs-find-page--case)) (q (regexp-quote (eemacs-find-page--get 'query))) (at 0) spans)
      (while (and (not (string-empty-p q)) (string-match q line at))
        (push (list (match-beginning 0) (match-end 0)) spans) (setq at (match-end 0)))
      (if (null spans) 0
        (push (eemacs-find-page--match line n (nreverse spans)) (gethash (string-remove-prefix "./" file) found))
        (length spans)))))

(defun eemacs-find-page--show (found count more)
  "Show what is in the table FOUND."
  (let (out)
    (maphash (lambda (f ms) (push (cons f (reverse ms)) out)) found)
    (setq eemacs-find-page--found (sort out (lambda (a b) (string< (car a) (car b))))
          eemacs-find-page--count count eemacs-find-page--more more)
    (eemacs-find-page--fill)))

(defun eemacs-find-page--fill ()
  "Work the rows out from what was found and what is folded."
  (let ((was (and (>= eemacs-find-page--selected 0) (< eemacs-find-page--selected (length eemacs-find-page--rows))
                  (aref eemacs-find-page--rows eemacs-find-page--selected)))
        rows)
    (dolist (f eemacs-find-page--found)
      (push (list (car f)) rows)
      (unless (member (car f) eemacs-find-page--closed)
        (dolist (m (cdr f)) (push (cons (car f) m) rows))))
    (setq eemacs-find-page--rows (vconcat (nreverse rows))
          eemacs-find-page--selected (or (and was (seq-position eemacs-find-page--rows was
                                                                (lambda (a b) (and (equal (car a) (car b)) (equal (cadr a) (cadr b))))))
                                         (if (> (length eemacs-find-page--rows) 1) 1 -1)))
    (cl-incf eemacs-find-page--rows-tick)
    (eemacs-find-page--changed)))

(defun eemacs-find-page--search ()
  "Look for what is typed, from the start.  What was found before stays
until there is something newer to show: the list never blinks."
  (when (timerp eemacs-find-page--timer) (cancel-timer eemacs-find-page--timer))
  (when (process-live-p eemacs-find-page--proc) (delete-process eemacs-find-page--proc))
  (setq eemacs-find-page--note "")
  (let ((query (eemacs-find-page--get 'query)) (found (make-hash-table :test 'equal)) (count 0) (tail "") (shown (float-time))
        (errors "") (json nil)
        (default-directory (file-name-as-directory (or eemacs-find-page--dir eemacs-find-page--root default-directory))))
    (setq json (and (executable-find "rg" t) t))
    (if (string-empty-p query) (eemacs-find-page--show found 0 nil)
      (setq eemacs-find-page--proc
            (make-process
             :name "eemacs-find-page" :file-handler t :buffer nil :noquery t :connection-type 'pipe
             :command (if json `("rg" "--json" ,@(eemacs-find-page--options) ,@(eemacs-find-page--globs) "--" ,query ".")
                        `("grep" "-rnF" "-I" ,@(unless eemacs-find-page--case '("-i")) ,@(and eemacs-find-page--word '("-w"))
                          "--exclude-dir=.git" "--" ,query "."))
             :filter (lambda (p text)
                       (when (eq p eemacs-find-page--proc)
                         (let ((lines (split-string (concat tail text) "\n")))
                           (setq tail (car (last lines)))
                           (dolist (l (butlast lines))
                             (when (< count eemacs-find-page-limit)
                               (if (string-prefix-p (if json "{" "./") l)
                                   (setq count (+ count (if json (eemacs-find-page--read-json l found) (eemacs-find-page--read-grep l found))))
                                 (setq errors (concat errors l "\n"))))))
                         (cond ((>= count eemacs-find-page-limit)
                                (setq eemacs-find-page--proc nil)
                                (delete-process p)
                                (eemacs-find-page--show found count t)
                                (run-with-timer 0 nil #'ignore))
                               ((and (> count 0) (> (- (float-time) shown) 0.12))
                                (setq shown (float-time))
                                (eemacs-find-page--show found count nil)
                                (run-with-timer 0 nil #'ignore)))))   ; have the frame drawn again
             :sentinel (lambda (p _)
                         (when (and (eq p eemacs-find-page--proc) (not (process-live-p p)))
                           (setq eemacs-find-page--proc nil)
                           (eemacs-find-page--show found count nil)
                           (when (and (= count 0) (= 2 (process-exit-status p)))
                             (setq eemacs-find-page--note
                                   (if (string-match "error: \\(.+\\)" errors) (concat "That pattern isn't complete: " (match-string 1 errors))
                                     "That pattern can't be searched for")))
                           (run-with-timer 0 nil #'ignore))))))
    (eemacs-find-page--changed)))

(defun eemacs-find-page--soon ()
  "Look, once typing pauses for a moment."
  (when (timerp eemacs-find-page--timer) (cancel-timer eemacs-find-page--timer))
  (setq eemacs-find-page--timer (run-with-timer 0.06 nil #'eemacs-find-page--search)))

;;; ── What the window draws ───────────────────────────────────────────────

(defun eemacs-find-page--says ()
  "The line over the results."
  (let ((files (length eemacs-find-page--found)) (n eemacs-find-page--count))
    (cond ((not (string-empty-p eemacs-find-page--note)) eemacs-find-page--note)
          ((string-empty-p (eemacs-find-page--get 'query)) "")
          ((> n 0) (format "%s%d %s in %d %s%s" (if eemacs-find-page--more "First " "") n (if (= n 1) "match" "matches")
                           files (if (= files 1) "file" "files")
                           (if eemacs-find-page--more " — type more to narrow it" "")))
          ((or (process-live-p eemacs-find-page--proc) (memq eemacs-find-page--timer timer-list)) "Looking…")
          (t "No results"))))

(defun eemacs-find-page--scope ()
  "The folder looked in, when it isn't the whole project."
  (and eemacs-find-page--dir eemacs-find-page--root (not (file-equal-p eemacs-find-page--dir eemacs-find-page--root))
       (directory-file-name (file-relative-name eemacs-find-page--dir eemacs-find-page--root))))

(defun eemacs-find-page--state ()
  "(TICK PAGE), PAGE only when it changed and is on screen: (QUERY REPLACE FILES
FIELD AT ALL CASE WORD REGEXP REPLACING SCOPE NOTE SELECTED ROWS-TICK ROWS),
ROWS (`same' when they are what was last sent) (KIND TEXT DETAIL CLOSED SPANS)."
  (let ((w (get-buffer-window eemacs-find-page--buffer)))
    (if (or (not w) (= (car eemacs-find-page--sent) eemacs-find-page--tick)) (list eemacs-find-page--tick nil)
      (let ((same (= (cdr eemacs-find-page--sent) eemacs-find-page--rows-tick)))
        (setq eemacs-find-page--sent (cons eemacs-find-page--tick eemacs-find-page--rows-tick))
        (list eemacs-find-page--tick
              (list (eemacs-find-page--get 'query) (eemacs-find-page--get 'replace) (eemacs-find-page--get 'files)
                    (pcase eemacs-find-page--field ('query 0) ('replace 1) ('files 2) (_ 3))
                    eemacs-find-page--at eemacs-find-page--all eemacs-find-page--case eemacs-find-page--word eemacs-find-page--regexp
                    eemacs-find-page--replacing (or (eemacs-find-page--scope) "") (eemacs-find-page--says) eemacs-find-page--selected
                    eemacs-find-page--rows-tick
                    (if same 'same
                      (mapcar (lambda (r)
                                (if (cdr r) (list 1 (nth 3 r) (number-to-string (nth 1 r)) nil (nth 4 r))
                                  (list 0 (car r) (number-to-string (apply #'+ (mapcar (lambda (m) (max 1 (length (nth 3 m))))
                                                                                       (cdr (assoc (car r) eemacs-find-page--found)))))
                                        (and (member (car r) eemacs-find-page--closed) t) nil)))
                              eemacs-find-page--rows))))))))

;;; ── The fields ──────────────────────────────────────────────────────────

(defun eemacs-find-page--put (text at)
  "The field that has the cursor now says TEXT, the cursor at AT."
  (let ((new (not (equal text (eemacs-find-page--get eemacs-find-page--field)))))
    (setf (alist-get eemacs-find-page--field eemacs-find-page--fields) text)
    (setq eemacs-find-page--at (max 0 (min at (length text))) eemacs-find-page--all nil)
    (when (and new (not (eq eemacs-find-page--field 'replace))) (eemacs-find-page--soon))
    (eemacs-find-page--changed)))

(defun eemacs-find-page--insert (s)
  (let* ((text (if eemacs-find-page--all "" (eemacs-find-page--get eemacs-find-page--field)))
         (at (min (if eemacs-find-page--all 0 eemacs-find-page--at) (length text))))
    (eemacs-find-page--put (concat (substring text 0 at) s (substring text at)) (+ at (length s)))))

(defun eemacs-find-page--cut (from to)
  "Take FROM..TO out of the field (all of it, when it is selected)."
  (let ((text (eemacs-find-page--get eemacs-find-page--field)))
    (if eemacs-find-page--all (eemacs-find-page--put "" 0)
      (let ((from (max 0 from)) (to (min to (length text))))
        (when (< from to) (eemacs-find-page--put (concat (substring text 0 from) (substring text to)) from))))))

(defun eemacs-find-page--word-start (text at)
  (let ((i at))
    (while (and (> i 0) (not (string-match-p "[[:alnum:]_]" (substring text (1- i) i)))) (setq i (1- i)))
    (while (and (> i 0) (string-match-p "[[:alnum:]_]" (substring text (1- i) i))) (setq i (1- i)))
    i))
(defun eemacs-find-page--word-end (text at)
  (let ((i at) (n (length text)))
    (while (and (< i n) (not (string-match-p "[[:alnum:]_]" (substring text i (1+ i))))) (setq i (1+ i)))
    (while (and (< i n) (string-match-p "[[:alnum:]_]" (substring text i (1+ i)))) (setq i (1+ i)))
    i))

(defun eemacs-find-page--go (at) (setq eemacs-find-page--at (max 0 (min at (length (eemacs-find-page--get eemacs-find-page--field)))) eemacs-find-page--all nil)
       (eemacs-find-page--changed))

(defun eemacs-find-page-type () "What is typed goes to the field." (interactive)
  (when (characterp last-command-event) (eemacs-find-page--insert (string last-command-event))))
(defun eemacs-find-page-paste () "Paste into the field." (interactive)
  (eemacs-find-page--insert (car (split-string (or (ignore-errors (substring-no-properties (current-kill 0 t))) "") "\n"))))
(defun eemacs-find-page-copy () "Copy the field, or the selected line." (interactive)
  (let ((s (eemacs-find-page--get eemacs-find-page--field)))
    (kill-new s) (message "Copied")))
(defun eemacs-find-page-cut () "Cut the field." (interactive)
  (eemacs-find-page-copy) (setq eemacs-find-page--all t) (eemacs-find-page--cut 0 0))
(defun eemacs-find-page-backspace () "Take a character back." (interactive)
  (eemacs-find-page--cut (1- eemacs-find-page--at) eemacs-find-page--at))
(defun eemacs-find-page-delete () "Delete the next character." (interactive)
  (eemacs-find-page--cut eemacs-find-page--at (1+ eemacs-find-page--at)))
(defun eemacs-find-page-backspace-word () "Take a word back." (interactive)
  (eemacs-find-page--cut (eemacs-find-page--word-start (eemacs-find-page--get eemacs-find-page--field) eemacs-find-page--at) eemacs-find-page--at))
(defun eemacs-find-page-left () (interactive) (eemacs-find-page--go (if eemacs-find-page--all 0 (1- eemacs-find-page--at))))
(defun eemacs-find-page-right () (interactive) (eemacs-find-page--go (if eemacs-find-page--all most-positive-fixnum (1+ eemacs-find-page--at))))
(defun eemacs-find-page-word-left () (interactive)
  (eemacs-find-page--go (eemacs-find-page--word-start (eemacs-find-page--get eemacs-find-page--field) eemacs-find-page--at)))
(defun eemacs-find-page-word-right () (interactive)
  (eemacs-find-page--go (eemacs-find-page--word-end (eemacs-find-page--get eemacs-find-page--field) eemacs-find-page--at)))
(defun eemacs-find-page-home () (interactive) (eemacs-find-page--go 0))
(defun eemacs-find-page-end () (interactive) (eemacs-find-page--go most-positive-fixnum))
(defun eemacs-find-page-select-all () "Select the field, to type over." (interactive)
  (setq eemacs-find-page--all (not (string-empty-p (eemacs-find-page--get eemacs-find-page--field)))) (eemacs-find-page--changed))

(defun eemacs-find-page-focus (field)
  "A click in field FIELD (0 what is looked for, 1 what replaces it, 2 which files)."
  (eemacs-find-page--leave-to-page)
  (setq eemacs-find-page--field (nth field '(query replace files)))
  (eemacs-find-page--go most-positive-fixnum)
  (eemacs-find-page-select-all))
(defun eemacs-find-page--next-field (step)
  (let* ((all (if eemacs-find-page--replacing '(query replace files) '(query files)))
         (i (or (seq-position all eemacs-find-page--field) 0)))
    (eemacs-find-page-focus (seq-position '(query replace files) (nth (mod (+ i step) (length all)) all)))))
(defun eemacs-find-page-next-field () "The next field." (interactive) (eemacs-find-page--next-field 1))
(defun eemacs-find-page-previous-field () "The field before." (interactive) (eemacs-find-page--next-field -1))

(defun eemacs-find-page-toggle (what)
  "Turn WHAT (`case', `word', `regexp', `replace', `scope') on or off."
  (eemacs-find-page--leave-to-page)
  (pcase what
    ('case (setq eemacs-find-page--case (not eemacs-find-page--case)))
    ('word (setq eemacs-find-page--word (not eemacs-find-page--word)))
    ('regexp (setq eemacs-find-page--regexp (not eemacs-find-page--regexp)))
    ('scope (setq eemacs-find-page--dir eemacs-find-page--root))
    ('replace (setq eemacs-find-page--replacing (not eemacs-find-page--replacing))
              (setq eemacs-find-page--field (if eemacs-find-page--replacing 'replace 'query))
              (eemacs-find-page--go most-positive-fixnum)))
  (if (eq what 'replace) (eemacs-find-page--changed) (eemacs-find-page--search)))
(defun eemacs-find-page-case () "Tell upper from lower case, or don't." (interactive) (eemacs-find-page-toggle 'case))
(defun eemacs-find-page-word () "Whole words only, or not." (interactive) (eemacs-find-page-toggle 'word))
(defun eemacs-find-page-regexp () "A regular expression, or plain text." (interactive) (eemacs-find-page-toggle 'regexp))
(defun eemacs-find-page-replacing () "Show the field that replaces, or hide it." (interactive) (eemacs-find-page-toggle 'replace))

;;; ── The results ─────────────────────────────────────────────────────────

(defun eemacs-find-page--leave-to-page ()
  "Make the page's window the selected one: a click on it did something."
  (when-let* ((w (get-buffer-window eemacs-find-page--buffer))) (unless (window-minibuffer-p) (select-window w))))

(defun eemacs-find-page--move (n)
  (let ((all (length eemacs-find-page--rows)))
    (when (> all 0)
      (setq eemacs-find-page--selected (max 0 (min (1- all) (+ eemacs-find-page--selected n))))
      (eemacs-find-page--changed))))
(defun eemacs-find-page-down () (interactive) (eemacs-find-page--move 1))
(defun eemacs-find-page-up () (interactive) (eemacs-find-page--move -1))
(defun eemacs-find-page-page-down () (interactive) (eemacs-find-page--move 15))
(defun eemacs-find-page-page-up () (interactive) (eemacs-find-page--move -15))

(defun eemacs-find-page--row (&optional i) (let ((i (or i eemacs-find-page--selected)))
                                             (and (>= i 0) (< i (length eemacs-find-page--rows)) (aref eemacs-find-page--rows i))))
(defun eemacs-find-page--file (r)
  (expand-file-name (car r) (or eemacs-find-page--dir eemacs-find-page--root)))

(defun eemacs-find-page--jump (r &optional side)
  "Open row R's file at its match, the match selected; with SIDE, in a pane beside."
  (let ((file (eemacs-find-page--file r)))
    (when side (select-window (split-window nil nil 'right)))
    (when (fboundp 'eemacs--nav-note) (eemacs--nav-note t))
    (if (fboundp 'eemacs--visit-preview) (eemacs--visit-preview file) (find-file file))
    (when (cdr r)
      (goto-char (point-min))
      (forward-line (1- (nth 1 r)))
      (let* ((bol (point)) (beg (min (+ bol (nth 2 r)) (line-end-position))) (span (car (nth 4 r)))
             (end (min (+ beg (if span (- (cadr span) (car span)) 0)) (line-end-position))))
        (goto-char end)
        (unless (= beg end) (push-mark beg t t) (setq deactivate-mark nil))
        (recenter)))
    (when (fboundp 'eemacs--nav-note) (eemacs--nav-note))))

(defun eemacs-find-page-open (&optional i)
  "Open the selected match (or row I: a file's row folds its matches away)."
  (interactive)
  (when i (eemacs-find-page--leave-to-page) (setq eemacs-find-page--selected i))
  (let ((r (eemacs-find-page--row)))
    (cond ((null r) (eemacs-find-page--search))
          ((and i (null (cdr r))) (eemacs-find-page-fold i))
          (t (eemacs-find-page--jump r)))))
(defun eemacs-find-page-fold (&optional i)
  "Fold file row I's matches away, or show them."
  (interactive)
  (when-let* ((r (eemacs-find-page--row i)))
    (setq eemacs-find-page--closed (if (member (car r) eemacs-find-page--closed) (delete (car r) eemacs-find-page--closed)
                                     (cons (car r) eemacs-find-page--closed))
          eemacs-find-page--selected (or (seq-position eemacs-find-page--rows (car r) (lambda (x f) (and (null (cdr x)) (equal (car x) f)))) 0))
    (eemacs-find-page--fill)))

;;; ── Replacing ───────────────────────────────────────────────────────────

(defun eemacs-find-page--replacement ()
  "What replaces a match, as ripgrep reads it.  With a pattern, \\1 (and $1)
is its first group, \\& all of the match, \\n a new line and \\t a tab, as in
the find bar; else every letter is itself."
  (let ((to (eemacs-find-page--get 'replace)))
    (if (not eemacs-find-page--regexp) (string-replace "$" "$$" to)
      (let ((out "") (i 0) (n (length to)))
        (while (< i n)
          (let ((c (aref to i)) (next (and (< (1+ i) n) (aref to (1+ i)))))
            (cond ((and (memq c '(?\\ ?$)) next (<= ?0 next ?9))
                   (let ((j (1+ i))) (while (and (< j n) (<= ?0 (aref to j) ?9)) (setq j (1+ j)))
                        (setq out (concat out "${" (substring to (1+ i) j) "}") i j)))
                  ((and (eq c ?\\) (eq next ?&)) (setq out (concat out "${0}") i (+ i 2)))
                  ((and (eq c ?\\) (memq next '(?n ?t))) (setq out (concat out (if (eq next ?n) "\n" "\t")) i (+ i 2)))
                  ((and (eq c ?\\) (eq next ?\\)) (setq out (concat out "\\") i (+ i 2)))
                  ((and (eq c ?$) (eq next ?{)) (let ((e (or (string-search "}" to i) (1- n)))) (setq out (concat out (substring to i (1+ e))) i (1+ e))))
                  ((eq c ?$) (setq out (concat out "$$") i (1+ i)))
                  (t (setq out (concat out (string c)) i (1+ i))))))
        out))))

(defun eemacs-find-page--replaced (text)
  "TEXT with every match replaced, by ripgrep: as the list has them."
  (let* ((to (eemacs-find-page--replacement))
         (coding-system-for-write 'utf-8-unix) (coding-system-for-read 'utf-8-unix)
         (out (with-temp-buffer
                (let ((status (apply #'eemacs-process-region text "rg" t
                                     `("--passthru" "--no-line-number" "--no-filename" "--color" "never" ,@(eemacs-find-page--options)
                                       "--replace" ,to "--" ,(eemacs-find-page--get 'query) "-"))))
                  (and (eql status 0) (buffer-string))))))
    ;; ripgrep ends the last line whether it was ended or not
    (if (and out (not (string-suffix-p "\n" text)) (string-suffix-p "\n" out)) (substring out 0 -1) out)))

(defun eemacs-find-page--replace-in (files)
  "Replace in FILES (as listed): open ones in their buffers, saved; the
others on disk.  Files with unsaved changes, or not UTF-8, are left alone."
  (let ((done nil) (n 0) (left 0))
    (dolist (rel files)
      (let* ((file (eemacs-find-page--file (list rel))) (open (find-buffer-visiting file))
             (matches (apply #'+ (mapcar (lambda (m) (max 1 (length (nth 3 m)))) (cdr (assoc rel eemacs-find-page--found))))))
        (condition-case nil
            (cond
             ((and open (buffer-modified-p open)) (setq left (1+ left)))
             (open
              (with-current-buffer open
                (let* ((before (save-restriction (widen) (buffer-substring-no-properties (point-min) (point-max)))) (after (eemacs-find-page--replaced before)))
                  (if (null after) (setq left (1+ left))
                    (let ((inhibit-message t) (p (point)))
                      (save-restriction (widen) (erase-buffer) (insert after) (goto-char (min p (point-max))))
                      (eemacs-save-as-is))
                    (push (list file before after) done) (setq n (+ n matches))))))
             (t
              (with-temp-buffer
                (set-buffer-multibyte nil)
                (insert-file-contents-literally file)
                (let* ((before (buffer-string)) (text (decode-coding-string before 'utf-8-unix))
                       (after (and (equal (encode-coding-string text 'utf-8-unix) before) (eemacs-find-page--replaced text))))
                  (if (null after) (setq left (1+ left))
                    (let ((bytes (encode-coding-string after 'utf-8-unix)) (coding-system-for-write 'no-conversion))
                      (erase-buffer) (insert bytes)
                      (write-region nil nil file nil 'silent)
                      (push (list file before bytes) done) (setq n (+ n matches))))))))
          (error (setq left (1+ left))))))
    (setq eemacs--project-replaced done)
    (cl-incf eemacs--files-changed)
    (eemacs-find-page--search)
    (setq eemacs-find-page--note
          (concat (format "Replaced %d %s in %d %s" n (if (= n 1) "match" "matches") (length done) (if (= 1 (length done)) "file" "files"))
                  (if (> left 0) (format "; %d %s left alone (unsaved changes, not plain text, or it couldn't be written)" left (if (= left 1) "file was" "files were")) "")
                  (if done ".  Ctrl+Z here takes it back." "")))
    (message "%s" eemacs-find-page--note)
    (eemacs-find-page--changed)))

(defun eemacs-find-page-replace (&optional i)
  "Replace every match listed, or those of row I's file."
  (interactive)
  (let ((r (and i (eemacs-find-page--row i))))
    (cond ((not (executable-find "rg")) (message "Replacing needs ripgrep (rg), which isn't installed"))
          ((null eemacs-find-page--found) (message "Nothing to replace"))
          ((process-live-p eemacs-find-page--proc) (message "Still looking; try again in a moment"))
          (r (eemacs-find-page--replace-in (list (car r))))
          (eemacs-find-page--more (message "There are more matches than are listed: narrow it first"))
          (t (let ((n eemacs-find-page--count) (files (length eemacs-find-page--found)))
               ;; (one file's are all in sight, beside what replaces them; a pattern's replacement isn't shown, so it is asked about)
               (when (or (and (= files 1) (not eemacs-find-page--regexp))
                         (equal "Replace" (eemacs--choose (format "Replace %d %s in %d %s?" n (if (= n 1) "match" "matches") files (if (= files 1) "file" "files")) "Replace" "Cancel")))
                 (eemacs-find-page--replace-in (mapcar #'car eemacs-find-page--found))))))))

;;; ── Its menu ────────────────────────────────────────────────────────────

(defun eemacs-find-page-menu (i)
  "A right click on row I."
  (eemacs-find-page--leave-to-page)
  (setq eemacs-find-page--selected i)
  (eemacs-find-page--changed)
  (when-let* ((r (eemacs-find-page--row i)))
    (let ((file (eemacs-find-page--file r)))
      (eemacs--menu-of
       `(("Open" ,(lambda () (eemacs-find-page--jump r)) "RET")
         ("Open to the Side" ,(lambda () (eemacs-find-page--jump r t)))
         nil
         ,@(and (cdr r) `(("Copy Line" ,(lambda () (kill-new (nth 3 r)) (message "Copied")))))
         ("Copy Path" ,(lambda () (kill-new file) (message "Copied %s" (abbreviate-file-name file))))
         nil
         ("Find Only in This Folder" ,(lambda () (eemacs-find-in-folder (file-name-directory file))))
         ("Leave This File Out" ,(lambda ()
                                   (setq eemacs-find-page--count (- eemacs-find-page--count (length (cdr (assoc (car r) eemacs-find-page--found))))
                                         eemacs-find-page--found (assoc-delete-all (car r) eemacs-find-page--found))
                                   (eemacs-find-page--fill)))
         ,@(and eemacs-find-page--replacing `(nil ("Replace in This File" ,(lambda () (eemacs-find-page-replace i))))))))))

;;; ── Keys, and the way in ────────────────────────────────────────────────

(defun eemacs-find-page-undo ()
  "Ctrl+Z on the page: take back the Replace it just did."
  (interactive)
  (if (not eemacs--project-replaced) (message "Nothing to undo here")
    (eemacs-undo-project-replace)
    (let ((said (current-message)))
      (eemacs-find-page--search)
      (setq eemacs-find-page--note said)
      (eemacs-find-page--changed)
      (when said (message "%s" said)))))

(defvar eemacs-find-page-map
  (let ((m (make-sparse-keymap)))
    (define-key m [remap self-insert-command] #'eemacs-find-page-type)
    (define-key m [remap undo] #'eemacs-find-page-undo)
    (dolist (b '((yank . eemacs-find-page-paste) (eemacs-paste . eemacs-find-page-paste) (eemacs-copy . eemacs-find-page-copy)
                 (eemacs-cut . eemacs-find-page-cut) (eemacs-select-all . eemacs-find-page-select-all)
                 (eemacs-replace . eemacs-find-page-replacing) (eemacs-find . eemacs-find-page-select-all)))
      (define-key m (vector 'remap (car b)) (cdr b)))
    (dolist (b '(("DEL" . eemacs-find-page-backspace) ("<backspace>" . eemacs-find-page-backspace)
                 ("<delete>" . eemacs-find-page-delete) ("<deletechar>" . eemacs-find-page-delete)
                 ("C-<backspace>" . eemacs-find-page-backspace-word)
                 ("<left>" . eemacs-find-page-left) ("<right>" . eemacs-find-page-right)
                 ("C-<left>" . eemacs-find-page-word-left) ("C-<right>" . eemacs-find-page-word-right)
                 ("<home>" . eemacs-find-page-home) ("<end>" . eemacs-find-page-end)
                 ("<down>" . eemacs-find-page-down) ("<up>" . eemacs-find-page-up)
                 ("<next>" . eemacs-find-page-page-down) ("<prior>" . eemacs-find-page-page-up)
                 ("RET" . eemacs-find-page-open) ("<return>" . eemacs-find-page-open)
                 ("C-M-<return>" . eemacs-find-page-replace) ("M-RET" . eemacs-edit-results) ("M-<return>" . eemacs-edit-results)
                 ("TAB" . eemacs-find-page-next-field) ("<tab>" . eemacs-find-page-next-field)
                 ("<backtab>" . eemacs-find-page-previous-field) ("S-<tab>" . eemacs-find-page-previous-field)
                 ("M-c" . eemacs-find-page-case) ("M-w" . eemacs-find-page-word) ("M-r" . eemacs-find-page-regexp)
                 ("<escape>" . eemacs-find-page-select-all)))
      (define-key m (kbd (car b)) (cdr b)))
    m)
  "The page's keys, ahead of the editor's own.")
(add-to-list 'emulation-mode-map-alists `((eemacs-find-page--here . ,eemacs-find-page-map)))

(defun eemacs-find-page--p () "Does this frontend draw the page?" (and eemacs-beginner (bound-and-true-p eemacs-has-panels)))

(defun eemacs-find-page (&optional dir replace)
  "Find in Project, in its tab: in DIR (the project's folder), with what is
selected already typed; with REPLACE, ready to replace."
  (let ((word (and (use-region-p) (not buffer-read-only)
                   (let ((s (buffer-substring-no-properties (region-beginning) (region-end)))) (and (not (string-search "\n" s)) s))))
        (root (file-name-as-directory (expand-file-name (eemacs-search--root))))
        (b (get-buffer-create eemacs-find-page--buffer)))
    (with-current-buffer b
      (unless eemacs-find-page--here
        (let ((inhibit-read-only t)) (erase-buffer) (insert "Find in Project\n\nThe window draws this page.\n"))
        ;; (no major mode of its own: `special-mode' has letters for commands)
        (setq eemacs-find-page--here t buffer-read-only t buffer-undo-list t truncate-lines t)
        (set-buffer-modified-p nil))
      (setq default-directory root))
    (unless (equal root eemacs-find-page--root) (setq eemacs-find-page--found nil eemacs-find-page--closed nil))
    (setq eemacs-find-page--root root eemacs-find-page--dir (if dir (file-name-as-directory (expand-file-name dir)) root))
    (eemacs-show-page eemacs-find-page--buffer)
    (when word (setf (alist-get 'query eemacs-find-page--fields) word) (setq eemacs-find-page--regexp nil))
    (when replace (setq eemacs-find-page--replacing t))
    (setq eemacs-find-page--field (if (and replace (not (string-empty-p (eemacs-find-page--get 'query)))) 'replace 'query)
          eemacs-find-page--at (length (eemacs-find-page--get eemacs-find-page--field))
          eemacs-find-page--sent '(0 . 0))
    (eemacs-find-page-select-all)
    (eemacs-find-page--search)))

(defun eemacs-find-page-for (text)
  "Find TEXT in the project."
  (if (not (eemacs-find-page--p)) (eemacs-search-project text)
    (setf (alist-get 'query eemacs-find-page--fields) text)
    (setq eemacs-find-page--regexp nil)
    (deactivate-mark)
    (eemacs-find-page)))

(defun eemacs-find-in-folder (&optional dir)
  "Find text in the files of DIR: this file's folder, or the one clicked."
  (interactive)
  (let ((dir (or dir (and buffer-file-name (file-name-directory buffer-file-name)) default-directory)))
    (if (eemacs-find-page--p) (eemacs--leave-prompt (eemacs-find-page dir))
      (let ((default-directory dir)) (cl-letf (((symbol-function 'eemacs-search--root) (lambda () dir))) (eemacs-search-project))))))

(advice-add 'eemacs-search-project :around
            (lambda (f &rest args)
              (if (and (eemacs-find-page--p) (null (car args)) (not (eq this-command 'eemacs-search-project-picker)))
                  (eemacs-find-page)
                (apply f args)))
            '((name . eemacs-find-page)))
(advice-add 'eemacs-replace-in-project :around
            (lambda (f &rest args) (if (eemacs-find-page--p) (eemacs-find-page nil t) (apply f args)))
            '((name . eemacs-find-page)))

(provide 'eemacs-find-page)
;;; eemacs-find-page.el ends here
