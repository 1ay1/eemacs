;;; conflicts.el --- merge conflicts: found, drawn, settled, taken back  -*- lexical-binding: t -*-
;; engine_tests.inc loads this with `rig-root' (an empty folder) set.  Its value: what went wrong.
(require 'cl-lib)
(defvar rig-root) (defvar cf-bad nil) (defvar eemacs-beginner)
(defun cf-is (name what want) (unless (equal what want) (push (format "%s: %S\n not %S\n" name what want) cf-bad)))
(defun cf-text () (buffer-substring-no-properties (point-min) (point-max)))
(defmacro cf-with (text &rest body)
  "BODY in the buffer of a file that says TEXT."
  (declare (indent 1))
  `(let* ((eemacs-beginner t) (f (expand-file-name (format "c%d.txt" (random 1000000)) rig-root)) (b (progn (write-region ,text nil f nil 'quiet) (find-file-noselect f))))
     (unwind-protect (with-current-buffer b ,@body) (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b))))
(defun cf-drawn () (sort (delq nil (mapcar (lambda (o) (and (overlay-get o 'eemacs-conflict) (let ((d (overlay-get o 'display))) (and d (overlay-get o 'keymap) (string-trim d))))) (overlays-in (point-min) (point-max)))) #'string<))

(defconst cf-two "one\n<<<<<<< HEAD\nmine\n=======\nyours\n>>>>>>> other\ntwo\n<<<<<<< HEAD\nA\n||||||| base\nB\n=======\nC\n>>>>>>> other\nend\n")

(cf-with cf-two
  (cf-is "found" (length eemacs--conflicts) 2)
  (cf-is "one stands at the first" (point) 5)
  (cf-is "buttons" (cf-drawn) '("Keep Both" "Keep Both" "Keep Theirs" "Keep Theirs" "Keep Yours" "Keep Yours"))
  (cf-is "the text is the file's" (cf-text) cf-two)
  (cf-is "tinted" (mapcar (lambda (s) (goto-char (point-min)) (search-forward (concat "\n" s "\n")) (seq-some (lambda (o) (car (memq (overlay-get o 'face) '(eemacs-conflict-yours eemacs-conflict-theirs eemacs-conflict-base)))) (overlays-at (- (point) 2)))) '("mine" "yours" "B" "C"))
         '(eemacs-conflict-yours eemacs-conflict-theirs eemacs-conflict-base eemacs-conflict-theirs))
  (buffer-enable-undo)
  (goto-char (point-min)) (eemacs-next-conflict) (cf-is "the first" (line-number-at-pos) 2)
  (eemacs-next-conflict) (cf-is "the next" (line-number-at-pos) 8)
  (eemacs-next-conflict) (cf-is "around" (line-number-at-pos) 2)
  (eemacs-previous-conflict) (cf-is "and back" (line-number-at-pos) 8)
  (forward-line 2) (eemacs-keep-theirs)
  (cf-is "theirs, without the base" (cf-text) "one\n<<<<<<< HEAD\nmine\n=======\nyours\n>>>>>>> other\ntwo\nC\nend\n")
  (goto-char (point-min)) (forward-line 3) (eemacs-keep-both)
  (cf-is "both" (cf-text) "one\nmine\nyours\ntwo\nC\nend\n")
  (cf-is "none left" (list eemacs--conflicts (cf-drawn)) '(nil nil))
  ;; one undo is one conflict, and it is drawn again
  (primitive-undo 1 (progn (while (null (car buffer-undo-list)) (pop buffer-undo-list)) buffer-undo-list))
  (let ((end (+ (float-time) 3))) (while (and (null eemacs--conflicts) (< (float-time) end)) (accept-process-output nil 0.02)))
  (cf-is "taken back" (list (length eemacs--conflicts) (length (cf-drawn))) '(1 3)))

;; another mode, as a parser's takes the place of the first: still there, and still watched
(cf-with cf-two
  (prog-mode)
  (cf-is "in another mode" (list (length eemacs--conflicts) (length (cf-drawn)) (and (memq 'eemacs--conflicts-changed after-change-functions) t)) '(2 6 t)))

(require 'flymake)
(cf-with cf-two
  (flymake-mode 1) (cf-is "problems wait" flymake-mode nil)
  (goto-char (aref (car eemacs--conflicts) 0)) (eemacs-keep-yours) (cf-is "for the last of them" flymake-mode nil)
  (let ((flymake--state (make-hash-table))) (cf-is "one that comes late" (flymake--handle-report 'late 'x (list (flymake-make-diagnostic (current-buffer) 1 3 :error "no"))) t))
  (cf-is "isn't drawn" (seq-filter (lambda (o) (overlay-get o 'flymake-overlay)) (overlays-in (point-min) (point-max))) nil)
  (eemacs-next-conflict) (eemacs-keep-yours) (cf-is "and are shown again" flymake-mode t))

;; the button, as a click runs it
(cf-with cf-two
  (let* ((o (seq-find (lambda (o) (equal (overlay-get o 'display) " Keep Yours ")) (overlays-in (point-min) (point-max)))))
    (cf-is "a link" (overlay-get o 'follow-link) t)
    (funcall (lookup-key (overlay-get o 'keymap) [mouse-1]) nil)
    (cf-is "clicked" (eemacs--conflicts-in-p (buffer-substring-no-properties (point-min) (progn (goto-char (point-min)) (search-forward "two") (point)))) nil)))

;; not conflicts: a heading underlined, half of one, a side with nothing in it is one
(cf-with "Title\n=======\ntext\n<<<<<<< x\nno end\n" (cf-is "half of one" (list eemacs--conflicts (cf-drawn)) '(nil nil)))
(cf-with "<<<<<<< a\n<<<<<<< a\nm\n=======\n>>>>>>> b\n"
  (cf-is "started twice" (length eemacs--conflicts) 1) (goto-char (point-min)) (forward-line 2) (eemacs-keep-theirs) (cf-is "an empty side" (cf-text) "<<<<<<< a\n"))
(cf-with "<<<<<<< a\r\nm\r\n=======\r\nt\r\n>>>>>>> b\r\n" (cf-is "Windows' lines" (length eemacs--conflicts) 1) (eemacs-keep-yours) (cf-is "kept" (cf-text) "m\n"))
(let ((eemacs-beginner nil)) (with-temp-buffer (insert cf-two) (setq buffer-file-name "/nowhere/x") (eemacs--conflicts-look) (cf-is "Emacs users have smerge" eemacs--conflicts nil) (set-buffer-modified-p nil) (setq buffer-file-name nil)))

;; git's own: such a file isn't ticked while it has them, nor formatted
(let* ((dir (file-name-as-directory (expand-file-name "repo" rig-root))) (default-directory dir) (file (expand-file-name "a.txt" dir)) (eemacs-beginner t))
  (make-directory dir t)
  (call-process "sh" nil nil nil "-c" "g() { git -c user.name=T -c user.email=t@t \"$@\"; }; g init -q -b main . && printf 'a\\nb\\nc\\n' > a.txt && g add . && g commit -qm 1 && g checkout -qb o && printf 'a\\nX\\nc\\n' > a.txt && g commit -qam 2 && g checkout -q main && printf 'a\\nY\\nc\\n' > a.txt && g commit -qam 3; g merge o")
  (let ((status (lambda () (setq eemacs--git (eemacs--git-parse dir (with-temp-buffer (call-process "git" nil t nil "status" "--porcelain=v2" "--branch" "-z") (buffer-string)))) (nth 5 eemacs--git))))
    (cf-is "git says so" (funcall status) '(("a.txt" ?U ?U)))
    (save-window-excursion (eemacs--git-stage (nth 5 eemacs--git) t))
    (cf-is "not ticked" (funcall status) '(("a.txt" ?U ?U)))
    (with-current-buffer (find-file-noselect file)
      (cf-is "there" (length eemacs--conflicts) 1)
      (cf-is "not formatted" (eemacs--format-before-save) t)
      (goto-char (aref (car eemacs--conflicts) 0)) (eemacs-keep-yours) (cf-is "settled" (cf-text) "a\nY\nc\n")
      (let ((inhibit-message t)) (save-buffer)) (kill-buffer))
    (eemacs--git-stage (nth 5 eemacs--git) t)
    (cf-is "ticked" (seq-filter (lambda (f) (eq (nth 1 f) ?U)) (funcall status)) nil))
  ;; and what became of a file, through a new name
  (call-process "sh" nil nil nil "-c" "g() { git -c user.name=T -c user.email=t@t \"$@\"; }; g commit -qm merged; g mv a.txt b.txt && g commit -qm 'called b' && printf 'a\\nY\\nd\\n' > b.txt && g commit -qam 'c is d'")
  (let* ((new (expand-file-name "b.txt" dir)) (all 'none)
         (until (lambda (f) (let ((end (+ (float-time) 5))) (while (and (not (funcall f)) (< (float-time) end)) (accept-process-output nil 0.02))))))
    (eemacs--file-history new (lambda (l) (setq all l))) (funcall until (lambda () (listp all)))
    (cf-is "its commits" (seq-take (mapcar (lambda (c) (car (split-string (car c) "  "))) all) 2) '("c is d" "called b"))
    (cf-is "from before it was called that" (and (> (length all) 2) (nth 2 (car (last all)))) "a.txt")
    (save-window-excursion
      (switch-to-buffer (find-file-noselect new))
      (cl-letf (((symbol-function 'completing-read) (lambda (_p table &rest _) (car (all-completions "" table)))))
        (eemacs-file-history) (cf-is "nobody waits" buffer-file-name new) (funcall until (lambda () (null (buffer-file-name (window-buffer))))))
      (set-buffer (window-buffer))
      (cf-is "what one did" (list buffer-read-only (string-prefix-p "c is d\n" (buffer-string))) '(t t))
      (cf-is "is shown" (and (string-match-p "^-c\n\\+d$" (buffer-string)) t) t) (kill-buffer)
      ;; who went on to something else isn't asked
      (switch-to-buffer (find-file-noselect new))
      (let ((asked nil)) (cl-letf (((symbol-function 'completing-read) (lambda (&rest _) (setq asked t) "")))
                           (eemacs-file-history) (switch-to-buffer "*scratch*") (funcall until (lambda () (null eemacs--file-history-proc))) (accept-process-output nil 0.05) (cf-is "gone on" asked nil)))
      (kill-buffer (find-buffer-visiting new))))
  (setq eemacs--git nil))

(apply #'concat (nreverse cf-bad))
