;;; eemacs-complete.el --- the minibuffer's list of candidates, vertico-style  -*- lexical-binding: t -*-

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
(defvar eemacs-complete--recent 0 "How many of the first commands listed are there for having been run lately.")
(defvar eemacs-complete--active nil "Non-nil in a minibuffer this mode drives.")
(defvar-local eemacs-complete-dynamic nil
  "A function of the input returning the candidates, already ordered.
When set (by a command, in its minibuffer), completion styles are not
used: the source decides what matches (a search, a server's answers).")
(defvar-local eemacs-complete-dynamic-category nil)
(defvar-local eemacs-complete--answered nil "(INPUT) whose dynamic candidates are shown.")
(defvar eemacs-search--proc nil)
(defvar eemacs-files--proc nil)

(defvar eemacs-beginner nil
  "Non-nil in eemacs's Beginner profile (`eemacs-zed-mode' is on).")
(declare-function eemacs--plain-title "eemacs-key-hints")

(defun eemacs-complete-escape ()
  "Escape: close the minibuffer for a beginner; a Meta prefix otherwise."
  (interactive)
  (if eemacs-beginner
      (when (active-minibuffer-window) (abort-minibuffers))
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
    ;; Emacs's Space and ? complete a word and list completions: a beginner
    ;; typing "Open File" got "OpenFile", which nothing matches
    (dolist (k '("SPC" "?"))
      (define-key m (kbd k) '(menu-item "" self-insert-command
                                        :filter (lambda (c) (and (bound-and-true-p eemacs-beginner) c)))))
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
    ;; sorted by built-in comparisons (stable: by name, then by length), then
    ;; split: a Lisp predicate over every command took 0.1 s per palette
    (let (ranked prefixed rest)
      (dolist (c (sort (sort cands #'string<) :key #'length))
        (cond ((gethash c rank) (push c ranked))
              ((string-prefix-p input c) (push c prefixed))
              (t (push c rest))))
      (nconc (sort ranked :key (lambda (c) (gethash c rank)))
             (nreverse prefixed) (nreverse rest)))))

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
    ;; `pending': the last answer stays until the new one comes
    (if (eq cands 'pending) (setq eemacs-complete--input input)
      (eemacs-complete--set-dynamic input cands))))

(defun eemacs-complete--set-dynamic (input cands)
  "Show CANDS, the answer for INPUT; more of the same answer keeps the selection."
  (let ((more (and eemacs-complete--answered (equal (car eemacs-complete--answered) input)
                   (> eemacs-complete--index 0))))
    (setq eemacs-complete--answered (list input)
          eemacs-complete--all (vconcat cands)
          eemacs-complete--total (length cands)
          eemacs-complete--base 0
          eemacs-complete--input input
          eemacs-complete--category eemacs-complete-dynamic-category)
    (unless more
      (setq eemacs-complete--index (if cands 0 -1)
            eemacs-complete--offset 0))))

(defvar eemacs-complete--commands nil
  "(KEY . NAMES): every command, sorted, as the palette opens with them.")
(defun eemacs-complete--commands-key ()
  "Non-nil when the palette just opened on every command: what the list
depends on.  (One defined since by hand is found as soon as you type.)"
  (and eemacs-beginner (equal (minibuffer-prompt) "M-x ") (null read-extended-command-predicate)
       (list (length features) (length load-history))))

(defvar read-extended-command-predicate)
(defun eemacs-complete--warm ()
  "Make the palette's list of commands before it is first opened: finding
them among every symbol, and leaving Emacs's jargon out, was 0.1 s at the
first Ctrl+Shift+P."
  (when (and eemacs-beginner (null eemacs-complete--commands)
             (null (bound-and-true-p read-extended-command-predicate))
             (not (input-pending-p)) (not (active-minibuffer-window)))
    (let ((minibuffer-history-variable 'extended-command-history))
      (setq eemacs-complete--commands
            (cons (list (length features) (length load-history))
                  (eemacs-complete--plain-only
                   (eemacs-complete--sort (all-completions "" obarray #'commandp) "")))))
    (dolist (c (cdr eemacs-complete--commands)) (when (string-prefix-p "eemacs-" c) (eemacs-complete--place c)))))
(unless noninteractive (run-with-idle-timer 2 nil #'eemacs-complete--warm))

(defun eemacs-complete--compute-table ()
  (let* ((key (and (string-empty-p (minibuffer-contents-no-properties)) (eemacs-complete--commands-key)))
         (known (and key (equal key (car eemacs-complete--commands)) (cdr eemacs-complete--commands))))
    (if known
        (let ((cands (eemacs-complete--plain-first (copy-sequence known) "")))
          (setq eemacs-complete--category 'command
                eemacs-complete--all (vconcat cands)
                eemacs-complete--total (length cands)
                eemacs-complete--base 0
                eemacs-complete--input ""
                eemacs-complete--index 0
                eemacs-complete--offset 0))
      (eemacs-complete--compute-table-1 key))))

(defun eemacs-complete--compute-table-1 (key)
  (let* ((input (minibuffer-contents-no-properties))
         (pt (max 0 (- (point) (minibuffer-prompt-end))))
         (md (completion-metadata (substring input 0 (min pt (length input)))
                                  minibuffer-completion-table minibuffer-completion-predicate))
         (command (eq (completion-metadata-get md 'category) 'command))
         ;; The palette's own list, made when it opened (every command a beginner is
         ;; shown), is what a letter narrows: asking each of Emacs's 60 000 symbols
         ;; whether it is a command, and each command's name whether it is jargon, at
         ;; every key was 20 ms a letter.
         (known (and command eemacs-beginner (not key) (cdr eemacs-complete--commands)
                     (equal (eemacs-complete--commands-key) (car eemacs-complete--commands))
                     (cdr eemacs-complete--commands)))
         (all (lambda (table pred)
                ;; (a beginner's "Calculator" finds `calculator': nobody types a command's name in its own case)
                (let ((completion-ignore-case (or completion-ignore-case (and eemacs-beginner command))))
                  (condition-case nil
                      (completion-all-completions input table pred pt md)
                    (error nil)))))
         ;; (nothing in the list: a command defined since, by hand, is still found)
         (cands (or (and known (funcall all known nil))
                    (progn (setq known nil)
                           (funcall all minibuffer-completion-table minibuffer-completion-predicate))))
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
      ;; (nor the lock on a file being edited, ".#main.py": a link to nowhere)
      (setq cands (seq-remove (lambda (c) (string-prefix-p ".#" c)) (delete "./" (delete "../" cands)))))
    (when eemacs-beginner (setq cands (delete "*Rescan*" cands)))
    (when (and eemacs-beginner (eq eemacs-complete--category 'command) (not known))
      (setq cands (eemacs-complete--plain-only cands)))
    (when (and key cands (eq eemacs-complete--category 'command))
      (setq eemacs-complete--commands (cons key (copy-sequence cands))))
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
          eemacs-complete--offset 0)
    ;; a list whose selection is tried on (themes) starts on the one in use
    (when (and (eq eemacs-complete--category 'theme) (equal input "") minibuffer-default)
      (when-let* ((i (seq-position cands (if (consp minibuffer-default) (car minibuffer-default) minibuffer-default))))
        (eemacs-complete--goto i)
        (setq eemacs-complete--offset (max 0 (min (- i 2) (- (length cands) eemacs-complete-count))))))))

(defvar eemacs-command-titles nil
  "((SYMBOL TITLE . SUMMARY) ...): commands a beginner knows by a plain name
(\"Format Document\" for `eglot-format-buffer'), set by the frontend from
its command table.")

(defun eemacs-complete--plain-match (words entry)
  "How well WORDS find ENTRY, less is better, or nil: its whole title, its
beginning, words of it begun, letters inside them, the title's letters in
order from a word's start (\"savas\", \"thm\"), words begun in its summary."
  (let* ((title (downcase (cadr entry))) (typed (string-join words " "))
         (starts (lambda (s) (lambda (w) (string-match-p (concat "\\(?:\\`\\|[^[:alnum:]]\\)" (regexp-quote w)) s)))))
    (cond ((equal words (split-string title "[ …-]+" t)) -100)
          ((string-prefix-p typed title) -50)
          ((cl-every (funcall starts title) words) 0)
          ((cl-every (lambda (w) (string-search w title)) words) 100)
          ((let ((letters (string-join words "")))
             (and (> (length letters) 1)
                  (string-match (concat "\\(?:\\`\\|[^[:alnum:]]\\)"
                                        (mapconcat (lambda (c) (regexp-quote (string c))) letters ".*?"))
                                title)
                  ;; (the closer together the letters, the better)
                  (+ 200 (min 99 (- (match-end 0) (match-beginning 0)))))))
          ((cl-every (funcall starts (downcase (or (cddr entry) ""))) words) 400)
          ((cl-every (lambda (w) (string-search w (downcase (concat (cadr entry) " " (cddr entry))))) words) 500))))

(defun eemacs-complete--plain-first (cands input)
  "CANDS with the commands whose plain name matches INPUT first, for a
beginner's palette: \"format\" finds Format Document before
`format-find-file'.  Commands only their name matches stay in the list.
With no INPUT, as Zed's palette: recently run commands, then the ones with
a plain name in the frontend's order, then everything else."
  (when (and eemacs-command-titles (not (assq 'eemacs-mc-next eemacs-command-titles)))   ; (the frontend sets the list when it is ready)
    (setq eemacs-command-titles (append eemacs-command-titles eemacs-complete--own-titles)))
  (setq cands (eemacs-complete--here cands))
  ;; an Emacs command a beginner's stands in for shows once ("Split Right")
  (let ((twice (make-hash-table :test 'equal)))
    (dolist (w eemacs-command-wrappers)
      (when (commandp (cdr w)) (puthash (symbol-name (car w)) t twice)))
    (setq cands (cl-remove-if (lambda (c) (gethash c twice)) cands)))
  (setq eemacs-complete--recent 0)
  (let ((words (split-string (downcase input) "[ -]+" t)))
    (if (not words)
        (let* ((hist (and (boundp minibuffer-history-variable)
                          (symbol-value minibuffer-history-variable)))
               (recent (seq-take (delete-dups (copy-sequence hist)) 5))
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
          (setq eemacs-complete--recent (cl-count-if (lambda (c) (member c recent)) head))
          (nconc head (cl-remove-if (lambda (c) (gethash c seen)) cands)))
      (let (hits)
        (dolist (e eemacs-command-titles)
          (when (and (fboundp (car e)) (commandp (car e)))
            (when-let* ((rank (eemacs-complete--plain-match words e))
                        ((eemacs-complete--here (list (symbol-name (car e))))))
              (push (cons rank (symbol-name (car e))) hits))))
        (setq hits (delete-dups (mapcar #'cdr (sort (nreverse hits) (lambda (a b) (< (car a) (car b)))))))
        (append hits (cl-remove-if (lambda (c) (member c hits)) cands))))))

(defconst eemacs-complete--jargon
  (concat "\\b\\(?:mini\\)?buffers?\\b\\|\\b\\(?:e?lisp\\|yank[[:alnum:]]*\\|kill[[:alnum:]]*\\|defun\\|sexps?\\|xref\\|eglot\\|flymake\\|eldoc\\|dired\\|jsonrpc\\|keymaps?\\|customi[sz]e\\|boolean\\|options?\\|variables?\\|hooks?\\|obarray\\)\\b"
          "\\|\\b\\(?:major\\|minor\\) modes?\\b\\|\\b[[:alnum:]]+-mode\\b\\|\\beemacs-[a-z]+\\|\\bprefix arg"
          "\\|\\(?:\\`\\|[ (`']\\)[CM]-[^ ]\\|\\*[A-Z][^*]*\\*")
  "Words only an Emacs user knows.  A beginner's palette shows none of them:
the editor is the same program, named differently (VISION.md).")
(defun eemacs-complete--jargon-p (s) (let ((case-fold-search t)) (string-match-p eemacs-complete--jargon s)))
(defvar eemacs-complete--jargon-names (make-hash-table :test 'equal :size 6000)
  "NAME -> `yes' or `no': is the command's name jargon?  Asked of five thousand names at the first palette.")
(defun eemacs-complete--jargon-name-p (c)
  (eq 'yes (or (gethash c eemacs-complete--jargon-names)
               (puthash c (if (or (string-suffix-p "-mode" c) (eemacs-complete--jargon-p (string-replace "-" " " c))) 'yes 'no)
                        eemacs-complete--jargon-names))))
(defun eemacs-complete--plain-only (cands)
  "CANDS, commands, without Emacs's own whose very name is its jargon
\(`save-some-buffers', `org-mode'): a beginner's palette has those the editor
named for them, and the rest of Emacs under names that read as words."
  (let ((titled (make-hash-table :test 'equal :size 256)))
    (dolist (e eemacs-command-titles) (puthash (symbol-name (car e)) t titled))
    (seq-remove (lambda (c) (and (eemacs-complete--jargon-name-p c) (not (gethash c titled))))
                cands)))

(defconst eemacs-complete--places
  (let ((any (lambda (prefix &rest names) (concat prefix (regexp-opt names) "\\'"))))
    `(;; the keys of a page, a list or a field: nothing anyone asks for by name
      ("-\\(?:-\\|\\(?:complete\\|popup\\|ext\\|settings\\|snippet\\|panel\\|find-page\\|row\\)-\\)" . nil)
      ("-web-find-" . nil)
      (,(funcall any "-find-" "copy" "cut" "delete-forward" "end" "enter" "home" "leave" "left" "right" "other-field" "replace-one" "replace-all"
                 "select-all" "select-end" "select-home" "select-left" "select-right") . nil)
      (,(funcall any "-markdown-" "wrap" "tab" "backtab" "enter" "follow-link" "preview" "beside") . nil)   ; (the last two are others' second names)
      (,(funcall any "-" "tab" "backtab" "escape" "no-shortcut" "load-theme" "install-queued" "show-page" "page-up" "page-down" "mc-clear" "selection-start" "selection-end" "menu-here"
                 "about" "choose-theme" "files-open") . nil)   ; (these three: others' second names)
      ;; what only one kind of file or program has
      ("-archive-" . (derived-mode-p 'eemacs-archive-mode))
      ("-bytes-" . (derived-mode-p 'eemacs-bytes-mode))
      ("-database-" . (derived-mode-p 'eemacs-database-mode))
      (,(funcall any "-mail-" "list" "next" "previous" "earlier" "later" "save" "text") . (derived-mode-p 'eemacs-mail-view-mode))
      ("-mail-next-field\\'" . (derived-mode-p 'message-mode))
      ("-web-" . (derived-mode-p 'eemacs-browser-mode 'eww-mode))
      ("-results-" . (derived-mode-p 'eemacs-results-mode))
      ("-markdown-" . (bound-and-true-p eemacs--md-on))
      ("-\\(?:next\\|previous\\|show\\)-sheet\\'" . (cdr (bound-and-true-p eemacs--sheets)))
      ("-media-" . (eq (bound-and-true-p eemacs--shown-as) 'media))
      ("-picture-keys\\'" . (eq (bound-and-true-p eemacs--shown-as) 'picture))
      ("-picture-put-back\\'" . (bound-and-true-p eemacs--picture-trashed))
      ("-calc-clear\\'" . (derived-mode-p 'calc-mode))
      ("-compare-done\\'" . (derived-mode-p 'ediff-mode))
      ;; what only a program that runs, or a server, has
      (,(funcall any "-terminal-" "bottom" "clear" "close" "copy" "find" "interrupt" "next-pane" "paste" "quick-open" "select-all" "top")
       . (and (fboundp 'eemacs-terminal-p) (eemacs-terminal-p)))
      (,(funcall any "-terminal-" "next" "previous") . (bound-and-true-p eemacs--terminals))
      (,(funcall any "-debug-" "into" "out" "over" "pause") . (bound-and-true-p eemacs-debug--status))
      (,(concat "-remote-" (regexp-opt '("disconnect" "menu" "open-folder" "reconnect")) "\\'\\|-\\(?:up\\|down\\)load\\'")
       . (and (fboundp 'eemacs-remote--current) (eemacs-remote--current)))))
  "(REGEXP . FORM): the editor's commands that REGEXP finds are offered where FORM is so
\(nil: nowhere, unless `eemacs-command-titles' names them).
The first that finds one decides; one that none finds is offered everywhere.")
(defvar eemacs-complete--place-of (make-hash-table :test 'equal :size 512) "NAME -> its entry of `eemacs-complete--places', or nil.")
(defun eemacs-complete--place (c)
  (let ((p (gethash c eemacs-complete--place-of 'unasked)))
    (if (not (eq p 'unasked)) p
      (puthash c (seq-find (lambda (p) (string-match-p (concat "\\`eemacs\\(?:" (car p) "\\)") c)) eemacs-complete--places) eemacs-complete--place-of))))
(defun eemacs-complete--here (cands)
  "CANDS, commands, without the editor's own that do nothing in the window the palette was opened from."
  (let ((said (make-hash-table :test 'eq)) (w (minibuffer-selected-window)) (case-fold-search nil))
    (with-current-buffer (if w (window-buffer w) (current-buffer))
      (seq-filter (lambda (c)
                    (or (not (string-prefix-p "eemacs-" c))
                        (let ((place (eemacs-complete--place c)))
                          (or (null place)
                              (if (null (cdr place)) (assq (intern-soft c) eemacs-command-titles)   ; (a name was given to it after all)
                                (let ((v (gethash place said 'unasked)))
                                  (if (eq v 'unasked) (puthash place (and (eval (cdr place) t) t) said) v)))))))
                  cands))))

(defconst eemacs-complete--own-titles
  '((eemacs-mc-next "Select Next Match" . "Select the word at the cursor; again, add a cursor at the next one like it")
    (eemacs-mc-all "Select Every Match" . "A cursor at every place that is like the selection, or the word at the cursor")
    (eemacs-mc-add-above "Add Cursor Above" . "One more cursor, on the line above")
    (eemacs-mc-add-below "Add Cursor Below" . "One more cursor, on the line below")
    (eemacs-newline-above "New Line Above" . "Start a line above this one")
    (eemacs-newline-below "New Line Below" . "Start a line below this one")
    (eemacs-undo-selection "Undo Selection" . "Take back the last cursor added, or the last change to what is selected")
    (eemacs-remove-hidden "Remove Hidden Characters" . "Take out what can't be seen: spaces of no width, marks that turn text around")
    (eemacs-find-all "Select Every Result" . "A cursor at each place the search found")
    (eemacs-matching-bracket "Go to Matching Bracket" . "To the bracket that closes the one at the cursor, or opens it")
    (eemacs-definition-beside "Go to Definition Beside" . "Open where the thing under the cursor is defined in a pane beside this one")
    (eemacs-subword-left "Part of Word Left" . "Back to the start of a word's part, as in camelCase")
    (eemacs-subword-right "Part of Word Right" . "To the end of a word's part, as in camelCase")
    (eemacs-delete-word-left "Delete Word Left" . "Back to the start of the word")
    (eemacs-delete-word-right "Delete Word Right" . "To the end of the word")
    (eemacs-delete-subword-left "Delete Part of Word Left" . "Back to the start of a word's part, as in camelCase")
    (eemacs-delete-subword-right "Delete Part of Word Right" . "To the end of a word's part, as in camelCase")
    (eemacs-switch-recent "Recent Tabs" . "Go to the file used before this one")
    (eemacs-switch-recent-back "Recent Tabs, the Other Way" . "Go to the file used the longest ago")
    (eemacs-files-panel "Go to Project Panel" . "The arrows move among the files, Enter opens one")
    (eemacs-close-window "Close Window or Workspace" . "Close this workspace; the last one closes the window")
    (eemacs-save-as-is "Save without Formatting" . "Save the file just as it is")
    (eemacs-reopen-encoding "Reopen with Encoding…" . "Read this file again as another encoding: for when its letters are wrong")
    (eemacs-save-encoding "Save with Encoding…" . "Write this file in another encoding")
    (eemacs-line-ends-lf "Line Ends: LF (Linux, macOS)" . "End this file's lines as Linux and macOS do")
    (eemacs-line-ends-crlf "Line Ends: CRLF (Windows)" . "End this file's lines as Windows does")
    (eemacs-view-bytes "Show as Bytes" . "Look at the file as the bytes it is made of")
    (eemacs-stage-change "Stage This Change" . "Only the changed lines here go in the next commit")
    (eemacs-git-commit "Commit What Is Ticked" . "Commit the files ticked in the Git panel, or every change when none is")
    (eemacs-git-sync "Sync with Server" . "Take the server's commits in beside yours, then push both")
    (eemacs-git-more "More Git Commands" . "Set changes aside, undo or change the last commit, switch branch")
    (eemacs-terminal-toggle "Show or Hide Terminal" . "The terminal panel at the bottom")
    (eemacs-terminal-next "Terminal: Next" . "") (eemacs-terminal-previous "Terminal: Previous" . "")
    (eemacs-terminal-clear "Terminal: Clear" . "Empty it, with what scrolled away")
    (eemacs-terminal-close "Terminal: Close" . "End what runs in it") (eemacs-terminal-find "Terminal: Find" . "Find in what was printed")
    (eemacs-terminal-top "Terminal: Scroll to Top" . "The oldest output") (eemacs-terminal-bottom "Terminal: Scroll to Bottom" . "Back to the prompt")
    (eemacs-debug-go "Debug: Continue" . "Go on to the next breakpoint, or start debugging")
    (eemacs-debug-over "Debug: Step Over" . "Run this line") (eemacs-debug-into "Debug: Step Into" . "Go into the function this line calls")
    (eemacs-debug-out "Debug: Step Out" . "Run to the end of this function") (eemacs-debug-pause "Debug: Pause" . "Stop the program where it is")
    (eemacs-debug-restart "Debug: Start Again" . "Debug the same thing once more") (eemacs-debug-console "Debug: Output" . "What the program prints")
    (eemacs-web-back "Web: Back" . "The page before") (eemacs-web-forward "Web: Forward" . "The page after") (eemacs-web-reload "Web: Reload" . "Get the page again")
    (eemacs-web-reader "Web: Reader View" . "Only the page's main text, or all of it") (eemacs-web-find "Web: Find in Page" . "")
    (eemacs-web-address "Web: Go to Address" . "An address, or words to search for") (eemacs-web-outside "Web: Open in System Browser" . "")
    (eemacs-mail-setup "Set Up Mail" . "Read and send mail from an address of yours") (eemacs-news-setup "Set Up News" . "Newsgroups and mailing lists, open to everyone")
    (eemacs-mail-next "Next Letter" . "") (eemacs-mail-previous "Previous Letter" . "") (eemacs-mail-list "All Letters" . "The list of this box's letters")
    (eemacs-mail-save "Save Attached Files…" . "Put this letter's files in a folder") (eemacs-mail-text "Open Mail as Text" . "")
    (eemacs-media-play "Play or Pause" . "") (eemacs-media-full-screen "Film on the Whole Screen" . "") (eemacs-media-screenshot "Save a Picture of the Film" . "")
    (eemacs-calc-clear "Clear Calculator" . "") (eemacs-compare-done "End Comparison" . "The panes as they were before it")
    (eemacs-results-open "Open This Result" . "") (eemacs-results-save "Save Every Changed File" . "")
    (eemacs-remote-disconnect "Server: Disconnect" . "The files that are open stay on screen") (eemacs-remote-reconnect "Server: Connect Again" . "")
    (eemacs-remote-open-folder "Server: Open Another Folder…" . "") (eemacs-remote-menu "Server…" . "What can be done about this project's server"))
  "More of `eemacs-command-titles': the editor's commands that no menu of the frontend names.")

(defconst eemacs-complete--acronyms
  '("HTML" "CSS" "JSON" "XML" "HTTP" "HTTPS" "URL" "URLS" "ASCII" "SQL" "PDF" "RSS" "RFC" "ISO" "API" "CSV" "TAB" "RET" "IRC" "FTP" "SSH" "GNU" "UTF" "CVS" "PNG" "SVG" "TLS")
  "Words in capitals that are no argument's name.")
(defun eemacs-complete--argument-p (s)
  "Non-nil when sentence S speaks of an argument, as a docstring does (\"Kill REGION\")."
  (let ((case-fold-search nil) (at 0) hit)
    (while (and (not hit) (string-match "\\b[A-Z][A-Z0-9-]\\{2,\\}\\b" s at))
      (setq at (match-end 0) hit (not (member (match-string 0 s) eemacs-complete--acronyms))))
    hit))
(defun eemacs-complete--plain-doc (d)
  "A command's first line of documentation D as a beginner's palette shows it:
without the sentence that points at a key by its Lisp name or Lisp's quotes,
and not at all when it speaks Emacs's own words."
  (if (not eemacs-beginner) d
    (let* ((d (replace-regexp-in-string "[ \t]*[^.]*\\\\\\[[^]]*\\][^.]*\\(?:\\.\\|\\'\\)" "" d))
           ;; (a sentence in Emacs's own words goes; what the others say stays:
           ;; "The Emacs Calculator.  Full documentation is listed under `calc-mode'.")
           (kept (seq-remove (lambda (s) (or (string-empty-p s) (eemacs-complete--jargon-p s) (eemacs-complete--argument-p s)))
                             (mapcar #'string-trim (split-string d "\\.\\(?:[ \t]+\\|\\'\\)" t))))
           (d (mapconcat (lambda (s) (replace-regexp-in-string "[`\u2018]\\([^'\u2019\n]*\\)['\u2019]" "\\1" s)) kept ". ")))
      (if (string-empty-p d) "" (concat d (if (string-match-p "[.!?:]\\'" d) "" "."))))))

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

(defvar eemacs-complete-folder nil "Non-nil while a prompt asks for a folder.")
(defvar eemacs-complete-writing nil
  "Non-nil while a prompt asks what to call a file being written: the list
shows what is there, and nothing in it is chosen until an arrow goes there.")
(defvar eemacs-complete--written nil "The input the list was last cleared of its choice for.")
(advice-add 'eemacs-complete--compute :after
            (lambda (&rest _)
              (when (and eemacs-complete-writing (minibufferp))
                (let ((input (minibuffer-contents-no-properties)))
                  (unless (equal input eemacs-complete--written)
                    (setq eemacs-complete--written input eemacs-complete--index -1)))))
            '((name . eemacs-writing)))
(add-hook 'minibuffer-setup-hook (lambda () (setq eemacs-complete--written nil)))
;; any prompt for a folder is one (C-x d, a package's): Enter takes the folder it names
(dolist (f '(read-directory-name dired-read-dir-and-switches))
  (advice-add f :around
              (lambda (f &rest args) (let ((eemacs-complete-folder t)) (apply f args)))
              '((name . eemacs-folder-prompt))))
(defun eemacs-complete-exit ()
  "Accept the selected candidate; a directory in a file prompt is entered."
  (interactive)
  ;; Enter came before the search's first answer: that answer, not the last one's
  (when eemacs-complete-dynamic
    (let ((end (+ (float-time) 2)))
      (while (and (not (equal (car eemacs-complete--answered) (minibuffer-contents-no-properties)))
                  (or (process-live-p eemacs-search--proc) (process-live-p eemacs-files--proc)) (< (float-time) end))
        (accept-process-output nil 0.02))))
  (let ((c (eemacs-complete--candidate)))
    (cond
     ;; asked for a folder, and one is named: Enter takes it (the list goes deeper)
     ((and eemacs-complete-folder (< eemacs-complete--index 0) (string-suffix-p "/" (minibuffer-contents-no-properties))
           (file-directory-p (minibuffer-contents-no-properties)))
      (exit-minibuffer))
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
  "Accept candidate I (a click)."
  (when (and eemacs-complete--active (minibufferp) (< i eemacs-complete--total))
    (eemacs-complete--goto i)
    (eemacs-complete-exit)))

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
             (not (bound-and-true-p evil-ex-current-buffer))   ; (Vim's ":" is a line to type, not a list)
             (or eemacs-complete-dynamic
                 (and minibuffer-completion-table (not (eq minibuffer-completion-table t)))))
    (setq-local eemacs-complete--active t)
    (setq-local eemacs-complete--input nil)
    (setq-local eemacs-complete--notes (make-hash-table :test 'equal))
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

(defvar eemacs-complete--asking-keys nil "Non-nil while looking up the key to show for a command.")
(defun eemacs-complete--no-key-p (e)
  "Is the event E none that is pressed: a click, a touch, a window that comes or goes?"
  (and (symbolp e) (string-match-p "mouse\\|wheel\\|touch\\|pinch\\|drag-n-drop\\|-frame\\|-event\\|-bar\\|-window" (symbol-name e))))
(defun eemacs-complete--key-for (sym)
  "The key to show for command SYM.  Emacs's choice (`where-is-internal'
prefers ASCII sequences, so C-x C-f); with Zed's keys on, a single chord
wins instead (Ctrl+Shift+F, not M-s p), as Zed's palette shows, and a
command a beginner reaches through a wrapper shows the wrapper's key."
  (if (not (bound-and-true-p eemacs-zed-mode))
      (let ((k (where-is-internal sym nil t)))
        (if (seq-some #'eemacs-complete--no-key-p k)
            (seq-find (lambda (k) (not (seq-some #'eemacs-complete--no-key-p k))) (where-is-internal sym))
          k))
    (let* ((eemacs-complete--asking-keys t)
           (wrapper (cdr (assq sym eemacs-command-wrappers)))
           (keys (cl-remove-if (lambda (k) (let ((e (aref k 0)))   ; menu-bar, remap, mouse
                                             (or (consp e)
                                                 (and (symbolp e)
                                                      (or (memq e '(menu-bar tool-bar tab-bar remap header-line mode-line))
                                                          (eemacs-complete--no-key-p e))))))
                               (append (and wrapper (where-is-internal wrapper nil nil))
                                       (where-is-internal sym nil nil)))))
      (setq keys (or (cl-remove-if (lambda (k) (member (vconcat k) (bound-and-true-p eemacs--alias-keys))) keys) keys))
      ;; no key at all beats one that isn't true here: Ctrl+X cuts
      (or (cl-find-if (lambda (k) (and (= (length k) 1) (not (memq (aref k 0) '(open find copy cut paste undo again XF86Open))))) keys)
          (cl-find-if (lambda (k) (not (memq (aref k 0) '(?\C-x ?\C-c ?\C-h ?\e)))) keys)))))

(defun eemacs-complete--key-text (key)
  "KEY as `key-description' writes it, but for Ctrl+Shift+I and Ctrl+Shift+M:
to Emacs they are Tab and Return with Shift, which come as function keys here."
  (string-replace "S-RET" "C-S-m" (string-replace "S-TAB" "C-S-i" (key-description key))))

(defvar-local eemacs-complete--notes nil
  "A command's name to its annotation, while one palette is open: the list is
drawn again at every key and arrow, and a command's key and first line of
documentation (two walks of every keymap, a handful of regexps) are the same.")

(defun eemacs-complete--annotate (cand)
  "Marginalia for CAND: a command's key and docstring, a buffer's mode/file."
  (pcase eemacs-complete--category
    ('command
     (or (and eemacs-complete--notes (gethash cand eemacs-complete--notes))
      (let* ((notes eemacs-complete--notes)
            (sym (intern-soft cand))
            ;; the keys where the command would run: the window the palette
            ;; came from (the minibuffer filters the editor's keys out)
            (key (and sym (let ((w (minibuffer-selected-window)))
                            (if (window-live-p w)
                                (with-selected-window w
                                  (with-current-buffer (window-buffer w) (eemacs-complete--key-for sym)))
                              (eemacs-complete--key-for sym)))))
            (titled (and sym eemacs-beginner (assq sym eemacs-command-titles)))
            (doc (and sym (fboundp sym) (not titled)
                      (let ((d (ignore-errors (documentation sym t))))
                        (and d (eemacs-complete--plain-doc (car (split-string d "\n")))))))
            (note (list (or (cddr titled) doc "") (and key (eemacs-complete--key-text key)))))
        (when notes (puthash cand note notes))
        note)))
    ('buffer
     (let ((b (get-buffer cand)))
       (list (if b (with-current-buffer b
                     (concat (format-mode-line mode-name nil nil b)
                             (if buffer-file-name
                                 ;; (a file of the project by its place in it; any other by its whole path)
                                 (let ((root (and eemacs-beginner (fboundp 'eemacs-search--root) (ignore-errors (expand-file-name (eemacs-search--root))))))
                                   (concat "  " (if (and root (string-prefix-p (file-name-as-directory root) buffer-file-name))
                                                    (file-relative-name buffer-file-name root)
                                                  (abbreviate-file-name buffer-file-name))))
                               "")))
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
  (if (eq eemacs-complete--category 'quick-open) (get-text-property 0 'eemacs-matches cand)
   (if eemacs-complete-dynamic
      (let ((case-fold-search (let ((case-fold-search nil)) (not (string-match-p "[[:upper:]]" eemacs-complete--input))))
            (input eemacs-complete--input) out)
        (when (and (> (length input) 0) (string-match (regexp-quote input) cand
                                                      (or (string-match "\\`[^:]+:[0-9]+:\\(?:[0-9]+:\\)?" cand) 0)))
          (let ((i (match-beginning 0)))
            (while (< i (match-end 0)) (push i out) (setq i (1+ i)))))
        (nreverse out))
    (eemacs-complete--face-matches cand))))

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
the shown candidates as (TEXT ANNOTATION KEY MATCHES RECENT TITLE):
TITLE is what a beginner reads for a command of the editor's own."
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
                  (push (list (substring-no-properties c) (car ann) (cadr ann) (eemacs-complete--matches c)
                              (and (eq eemacs-complete--category 'command) (< i eemacs-complete--recent))
                              (and eemacs-beginner (eq eemacs-complete--category 'command) (string-prefix-p "eemacs-" c)
                                   (eemacs--plain-title (substring-no-properties c))))
                        rows))
                (setq i (1+ i))))
            (list eemacs-complete--total eemacs-complete--index eemacs-complete--offset
                  (and eemacs-complete--category (symbol-name eemacs-complete--category))
                  (nreverse rows))))))))

(provide 'eemacs-complete)
;;; eemacs-complete.el ends here
