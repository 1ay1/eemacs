;;; eemacs-preview-database.el --- the tables of a database  -*- lexical-binding: t -*-

;;; An SQLite database: its tables with how many rows each has and its columns.
;;; A click shows a table's rows as a table, a piece at a time, so that one of
;;; millions opens as fast as a small one.  This program reads it itself, in a
;;; process of its own (src/office/database.cpp), and never writes to it.

(require 'cl-lib)
(require 'subr-x)

(defvar eemacs--viewer-menu) (defvar eemacs--shown-as) (defvar eemacs--self)
(declare-function eemacs--preview-say "eemacs-preview") (declare-function eemacs-viewer-mode "eemacs-preview")
(declare-function eemacs--office-run "eemacs-preview-office")
(declare-function eemacs--header-acts "eemacs-preview-office")

(defconst eemacs--database-piece 10000 "How many rows of a table are shown at a time.")
(defvar-local eemacs--tables nil "This database's tables: (NAME COUNT COLUMNS VIEW) each; COUNT is as `--tables' writes it.")
(defvar-local eemacs--tables-note nil "What isn't shown of it.")
(defvar-local eemacs--table nil "Which table's rows are shown; nil is the list of them.")
(defvar-local eemacs--table-from 0 "The row the piece shown starts with.")
(defvar-local eemacs--table-only "" "Only the rows with this in them are shown.")

(defvar eemacs-database-mode-map
  (let ((m (make-sparse-keymap)))
    (define-key m "/" #'eemacs-database-find)
    (define-key m "t" #'eemacs-database-tables)
    (define-key m "]" #'eemacs-database-later) (define-key m "[" #'eemacs-database-earlier)
    m))
(define-derived-mode eemacs-database-mode eemacs-viewer-mode "Database" "The tables of a database, to look at."
  (setq truncate-lines t)
  (setq-local eemacs--viewer-menu #'eemacs--database-menu))

(defun eemacs--database-count (count)
  "COUNT, as `--tables' writes it, for people."
  (let* ((about (string-prefix-p "~" count)) (n (string-remove-prefix "~" count)))
    (if (equal n "?") "" (while (string-match "\\`\\(.*[0-9]\\)\\([0-9]\\{3\\}\\)" n) (setq n (replace-match "\\1,\\2" t nil n)))
      (concat (if about "about " "") n (if (equal n "1") " row" " rows")))))

(defun eemacs--database-draw ()
  "Write the list of tables."
  (setq eemacs--table nil eemacs--shown-as 'list)
  (let* ((inhibit-read-only t) (wide 12) (n -1))
    (dolist (x eemacs--tables) (setq wide (max wide (min 48 (string-width (car x))))))
    (erase-buffer)
    (when eemacs--tables-note (insert (propertize eemacs--tables-note 'face 'warning) "\n\n"))
    (dolist (x eemacs--tables)
      (pcase-let ((`(,name ,count ,columns ,view) x) (at (point)) (i (setq n (1+ n))))
        (insert name (make-string (max 2 (- (+ wide 2) (string-width name))) ?\s)
                (format "%18s   " (if view "made from others" (eemacs--database-count count))) columns)
        (make-text-button at (point) 'face nil 'mouse-face 'highlight 'follow-link t 'help-echo nil 'action (lambda (_) (eemacs-database-show i)))
        (put-text-property at (+ at (length name)) 'face 'font-lock-function-name-face)
        (put-text-property (+ at (length name)) (point) 'face 'shadow)
        (insert "\n")))
    (unless eemacs--tables (insert "There are no tables in this database.\n"))
    (goto-char (point-min))
    (set-buffer-modified-p nil)
    (setq header-line-format (let ((n (length eemacs--tables))) (format " %d %s. Click one to see its rows." n (if (= n 1) "table" "tables"))))
    (force-mode-line-update)))

(defun eemacs--database-show ()
  "Show this buffer's database: its tables, or the rows it was at."
  (unless (derived-mode-p 'eemacs-database-mode) (eemacs-database-mode))
  (unless eemacs--tables (setq eemacs--shown-as 'list) (eemacs--preview-say (current-buffer) "Reading the database…\n"))
  (let ((name (car (and eemacs--table (nth eemacs--table eemacs--tables)))))
    (eemacs--office-run
     (list "--tables" (expand-file-name buffer-file-name))
     (lambda (text why)
       (if (not text) (eemacs--database-trouble why)
         (let* ((end (string-search "\n" text)) (note (substring text 0 end)))
           (setq eemacs--tables-note (and (not (equal note "")) note)
                 eemacs--tables (mapcar (lambda (line) (pcase-let ((`(,kind ,count ,name ,columns) (split-string line "\t"))) (list name count columns (equal kind "v"))))
                                        (split-string (substring text end) "\n" t)))
           (let ((again (and name (cl-position name eemacs--tables :key #'car :test #'equal))))
             (if again (eemacs--database-rows again eemacs--table-from eemacs--table-only) (eemacs--database-draw)))))))))
(defun eemacs--database-trouble (why)
  (setq eemacs--tables nil eemacs--table nil eemacs--shown-as 'list header-line-format nil)
  (eemacs--preview-say (current-buffer) (format "This database can't be shown.\n\n%s\n" why))
  (force-mode-line-update))

(defun eemacs--database-rows (n from only)
  "Show the rows of table N from row FROM on, those with ONLY in them."
  (eemacs--office-run
   (list "--table-rows" (expand-file-name buffer-file-name) (number-to-string n) (number-to-string from) (number-to-string eemacs--database-piece) only)
   (lambda (text why)
     (if (not text) (message "%s" why)
       (setq eemacs--table n eemacs--table-from from eemacs--table-only only eemacs--shown-as 'table)
       (eemacs--preview-say (current-buffer) text)
       (goto-char (point-min))
       (setq header-line-format (eemacs--database-line))
       (force-mode-line-update)))))
(defun eemacs--database-line ()
  "The row over a table's rows: the way back, which rows these are, and the way on."
  (let* ((x (nth eemacs--table eemacs--tables)) (count (cadr x)) (total (and (string-match-p "\\`[0-9]+\\'" count) (string-to-number count)))
         (found (not (equal eemacs--table-only ""))) (to (+ eemacs--table-from eemacs--database-piece)))
    `(" " ,@(eemacs--header-acts `(("All Tables" . eemacs-database-tables) ("Find…" . eemacs-database-find)
                                   ,@(when found '(("Show All" . eemacs-database-all)))
                                   ,@(when (> eemacs--table-from 0) '(("Earlier" . eemacs-database-earlier)))
                                   ,@(when (or found (nth 3 x) (not total) (< to total)) '(("Later" . eemacs-database-later)))))
      ,(string-replace "%" "%%"
                       (concat "   " (car x) ": "
                               (cond (found (format "rows with “%s” in them%s" eemacs--table-only (if (> eemacs--table-from 0) (format ", from the %dth on" (1+ eemacs--table-from)) "")))
                                     ((and total (<= total eemacs--database-piece)) (eemacs--database-count count))
                                     (t (concat (format "from row %s on" (car (split-string (eemacs--database-count (number-to-string (1+ eemacs--table-from))))))
                                                (if (equal count "?") "" (concat ", of " (eemacs--database-count count)))))))))))

(defun eemacs-database-show (n)
  "Show the rows of table N, from 0, of this database."
  (interactive (list (cl-position (completing-read "Table: " (or (mapcar #'car eemacs--tables) (user-error "There are no tables here")) nil t) eemacs--tables :key #'car :test #'equal)))
  (when n (eemacs--database-rows n 0 "")))
(defun eemacs-database-tables () "Show the list of this database's tables." (interactive) (eemacs--database-draw))
(defun eemacs--database-in-table () (or eemacs--table (user-error "Open a table first")))
(defun eemacs-database-later () "Show the rows after these." (interactive)
  (eemacs--database-rows (eemacs--database-in-table) (+ eemacs--table-from eemacs--database-piece) eemacs--table-only))
(defun eemacs-database-earlier () "Show the rows before these." (interactive)
  (eemacs--database-rows (eemacs--database-in-table) (max 0 (- eemacs--table-from eemacs--database-piece)) eemacs--table-only))
(defun eemacs-database-all () "Show all rows again." (interactive) (eemacs--database-rows (eemacs--database-in-table) 0 ""))
(defun eemacs-database-find (what)
  "Show only this table's rows with WHAT in them, wherever in the table they are; all of them when it is empty."
  (interactive (progn (eemacs--database-in-table) (list (read-string "Rows with this in them: " eemacs--table-only))))
  (eemacs--database-rows (eemacs--database-in-table) 0 (string-trim what)))
(defun eemacs--database-menu ()
  "What a right click offers."
  `(,@(when (button-at (point)) `(("Show Its Rows" ,(lambda () (button-activate (button-at (point)))) "RET") nil))
    ,@(when eemacs--table `(("All Tables" ,#'eemacs-database-tables) ("Find…" ,(lambda () (call-interactively #'eemacs-database-find))) nil))))

(eemacs--only-in 'eemacs-database-mode '(eemacs-database-show eemacs-database-tables eemacs-database-later eemacs-database-earlier eemacs-database-all eemacs-database-find)
                 "This isn't a database")

(provide 'eemacs-preview-database)
;;; eemacs-preview-database.el ends here
