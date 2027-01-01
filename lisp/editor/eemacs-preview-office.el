;;; eemacs-preview-office.el --- workbooks, shown a sheet at a time  -*- lexical-binding: t -*-

;;; This program reads them itself, in a process of its own (src/office): a
;;; file made to break it can only end that.

(require 'cl-lib)
(require 'subr-x)

(defvar eemacs--self) (defvar eemacs--shown-as) (defvar eemacs--preview-process)
(declare-function eemacs--preview-say "eemacs-preview") (declare-function eemacs--menu-of "eemacs-frame-menus")

(defun eemacs--office-run (args then &optional apart)
  "Have this program read a file as ARGS say; THEN is called in this buffer with what it wrote, or with nil and why not.
What was asked for before is no longer wanted, unless one of them is APART."
  ;; (never the `eemacs' of PATH: an older one opens a window for words it doesn't know)
  (if (not eemacs--self) (funcall then nil "This eemacs doesn't know its own program, which reads it.")
   (let ((b (current-buffer)) (out (generate-new-buffer " *office*")) (why (generate-new-buffer " *office errors*")) (process-connection-type nil) p)
    (when (and (not apart) (process-live-p eemacs--preview-process)) (delete-process eemacs--preview-process))
    (setq p
          (make-process :name "eemacs-office" :buffer out :command (cons eemacs--self args) :connection-type 'pipe :noquery (not apart) :coding 'utf-8-unix
                        :stderr (make-pipe-process :name "eemacs-office-errors" :buffer why :noquery t :sentinel #'ignore)
                        :sentinel (lambda (p _e)
                                    (when (memq (process-status p) '(exit signal))
                                      (let ((mine (and (buffer-live-p b) (or apart (eq p (buffer-local-value 'eemacs--preview-process b))))) (fine (eql 0 (process-exit-status p))))
                                        (when (and mine (not fine)) (when-let* ((e (get-buffer-process why))) (accept-process-output e 0.2)))
                                        (let ((said (and mine fine (with-current-buffer out (buffer-string)))) (error (with-current-buffer why (string-trim (buffer-string)))))
                                          (kill-buffer out) (when-let* ((e (get-buffer-process why))) (delete-process e)) (kill-buffer why)
                                          (when mine (with-current-buffer b (funcall then said (if (string-empty-p error) "Reading it took too long." error))))))))))
    (unless apart (setq eemacs--preview-process p)))))
(defun eemacs--header-acts (acts)
  "ACTS, (LABEL . COMMAND) each, as pieces of a `header-line-format' to click on."
  (mapcar (lambda (a)
            (let ((map (make-sparse-keymap)))
              (define-key map [header-line mouse-1] (lambda (e) (interactive "e") (select-window (posn-window (event-start e))) (call-interactively (cdr a))))
              (propertize (concat " " (string-replace "%" "%%" (car a)) " ") 'local-map map 'mouse-face 'highlight 'help-echo (car a) 'face 'link)))
          acts))

;;; ── Workbooks ───────────────────────────────────────────────────────────

(defvar-local eemacs--sheets nil "The names of this workbook's sheets.")
(defvar-local eemacs--sheet 0 "Which of them is shown.")

(defun eemacs--sheets-trouble (why)
  (setq eemacs--shown-as 'document header-line-format nil)
  (eemacs--preview-say (current-buffer) (format "**This file can't be shown.** %s\n" why)))
(defun eemacs--sheets-line ()
  "The row of sheet names over a workbook; a click shows that sheet.
One string per name, so that a % in a name can't move the next one's look."
  (let ((i -1))
    (cons " " (mapcar (lambda (name)
                             (let ((n (setq i (1+ i))) (map (make-sparse-keymap)))
                               (define-key map [header-line mouse-1] (lambda (e) (interactive "e") (with-current-buffer (window-buffer (posn-window (event-start e))) (eemacs-show-sheet n))))
                               (propertize (concat " " (string-replace "%" "%%" (truncate-string-to-width name 30 nil nil "…")) " ") 'local-map map 'mouse-face 'highlight 'help-echo name
                                           'face (if (eql n eemacs--sheet) '(:inherit link :weight bold) 'shadow))))
                           eemacs--sheets))))
(defun eemacs-show-sheet (n)
  "Show sheet N, from 0, of this workbook."
  (interactive (list (let ((name (completing-read "Sheet: " (or eemacs--sheets (user-error "This isn't a workbook")) nil t))) (cl-position name eemacs--sheets :test #'equal))))
  (when (and n eemacs--sheets (<= 0 n) (< n (length eemacs--sheets)))
    (eemacs--office-run (list "--sheet" buffer-file-name (number-to-string n))
                        (lambda (text why)
                          (if (not text) (eemacs--sheets-trouble why)
                            (unless (eql n eemacs--sheet) (goto-char (point-min)))
                            (setq eemacs--sheet n eemacs--shown-as 'table header-line-format (and (cdr eemacs--sheets) (eemacs--sheets-line)))
                            (eemacs--preview-say (current-buffer) (if (string-empty-p text) "This sheet is empty\n" text)))
                          (force-mode-line-update)))))
(defun eemacs-next-sheet () "Show this workbook's next sheet." (interactive) (eemacs-show-sheet (1+ eemacs--sheet)))
(defun eemacs-previous-sheet () "Show this workbook's sheet before this one." (interactive) (eemacs-show-sheet (1- eemacs--sheet)))
(defun eemacs--sheets-show ()
  "Show this buffer's workbook, at the sheet it was at."
  (setq eemacs--shown-as 'table)
  (eemacs--office-run (list "--sheets" buffer-file-name)
                      (lambda (names why)
                        (setq eemacs--sheets (and names (split-string names "\n" t)))
                        (if eemacs--sheets (eemacs-show-sheet (min eemacs--sheet (1- (length eemacs--sheets))))
                          (eemacs--sheets-trouble (if names "This workbook has no sheets that can be shown." why))))))

(provide 'eemacs-preview-office)
;;; eemacs-preview-office.el ends here
