;;; eemacs-complete.el --- the minibuffer's candidate list, vertico-style  -*- lexical-binding: t -*-

;; While a minibuffer completes (M-x, C-x C-f, C-x b, any `completing-read'),
;; this keeps a sorted list of the candidates that match what's typed, using
;; Emacs's own `completion-styles', and a selection in it.  The frontends
;; draw the list under the prompt (or in the beginner's palette); the keys
;; are ordinary Lisp bindings in `eemacs-complete-map':
;;
;;   C-n / <down>   next          C-p / <up>     previous
;;   M-< / M->      first / last  <prior> <next> a page
;;   RET            accept the selected candidate (or what's typed, when
;;                  nothing matches or the input is a directory to enter)
;;   M-RET          accept exactly what's typed
;;   TAB            insert the selected candidate (enter a directory)
;;   DEL            in a file prompt after a "/": up one directory
;;
;; It is a global minor mode, on by default; turn it off and the plain Emacs
;; minibuffer (with *Completions*) is back.

(defgroup eemacs-complete nil "The minibuffer's candidate list." :group 'minibuffer)

(defcustom eemacs-complete-count 10
  "How many candidates the list shows at once."
  :type 'integer)

(defvar eemacs-complete--all nil "Every matching candidate, sorted.")
(defvar eemacs-complete--total 0)
(defvar eemacs-complete--index 0 "The selected candidate, or -1: what's typed.")
(defvar eemacs-complete--offset 0 "The first candidate shown.")
(defvar eemacs-complete--input nil "The input the list was computed for.")
(defvar eemacs-complete--base 0 "Length of the input part completion doesn't replace.")
(defvar eemacs-complete--category nil)
(defvar eemacs-complete--active nil "Non-nil in a minibuffer this mode drives.")
(defvar-local eemacs-complete-dynamic nil
  "A function of the input returning the candidates, already ordered.
When set (by a command, in its minibuffer), completion styles are not
used: the source decides what matches (a search, a server's answers).")
(defvar-local eemacs-complete-dynamic-category nil)

(defvar eemacs-beginner nil
  "Non-nil in eemacs's Beginner profile (`eemacs-zed-mode' is on).")

(defun eemacs-complete-escape ()
  "Escape: close the minibuffer for a beginner; a Meta prefix otherwise."
  (interactive)
  (if eemacs-beginner
      (abort-minibuffers)
    (setq unread-command-events (list 27))))

(defvar eemacs-complete-map
  (let ((m (make-sparse-keymap)))
    (define-key m (kbd "<escape>") #'eemacs-complete-escape)
    (define-key m (kbd "C-n") #'eemacs-complete-next)
    (define-key m (kbd "<down>") #'eemacs-complete-next)
    (define-key m (kbd "C-p") #'eemacs-complete-previous)
    (define-key m (kbd "<up>") #'eemacs-complete-previous)
    (define-key m (kbd "M-<") #'eemacs-complete-first)
    (define-key m (kbd "M->") #'eemacs-complete-last)
    (define-key m (kbd "<prior>") #'eemacs-complete-page-up)
    (define-key m (kbd "<next>") #'eemacs-complete-page-down)
    (define-key m (kbd "RET") #'eemacs-complete-exit)
    (define-key m (kbd "<return>") #'eemacs-complete-exit)
    (define-key m (kbd "M-RET") #'eemacs-complete-exit-input)
    (define-key m (kbd "TAB") #'eemacs-complete-insert)
    (define-key m (kbd "<tab>") #'eemacs-complete-insert)
    (define-key m (kbd "DEL") #'eemacs-complete-delete-backward)
    (define-key m (kbd "<backspace>") #'eemacs-complete-delete-backward)
    m)
  "Keys in a minibuffer with a candidate list.")

;;; Computing the list

(defun eemacs-complete--sort (cands input)
  "Shortest first after history order, as vertico does; exact prefix matches lead."
  (let* ((hist (and (not (eq minibuffer-history-variable t))
                    (boundp minibuffer-history-variable)
                    (symbol-value minibuffer-history-variable)))
         (rank (make-hash-table :test 'equal :size 256))
         (i 0))
    (while (and hist (< i 200))         ; recent history first, as vertico does
      (unless (gethash (car hist) rank) (puthash (car hist) i rank))
      (setq hist (cdr hist) i (1+ i)))
    (sort cands
          (lambda (a b)
            (let ((ra (gethash a rank)) (rb (gethash b rank)))
              (cond ((and ra rb) (< ra rb))
                    (ra t)
                    (rb nil)
                    (t (let ((pa (string-prefix-p input a)) (pb (string-prefix-p input b)))
                         (cond ((and pa (not pb)) t)
                               ((and pb (not pa)) nil)
                               ((/= (length a) (length b)) (< (length a) (length b)))
                               (t (string< a b)))))))))))

(defun eemacs-complete--sort-files (cands)
  "Directories first, then files, alphabetically; hidden ones last."
  (sort cands
        (lambda (a b)
          (let ((ha (string-prefix-p "." a)) (hb (string-prefix-p "." b))
                (da (string-suffix-p "/" a)) (db (string-suffix-p "/" b)))
            (cond ((not (eq ha hb)) hb)
                  ((not (eq da db)) da)
                  (t (string-lessp (downcase a) (downcase b))))))))

(defun eemacs-complete--compute ()
  (if eemacs-complete-dynamic
      (eemacs-complete--compute-dynamic)
    (eemacs-complete--compute-table)))

(defun eemacs-complete--compute-dynamic ()
  (let* ((input (minibuffer-contents-no-properties))
         (cands (condition-case err (funcall eemacs-complete-dynamic input)
                  (error (message "%s" (error-message-string err)) nil))))
    (setq eemacs-complete--all (vconcat cands)
          eemacs-complete--total (length cands)
          eemacs-complete--base 0
          eemacs-complete--input input
          eemacs-complete--category eemacs-complete-dynamic-category
          eemacs-complete--index (if cands 0 -1)
          eemacs-complete--offset 0)))

(defun eemacs-complete--compute-table ()
  (let* ((input (minibuffer-contents-no-properties))
         (pt (max 0 (- (point) (minibuffer-prompt-end))))
         (md (completion-metadata (substring input 0 (min pt (length input)))
                                  minibuffer-completion-table minibuffer-completion-predicate))
         (cands (condition-case nil
                    (completion-all-completions input minibuffer-completion-table
                                                minibuffer-completion-predicate pt md)
                  (error nil)))
         (last (last cands))
         (base (or (and last (cdr last)) 0)))
    (when last (setcdr last nil))
    (setq eemacs-complete--category (completion-metadata-get md 'category))
    (let ((sorter (completion-metadata-get md 'display-sort-function)))
      (setq cands (cond (sorter (funcall sorter cands))
                        ((eq eemacs-complete--category 'file)
                         (eemacs-complete--sort-files cands))
                        (t (eemacs-complete--sort cands (substring input base))))))
    ;; hidden files and ./ ../ last, as everyone expects
    (when (eq eemacs-complete--category 'file)
      (setq cands (delete "./" (delete "../" cands))))
    (when (and (eq eemacs-complete--category 'command) eemacs-beginner)
      (setq cands (eemacs-complete--plain-first cands (substring input base))))
    (setq eemacs-complete--all (vconcat cands)
          eemacs-complete--total (length cands)
          eemacs-complete--base base
          eemacs-complete--input input
          eemacs-complete--index (if (and (> (length cands) 0)
                                          (not (and minibuffer-completion-confirm
                                                    (equal input "")
                                                    (eq eemacs-complete--category 'file))))
                                     0 -1)
          eemacs-complete--offset 0)))

(defvar eemacs-command-titles nil
  "((SYMBOL TITLE . SUMMARY) ...): commands a beginner knows by a plain name
(\"Format Document\" for `eglot-format-buffer'), set by the frontend from
its command table.")

(defun eemacs-complete--plain-match (words entry)
  "Whether every word of WORDS is in ENTRY's title or summary: 0 for the
title alone, 1 with the summary, nil when one is in neither."
  (let ((title (downcase (cadr entry))) (all (downcase (concat (cadr entry) " " (cddr entry)))))
    (cond ((cl-every (lambda (w) (string-search w title)) words) 0)
          ((cl-every (lambda (w) (string-search w all)) words) 1))))

(defun eemacs-complete--plain-first (cands input)
  "CANDS with the commands whose plain name matches INPUT first, for a
beginner's palette: \"format\" finds Format Document before
`format-find-file'.  Commands only their name matches stay in the list.
With no INPUT, as Zed's palette: recently run commands, then the ones with
a plain name in the frontend's order, then everything else."
  (let ((words (split-string (downcase input) "[ -]+" t)))
    (if (not words)
        (let* ((hist (and (boundp minibuffer-history-variable)
                          (symbol-value minibuffer-history-variable)))
               (recent (seq-take (delete-dups (copy-sequence hist)) 8))
               (seen (make-hash-table :test 'equal :size 512))
               head)
          (dolist (c recent) (puthash c t seen) (push c head))
          (dolist (e eemacs-command-titles)
            (let ((name (symbol-name (car e))))
              (when (and (not (gethash name seen)) (commandp (car e)))
                (puthash name t seen) (push name head))))
          (setq head (nreverse head))
          ;; only those the table offers (the predicate may hide some)
          (let ((offered (make-hash-table :test 'equal :size (length cands))))
            (dolist (c cands) (puthash c t offered))
            (setq head (cl-remove-if-not (lambda (c) (gethash c offered)) head)))
          (nconc head (cl-remove-if (lambda (c) (gethash c seen)) cands)))
      (let (hits)
        (dolist (e eemacs-command-titles)
          (when (and (fboundp (car e)) (commandp (car e)))
            (when-let* ((rank (eemacs-complete--plain-match words e)))
              (push (cons rank (symbol-name (car e))) hits))))
        (setq hits (delete-dups (mapcar #'cdr (sort (nreverse hits) (lambda (a b) (< (car a) (car b)))))))
        (append hits (cl-remove-if (lambda (c) (member c hits)) cands))))))

(defun eemacs-complete--post-command ()
  (when (and eemacs-complete--active
             (not (equal (minibuffer-contents-no-properties) eemacs-complete--input)))
    (eemacs-complete--compute)))

;;; Moving

(defun eemacs-complete--goto (i)
  (let ((n eemacs-complete--total))
    (setq eemacs-complete--index (if (> n 0) (max 0 (min (1- n) i)) -1))
    (when (>= eemacs-complete--index 0)
      (cond ((< eemacs-complete--index eemacs-complete--offset)
             (setq eemacs-complete--offset eemacs-complete--index))
            ((>= eemacs-complete--index (+ eemacs-complete--offset eemacs-complete-count))
             (setq eemacs-complete--offset (1+ (- eemacs-complete--index eemacs-complete-count))))))))

(defun eemacs-complete-next (&optional n)
  "Select the next candidate (wrapping at the end)."
  (interactive "p")
  (let ((i (+ eemacs-complete--index (or n 1))))
    (eemacs-complete--goto (if (>= i eemacs-complete--total) 0 i))))

(defun eemacs-complete-previous (&optional n)
  "Select the previous candidate (wrapping at the start)."
  (interactive "p")
  (let ((i (- eemacs-complete--index (or n 1))))
    (eemacs-complete--goto (if (< i 0) (1- eemacs-complete--total) i))))

(defun eemacs-complete-first () (interactive) (eemacs-complete--goto 0))
(defun eemacs-complete-last () (interactive) (eemacs-complete--goto (1- eemacs-complete--total)))
(defun eemacs-complete-page-down () (interactive)
  (eemacs-complete--goto (+ eemacs-complete--index eemacs-complete-count)))
(defun eemacs-complete-page-up () (interactive)
  (eemacs-complete--goto (- eemacs-complete--index eemacs-complete-count)))

(defun eemacs-complete-select (i)
  "Select candidate I (a click)."
  (eemacs-complete--goto i))

;;; Accepting

(defun eemacs-complete--candidate ()
  "The full input the selected candidate stands for, or nil."
  (when (and (>= eemacs-complete--index 0) (< eemacs-complete--index eemacs-complete--total))
    (concat (substring eemacs-complete--input 0 (min eemacs-complete--base (length eemacs-complete--input)))
            (substring-no-properties (aref eemacs-complete--all eemacs-complete--index)))))

(defun eemacs-complete--replace (s)
  (delete-minibuffer-contents)
  (insert s))

(defun eemacs-complete-insert ()
  "Put the selected candidate in the minibuffer (TAB): enter a directory."
  (interactive)
  (let ((c (eemacs-complete--candidate)))
    (when c (eemacs-complete--replace c))))

(defun eemacs-complete-exit ()
  "Accept the selected candidate; a directory in a file prompt is entered."
  (interactive)
  (let ((c (eemacs-complete--candidate)))
    (cond
     ((and c (eq eemacs-complete--category 'file) (string-suffix-p "/" c)
           (not (equal c (minibuffer-contents-no-properties))))
      (eemacs-complete--replace c))            ; into the directory, keep reading
     (c (eemacs-complete--replace c) (exit-minibuffer))
     (t (eemacs-complete-exit-input)))))

(defun eemacs-complete-exit-input ()
  "Accept exactly what's typed (if the prompt takes any answer)."
  (interactive)
  (if (or minibuffer-completion-confirm (eq (bound-and-true-p minibuffer--require-match) t))
      (minibuffer-complete-and-exit)
    (exit-minibuffer)))

(defun eemacs-complete-accept (i)
  "Accept candidate I (a double click)."
  (eemacs-complete--goto i)
  (eemacs-complete-exit))

(defun eemacs-complete-delete-backward (n)
  "Delete a character; in a file prompt right after a \"/\", a whole directory."
  (interactive "p")
  (if (and (eq eemacs-complete--category 'file)
           (eq (char-before) ?/)
           (> (point) (1+ (minibuffer-prompt-end))))
      (let ((dir (file-name-directory (directory-file-name (minibuffer-contents-no-properties)))))
        (when dir (eemacs-complete--replace dir)))
    (delete-char (- n))))

;;; Setup

(defun eemacs-complete--yield-p ()
  "Is another completion UI on (vertico, icomplete/fido, ivy, helm, mct,
selectrum)?  Then the native list steps aside and that UI draws the
minibuffer itself."
  (or (bound-and-true-p vertico-mode) (bound-and-true-p icomplete-mode) (bound-and-true-p fido-mode)
      (bound-and-true-p ivy-mode) (bound-and-true-p helm-mode) (bound-and-true-p mct-mode)
      (bound-and-true-p selectrum-mode)))

(defun eemacs-complete--setup ()
  (when (and eemacs-complete-mode
             (not (eemacs-complete--yield-p))
             (or eemacs-complete-dynamic
                 (and minibuffer-completion-table (not (eq minibuffer-completion-table t)))))
    (setq-local eemacs-complete--active t)
    (setq-local eemacs-complete--input nil)
    (use-local-map (make-composed-keymap eemacs-complete-map (current-local-map)))
    (add-hook 'post-command-hook #'eemacs-complete--post-command nil t)
    (eemacs-complete--compute)))

(define-minor-mode eemacs-complete-mode
  "A vertical candidate list in every completing minibuffer."
  :global t :init-value t
  (if eemacs-complete-mode
      (add-hook 'minibuffer-setup-hook #'eemacs-complete--setup)
    (remove-hook 'minibuffer-setup-hook #'eemacs-complete--setup)))
(add-hook 'minibuffer-setup-hook #'eemacs-complete--setup)

;;; What the frontends draw

(defvar eemacs-command-wrappers nil
  "((EMACS-COMMAND . BEGINNER-COMMAND) ...): the command a beginner's key
runs in place of Emacs's (`eemacs-cut' for `kill-region'), set by the
frontend from its command table.")

(defun eemacs-complete--key-for (sym)
  "The key to show for command SYM.  Emacs's choice (`where-is-internal'
prefers ASCII sequences, so C-x C-f); with Zed's keys on, a single chord
wins instead (Ctrl+Shift+F, not M-s p), as Zed's palette shows, and a
command a beginner reaches through a wrapper shows the wrapper's key."
  (if (not (bound-and-true-p eemacs-zed-mode))
      (where-is-internal sym nil t)
    (let* ((wrapper (cdr (assq sym eemacs-command-wrappers)))
           (keys (cl-remove-if (lambda (k) (let ((e (aref k 0)))   ; menu-bar, remap, mouse
                                             (or (consp e)
                                                 (and (symbolp e)
                                                      (or (memq e '(menu-bar tool-bar tab-bar remap header-line mode-line))
                                                          (string-match-p "mouse\\|wheel" (symbol-name e)))))))
                               (append (and wrapper (where-is-internal wrapper nil nil))
                                       (where-is-internal sym nil nil)))))
      (or (cl-find-if (lambda (k) (= (length k) 1)) keys)
          (where-is-internal sym nil t)
          (and wrapper (where-is-internal wrapper nil t))))))

(defun eemacs-complete--annotate (cand)
  "Marginalia for CAND: a command's key and docstring, a buffer's mode/file."
  (pcase eemacs-complete--category
    ('command
     (let* ((sym (intern-soft cand))
            ;; the keys where the command would run: the window the palette
            ;; came from (the minibuffer filters the editor's keys out)
            (key (and sym (let ((w (minibuffer-selected-window)))
                            (if (window-live-p w)
                                (with-selected-window w
                                  (with-current-buffer (window-buffer w) (eemacs-complete--key-for sym)))
                              (eemacs-complete--key-for sym)))))
            (doc (and sym (fboundp sym)
                      (let ((d (ignore-errors (documentation sym t))))
                        (and d (car (split-string d "\n")))))))
       (list (or doc "") (and key (key-description key)))))
    ('buffer
     (let ((b (get-buffer cand)))
       (list (if b (with-current-buffer b
                     (concat (format-mode-line mode-name nil nil b)
                             (if buffer-file-name (concat "  " (abbreviate-file-name buffer-file-name)) "")))
               "")
             nil)))
    (_
     (let ((af (or (plist-get completion-extra-properties :annotation-function)
                   (completion-metadata-get
                    (completion-metadata "" minibuffer-completion-table minibuffer-completion-predicate)
                    'annotation-function))))
       (list (or (and af (ignore-errors (string-trim (or (funcall af cand) "")))) "") nil)))))

(defun eemacs-complete--matches (cand)
  "Indices of CAND's characters that matched (the faces completion put on;
for a dynamic source, where the input occurs in it)."
  (if eemacs-complete-dynamic
      (let ((case-fold-search (let ((case-fold-search nil)) (not (string-match-p "[[:upper:]]" eemacs-complete--input))))
            (input eemacs-complete--input) out)
        (when (and (> (length input) 0) (string-match (regexp-quote input) cand
                                                      (or (string-match "\\`[^:]+:[0-9]+:\\(?:[0-9]+:\\)?" cand) 0)))
          (let ((i (match-beginning 0)))
            (while (< i (match-end 0)) (push i out) (setq i (1+ i)))))
        (nreverse out))
    (eemacs-complete--face-matches cand)))

(defun eemacs-complete--face-matches (cand)
  "Indices of CAND's characters that matched (the faces completion put on)."
  (let ((out nil) (i 0) (n (length cand)))
    (while (< i n)
      (let ((f (get-text-property i 'face cand)))
        (when (or (eq f 'completions-common-part)
                  (and (listp f) (memq 'completions-common-part f)))
          (push i out)))
      (setq i (1+ i)))
    (nreverse out)))

(defun eemacs-complete--state ()
  "For the frontends: nil, or (TOTAL INDEX OFFSET CATEGORY ROWS) with ROWS
the shown candidates as (TEXT ANNOTATION KEY MATCHES)."
  (let ((mini (active-minibuffer-window)))
    (when mini
      (with-current-buffer (window-buffer mini)
        (when eemacs-complete--active
          (let ((rows nil)
                (end (min eemacs-complete--total (+ eemacs-complete--offset eemacs-complete-count))))
            (let ((i eemacs-complete--offset))
              (while (< i end)
                (let* ((c (aref eemacs-complete--all i))
                       (ann (eemacs-complete--annotate (substring-no-properties c))))
                  (push (list (substring-no-properties c) (car ann) (cadr ann) (eemacs-complete--matches c)) rows))
                (setq i (1+ i))))
            (list eemacs-complete--total eemacs-complete--index eemacs-complete--offset
                  (and eemacs-complete--category (symbol-name eemacs-complete--category))
                  (nreverse rows))))))))

(provide 'eemacs-complete)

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

(defun eemacs-search--lines (input root)
  "Matches of INPUT under ROOT as \"FILE:LINE:COL:TEXT\" (FILE relative).
Case-insensitive unless INPUT has an uppercase letter (smart case)."
  (when (>= (length input) 2)
    (let ((default-directory root) (out nil) (n 0))
      (with-temp-buffer
        (if (executable-find "rg")
            (call-process "rg" nil t nil "--vimgrep" "--smart-case" "--fixed-strings" "--max-columns" "300"
                          "--max-count" "50" "--color" "never" "--" input ".")
          (call-process "grep" nil t nil "-rniF" "-I" "--exclude-dir=.git" "--" input "."))
        (goto-char (point-min))
        (while (and (not (eobp)) (< n eemacs-search-max-results))
          (let ((line (buffer-substring-no-properties (line-beginning-position) (line-end-position))))
            (when (string-prefix-p "./" line) (setq line (substring line 2)))
            (push line out)
            (setq n (1+ n)))
          (forward-line 1)))
      (nreverse out))))

(defun eemacs-search--parse (c)
  "\"FILE:LINE[:COL]:TEXT\" -> (FILE LINE COL)."
  (when (string-match "\\`\\([^:]+\\):\\([0-9]+\\):\\(?:\\([0-9]+\\):\\)?" c)
    (list (match-string 1 c) (string-to-number (match-string 2 c))
          (if (match-string 3 c) (string-to-number (match-string 3 c)) 1))))

(defun eemacs-search-project (&optional initial)
  "Search every file in the project as you type; RET jumps to the match."
  (interactive)
  (let* ((root (eemacs-search--root))
         (pick (minibuffer-with-setup-hook
                   (lambda ()
                     (setq-local eemacs-complete-dynamic
                                 (lambda (input) (eemacs-search--lines input root)))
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
;;; eemacs-complete.el ends here
