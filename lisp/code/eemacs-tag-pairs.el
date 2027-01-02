;;; eemacs-tag-pairs.el --- a tag's two names are one: change one, and the other follows  -*- lexical-binding: t -*-

;;; In HTML, XML, JSX and templates.  Which is the other is worked out from the
;;; text as it was before the first letter changed; from then on both are kept by
;;; markers until the cursor leaves the name.  It is one change: one undo takes
;;; both back.

(require 'cl-lib)
(defvar eemacs-beginner) (defvar eemacs-mc--cursors) (defvar eemacs--void-tags)
(declare-function eemacs--tags-p "eemacs-pages") (declare-function eemacs--tag-end "eemacs-pages")
(declare-function eemacs--tag-at-p "eemacs-pages") (declare-function eemacs--tag-opener "eemacs-pages")

(defcustom eemacs-rename-tags t "Change a tag's end with its start, and its start with its end." :type 'boolean :group 'eemacs-code)

(defconst eemacs--tag-name "[^] \t\n/<>(){}\"'=,;]" "A character of a tag's name.")
(defvar-local eemacs--tag-pair nil "(FROM TO OTHER-FROM OTHER-TO), markers: the name being changed and the other.")
(defvar eemacs--tag-following nil "Non-nil while the other name is written.")

(defun eemacs--tag-closer (name start code)
  "Where the </NAME> of the tag that begins at START is; nil: it has none."
  (save-excursion
    (when-let* ((end (eemacs--tag-end start)) ((not (cdr end))))
      (goto-char (car end))
      (let ((n 1) (stop (min (point-max) (+ start 400000))) (found nil) (case-fold-search nil)
            (re (concat "<!--\\|<\\(/\\)?" (regexp-quote name) "\\(?:[ \t\n/>]\\)")))
        (while (and (not found) (re-search-forward re stop t))
          (let ((at (match-beginning 0)))
            (cond ((eq (char-after (1+ at)) ?!) (search-forward "-->" stop 'move))
                  ((match-beginning 1) (when (= 0 (setq n (1- n))) (setq found at)))
                  (t (goto-char at)
                     (let ((e (and (eemacs--tag-at-p code) (eemacs--tag-end at))))
                       (goto-char (if e (car e) (1+ at)))
                       (when (and e (not (cdr e))) (setq n (1+ n))))))))
        found))))

(defun eemacs--tag-names (pos)
  "(FROM TO OTHER-FROM OTHER-TO) of the tag whose name POS is in, or at an end of; nil: none, or it is alone."
  (save-excursion
    (goto-char pos)
    (skip-chars-backward "^] \t\n/<>(){}\"'=,;" (max (point-min) (- pos 100)))
    (let* ((from (point)) (to (progn (skip-chars-forward "^] \t\n/<>(){}\"'=,;" (min (point-max) (+ from 200))) (point))) (name (buffer-substring-no-properties from to))
           (ends (and (eq (char-before from) ?/) (eq (char-before (1- from)) ?<))) (start (cond (ends (- from 2)) ((eq (char-before from) ?<) (1- from)))))
      (when-let* (((< from to)) (start) (kind (eemacs--tags-p start)))
        (let* ((code (eq kind 'code)) (other (if ends (eemacs--tag-opener name start code)
                       (goto-char start)
                       (and (eemacs--tag-at-p code) (not (and (not code) (member (downcase name) eemacs--void-tags))) (eemacs--tag-closer name start code)))))
          (when other
            (let ((at (+ other (if ends 1 2)))) (list from to at (+ at (length name))))))))))

(defun eemacs--tag-pair-drop ()
  (when eemacs--tag-pair (dolist (m eemacs--tag-pair) (set-marker m nil)) (setq eemacs--tag-pair nil)))

(defun eemacs--tag-changing (beg end)
  "Before a change of BEG..END: if somebody types in a tag's name, know the other."
  (unless (or eemacs--tag-following (and undo-in-progress (null eemacs--tag-pair)))
    (unless (and eemacs--tag-pair (<= (car eemacs--tag-pair) beg) (<= end (cadr eemacs--tag-pair)))
      (eemacs--tag-pair-drop)
      (when (and eemacs-rename-tags (bound-and-true-p eemacs-beginner) (not undo-in-progress) (not (bound-and-true-p eemacs-mc--cursors))
                 (<= beg (point) end) (< (- end beg) 100) (symbolp this-command)
                 ;; (a formatter's changes, a server's: they see to both themselves)
                 (string-match-p "self-insert\\|delete\\|backspace\\|kill\\|yank\\|paste\\|cut" (symbol-name this-command)))
        (save-match-data
          (when-let* ((names (eemacs--tag-names beg)) ((<= (car names) beg)) ((<= end (cadr names))))
            (setq eemacs--tag-pair (mapcar #'copy-marker names))
            (set-marker-insertion-type (nth 1 eemacs--tag-pair) t) (set-marker-insertion-type (nth 3 eemacs--tag-pair) t)))))))

(defun eemacs--tag-changed (_beg _end _len)
  "After a change in a tag's name: the other is the same."
  (when (and eemacs--tag-pair (not eemacs--tag-following))
    (pcase-let ((`(,from ,to ,at ,till) eemacs--tag-pair))
      (let ((name (buffer-substring-no-properties from to)))
        (if (or undo-in-progress (not (string-match-p (concat "\\`" eemacs--tag-name "*\\'") name))) (eemacs--tag-pair-drop)
          (unless (equal name (buffer-substring-no-properties at till))
            (let ((eemacs--tag-following t))
              (save-match-data
                (save-excursion
                  (goto-char at) (insert name) (delete-region (point) till))))))))))

(defun eemacs--tag-pair-left ()
  "The cursor is out of the name: they are two again."
  (when (and eemacs--tag-pair (not (<= (car eemacs--tag-pair) (point) (cadr eemacs--tag-pair)))) (eemacs--tag-pair-drop)))

(defun eemacs--tag-pairs-on ()
  (add-hook 'before-change-functions #'eemacs--tag-changing nil t)
  (add-hook 'after-change-functions #'eemacs--tag-changed nil t)
  (add-hook 'post-command-hook #'eemacs--tag-pair-left nil t))
(advice-add 'eemacs--tags-on :after #'eemacs--tag-pairs-on)

(provide 'eemacs-tag-pairs)
;;; eemacs-tag-pairs.el ends here
