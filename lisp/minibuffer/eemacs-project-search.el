;;; eemacs-project-search.el --- project search: every matching line, live  -*- lexical-binding: t -*-

;;; Project search: every line in the project matching what's typed, live
;;; (consult-ripgrep's shape), from ripgrep (or grep -rn without it).

(defcustom eemacs-search-max-results 400
  "Most matches project search lists."
  :type 'integer)

(defvar eemacs-search-history nil)

(defun eemacs-search--root ()
  (or (and (fboundp 'project-current) (project-current)
           (expand-file-name (project-root (project-current))))
      default-directory))

(defvar eemacs-search--root nil)

(defun eemacs-search--command (input)
  (if (executable-find "rg" t)
      (list "rg" "--line-number" "--column" "--no-heading" "--with-filename" "--smart-case" "--fixed-strings" "--max-columns" "300"
            "--max-count" "50" "--color" "never" "--" input ".")
    (list "grep" "-rnF" "-I" "--exclude-dir=.git" "--" input ".")))

(defun eemacs-search--lines (input)
  "Search for INPUT in the background: \"FILE:LINE:COL:TEXT\" lines (FILE
relative), handed to the list as they are found.  Case-insensitive unless
INPUT has an uppercase letter (smart case)."
  (when (process-live-p eemacs-search--proc) (delete-process eemacs-search--proc))
  (if (< (length input) 2) nil
    (let* ((default-directory eemacs-search--root) (mini (current-buffer)) (out nil) (n 0) (tail "") (shown 0.0)
           (show (lambda ()
                   (setq shown (float-time))
                   (when (and (buffer-live-p mini) eemacs-complete--active)
                     (with-current-buffer mini
                       (when (equal input (minibuffer-contents-no-properties))
                         (eemacs-complete--set-dynamic input (reverse out))))))))
      (setq eemacs-search--proc
            (make-process
             :name "eemacs-search" :file-handler t :buffer nil :noquery t :connection-type 'pipe
             :command (eemacs-search--command input)
             :filter (lambda (p text)
                       (when (and (eq p eemacs-search--proc) (< n eemacs-search-max-results))
                         (let ((lines (split-string (concat tail text) "\n")))
                           (setq tail (car (last lines)))
                           (dolist (l (butlast lines))
                             (when (< n eemacs-search-max-results)
                               (push (string-remove-prefix "./" l) out)
                               (setq n (1+ n)))))
                         (cond ((>= n eemacs-search-max-results) (delete-process p) (funcall show))
                               ;; the first ones at once, then a few times a second
                               ((> (- (float-time) shown) 0.1) (funcall show)))))
             :sentinel (lambda (p _)
                         (when (and (eq p eemacs-search--proc) (not (process-live-p p))) (funcall show)))))
      'pending)))

(defun eemacs-search--parse (c)
  "\"FILE:LINE[:COL]:TEXT\" -> (FILE LINE COL)."
  (when (string-match "\\`\\([^:]+\\):\\([0-9]+\\):\\(?:\\([0-9]+\\):\\)?" c)
    (list (match-string 1 c) (string-to-number (match-string 2 c))
          (if (match-string 3 c) (string-to-number (match-string 3 c)) 1))))

(defun eemacs-search-project (&optional initial)
  "Search every file in the project as you type; RET jumps to the match."
  (interactive)
  (let* ((root (setq eemacs-search--root (eemacs-search--root)))
         (pick (minibuffer-with-setup-hook
                   (lambda ()
                     (setq-local eemacs-complete-dynamic
                                 #'eemacs-search--lines)
                     (setq-local eemacs-complete-dynamic-category 'search))
                 (read-from-minibuffer "Search project: " initial nil nil 'eemacs-search-history)))
         (hit (eemacs-search--parse pick)))
    (if (not hit)
        (message "No match chosen")
      (push-mark nil t)
      (find-file (expand-file-name (nth 0 hit) root))
      (goto-char (point-min))
      (forward-line (1- (nth 1 hit)))
      (forward-char (min (1- (nth 2 hit)) (- (line-end-position) (point)))))))

(define-key global-map (kbd "M-s p") #'eemacs-search-project)

(provide 'eemacs-project-search)
;;; eemacs-project-search.el ends here
