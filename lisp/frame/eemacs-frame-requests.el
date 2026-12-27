;;; eemacs-frame-requests.el --- what Lisp asks of the frame: its own commands, themes, the panel  -*- lexical-binding: t -*-

(require 'cl-lib)
(require 'seq)
(require 'subr-x)

(defvar eemacs--frontend-request '(0)
  "(COUNT . NAME): the frontend runs its own command NAME when COUNT moves.")
(defun eemacs--run-in-frontend (name)
  (setq eemacs--frontend-request (cons (1+ (car eemacs--frontend-request)) name)))
(defvar eemacs--frontend-answered nil
  "The COUNT of `eemacs--frontend-request' the frame has acted on, in a frame
that says so (the window's).  Until it has, keys typed after the request
wait: they are for what it opens (a list of themes), not for the file.")
(defvar eemacs--frontend-answering nil "Non-nil while the frame is doing what was asked (it sets this).")

(defvar eemacs--tui-themes nil
  "((TITLE . NAME) ...): the terminal frontend's themes (nil in the window one,
which applies a pick itself).")

(defun eemacs--use-theme (sym)
  "Load theme SYM and keep it for the terminal's next start (custom.el)."
  (eemacs-load-theme sym)
  (when (fboundp 'eemacs-ext--save) (eemacs-ext--save 'eemacs-tui-theme sym))
  (message (if (bound-and-true-p eemacs-beginner) "Theme: %s" "Loaded theme ‘%s’")
           (or (car (rassoc (symbol-name sym) eemacs--tui-themes)) sym)))

(defun eemacs-choose-theme ()
  "Pick a theme from a list; it is kept for next time."
  (interactive)
  (cond (eemacs--tui-themes
         (eemacs--choose-theme (mapcar (if (bound-and-true-p eemacs-beginner) #'car #'cdr) eemacs--tui-themes)
                               (mapcar #'cdr eemacs--tui-themes)))
        ((fboundp 'eemacs-ui-load-theme) (eemacs-ui-load-theme))
        (t (call-interactively #'load-theme))))

(defun eemacs--tui-start-theme ()
  "The terminal's theme at start: the saved one, else the house theme."
  (unless custom-enabled-themes
    (let ((saved (car (get 'eemacs-tui-theme 'saved-value))))
      (ignore-errors
        (eemacs-load-theme (or (and saved (ignore-errors (eval saved t)))
                               (bound-and-true-p eemacs-tui-theme)
                               'eemacs-mocha))))))

(defun eemacs--choose-theme (names &optional raw current)
  "Ask for one of the frontend's themes NAMES; it applies the pick.
CURRENT, the one in use, is where the list starts (the selection is tried on).
RAW are their `load-theme' names: any other theme Emacs can load (its own,
an installed package's) is offered after them, and loaded as Lisp's."
  (let* ((completion-ignore-case t)
         (others (and raw (cl-remove-if (lambda (s) (member (symbol-name s) raw))
                                        (ignore-errors (custom-available-themes)))))
         (extra (mapcar (lambda (s)
                          (cons (if (bound-and-true-p eemacs-beginner)
                                    (mapconcat #'capitalize (split-string (symbol-name s) "-") " ")
                                  (symbol-name s))
                                s))
                        others))
         (extra (cl-remove-if (lambda (e) (member (car e) names)) extra))
         (all (append names (mapcar #'car extra)))
         (pick (completing-read "Theme: "
                                (lambda (s pred action)
                                  (if (eq action 'metadata)
                                      '(metadata (category . theme) (display-sort-function . identity))
                                    (complete-with-action action all s pred)))
                                nil t nil nil (and current (member current all) current))))
    (cond ((and (member pick names) eemacs--tui-themes)
           (eemacs--use-theme (intern (or (cdr (assoc pick eemacs--tui-themes)) pick))))
          ((member pick names) (eemacs--run-in-frontend (concat "theme " pick)))
          ((assoc pick extra)
           (let ((sym (cdr (assoc pick extra))))
             (eemacs-load-theme sym)
             (when (fboundp 'eemacs-ext--save) (eemacs-ext--save 'eemacs-extensions-theme sym)))))))

(defvar eemacs--panel-toggles 0
  "How often `eemacs-toggle-panel' ran: the frontend flips its project
panel when this moves (the panel is the frame's chrome, a Setting).")

(defun eemacs-toggle-panel ()
  "Show or hide the project panel (Zed's Ctrl+B)."
  (interactive)
  (cl-incf eemacs--panel-toggles))

(provide 'eemacs-frame-requests)
;;; eemacs-frame-requests.el ends here
