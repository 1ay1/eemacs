;;; eemacs-signature.el --- signature help inside a call  -*- lexical-binding: t -*-

;;; Signature help: inside a call, the function's parameters above the
;;; cursor with the one being typed highlighted (Zed's, VS Code's).  The
;;; sources are eldoc's signature functions: the language server's
;;; signatureHelp, Emacs Lisp's arglists.

(require 'cl-lib)

(defcustom eemacs-signature-help t
  "Show a function's parameters above the cursor while typing its arguments."
  :type 'boolean :group 'eemacs-code)

(defvar eemacs--signature nil
  "What the frontends draw: (WINDOW-ID TEXT ACTIVE-BEG ACTIVE-END OPEN), the
active parameter's character range in TEXT (nil: none) and where the call's
bracket is, or nil.")
(defvar eemacs--signature-key nil)
(defvar eemacs--signature-seq 0)

(defun eemacs--signature-active (s)
  "The range of S whose face marks the parameter being typed."
  (let ((p 0) beg end)
    (while (and (< p (length s)) (not end))
      (let* ((f (get-text-property p 'face s)) (fs (if (listp f) f (list f)))
             (next (or (next-single-property-change p 'face s) (length s))))
        (when (memq 'eldoc-highlight-function-argument fs) (setq beg p end next))
        (setq p next)))
    (and beg (list beg end))))

(defun eemacs--call-open ()
  "Where the bracket that opens the call point is in is: past a subscript or
a list in one of its arguments, and brackets that only group."
  (let ((open (nth 9 (syntax-ppss))) (lisp (derived-mode-p 'lisp-data-mode)) found)
    (setq open (nreverse (copy-sequence open)))
    (while (and open (not found))
      (let ((c (char-after (car open))) (before (char-before (car open))))
        (cond ((and (eq c ?\() (or lisp (and before (or (memq (char-syntax before) '(?w ?_)) (memq before '(?> ?\) ?\])))))) (setq found (car open)))
              ((and (eq c ?\{) (not (memq before '(?\( ?, ?= ?\s ?> ?\])))) (setq open nil))
              ((and (eq c ?\{) (eq before ?\s)) (setq open nil))))   ; a block: outside any call
      (setq open (cdr open)))
    found))

(defun eemacs--signature-sources ()
  (seq-filter #'functionp
              (list (and (fboundp 'eglot-managed-p) (eglot-managed-p) #'eglot-signature-eldoc-function)
                    (and (derived-mode-p 'emacs-lisp-mode 'lisp-interaction-mode) #'elisp-eldoc-funcall))))

(defvar eemacs--signature-off nil "Where the call opens whose card Escape closed: it stays closed there.")
(defun eemacs--signature-close ()
  "Close the card, for the rest of this call."
  (setq eemacs--signature-off (nth 2 eemacs--signature-key) eemacs--signature nil)
  (cl-incf eemacs--signature-seq))
(defun eemacs--signature-update ()
  "On idle: ask for the signature of the call point is in."
  (let* ((w (selected-window)) (b (window-buffer w)))
    (with-current-buffer b
      (let* ((open (and eemacs-signature-help (not (minibufferp)) buffer-file-name
                        (not (bound-and-true-p isearch-mode))   ; a search walks through calls: it isn't typing one
                        (eemacs--call-open)))
             (sources (and open (eemacs--signature-sources)))
             (key (and sources (list w b open (point) (buffer-chars-modified-tick)))))
        (unless (eql open eemacs--signature-off) (setq eemacs--signature-off nil))
        (cond
         ((not sources) (setq eemacs--signature nil eemacs--signature-key nil eemacs--signature-off nil))
         ((and eemacs--signature-off (eql open eemacs--signature-off)))
         ((equal key eemacs--signature-key))
         ;; inside a string a server guesses (clangd names another call): what
         ;; the call's `(' or `,' already showed stays, nothing new is asked
         ((nth 3 (syntax-ppss))
          (unless (eq open (nth 2 eemacs--signature-key)) (setq eemacs--signature nil eemacs--signature-key nil)))
         (t
          (setq eemacs--signature-key key)
          ;; the server must see what was just typed (eglot sends changes on idle)
          (when (fboundp 'eglot--signal-textDocument/didChange)
            (ignore-errors (eglot--signal-textDocument/didChange)))
          (let ((seq (cl-incf eemacs--signature-seq)) (id (eemacs--window-id w)))
            (dolist (f sources)
              (ignore-errors
                (let ((r (funcall f (lambda (doc &rest plist)
                                      (when (and (= seq eemacs--signature-seq) (stringp doc) (not (string-empty-p doc)))
                                        (let* ((echo (plist-get plist :echo))
                                               (s (car (split-string (if (stringp echo) echo doc) "\n")))
                                               (thing (plist-get plist :thing))
                                               (s (if (and thing (string-prefix-p "(" s))
                                                      (concat (format "%s " thing) (substring s 1 -1))
                                                    s))
                                               (act (eemacs--signature-active s)))
                                          (setq eemacs--signature
                                                (list id (substring-no-properties s) (car act) (cadr act) (copy-marker open)))))))))
                  (when (stringp r) nil)))))))))))

(defvar eemacs--signature-timer (run-with-idle-timer 0.15 t #'eemacs--signature-update))

(defun eemacs--signature-after-command ()
  "Typing `(' or `,' asks at once (the trigger characters); moving out of the
call or closing it drops the card at once."
  (when eemacs-signature-help
    (cond ((memq last-command-event '(?\( ?,)) (eemacs--signature-update))
          ((and eemacs--signature (not (eq (eemacs--call-open) (nth 2 eemacs--signature-key))))
           (setq eemacs--signature nil eemacs--signature-key nil)))))
(add-hook 'post-command-hook #'eemacs--signature-after-command)

(provide 'eemacs-signature)
;;; eemacs-signature.el ends here
