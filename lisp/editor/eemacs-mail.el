;;; eemacs-mail.el --- mail and news without a page of setup  -*- lexical-binding: t -*-

;;; Emacs reads mail and news with Gnus and sends with smtpmail; what to put
;;; in which of a dozen variables is a manual's work.  Here it is an address:
;;; the servers are the provider's, known or looked up in the directory every
;;; mail program uses (Mozilla's).  They are Gnus's and smtpmail's own
;;; variables that are set, so an init.el that sets them wins and nothing
;;; here gets in its way.
;;;
;;; The password isn't handled here: Emacs asks for it when it first connects
;;; and offers to remember it, as it does for everything (auth-source).

(require 'cl-lib)
(require 'seq)
(defvar eemacs-beginner)
(defvar gnus-select-method) (defvar gnus-secondary-select-methods) (defvar gnus-default-subscribed-newsgroups)
(defvar smtpmail-smtp-server) (defvar smtpmail-smtp-service) (defvar smtpmail-stream-type) (defvar smtpmail-smtp-user)
(defvar message-send-mail-function) (defvar send-mail-function)

(defconst eemacs-mail--known
  '(("gmail.com" "imap.gmail.com" "smtp.gmail.com" "Gmail wants an app password here, not your usual one: myaccount.google.com/apppasswords")
    ("googlemail.com" "imap.gmail.com" "smtp.gmail.com" "Gmail wants an app password here, not your usual one: myaccount.google.com/apppasswords")
    ("fastmail.com" "imap.fastmail.com" "smtp.fastmail.com" "Fastmail wants an app password here: Settings, Privacy & Security")
    ("icloud.com" "imap.mail.me.com" ("smtp.mail.me.com" 587 starttls) "iCloud wants an app password here: account.apple.com")
    ("me.com" "imap.mail.me.com" ("smtp.mail.me.com" 587 starttls) "iCloud wants an app password here: account.apple.com")
    ("yahoo.com" "imap.mail.yahoo.com" "smtp.mail.yahoo.com" "Yahoo wants an app password here: Account Security")
    ("gmx.net" "imap.gmx.net" "mail.gmx.net") ("gmx.de" "imap.gmx.net" "mail.gmx.net") ("gmx.com" "imap.gmx.com" "mail.gmx.com")
    ("web.de" "imap.web.de" "smtp.web.de") ("wp.pl" "imap.wp.pl" "smtp.wp.pl") ("onet.pl" "imap.poczta.onet.pl" "smtp.poczta.onet.pl")
    ("o2.pl" "poczta.o2.pl" "poczta.o2.pl") ("interia.pl" "poczta.interia.pl" "poczta.interia.pl") ("mailbox.org" "imap.mailbox.org" "smtp.mailbox.org")
    ("posteo.de" "posteo.de" "posteo.de") ("zoho.com" "imap.zoho.com" "smtp.zoho.com"))
  "(DOMAIN IMAP SMTP [NOTE]): mail over TLS, 993 and 465; SMTP can be (HOST PORT TYPE).")

(defconst eemacs-mail--not-here
  '("outlook.com" "hotmail.com" "live.com" "msn.com")
  "Providers that let no program in with a password any more.")

(defun eemacs-mail--look-up (domain)
  "DOMAIN's servers from Mozilla's directory: (IMAP SMTP) as in `eemacs-mail--known', or nil."
  (when-let* ((b (ignore-errors (let ((url-request-extra-headers nil))
                                  (url-retrieve-synchronously (concat "https://autoconfig.thunderbird.net/v1.1/" (url-hexify-string domain)) t t 6)))))
    (unwind-protect
        (with-current-buffer b
          (goto-char (point-min))
          (when (and (looking-at "HTTP/[0-9.]+ 200") (re-search-forward "\r?\n\r?\n" nil t))
            (eemacs-mail--read-directory (car (xml-parse-region (point) (point-max))))))
      (kill-buffer b))))

(defun eemacs-mail--read-directory (config)
  "The servers in CONFIG, a parsed clientConfig: those reached with TLS."
  (let* ((provider (car (xml-get-children config 'emailProvider)))
         (servers (lambda (tag type)
                    (delq nil
                          (mapcar (lambda (s)
                                    (let ((get (lambda (k) (string-trim (or (nth 2 (car (xml-get-children s k))) "")))))
                                      (and (equal (xml-get-attribute s 'type) type) (member (funcall get 'socketType) '("SSL" "STARTTLS"))
                                           (list (funcall get 'hostname) (string-to-number (funcall get 'port))
                                                 (if (equal (funcall get 'socketType) "SSL") 'ssl 'starttls)))))
                                  (xml-get-children provider tag)))))
         (best (lambda (l) (or (seq-find (lambda (s) (eq (nth 2 s) 'ssl)) l) (car l))))
         (imap (funcall best (funcall servers 'incomingServer "imap"))) (smtp (funcall best (funcall servers 'outgoingServer "smtp"))))
    (and imap smtp (list imap smtp))))

(defun eemacs-mail--server (s port)
  "S, a host or (HOST PORT TYPE), as the latter."
  (if (consp s) s (list s port 'ssl)))

(defun eemacs-mail--save (var value)
  "Set VAR to VALUE, now and in the settings file."
  ;; (Custom writes nothing for an Emacs with no init file of its own)
  (let ((inhibit-message t) (user-init-file (or user-init-file custom-file))) (customize-save-variable var value)))

(defun eemacs-mail--use (address name imap smtp)
  "Send and read ADDRESS's mail (NAME's) through IMAP and SMTP, each (HOST PORT TYPE)."
  (require 'smtpmail) (require 'message) (require 'gnus)
  (eemacs-mail--save 'user-full-name name)
  (eemacs-mail--save 'user-mail-address address)
  (eemacs-mail--save 'smtpmail-smtp-server (car smtp))
  (eemacs-mail--save 'smtpmail-smtp-service (nth 1 smtp))
  (eemacs-mail--save 'smtpmail-stream-type (nth 2 smtp))
  (eemacs-mail--save 'smtpmail-smtp-user address)
  (eemacs-mail--save 'send-mail-function 'smtpmail-send-it)
  (eemacs-mail--save 'message-send-mail-function 'message-smtpmail-send-it)
  (let ((mail `(nnimap ,address (nnimap-address ,(car imap)) (nnimap-server-port ,(nth 1 imap)) (nnimap-stream ,(nth 2 imap)) (nnimap-user ,address))))
    (eemacs-mail--save 'gnus-secondary-select-methods
                       (cons mail (seq-remove (lambda (m) (eq (car m) 'nnimap)) gnus-secondary-select-methods)))
    (when (eemacs-mail--news-untouched-p) (eemacs-mail--save 'gnus-select-method '(nnnil "")))))

(defun eemacs-mail-setup ()
  "Read and send mail from an address of yours."
  (interactive)
  (let* ((address (string-trim (read-string "Your mail address: " (and (string-match-p "@.+\\.[a-z]+\\'" (or user-mail-address "")) user-mail-address))))
         (domain (and (string-match "\\`[^@ ]+@\\([^@ ]+\\.[^@ ]+\\)\\'" address) (downcase (match-string 1 address)))))
    (cond
     ((not domain) (message "That isn't a mail address"))
     ((member domain eemacs-mail--not-here)
      (message "Microsoft's mail (%s) no longer lets programs in with a password, so eemacs can't read it" domain))
     (t
      (let* ((name (string-trim (read-string "Your name, as others see it: " (user-full-name))))
             (known (cdr (assoc domain eemacs-mail--known)))
             (found (or known (progn (message "Looking up %s…" domain) (eemacs-mail--look-up domain))))
             (imap (if found (eemacs-mail--server (car found) 993)
                     (list (string-trim (read-string (format "%s isn't in the directory. Its server for reading mail: " domain) (concat "imap." domain))) 993 'ssl)))
             (smtp (if found (eemacs-mail--server (nth 1 found) 465)
                     (list (string-trim (read-string "Its server for sending: " (concat "smtp." domain))) 465 'ssl))))
        (eemacs-mail--use address name imap smtp)
        (message "Mail for %s is set up (%s, %s). %s" address (car imap) (car smtp)
                 (or (nth 2 known) "You are asked for the password when it connects")))))))

(defun eemacs-mail--news-untouched-p ()
  "Is the news server still the one Gnus makes up when none was said?"
  (equal gnus-select-method '(nntp "news")))

(defun eemacs-mail--needs-setup-p ()
  "Is there nothing for Gnus to read: no account said here, in init.el or in a file of its own?"
  (require 'gnus-start)
  (and (bound-and-true-p eemacs-beginner) (not (gnus-alive-p)) (eemacs-mail--news-untouched-p) (null gnus-secondary-select-methods)
       (not (getenv "NNTPSERVER"))
       (not (seq-some (lambda (ext) (file-exists-p (concat gnus-init-file ext))) '("" ".el" ".elc")))))

(defun eemacs-news-setup ()
  "Read newsgroups and mailing lists from Gmane, which is open to everyone."
  (interactive)
  (require 'gnus)
  (eemacs-mail--save 'gnus-select-method '(nntp "news.gmane.io"))
  (eemacs-mail--save 'gnus-default-subscribed-newsgroups '("gmane.emacs.help" "gmane.emacs.devel" "gmane.emacs.announce"))
  (message "News comes from news.gmane.io"))

;;; ── What it looks like ──────────────────────────────────────────────────

(defvar gnus-permanently-visible-groups) (defvar gnus-group-line-format) (defvar gnus-summary-line-format) (defvar gnus-inhibit-startup-message)
(defvar gnus-read-active-file) (defvar gnus-always-read-dribble-file) (defvar gnus-check-new-newsgroups) (defvar gnus-interactive-exit)
(defvar gnus-large-newsgroup) (defvar gnus-newsgroup-maximum-articles) (defvar gnus-parameters) (defvar gnus-tmp-group) (defvar gnus-tmp-number-of-unread)
(defvar gnus-active-hashtb) (defvar gnus-newsrc-hashtb)

(defun eemacs-mail--group-name (group)
  "GROUP as a person calls it: \"nnimap+me@x.org:INBOX\" is \"Inbox\"."
  (let ((name (replace-regexp-in-string "\\`[^:]*:" "" (string-remove-prefix "nndraft:" group))))
    (cond ((string-equal-ignore-case name "inbox") "Inbox")
          ((equal group "nndraft:drafts") "Drafts (unsent)")
          (t (replace-regexp-in-string "\\`\\[[^]]+\\]/" "" name)))))   ; "[Gmail]/Sent Mail"
(defun gnus-user-format-function-E (_) (eemacs-mail--group-name gnus-tmp-group))
(defun gnus-user-format-function-N (_)
  (let ((n (if (numberp gnus-tmp-number-of-unread) gnus-tmp-number-of-unread (string-to-number (format "%s" gnus-tmp-number-of-unread)))))
    (format "%6s" (if (> n 0) n ""))))

(defun eemacs-mail--subscribe ()
  "List every folder of the mail accounts, the inbox first, and the newsgroups asked for.
(Gnus waits to be told which: a new account showed nothing.)"
  (let ((mail (sort (seq-filter (lambda (g) (string-prefix-p "nnimap" g)) (hash-table-keys gnus-active-hashtb))
                    (lambda (a b) (let ((x (string-suffix-p ":INBOX" a t)) (y (string-suffix-p ":INBOX" b t))) (if (eq x y) (string< a b) x))))))
    (dolist (g (append mail (let ((own (bound-and-true-p gnus-default-subscribed-newsgroups))) (and (consp own) own))))
      (unless (gethash g gnus-newsrc-hashtb)
        (ignore-errors
          (unless (gethash g gnus-active-hashtb) (gnus-activate-group g))
          (when (gethash g gnus-active-hashtb) (gnus-group-change-level g (if (string-suffix-p ":INBOX" g t) 1 3) 9)))))))

(defconst eemacs-mail--faces
  '((message-header-name :inherit shadow) (message-header-to :weight bold) (message-header-cc :inherit default) (message-header-subject :weight bold)
    (message-header-newsgroups :inherit default) (message-header-other :inherit shadow) (message-header-xheader :inherit shadow)
    (message-separator :inherit shadow) (message-mml :inherit font-lock-constant-face)
    (message-cited-text-1 :inherit font-lock-comment-face) (message-cited-text-2 :inherit shadow) (message-cited-text-3 :inherit shadow)
    (message-cited-text-4 :inherit shadow)
    (gnus-header-name :inherit shadow) (gnus-header-from :weight bold) (gnus-header-subject :weight bold) (gnus-header-content :inherit default)
    (gnus-header-newsgroups :inherit default))
  "A mail's head and what it quotes, in the theme's own colours.")
(defun eemacs-mail--style ()
  "As their defaults, so a theme that has colours for these keeps them."
  (dolist (f eemacs-mail--faces) (when (facep (car f)) (face-spec-set (car f) `((t ,(cdr f))) 'face-defface-spec))))
(with-eval-after-load 'message (when (bound-and-true-p eemacs-beginner) (eemacs-mail--style)))
(with-eval-after-load 'gnus-art (when (bound-and-true-p eemacs-beginner) (eemacs-mail--style)))

(defmacro eemacs-mail--default (var value)
  "Set VAR to VALUE where nobody chose another."
  `(unless (and (boundp ',var) (or (get ',var 'saved-value) (not (equal ,var (eval (car (get ',var 'standard-value)) t))))) (setq ,var ,value)))

(with-eval-after-load 'gnus-sum
  (when (bound-and-true-p eemacs-beginner)
    (eemacs-mail--default gnus-summary-line-format "%U%R %*%-22,22f  %B%s  %&user-date;\n")
    (eemacs-mail--default gnus-newsgroup-maximum-articles 400)))   ; the newest: not a question about how many
(with-eval-after-load 'gnus
  (when (bound-and-true-p eemacs-beginner)
    ;; every group is listed, not only those with something unread: an empty
    ;; page says nothing.  And not all thirty thousand the server has
    (eemacs-mail--default gnus-permanently-visible-groups ".")
    (setq gnus-inhibit-startup-message t gnus-read-active-file 'some gnus-check-new-newsgroups nil
          gnus-always-read-dribble-file t gnus-interactive-exit nil gnus-large-newsgroup nil)
    (unless (bound-and-true-p gnus-parameters) (setq gnus-parameters '(("\\`nnimap" (display . all)))))   ; a folder shows what is in it
    (add-hook 'gnus-setup-news-hook #'eemacs-mail--subscribe))
  (advice-add 'gnus :around
              (lambda (f &rest args)
                (if (not (and (called-interactively-p 'any) (eemacs-mail--needs-setup-p))) (apply f args)
                  (pcase (eemacs--choose "Nothing to read is set up yet: " "Set Up My Mail" "Read Newsgroups (Gmane, open to everyone)" "Cancel")
                    ("Set Up My Mail" (eemacs-mail-setup))
                    ((pred (string-prefix-p "Read")) (eemacs-news-setup)))
                  (unless (eemacs-mail--needs-setup-p) (apply f args))))   ; (it can be left half way)
              '((name . eemacs-mail))))
;; sending with nothing set up: the address first, not a page about
;; `transport' (and before the mail is made up: its From is that address)
(defun eemacs-mail--before-send (&rest _)
  (when (and (bound-and-true-p eemacs-beginner) (eq send-mail-function 'sendmail-query-once)
             (memq message-send-mail-function '(message--default-send-mail-function sendmail-query-once)))
    (eemacs-mail-setup)
    (unless (eq send-mail-function 'smtpmail-send-it) (user-error "Not sent: no mail account is set up"))
    (save-excursion
      (save-restriction
        (message-narrow-to-headers)
        (message-remove-header "From")
        (goto-char (point-max))
        (insert "From: " (message-make-from) "\n")))))

(defun eemacs-mail-next-field ()
  "In a mail's head: finish the address, or go to the next line of it, then to the text."
  (interactive)
  (let ((tick (buffer-chars-modified-tick)) (completion-fail-discreetly t))
    (unless (and (looking-at-p "[ \t]*$") (not (memq (char-before) '(?\s ?:))) (message-point-in-header-p)
                 (ignore-errors (completion-at-point)) (/= tick (buffer-chars-modified-tick)))
      (forward-line 1)
      ;; (what the mail program writes is not for filling in)
      (while (and (not (eobp)) (message-point-in-header-p) (not (looking-at-p "\\(To\\|Cc\\|Bcc\\|Subject\\|Newsgroups\\):"))) (forward-line 1))
      (if (message-point-in-header-p) (end-of-line) (message-goto-body)))))
(with-eval-after-load 'message
  (advice-add 'message-send :before #'eemacs-mail--before-send)
  (advice-add 'message-tab :around
              (lambda (f) (if (and (bound-and-true-p eemacs-beginner) (message-point-in-header-p)) (eemacs-mail-next-field) (funcall f)))
              '((name . eemacs-mail))))

(defun eemacs-mail () "Read your mail and newsgroups." (interactive) (require 'gnus) (call-interactively #'gnus))

(defvar auth-source-creation-prompts)
(with-eval-after-load 'nnimap
  (advice-add 'nnimap-credentials :around
              (lambda (f address ports user)
                (if (not (bound-and-true-p eemacs-beginner)) (funcall f address ports user)
                  (require 'auth-source)   ; (its variable is bound below: it has to be one by then)
                  (cl-letf* ((search (symbol-function 'auth-source-search))
                             ((symbol-function 'auth-source-search)
                              (lambda (&rest args)
                                (let ((auth-source-creation-prompts `((secret . ,(format "Password for %s: " (or user "%u"))))))
                                  (apply search args)))))
                    (funcall f address ports user))))
              '((name . eemacs-mail))))

(with-eval-after-load 'gnus-group
  (when (bound-and-true-p eemacs-beginner) (eemacs-mail--default gnus-group-line-format "%M%uN  %*%(%uE%)\n")))

(provide 'eemacs-mail)
;;; eemacs-mail.el ends here
