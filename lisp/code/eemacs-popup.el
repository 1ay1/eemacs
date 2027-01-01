;;; eemacs-popup.el --- completion at point: a popup  -*- lexical-binding: t -*-

;;; Completion at point: a popup
;;;
;;; It opens by itself as a word is typed, after a `.' `->' `::' (whatever
;;; the language server says lists something) and while a word is erased, and
;;; it never holds up a letter: a server is asked without waiting, and the
;;; list is there when it answers (if the cursor is still where it was asked
;;; about).  While it is open the letters typed narrow what it has at once; a
;;; server whose list was cut short is asked again behind that.  With no
;;; server and nothing else to ask, it offers the names already in the file.
;;;
;;; Enter or Tab take the selected one the way the server means it: with its
;;; brackets and its places to fill in (lisp/code/eemacs-snippet.el), and the
;;; `#include' or `import' it needs.

(require 'cl-lib)

(defcustom eemacs-auto-complete t
  "Open the completion popup by itself after typing part of a word."
  :type 'boolean)
(defcustom eemacs-auto-complete-prefix 2
  "Characters of a word typed before the popup opens by itself with the
names in the file (a language server is asked from the first)."
  :type 'integer)
(defcustom eemacs-auto-complete-count 10
  "Rows the popup shows."
  :type 'integer)

(defvar-local eemacs-popup--items nil "Candidates, a vector.")
(defvar-local eemacs-popup--index 0)
(defvar-local eemacs-popup--offset 0)
(defvar-local eemacs-popup--beg nil "Marker: where the completed text starts.")
(defvar-local eemacs-popup--end nil "Marker: where it ends.")
(defvar-local eemacs-popup--props nil "The capf's extra properties (exit function, annotations).")
(defvar-local eemacs-popup--table nil)
(defvar-local eemacs-popup--from nil "Where the cursor was when the candidates came.")
(defvar-local eemacs-popup--partial nil
  "Non-nil if the server cut its list short: it is asked again as the word grows.")
(defvar-local eemacs-popup--asked nil
  "The question a language server hasn't answered yet: (ID (POINT TICK) SERVER).")
(defvar-local eemacs-popup--doc nil
  "(CANDIDATE . TEXT): what the server says about the selected candidate.")
(defvar eemacs-popup--auto nil "Non-nil while the popup opens by itself.")
(defvar eemacs-popup--answer nil
  "A server's answer in a list: eglot is handed it in place of asking again.")
(defvar eemacs-popup--cut nil "Non-nil if the last answer a server gave was a list cut short.")
(defvar eemacs-popup--stopgap nil "Non-nil if it was only words: the server hadn't read the file yet.")
(defvar-local eemacs-popup--again nil "((POINT TICK) . TIMES) a stopgap list was asked for again.")

(defvar eemacs-popup-map
  (let ((m (make-sparse-keymap)))
    (define-key m (kbd "C-n") #'eemacs-popup-next)
    (define-key m (kbd "<down>") #'eemacs-popup-next)
    (define-key m (kbd "C-p") #'eemacs-popup-previous)
    (define-key m (kbd "<up>") #'eemacs-popup-previous)
    (define-key m (kbd "<next>") #'eemacs-popup-page-down)
    (define-key m (kbd "<prior>") #'eemacs-popup-page-up)
    (define-key m (kbd "RET") #'eemacs-popup-enter)
    (define-key m (kbd "<return>") #'eemacs-popup-enter)
    (define-key m (kbd "TAB") #'eemacs-popup-insert)
    (define-key m (kbd "<tab>") #'eemacs-popup-insert)
    (define-key m (kbd "C-g") #'eemacs-popup-close)
    (define-key m (kbd "<escape>") #'eemacs-popup-close)
    m)
  "Keys while the completion popup is open.")

(define-minor-mode eemacs-popup-mode
  "The completion popup is open (its keys take precedence)."
  :keymap eemacs-popup-map)

(defun eemacs-popup--open-p () (and eemacs-popup-mode eemacs-popup--items (> (length eemacs-popup--items) 0)))

(defun eemacs-popup--redraw ()
  "Have the frame drawn again: a server's answer changed what it shows."
  (run-with-timer 0 nil #'ignore))

(defun eemacs-popup--hide ()
  (setq eemacs-popup--items nil eemacs-popup--doc nil)
  (eemacs-popup-mode -1))

(defun eemacs-popup--forget ()
  "Drop the question a server hasn't answered, and tell it not to bother."
  (when eemacs-popup--asked
    (let ((id (car eemacs-popup--asked)) (server (nth 2 eemacs-popup--asked)))
      (setq eemacs-popup--asked nil)
      (when id (ignore-errors (jsonrpc-notify server '$/cancelRequest (list :id id)))))))

(defun eemacs-popup-close ()
  "Close the completion popup."
  (interactive)
  (eemacs-popup--forget)
  (eemacs-popup--hide))

(defun eemacs-popup--goto (i)
  (let ((n (length eemacs-popup--items)))
    (setq eemacs-popup--index (if (> n 0) (mod i n) 0))
    (cond ((< eemacs-popup--index eemacs-popup--offset) (setq eemacs-popup--offset eemacs-popup--index))
          ((>= eemacs-popup--index (+ eemacs-popup--offset eemacs-auto-complete-count))
           (setq eemacs-popup--offset (1+ (- eemacs-popup--index eemacs-auto-complete-count)))))
    (eemacs-popup--ask-doc)))

(defun eemacs-popup-next () (interactive) (eemacs-popup--goto (1+ eemacs-popup--index)))
(defun eemacs-popup-previous () (interactive) (eemacs-popup--goto (1- eemacs-popup--index)))
(defun eemacs-popup-page-down ()
  "A page down the list (stopping at its end)."
  (interactive)
  (eemacs-popup--goto (min (1- (length eemacs-popup--items)) (+ eemacs-popup--index eemacs-auto-complete-count))))
(defun eemacs-popup-page-up ()
  "A page up the list (stopping at its start)."
  (interactive)
  (eemacs-popup--goto (max 0 (- eemacs-popup--index eemacs-auto-complete-count))))
(defun eemacs-popup-select (i) (eemacs-popup--goto i))

(defun eemacs-popup-insert (&optional i)
  "Insert the selected candidate (or candidate I, a click)."
  (interactive)
  (when (and i (eemacs-popup--open-p)) (eemacs-popup--goto i))
  (when (eemacs-popup--open-p)
    (let* ((cand (aref eemacs-popup--items eemacs-popup--index))
           (exit (plist-get eemacs-popup--props :exit-function))
           (beg (marker-position eemacs-popup--beg)) (end (marker-position eemacs-popup--end)))
      (eemacs-popup-close)
      (completion--replace beg end (substring-no-properties cand))
      ;; eglot's exit function expands snippets and applies extra edits
      (when exit (funcall exit cand 'finished)))))

(defun eemacs-popup--says-more-p (cand &optional beg end)
  "Would taking CAND change the text: is it more than what is typed (from BEG to END)?"
  (or (not (string= (substring-no-properties cand)
                    (buffer-substring-no-properties (or beg eemacs-popup--beg) (or end eemacs-popup--end))))
      (let ((item (get-text-property 0 'eglot--lsp-item cand)))
        (and item (or (eql (plist-get item :insertTextFormat) 2)
                      (> (length (plist-get item :additionalTextEdits)) 0))))))

(defun eemacs-popup--idle-p (items beg end)
  "Is what is typed from BEG to END all there is in ITEMS?  Then there is nothing to show."
  (and items (null (cdr items)) (not (eemacs-popup--says-more-p (car items) beg end))))

(defun eemacs-popup-enter ()
  "Take the selected candidate; when it is only what was typed already,
Enter is Enter (a new line)."
  (interactive)
  (if (or (not (eemacs-popup--open-p))
          (eemacs-popup--says-more-p (aref eemacs-popup--items eemacs-popup--index)))
      (eemacs-popup-insert)
    (eemacs-popup-close)
    (let ((cmd (or (key-binding (this-command-keys-vector) t) (key-binding (kbd "RET") t))))
      (when (and (commandp cmd) (not (eq cmd 'eemacs-popup-enter)))
        (setq this-command cmd)
        (call-interactively cmd)))))

(defun eemacs-popup--candidates (beg end table pred)
  (let* ((input (buffer-substring-no-properties beg end))
         (all (completion-all-completions input table pred (length input)))
         (last (last all)))
    (when last (setcdr last nil))
    (let* ((sorter (completion-metadata-get (completion-metadata input table pred) 'display-sort-function))
           (sorted (if sorter (funcall sorter all)
                     (sort all (lambda (a b) (or (< (length a) (length b))
                                                 (and (= (length a) (length b)) (string< a b))))))))
      (if (string-empty-p input) sorted
        ;; the word itself, then what starts with the letters typed, in the order it had
        (let (exact same fold rest)
          (dolist (c sorted)
            (cond ((string= input c) (push c exact))
                  ((string-prefix-p input c) (push c same))
                  ((string-prefix-p input c t) (push c fold))
                  (t (push c rest))))
          (nconc (nreverse exact) (nreverse same) (nreverse fold) (nreverse rest)))))))

(defun eemacs-popup--show (items beg end table)
  "Open the popup on ITEMS (or put them in the one that is open)."
  (let ((had (and (eemacs-popup--open-p) (substring-no-properties (aref eemacs-popup--items eemacs-popup--index))))
        (at eemacs-popup--index))
    (setq eemacs-popup--items (vconcat items)
          eemacs-popup--index 0 eemacs-popup--offset 0
          eemacs-popup--table table
          eemacs-popup--props completion-extra-properties
          eemacs-popup--from (point)
          eemacs-popup--partial eemacs-popup--cut
          eemacs-popup--doc nil
          eemacs-popup--beg (copy-marker beg)
          eemacs-popup--end (copy-marker end t))
    ;; a list that only got longer behind the one shown: the selection stays
    (when (and had (> at 0))
      (let ((i (cl-position had eemacs-popup--items :test #'string=)))
        (when i (eemacs-popup--goto i))))
    (eemacs-popup-mode 1)
    (eemacs-popup--ask-doc)))

(defun eemacs-popup--completion-in-region (beg end table &optional pred)
  "`completion-in-region-function': the popup instead of *Completions*."
  (setq eemacs-popup--cut nil)
  (let ((items (eemacs-popup--candidates beg end table pred)))
    (cond
     ((null items) (eemacs-popup--hide) nil)
     ((and eemacs-popup--auto (eemacs-popup--idle-p items beg end)) (eemacs-popup--hide) nil)
     ((and (null (cdr items)) (not eemacs-popup--auto))   ; one match on M-/: just insert it
      (setq eemacs-popup--props completion-extra-properties)
      (completion--replace beg end (substring-no-properties (car items)))
      (let ((exit (plist-get completion-extra-properties :exit-function)))
        (when exit (funcall exit (car items) 'finished)))
      t)
     (t (eemacs-popup--show items beg end table) t))))

(setq completion-in-region-function #'eemacs-popup--completion-in-region)

;;; A language server, asked without waiting

(defun eemacs-popup--lsp-p ()
  "Does a language server complete in this buffer?"
  (and (fboundp 'eglot-managed-p) (eglot-managed-p)
       (memq 'eglot-completion-at-point completion-at-point-functions)
       (ignore-errors (eglot-server-capable :completionProvider))))

(defun eemacs-popup--hand-over (f server method &rest args)
  "Around `eglot--request': the answer that came is the answer."
  (if (not (eq method :textDocument/completion)) (apply f server method args)
    (let* ((resp (if eemacs-popup--answer (car eemacs-popup--answer) (apply f server method args)))
           (items (if (vectorp resp) resp (plist-get resp :items))))
      ;; nothing but words: what a server that is still reading the file
      ;; says meanwhile (clangd).  Its real list is a moment away
      (setq eemacs-popup--stopgap
            (and (> (length items) 0)
                 (seq-every-p (lambda (it) (eql (plist-get it :kind) 1)) items)))
      (setq eemacs-popup--cut
            (or eemacs-popup--stopgap (and (listp resp) (eq (plist-get resp :isIncomplete) t))))
      resp)))
(with-eval-after-load 'eglot
  (advice-add 'eglot--request :around #'eemacs-popup--hand-over))

(defun eemacs-popup--ask-server ()
  "Ask the server what could go at point.  Nothing waits: `eemacs-popup--answered'
opens the popup when it says, if the cursor is still here."
  (let ((b (current-buffer)) (server (ignore-errors (eglot-current-server)))
        (here (list (point) (buffer-chars-modified-tick))))
    (unless (and eemacs-popup--asked (equal here (nth 1 eemacs-popup--asked)))   ; asked already
      (eemacs-popup--forget))
    (when (and server (null eemacs-popup--asked))
      (condition-case nil
          (progn
            (eglot--signal-textDocument/didChange)   ; what was typed, first
            (let* ((at (list (point) (buffer-chars-modified-tick)))
                   (req (jsonrpc-async-request
                         server :textDocument/completion (eglot--CompletionParams)
                         :success-fn (lambda (resp) (eemacs-popup--answered b at resp))
                         :error-fn #'ignore :timeout-fn #'ignore :timeout 10)))
              (setq eemacs-popup--asked (list (car-safe req) at server))))
        (error nil)))))

(defvar eglot--capf-session)
(defun eemacs-popup--answered (b at resp)
  "The server answered RESP to what buffer B asked at AT (POINT TICK)."
  (when (buffer-live-p b)
    (with-current-buffer b
      (when (and eemacs-popup--asked (equal at (nth 1 eemacs-popup--asked)))
        (setq eemacs-popup--asked nil)
        (when (and (eq b (window-buffer (selected-window))) (not (active-minibuffer-window))
                   (equal at (list (point) (buffer-chars-modified-tick))))
          (let ((eemacs-popup--auto t) (eemacs-popup--answer (list resp)))
            (setq eglot--capf-session :none eemacs-popup--stopgap nil)
            (unless (ignore-errors (completion-at-point)) (eemacs-popup--hide)))
          (when eemacs-popup--stopgap   ; ask once more in a moment (twice at most: some servers only have words)
            (let ((n (if (equal (car eemacs-popup--again) at) (cdr eemacs-popup--again) 0)))
              (when (< n 2)
                (setq eemacs-popup--again (cons at (1+ n)))
                (run-with-timer 0.35 nil
                                (lambda ()
                                  (when (buffer-live-p b)
                                    (with-current-buffer b
                                      (when (and (eq b (window-buffer (selected-window)))
                                                 (equal at (list (point) (buffer-chars-modified-tick))))
                                        (eemacs-popup--ask-server)))))))))
          (eemacs-popup--redraw))))))

(defun eemacs-popup--doc-text (doc)
  "DOC, a server's documentation (a string or MarkupContent), as plain lines."
  (let ((s (cond ((stringp doc) doc) ((consp doc) (or (plist-get doc :value) "")) (t ""))))
    (setq s (replace-regexp-in-string "^```.*\n?" "" (substring-no-properties s)))
    (setq s (replace-regexp-in-string "\\\\\\([_*<>#`\\[]\\|\\]\\)" "\\1" s))
    (setq s (replace-regexp-in-string "[@\\\\]brief[ \t]+" "" s))   ; doxygen's, as clangd passes it on
    ;; ...and its other commands, as words: "@param n How many" is "n: How many"
    (setq s (replace-regexp-in-string "[@\\\\]t?param\\(?:\\[[a-z,]*\\]\\)?[ \t]+\\([^ \t\n]+\\)[ \t]*" "\\1: " s))
    (setq s (replace-regexp-in-string "[@\\\\]returns?[ \t]+" "Returns: " s))
    (setq s (replace-regexp-in-string "[@\\\\]throws?[ \t]+" "Throws: " s))
    (setq s (replace-regexp-in-string "[@\\\\]note[ \t]+" "Note: " s))
    (setq s (replace-regexp-in-string "[@\\\\]warning[ \t]+" "Warning: " s))
    (setq s (replace-regexp-in-string "[@\\\\]see[ \t]+" "See: " s))
    (setq s (replace-regexp-in-string "\\(^\\|[ \t(]\\)[@\\\\][cape][ \t]+" "\\1" s))
    (when (derived-mode-p 'c-mode 'c++-mode 'c-ts-base-mode)   ; "%vector": a name doxygen is told not to link
      (setq s (replace-regexp-in-string "%\\([a-z_]\\{4,\\}\\)" "\\1" s)))
    (setq s (string-trim s))
    (cond ((string-empty-p s) nil)
          ((> (length s) 600) (concat (substring s 0 600) "…"))
          (t s))))

(defun eemacs-popup--ask-doc ()
  "Find out what the server says about the selected candidate, for the
panel beside the list (asked without waiting when it isn't known yet)."
  (when (eemacs-popup--open-p)
    (let* ((cand (aref eemacs-popup--items eemacs-popup--index))
           (item (get-text-property 0 'eglot--lsp-item cand)))
      (unless (eq (car eemacs-popup--doc) cand)
        (setq eemacs-popup--doc (list cand))
        (cond ((null item))
              ((plist-get item :documentation)
               (setcdr eemacs-popup--doc (eemacs-popup--doc-text (plist-get item :documentation))))
              ((and (plist-get item :data) (eemacs-popup--lsp-p)
                    (eglot-server-capable :completionProvider :resolveProvider))
               (let ((b (current-buffer)) (slot eemacs-popup--doc))
                 (ignore-errors
                   (jsonrpc-async-request
                    (eglot-current-server) :completionItem/resolve item
                    :success-fn (lambda (r)
                                  (when (buffer-live-p b)
                                    (with-current-buffer b
                                      (when (eq slot eemacs-popup--doc)
                                        (setcdr slot (eemacs-popup--doc-text (plist-get r :documentation)))
                                        (eemacs-popup--redraw)))))
                    :error-fn #'ignore :timeout-fn #'ignore :timeout 5)))))))))

;;; With nothing else to ask: the names already in the file

(defun eemacs-popup--here-p ()
  "Is this a buffer where the popup opens by itself?"
  (or (derived-mode-p 'prog-mode 'conf-mode 'sgml-mode 'yaml-ts-mode 'toml-ts-mode)
      (eemacs-popup--lsp-p)))

(defun eemacs-popup--word-start ()
  (save-excursion (skip-chars-backward "[:alnum:]_") (point)))

(defvar-local eemacs-popup--names nil "(TICK . NAMES): this buffer's names, for the popup of another file.")
(defun eemacs-popup--names-of (b)
  "The names in buffer B's first stretch, read once for each state of its text."
  (with-current-buffer b
    (let ((tick (buffer-chars-modified-tick)))
      (unless (eql (car eemacs-popup--names) tick)
        (let ((seen (make-hash-table :test 'equal)) (out nil) (case-fold-search nil))
          (save-excursion
            (save-match-data
              (save-restriction
                (widen)
                (goto-char (point-min))
                (while (re-search-forward "[[:alpha:]_][[:alnum:]_]\\{2,\\}" (min (point-max) 200000) t)
                  (let ((w (match-string-no-properties 0)))
                    (unless (gethash w seen) (puthash w t seen) (push w out)))))))
          (setq eemacs-popup--names (cons tick (nreverse out)))))
      (cdr eemacs-popup--names))))

(declare-function eemacs--language-words "engine.cpp")
(defun eemacs-popup--words ()
  "The names a file no language server reads can offer: those in it, the
nearest first; then those of the other open files in its language; then the
language's own words (its keywords and types)."
  (let ((seen (make-hash-table :test 'equal)) (out nil) (here (point))
        (lo (max (point-min) (- (point) 60000))) (hi (min (point-max) (+ (point) 60000)))
        (case-fold-search nil))
    (save-excursion
      (save-match-data
        (goto-char lo)
        (while (re-search-forward "[[:alpha:]_][[:alnum:]_]\\{2,\\}" hi t)
          (let ((b (match-beginning 0)) (e (match-end 0)))
            (unless (<= b here e)   ; not the one being typed
              (let* ((w (match-string-no-properties 0)) (d (abs (- b here))) (had (gethash w seen)))
                (when (or (null had) (< d had)) (puthash w d seen))))))))
    (maphash (lambda (w d) (push (cons d w) out)) seen)
    (let ((mine (mapcar #'cdr (sort out (lambda (a b) (< (car a) (car b)))))) (more nil) (n 0)
          (mode major-mode) (me (current-buffer)))
      (dolist (b (buffer-list))
        (when (and (< n 12) (not (eq b me)) (buffer-file-name b) (eq (buffer-local-value 'major-mode b) mode)
                   (< (buffer-size b) 2000000))
          (setq n (1+ n))
          (dolist (w (eemacs-popup--names-of b))
            (unless (gethash w seen) (puthash w t seen) (push w more)))))
      (when (and (or buffer-file-name (bound-and-true-p eemacs--code-language)) (fboundp 'eemacs--language-words))
        (dolist (w (eemacs--language-words (or (bound-and-true-p eemacs--code-language) buffer-file-name)))
          (unless (or (< (length w) 3) (gethash w seen)) (puthash w t seen) (push w more))))
      (nconc mine (nreverse more)))))

(defun eemacs-popup-words-at-point ()
  "A `completion-at-point-functions' entry of last resort for code: the
names already in the file."
  (when (eemacs-popup--here-p)
    (let ((beg (eemacs-popup--word-start)) (end (point)))
      (when (< beg end)
        (let ((words (eemacs-popup--words)))
          (when words
            (list beg end
                  (lambda (str pred action)
                    (if (eq action 'metadata)
                        '(metadata (category . eemacs-word) (display-sort-function . identity))
                      (complete-with-action action words str pred)))
                  :exclusive 'no
                  :company-kind (lambda (_) 'text))))))))
(add-hook 'completion-at-point-functions #'eemacs-popup-words-at-point 95)

(defun eemacs-popup--prose-p ()
  "Is the word being typed in a comment or a string?  Words there aren't names."
  (let* ((beg (eemacs-popup--word-start))
         (f (and (> beg (point-min)) (get-text-property (1- beg) 'face)))
         (fs (if (listp f) f (list f))))
    (cl-intersection fs '(font-lock-comment-face font-lock-comment-delimiter-face
                          font-lock-string-face font-lock-doc-face))))

;;; Opening by itself, and following what is typed

(defvar eemacs-popup--typed nil "Non-nil if the command inserted what was typed.")
(defvar eemacs-popup--before nil "(BUFFER TICK POINT SIZE) before the command.")
(add-hook 'post-self-insert-hook (lambda () (setq eemacs-popup--typed t)))
(add-hook 'pre-command-hook
          (lambda ()
            (setq eemacs-popup--typed nil
                  eemacs-popup--before (list (current-buffer) (buffer-chars-modified-tick) (point) (buffer-size)))))

(defun eemacs-popup--edit ()
  "What the command did to the word at point: `typed', `erased' or nil.
By what happened to the text, not by the command's name: every mode has
its own for a bracket, a colon and Backspace."
  (let ((was eemacs-popup--before))
    (cond ((and eemacs-popup--typed (characterp last-command-event)) 'typed)
          ((and was (eq (car was) (current-buffer)) (/= (nth 1 was) (buffer-chars-modified-tick))
                (= (point) (1- (nth 2 was))) (= (buffer-size) (1- (nth 3 was))))
           'erased))))

(defconst eemacs-popup--own
  '(completion-at-point complete-symbol indent-for-tab-command eemacs-suggest
    eemacs-popup-next eemacs-popup-previous eemacs-popup-select
    eemacs-popup-page-down eemacs-popup-page-up)
  "Commands that open the popup or move in it.")

(defun eemacs-popup--refresh (edit)
  "After a command: follow the word being typed, or close."
  (cond ((memq this-command eemacs-popup--own))
        ((or (null edit)
             (< (point) eemacs-popup--beg) (> (point) eemacs-popup--end)
             (and (eq edit 'typed) (not (memq (char-syntax (or (char-before) ?\s)) '(?w ?_))))
             ;; the word is gone (what follows a `.' stays listed)
             (and (eq edit 'erased) (= (point) eemacs-popup--beg)
                  (not (memq (char-before) '(?. ?> ?: ?/ ?\" ?<)))))
         (eemacs-popup-close))
        (t
         (set-marker eemacs-popup--end (point))
         ;; what the list has, narrowed, at once
         (let ((items (eemacs-popup--candidates eemacs-popup--beg eemacs-popup--end eemacs-popup--table nil))
               (again (and (eemacs-popup--lsp-p)
                           (or eemacs-popup--partial (< (point) (or eemacs-popup--from 0))))))
           (if (and items (not (eemacs-popup--idle-p items eemacs-popup--beg eemacs-popup--end)))
               (progn (setq eemacs-popup--items (vconcat items) eemacs-popup--index 0 eemacs-popup--offset 0
                            eemacs-popup--doc nil)
                      (eemacs-popup--ask-doc))
             (if again (eemacs-popup--hide) (eemacs-popup-close)))
           ;; and what the server has for the longer (or shorter) word, behind it
           (when again (eemacs-popup--ask-server))))))

(defun eemacs-popup--trigger-p ()
  "Was a character just typed that the server lists something after (`.',
`->', `::', the quote of an #include)?"
  (let ((c last-command-event))
    (and (characterp c) (eq c (char-before)) (not (memq c '(?\s ?\t ?\n)))
         (pcase c
           (?> (looking-back "->" (max (point-min) (- (point) 2))))
           (?: (looking-back "::" (max (point-min) (- (point) 2))))
           (?. (not (looking-back "[0-9]\\." (max (point-min) (- (point) 2)))))
           (_ t))
         (seq-contains-p (eglot-server-capable :completionProvider :triggerCharacters) (char-to-string c)))))

(defun eemacs-popup--ask ()
  "Open the popup on what could go at point."
  (if (eemacs-popup--lsp-p) (eemacs-popup--ask-server)
    (let ((eemacs-popup--auto t)) (ignore-errors (completion-at-point)))))

(defvar eemacs-popup--timer nil)
(defvar eemacs--parses)
(defun eemacs-popup--open-later (secs)
  "Open the popup SECS from now if nothing was typed or moved since, once the
parser is done with what was."
  (let ((b (current-buffer)) (at (list (point) (buffer-chars-modified-tick))))
    (when (timerp eemacs-popup--timer) (cancel-timer eemacs-popup--timer))
    (setq eemacs-popup--timer
          (run-with-timer
           secs nil
           (lambda ()
             (when (and (eq b (window-buffer (selected-window))) (not (active-minibuffer-window)))
               (with-current-buffer b
                 (when (and (equal at (list (point) (buffer-chars-modified-tick))) (not (eemacs-popup--open-p)))
                   (if (assq b eemacs--parses) (eemacs-popup--open-later 0.03)
                     (eemacs-popup--ask))))))))))

(defun eemacs-popup--auto-open (edit)
  "After typing part of a word, or a `.': open the popup by itself."
  (when (and eemacs-auto-complete edit
             ;; a completion UI the user chose draws its own popup
             (not (bound-and-true-p corfu-mode)) (not (bound-and-true-p company-mode))
             (not (eemacs-popup--open-p)) (not (minibufferp))
             (eemacs-popup--here-p))
    (let ((lsp (eemacs-popup--lsp-p))
          (len (- (point) (save-excursion
                            ;; by character alone: text properties would have
                            ;; a parser read the change first
                            (let ((parse-sexp-lookup-properties nil)) (skip-syntax-backward "w_"))
                            (point)))))
      (when (or (and (> len 0) (>= len (if lsp 1 eemacs-auto-complete-prefix))   ; a server is asked from the first letter
                     (not (<= ?0 (char-after (- (point) len)) ?9)))    ; a number isn't a name
                (and lsp (eq edit 'typed) (eemacs-popup--trigger-p)))
        (cond (lsp (eemacs-popup--ask-server))   ; never waited for
              ((eemacs-popup--prose-p))
              ((eemacs--slow-to-parse-p) (eemacs-popup--open-later 0.12))   ; at the next pause
              (t (let ((eemacs-popup--auto t)) (ignore-errors (completion-at-point)))))))))

(defun eemacs-popup--post-command ()
  (condition-case nil   ; an error here would take the hook off for good
      (let ((edit (eemacs-popup--edit)))
        (setq eemacs-popup--typed nil)
        (when (eemacs-popup--open-p) (eemacs-popup--refresh edit))
        (unless (eemacs-popup--open-p) (eemacs-popup--auto-open edit)))
    (error (ignore-errors (eemacs-popup-close)))))
(add-hook 'post-command-hook #'eemacs-popup--post-command)

(global-set-key (kbd "M-/") #'completion-at-point)

(provide 'eemacs-popup)
;;; eemacs-popup.el ends here
