;;; eemacs-outline-panel.el --- the Outline panel  -*- lexical-binding: t -*-

;;; ── The Outline panel ───────────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)
(defvar eemacs--parses)

(defvar-local eemacs--outline nil "(TICK . ROWS): this buffer's outline, ROWS (NAME KIND DEPTH POS END) each.
END, where the definition ends, is nil when only a pattern found it.")

(defun eemacs--outline-kind (name kind)
  "What NAME is: what a language server said of it (\"Function\", \"Class\"), else KIND."
  (or (and (stringp name) (get-text-property 0 'breadcrumb-kind name)) kind))

(defun eemacs--outline-region (name)
  "(BEG . END) of NAME's definition, when a language server said."
  (and (stringp name) (get-text-property 0 'breadcrumb-region name)))

(defun eemacs--outline-leaves (alist kind &optional parent parent-kind)
  "The definitions in ALIST, an imenu index: (NAME KIND POS) each.
KIND is what they are, PARENT the class whose own list this is and PARENT-KIND
what that is."
  (let (out)
    (dolist (e alist)
      (let ((name (car e)) (v (cdr e)))
        ;; python's "*class definition*" in the class's own list is the class
        (when (and parent (stringp name) (string-prefix-p "*" name)) (setq name parent))
        ;; and tree-sitter's " " in one: the class itself again
        (when (and parent (stringp name) (string-blank-p name)) (setq name (propertize parent 'breadcrumb-kind parent-kind)))
        (cond ((or (not (stringp name)) (equal name "*Rescan*")) nil)
              ((consp v)
               (if (or (numberp (car v)) (markerp (car v))) (push (list name (eemacs--outline-kind name kind) (car v)) out)
                 ;; a language server's class with what is in it: the class is a row too
                 (when-let* ((reg (eemacs--outline-region name)))
                   (push (list name (eemacs--outline-kind name kind) (car reg)) out))
                 (setq out (append (eemacs--outline-leaves v (cond ((string-match-p " (.*)\\'" name) kind)
                                                                     (kind "Function")   ; a class's own list
                                                                     (t name))
                                                             name kind) out))))
              ((overlayp v) (push (list name (eemacs--outline-kind name kind) (overlay-start v)) out))
              ((or (numberp v) (markerp v)) (push (list name (eemacs--outline-kind name kind) v) out)))))
    out))

(defun eemacs--outline-read ()
  "This buffer's functions and classes in order, nested as a
language server has them, or as they are indented."
  (require 'imenu)
  (let* ((imenu-auto-rescan-maxout most-positive-fixnum)
         (leaves (sort (seq-filter #'nth-2-p (eemacs--outline-leaves (ignore-errors (imenu--make-index-alist t)) nil))
                       (lambda (a b) (< (nth 2 a) (nth 2 b)))))
         (stack nil) (seen nil) rows)
    (save-excursion
      (dolist (l (seq-take leaves 4000))
        (let* ((pos (if (markerp (nth 2 l)) (marker-position (nth 2 l)) (nth 2 l))) (name (nth 0 l)) (kind (nth 1 l))
               (reg (eemacs--outline-region name)) (end (cdr reg)))
          (when (string-prefix-p "*" name) (setq name nil))   ; python's "*class definition*"
          (when (and name (string-match "\\`\\(.*\\) (\\([^()]*\\))\\(?:\\.\\.\\.\\)?\\'" name))
            (setq kind (match-string 2 name) name (match-string 1 name)))
          (when (and name (not (eql pos seen)))
            (setq seen pos)
            (goto-char pos)
            (let ((col (current-indentation)))
              ;; (each on the stack: its indentation, and where it ends)
              (while (and stack (if (and end (cdar stack)) (>= pos (cdar stack)) (>= (caar stack) col))) (pop stack))
              (push (list (string-trim (car (last (split-string name "[/.]" t))))
                          (and kind (downcase kind)) (length stack)
                          (if end pos (line-beginning-position)) end)
                    rows)
              (push (cons col end) stack))))))
    (nreverse rows)))
(defun nth-2-p (l) (nth 2 l))

(defun eemacs--outline-at (rows p)
  "Which of ROWS position P is in: the innermost that hasn't ended before it."
  (let ((cur nil) (i 0))
    (dolist (r rows cur)
      (when (and (<= (nth 3 r) p) (or (null (nth 4 r)) (<= p (nth 4 r)))) (setq cur i))
      (setq i (1+ i)))))

(defun eemacs--outline-go (pos)
  "Go to the definition at POS, its name's line in the middle."
  (goto-char (min pos (point-max)))
  (when (bolp) (back-to-indentation))   ; (else it is one of several on a line)
  (recenter))

(defun eemacs--outline-update ()
  "On idle: the outline of the selected window's file."
  (when (eq eemacs--panel 'outline)
    (with-current-buffer (window-buffer (or (minibuffer-selected-window) (selected-window)))
      (unless (or (assq (current-buffer) eemacs--parses) (minibufferp)
                  (eql (car eemacs--outline) (buffer-chars-modified-tick)))
        (setq eemacs--outline (cons (buffer-chars-modified-tick) (ignore-errors (eemacs--outline-read))))))))
(run-with-idle-timer 0.15 t #'eemacs--outline-update)
;; a language server that has just come up knows more than the patterns did
(add-hook 'eglot-managed-mode-hook
          (lambda ()
            (setq eemacs--outline nil)
            (run-with-idle-timer 0.3 nil #'eemacs--outline-update)))

(provide 'eemacs-outline-panel)
;;; eemacs-outline-panel.el ends here
