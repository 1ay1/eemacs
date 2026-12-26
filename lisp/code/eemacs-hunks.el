;;; eemacs-hunks.el --- changes against git: undo or stage the change at a line  -*- lexical-binding: t -*-

;;; Changes against git: undo or stage the change at a line (the gutter's menu,
;;; diff-hl's revert-hunk and Zed's "Stage hunk"), from `diff -u HEAD buffer'.

(require 'cl-lib)

(defun eemacs--git-root (file)
  (let ((d (locate-dominating-file file ".git"))) (and d (expand-file-name d))))

(defun eemacs--hunks ()
  "The buffer's `diff -u' hunks against HEAD, top to bottom:
\(OLD-START OLD-LINES NEW-START NEW-LINES TEXT REL ROOT), TEXT the hunk with
its @@ header.  nil when nothing changed or the file isn't in git."
  (when-let* ((file buffer-file-name) (root (eemacs--git-root file))
              (rel (file-relative-name file root)))
    (let* ((default-directory root)
           (head (with-temp-buffer
                   (and (zerop (call-process "git" nil t nil "show" (concat "HEAD:" rel))) (buffer-string))))
           (a (make-temp-file "eemacs-head")) (b (make-temp-file "eemacs-buf")))
      (unwind-protect
          (progn
            (with-temp-file a (when head (insert head)))
            (let ((text (buffer-substring-no-properties (point-min) (point-max))))
              (with-temp-file b (insert text)))
            (with-temp-buffer
              (call-process "diff" nil t nil "-U0" a b)
              (goto-char (point-min))
              (let (found)
                (while (re-search-forward "^@@ -\\([0-9]+\\)\\(?:,\\([0-9]+\\)\\)? \\+\\([0-9]+\\)\\(?:,\\([0-9]+\\)\\)? @@.*\n" nil t)
                  (let* ((os (string-to-number (match-string 1)))
                         (ol (if (match-string 2) (string-to-number (match-string 2)) 1))
                         (ns (string-to-number (match-string 3)))
                         (nl (if (match-string 4) (string-to-number (match-string 4)) 1))
                         (beg (match-beginning 0))
                         (end (if (re-search-forward "^@@" nil t) (match-beginning 0) (point-max))))
                    (goto-char end)
                    (push (list os ol ns nl (buffer-substring beg end) rel root) found)))
                (nreverse found))))
        (delete-file a) (delete-file b)))))

(defun eemacs--hunk-at (line)
  "The one of `eemacs--hunks' that covers LINE (1-based), or nil."
  (seq-find (lambda (h)
              (let ((ns (nth 2 h)) (nl (nth 3 h)))
                ;; a deletion (NL 0) sits after line NS: it's "at" NS and NS+1
                (if (zerop nl) (<= ns line (1+ ns)) (<= ns line (+ ns nl -1)))))
            (eemacs--hunks)))

(defun eemacs--goto-change (forward)
  (let* ((line (line-number-at-pos))
         (starts (mapcar (lambda (h) (max 1 (nth 2 h))) (eemacs--hunks)))
         (to (if forward (seq-find (lambda (l) (> l line)) starts)
               (seq-find (lambda (l) (< l line)) (reverse starts)))))
    (cond (to (push-mark nil t) (goto-char (point-min)) (forward-line (1- to)))
          ((null starts) (message "No changes since the last commit"))
          (t (message (if forward "No more changes below" "No more changes above"))))))
(defun eemacs-next-change () "Go to the next change since the last commit." (interactive) (eemacs--goto-change t))
(defun eemacs-previous-change () "Go to the change before this one." (interactive) (eemacs--goto-change nil))

(defun eemacs-revert-change (&optional line)
  "Put the change at LINE (default: point's) back as it is in the last commit."
  (interactive)
  (let ((h (eemacs--hunk-at (or line (line-number-at-pos)))))
    (if (not h) (message (if eemacs-beginner "There's no change here" "No hunk at point"))
      (pcase-let ((`(,_os ,_ol ,ns ,nl ,text . ,_) h))
        (let ((old (mapconcat (lambda (l) (concat (substring l 1) "\n"))
                              (seq-filter (lambda (l) (string-prefix-p "-" l)) (split-string text "\n" t))
                              "")))
          (save-excursion
            (goto-char (point-min))
            (if (zerop nl)
                (progn (forward-line ns) (insert old))
              (forward-line (1- ns))
              (let ((beg (point)))
                (forward-line nl)
                (delete-region beg (point))
                (insert old))))
          (message (if eemacs-beginner "Put back as in the last commit" "Reverted hunk")))))))

(defun eemacs-stage-change (&optional line)
  "Stage the change at LINE (default: point's) for the next commit: that
hunk only, as it is in the buffer (save the file to stage the rest of it)."
  (interactive)
  (let ((h (eemacs--hunk-at (or line (line-number-at-pos)))))
    (if (not h) (message (if eemacs-beginner "There's no change here" "No hunk at point"))
      (pcase-let ((`(,_os ,_ol ,_ns ,_nl ,text ,rel ,root) h))
        (let* ((default-directory root)
               (patch (concat "--- a/" rel "\n+++ b/" rel "\n" text
                              (if (string-suffix-p "\n" text) "" "\n")))
               (out (with-temp-buffer
                      (insert patch)
                      (list (call-process-region (point-min) (point-max) "git" t t nil
                                                 "apply" "--cached" "--unidiff-zero" "-")
                            (buffer-string)))))
          (if (zerop (car out))
              (message (if eemacs-beginner "Staged this change for the next commit" "Staged hunk"))
            (message "Couldn't stage this change: %s" (string-trim (cadr out)))))))))

(provide 'eemacs-hunks)
;;; eemacs-hunks.el ends here
