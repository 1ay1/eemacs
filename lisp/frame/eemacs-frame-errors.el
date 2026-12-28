;;; eemacs-frame-errors.el --- errors a frame must survive, and what waits for a prompt to close  -*- lexical-binding: t -*-

;; The engine calls `eemacs--frame-state' at each redisplay point (Lisp is
;; about to wait for input, or called `redisplay') and draws its answer.
;; It runs on every keystroke, so it stays small and allocation-light: no
;; text is returned here (buffers are mirrored by change events), only
;; which windows show what, where point is, and the echo/minibuffer lines.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--state-errors nil
  "Frame-state parts that signalled, each reported once in *Messages*.")

(defun eemacs--images-p (&rest _)
  "Does the frontend draw images (the GUI: mayag measures and decodes them)?"
  (condition-case nil
      (progn (image-size '(image :type svg :data "<svg xmlns='http://www.w3.org/2000/svg' width='1' height='1'/>")) t)
    (error nil)))
;; GNU asks `display-graphic-p'; here the terminal frame shows images when
;; the GUI draws it, so packages that check first (image-dired, svg-lib,
;; dashboards) insert their pictures
(advice-add 'display-images-p :before-until #'eemacs--images-p)

(defmacro eemacs--part (part &rest body)
  "BODY, or nil if it signals: one broken PART of the frame state (a menu,
the Settings page, a package's display spec) must never cost the whole
picture.  The error is logged once per PART and message."
  (declare (indent 1))
  `(condition-case err (progn ,@body)
     (error (eemacs--state-error ',part err) nil)))

(defun eemacs--state-error (part err)
  (let ((key (cons part (error-message-string err))))
    (unless (member key eemacs--state-errors)
      (push key eemacs--state-errors)
      (message "eemacs: %s failed: %s" part (cdr key)))))

(defun eemacs--goto-col (col)
  "Go COL characters into the line.  The frontends count characters;
`move-to-column' counts what they cover, and a tab covers several."
  (goto-char (min (line-end-position) (+ (line-beginning-position) col))))

(defun eemacs--plain-prompt (p)
  "Prompt P as shown: a beginner doesn't read the tag a package puts before its questions (\"[eglot] \")."
  (cond ((not (bound-and-true-p eemacs-beginner)) p)
        ((equal p ":") "Vim command: ")
        ((string-prefix-p "[" p) (replace-regexp-in-string "\\`\\[[[:alnum:]-]+\\] " "" p))
        (t p)))

(defvar eemacs--errors nil
  "Errors commands and clicks signalled, newest first, as \"WHERE: TEXT\".
What a user can cause on purpose (`user-error', the end of the buffer, a
read-only buffer, C-g) isn't one.")

(defconst eemacs--refusals
  '(("\\`Attempt to delete minibuffer or sole ordinary window" . "This is the only pane")
    ("too small for splitting" . "This pane is too small to split")
    ("\\`Kill ring is empty" . "Nothing to paste yet")
    ("connection to the server was lost\\|Not connected to the server" . "The server can't be reached right now")
    ("\\`Unknown terminal type" . "eemacs has one window: split it, or open a new workspace")
    ("not under version control" . "This file isn't in version control")
    ("No current JSON-RPC connection" . "The language server isn't running for this file")
    ("\\`Searching for program" . "The program this needs isn't installed")
    ("No code actions here" . "No quick fixes here"))
  "GNU's errors that only say a command has nothing to do here, and how a
beginner reads them.")
(defun eemacs--refusal (err)
  (and (memq (car err) '(error jsonrpc-error file-missing))
       (let ((text (error-message-string err)))
         (cdr (seq-find (lambda (r) (string-match-p (car r) text)) eemacs--refusals)))))

(defun eemacs--note-error (where err)
  (unless (or (eemacs--refusal err)
              (seq-intersection (get (car err) 'error-conditions)
                                '(user-error quit beginning-of-buffer end-of-buffer beginning-of-line end-of-line
                                  buffer-read-only text-read-only mark-inactive file-supersession)))
    (push (format "%s: %s" where (error-message-string err)) eemacs--errors)
    (when (nthcdr 100 eemacs--errors) (setcdr (nthcdr 99 eemacs--errors) nil))))

(defun eemacs--report-error (err)
  "ERR ended something the frame asked for (a click, a menu item): say so
in one line, and log it."
  (eemacs--note-error "click" err)
  (message "%s" (or (and (bound-and-true-p eemacs-beginner) (eemacs--refusal err))
                    (truncate-string-to-width
                     (replace-regexp-in-string "\n" " " (error-message-string err)) 160 nil nil "…"))))

(add-function :before command-error-function
              (lambda (data &rest _) (eemacs--note-error (or this-command "command") data)))
;; what a key couldn't do, as a beginner reads it (GNU: "Buffer is read-only: #<buffer a.txt>")
(defun eemacs--plain-refusal (err)
  (and (bound-and-true-p eemacs-beginner)
       (let ((is (get (car-safe err) 'error-conditions)))
         (cond ((memq 'buffer-read-only is)
                (if buffer-file-name (format "%s can't be changed: it is read-only" (file-name-nondirectory buffer-file-name)) "This can't be changed here"))
               ((memq 'text-read-only is) "This part can't be changed")
               ;; an arrow or a page key at the first or last line: nothing to say (GNU: "End of buffer", which stayed)
               ((or (memq 'beginning-of-buffer is) (memq 'end-of-buffer is)) "")
               ((and (memq 'user-error is) (string-match-p "\\`No further undo information" (error-message-string err))) "Nothing more to undo")
               ((and (memq 'user-error is) (string-match-p "\\`No further redo information\\|\\`No undo to redo" (error-message-string err))) "Nothing more to redo")
               ((eemacs--refusal err))
               ;; a package's tag before what it says ("[eglot] ..."): said without it
               ((let ((text (error-message-string err)))
                  (and (string-match "\\`\\[[[:alnum:]-]+\\] \\(.+\\)" text) (match-string 1 text))))))))
(add-function :around command-error-function
              (lambda (f data &rest rest)
                (let ((said (ignore-errors (eemacs--plain-refusal data))))
                  (if said (message (if (string-empty-p said) nil "%s") said) (apply f data rest)))))

(defun eemacs--hook-safely (hook fn &optional depth)
  "Add the editor's own FN to HOOK so that an error in it is noted, not passed
on: opening a file must not fail because something eemacs does beside it did."
  (let ((safe (intern (format "%s@safely" fn))))
    (defalias safe (lambda (&rest args) (condition-case err (apply fn args) (error (eemacs--note-error fn err) nil)))
      (format "`%s', its errors noted (`eemacs--errors')." fn))
    (add-hook hook safe depth)))

(defvar eemacs--rest nil)
(defun eemacs--moved-p ()
  "Did the click just handled change the window, its buffer or point?  The
engine then counts idleness anew, as after a key: what waits for a pause
\(blame, documentation) runs again."
  (let ((now (list (selected-window) (window-buffer) (window-point))))
    (unless (equal now eemacs--rest) (setq eemacs--rest now) t)))

(defvar eemacs--deferred nil "Functions to run once the open prompt is gone, in order.")
(defun eemacs--run-deferred ()
  "Called by the engine, back in the command loop."
  (when (and eemacs--deferred (not (active-minibuffer-window)))
    (funcall (pop eemacs--deferred))))

(defmacro eemacs--leave-prompt (&rest body)
  "Cancel the open prompt, if any, then run BODY.  `abort-minibuffers'
throws, so whatever followed it in a click's handler never ran: with a
prompt open BODY waits until the command loop is back."
  `(if (not (active-minibuffer-window)) (progn ,@body)
     (setq eemacs--deferred (append eemacs--deferred (list (lambda () ,@body))))
     (abort-minibuffers)))

(provide 'eemacs-frame-errors)
;;; eemacs-frame-errors.el ends here
