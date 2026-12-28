;;; eemacs-remote.el --- working on another computer, over ssh  -*- lexical-binding: t -*-

;; Connect to a Server, as a newcomer means it: pick a computer, pick a
;; folder, and it is the project.  Its files, git, search, terminals and
;; language servers are the server's; the window, the typing and the theme
;; are here, so nothing waits for the network but what is on the other end of
;; it (eemacs-remote-files.el, include/eemacs/core/remote.hpp).
;;
;; ssh makes the connection, with all that ~/.ssh/config says (keys, an agent,
;; jump hosts); what it asks (a password, a code, whether to trust a new
;; computer) is asked here.  One login carries everything after it: files,
;; terminals and servers go through it (ControlMaster).  A connection that
;; drops is made again by itself, and what was open is still open.

(require 'cl-lib)
(require 'seq)
(require 'subr-x)
(require 'eemacs-remote-files)

(defvar eemacs--files-changed) (defvar eemacs--menu) (defvar eemacs-complete-folder)
(declare-function eemacs--choose "eemacs-keys-maps") (declare-function eemacs--switch-project "eemacs-files")
(declare-function eemacs--menu-items "eemacs-frame-menus") (declare-function eemacs--projects "eemacs-files")
(declare-function eemacs--maybe-eglot "eemacs-eglot") (declare-function eemacs-search--root "eemacs-project-search")
(defvar eemacs-beginner)
(declare-function eemacs--terminal-create "eemacs-terminal") (declare-function eemacs--terminal-run-native "eemacs-terminal")
(declare-function eemacs--terminal-window "eemacs-terminal") (declare-function eemacs--terminal-show "eemacs-terminal")
(declare-function eemacs--terminal-buffer "eemacs-terminal") (declare-function eemacs--terminal-display "eemacs-terminal")

(defcustom eemacs-remote-ssh '("ssh")
  "The ssh command connections are made with, and its options (\"-F\" FILE...)."
  :type '(repeat string) :group 'eemacs-remote)

(cl-defstruct (eemacs-remote--link (:constructor eemacs-remote--make-link))
  host control
  master       ; the ssh process that is logged in
  (said "")    ; what it said, and asks
  asked        ; the last secret it asked for
  ready        ; it is let in
  (tries 0) timer
  wanted       ; connected once, and not left on purpose: a drop is mended
  forwards)    ; ((PORT-THERE . PORT-HERE)...)
(defvar eemacs-remote--links (make-hash-table :test 'equal) "HOST → its `eemacs-remote--link'.")

(defun eemacs-remote--link (host)
  (or (gethash host eemacs-remote--links)
      (puthash host (eemacs-remote--make-link
                     :host host
                     ;; (a socket's name may be a hundred characters and no more)
                     :control (expand-file-name (format "eemacs-%d-%s" (emacs-pid) (substring (md5 host) 0 10))
                                                (or (getenv "XDG_RUNTIME_DIR") "/tmp")))
               eemacs-remote--links)))
(defun eemacs-remote--label (host) (replace-regexp-in-string "#.*" "" host))

(defun eemacs-remote--to (host)
  "ssh's arguments that say HOST: \"me@box#2222\" → (\"-p\" \"2222\" \"me@box\")."
  (let ((port (and (string-match "#\\([0-9]+\\)\\'" host) (match-string 1 host))))
    (append (and port (list "-p" port))
            (list (replace-regexp-in-string "[][]" "" (eemacs-remote--label host))))))
(defun eemacs-remote--ssh (host &rest options)
  "The ssh command that goes through HOST's connection: never asks, never logs in again."
  (append eemacs-remote-ssh
          (list "-S" (eemacs-remote--link-control (eemacs-remote--link host)) "-o" "ControlMaster=no" "-o" "BatchMode=yes"
                "-o" "RemoteCommand=none" "-o" "ClearAllForwardings=yes")
          options (eemacs-remote--to host)))

;;; ── Logging in ──────────────────────────────────────────────────────────

(defconst eemacs-remote--ready "eemacs-is-in")
(defun eemacs-remote--login (l batch)
  "Start ssh for the link L; a BATCH one fails rather than ask."
  (when (process-live-p (eemacs-remote--link-master l)) (delete-process (eemacs-remote--link-master l)))
  (ignore-errors (delete-file (eemacs-remote--link-control l)))
  (setf (eemacs-remote--link-said l) "" (eemacs-remote--link-ready l) nil (eemacs-remote--link-asked l) nil)
  (let ((default-directory temporary-file-directory)
        (process-environment (append '("SSH_ASKPASS_REQUIRE=never" "LC_ALL=C") process-environment)))
    (setf (eemacs-remote--link-master l)
          (make-process
           :name (concat "ssh " (eemacs-remote--link-host l)) :buffer nil :noquery t :connection-type 'pty :coding 'utf-8
           :command (append eemacs-remote-ssh
                            (list "-M" "-N" "-S" (eemacs-remote--link-control l) "-o" "ControlPersist=no"
                                  "-o" "ServerAliveInterval=10" "-o" "ServerAliveCountMax=3" "-o" "ConnectTimeout=15" "-o" "Compression=yes"
                                  "-o" "RemoteCommand=none" "-o" "RequestTTY=no"
                                  "-o" "PermitLocalCommand=yes" "-o" (concat "LocalCommand=echo " eemacs-remote--ready))
                            (and batch '("-o" "BatchMode=yes"))
                            (eemacs-remote--to (eemacs-remote--link-host l)))
           :filter (lambda (_ text)
                     (setf (eemacs-remote--link-said l) (concat (eemacs-remote--link-said l) (string-replace "\r" "" text)))
                     (when (and (not (eemacs-remote--link-ready l)) (string-search eemacs-remote--ready (eemacs-remote--link-said l)))
                       (setf (eemacs-remote--link-ready l) t (eemacs-remote--link-said l) "")
                       (eemacs-remote--attach l)))
           :sentinel (lambda (p _)
                       (when (and (not (process-live-p p)) (eq p (eemacs-remote--link-master l)) (eemacs-remote--link-wanted l))
                         (eemacs-remote--mend l)))))))
(defun eemacs-remote--attach (l)
  (eemacs--remote-attach (eemacs-remote--link-host l) (eemacs-remote--ssh (eemacs-remote--link-host l) "-T")))

(defun eemacs-remote--asks (said)
  "The question at the end of what ssh SAID, or nil: it waits for nothing."
  (let ((last (car (last (split-string said "\n")))))
    (and (string-match-p "[?:>)] *\\'" last) (not (string-blank-p last)) (string-trim last))))
(defun eemacs-remote--answer (l question)
  "Ask the person what ssh asks of the link L, and pass the answer on."
  (let* ((said (eemacs-remote--link-said l)) (host (eemacs-remote--label (eemacs-remote--link-host l)))
         ;; "(me@box) Password:": which computer it is, we say ourselves
         (question (replace-regexp-in-string "\\`([^ ()]+@[^ ()]+) " "" question)) (said (replace-regexp-in-string "^([^ ()]+@[^ ()]+) " "" said))
         (answer
          (cond
           ((string-match-p "(yes/no" question)
            (let ((key (and (string-match "\\([A-Z0-9-]+\\) key fingerprint is:? *\\([^\n]*[^.\n]\\)" said)
                            (format " (its %s key is %s)" (match-string 1 said) (match-string 2 said)))))
              (if (equal (eemacs--choose (format "You haven't connected to %s before%s." host (or key "")) "Connect" "Cancel") "Connect") "yes"
                (signal 'quit nil))))
           ((string-match-p "password\\|passphrase\\|passcode\\|code\\|token\\|OTP\\|PIN\\b" question)
            (read-passwd (concat (and (or (string-match-p "try again" said) (equal question (eemacs-remote--link-asked l))) "That wasn't right. ")
                                 (cond ((string-match-p "'s password:\\|\\`password: *\\'" question) (format "Password for %s: " host))
                                       ((string-match "passphrase for key '\\(.*\\)'" question)
                                        (format "Passphrase of your key %s: " (abbreviate-file-name (match-string 1 question))))
                                       ;; (a menu of ways to prove it: what stands above the question belongs to it)
                                       (t (concat (string-trim (replace-regexp-in-string "\n+" " \u00b7 " (string-trim said))) " "))))))
           (t (read-string (concat (string-trim said) " "))))))
    (setf (eemacs-remote--link-said l) "" (eemacs-remote--link-asked l) question)
    (process-send-string (eemacs-remote--link-master l) (concat answer "\n"))
    (when (> (length answer) 0) (clear-string answer))))

(defun eemacs-remote--why (host said)
  "What went wrong with HOST, from what ssh SAID, in plain words."
  (let ((host (eemacs-remote--label host)) (case-fold-search t))
    (cond ((string-match-p "IDENTIFICATION HAS CHANGED" said)
           (format "%s isn't the computer it was: its key has changed. If you know why, forget the old one with: ssh-keygen -R %s"
                   host (replace-regexp-in-string "\\`.*@" "" host)))
          ((string-match-p "could not resolve\\|name or service not known" said) (format "No computer is called %s" host))
          ((string-match-p "connection refused" said) (format "%s is there, but takes no ssh connections" host))
          ((string-match-p "timed out\\|no route\\|unreachable" said) (format "%s can't be reached" host))
          ((string-match-p "permission denied\\|too many authentication" said) (format "%s didn't let you in" host))
          ((string-blank-p said) (format "The connection to %s ended" host))
          (t (format "%s: %s" host (car (last (split-string (string-trim said) "\n"))))))))

(defun eemacs-remote--connect (host)
  "Connect to HOST, asking what ssh asks, and wait until it is done; an error says why not."
  (let ((l (eemacs-remote--link host)) (state (eemacs--remote-state host)) quiet done)
    (when (eq state 'up) (setq done t))
    (unless done
      (when (eemacs-remote--link-timer l) (cancel-timer (eemacs-remote--link-timer l)) (setf (eemacs-remote--link-timer l) nil))
      (unless (executable-find (car eemacs-remote-ssh)) (user-error "Connecting needs the ssh program, which isn't installed"))
      (setf (eemacs-remote--link-wanted l) nil)
      (cl-pushnew host eemacs-remote--left :test #'equal)   ; (until it is)
      (eemacs--remote-detach host)
      (message "Connecting to %s…" (eemacs-remote--label host))
      (redisplay)
      (unwind-protect
          (progn
            (eemacs-remote--login l nil)
            (while (not done)
              (let ((m (eemacs-remote--link-master l)) (before (eemacs-remote--link-said l)))
                (accept-process-output (and (not (eemacs-remote--link-ready l)) (process-live-p m) m) 0.03)
                (pcase (eemacs--remote-state host)
                  ('up (setq done t))
                  ('lost (if (equal (eemacs--remote-why host) "no-python") (setq done 'tramp)
                           (user-error "%s" (eemacs-remote--why host (eemacs--remote-why host)))))
                  (_ (cond ((and (not (process-live-p m)) (not (eemacs-remote--link-ready l)))
                            (user-error "%s" (eemacs-remote--why host (eemacs-remote--link-said l))))
                           ;; a question stands still; the start of a line that is still coming doesn't
                           ((not (equal before (eemacs-remote--link-said l))) (setq quiet nil))
                           ((eemacs-remote--link-ready l))
                           ((not (eemacs-remote--asks before)))
                           ((not quiet) (setq quiet (float-time)))
                           ((> (- (float-time) quiet) 0.08)
                            (setq quiet nil)
                            (eemacs-remote--answer l (eemacs-remote--asks before))
                            (message "Connecting to %s…" (eemacs-remote--label host))
                            (redisplay))))))))
        (unless done
          (eemacs--remote-detach host)
          (when (process-live-p (eemacs-remote--link-master l)) (delete-process (eemacs-remote--link-master l)))))
      (setf (eemacs-remote--link-wanted l) t (eemacs-remote--link-tries l) 0)
      (setq eemacs-remote--left (delete host eemacs-remote--left))
      (eemacs-remote--forget-programs host)
      (remhash host eemacs-remote--since)
      (when (eq done t) (eemacs--remote-ping host))   ; (how far it is: its menu says)
      (if (not (eq done 'tramp)) (message "Connected to %s" (eemacs-remote--label host))
        (cl-pushnew host eemacs-remote--tramp :test #'equal)
        (require 'tramp)
        (setq tramp-use-connection-share t
              tramp-ssh-controlmaster-options (format "-S %s -o ControlMaster=no" (eemacs-remote--link-control l)))
        (message "Connected to %s. It has no Python: files there will be slower" (eemacs-remote--label host))))
    t))

(defun eemacs-remote--forget-programs (host)
  (remhash host eemacs-remote--envs)
  (puthash host 0 eemacs-remote--since)
  (maphash (lambda (k _) (when (equal (car k) host) (remhash k eemacs-remote--programs))) eemacs-remote--programs))

;;; ── When it drops ───────────────────────────────────────────────────────

(defun eemacs-remote--state-changed (host state)
  "The link to HOST is `up', or `lost'."
  (let ((l (gethash host eemacs-remote--links)))
    (when (and l (eemacs-remote--link-wanted l))
      (pcase state
        ('lost (when (and (zerop (eemacs-remote--link-tries l)) (not (member host eemacs-remote--tramp))) (message "Lost the connection to %s; reconnecting…" (eemacs-remote--label host)))
               (eemacs-remote--mend l))
        ('up (when (> (eemacs-remote--link-tries l) 0)   ; (else it is the first time, and `eemacs-remote--connect' said so)
               (setf (eemacs-remote--link-tries l) 0)
               (eemacs-remote--back host))))))
  (force-mode-line-update t))

(defun eemacs-remote--mend (l)
  "Make the link L's connection again: soon, then less and less often."
  (unless (or (eemacs-remote--link-timer l) (not (eemacs-remote--link-wanted l))
              ;; (TRAMP's, and its login stands: nothing was lost)
              (and (member (eemacs-remote--link-host l) eemacs-remote--tramp) (process-live-p (eemacs-remote--link-master l))))
    (let* ((tries (eemacs-remote--link-tries l)) (host (eemacs-remote--link-host l)))
      (if (string-match-p "permission denied\\|IDENTIFICATION HAS CHANGED\\|host key verification" (eemacs-remote--link-said l))
          ;; it wants something only the person has: asked for when they say so
          (progn (setf (eemacs-remote--link-wanted l) nil)
                 (message "%s wants you to log in again: click its name at the bottom" (eemacs-remote--label host)))
        (setf (eemacs-remote--link-tries l) (1+ tries)
              (eemacs-remote--link-timer l)
              (run-with-timer (nth (min tries 6) '(0.2 1 2 5 10 20 30)) nil
                              (lambda ()
                                (setf (eemacs-remote--link-timer l) nil)
                                (unless (memq (eemacs--remote-state host) '(up connecting))
                                  ;; (the login may be fine, and only the helper gone)
                                  (condition-case nil
                                      (if (and (process-live-p (eemacs-remote--link-master l)) (eemacs-remote--link-ready l) (< tries 2))
                                          (eemacs-remote--attach l)
                                        (eemacs-remote--login l t))
                                    (error (eemacs-remote--mend l)))))))))))   ; (ssh itself couldn't start: tried again too

(defun eemacs-remote--mend-now (host)
  "HOST is wanted this moment: don't wait for the next try."
  (when-let* ((l (gethash host eemacs-remote--links)) ((eemacs-remote--link-wanted l)) ((not (memq (eemacs--remote-state host) '(up connecting)))))
    (when (eemacs-remote--link-timer l) (cancel-timer (eemacs-remote--link-timer l)) (setf (eemacs-remote--link-timer l) nil))
    (unless (and (process-live-p (eemacs-remote--link-master l)) (not (eemacs-remote--link-ready l)))   ; (it is logging in)
      (setf (eemacs-remote--link-tries l) 0)
      (eemacs-remote--mend l))))
(defun eemacs-remote--check ()
  "The window is come back to, maybe after a night asleep: is everyone still there?
ssh itself takes half a minute to notice a connection that died in silence."
  (maphash
   (lambda (host l)
     (when (eemacs-remote--link-wanted l)
       (if (not (eq (eemacs--remote-state host) 'up)) (eemacs-remote--mend-now host)
         (let* ((there nil) (master (eemacs-remote--link-master l)))
           (eemacs-remote--post host '("ping") (lambda (_) (setq there t)))
           ;; (looked at twice: a Lisp that was busy hears the answer after its timers)
           (run-with-timer
            4 nil (lambda ()
                    (unless there
                      (run-with-timer
                       1 nil (lambda ()
                               (when (and (not there) (eq master (eemacs-remote--link-master l)) (eemacs-remote--link-wanted l))
                                 (when (process-live-p master) (delete-process master))
                                 (eemacs-remote--state-changed host 'lost)))))))))))
   eemacs-remote--links))

(defun eemacs-remote--back (host)
  "HOST is connected again: what stopped with it starts again."
  (message "Connected to %s again" (eemacs-remote--label host))
  (eemacs-remote--forget-programs host)
  (remhash host eemacs-remote--since)
  (cl-incf eemacs--files-changed)
  (dolist (f (eemacs-remote--link-forwards (eemacs-remote--link host))) (eemacs-remote--forward host (car f) (cdr f)))
  (dolist (b (buffer-list))
    (with-current-buffer b
      (when (and (bound-and-true-p eemacs-remote--save-later) buffer-file-name (equal (eemacs-remote-host buffer-file-name) host))
        (setq eemacs-remote--save-later nil)
        (when (buffer-modified-p)   ; (changed there meanwhile: that is for the person to look at)
          (if (verify-visited-file-modtime b) (save-buffer)
            (message "%s wasn't saved: it changed on %s meanwhile" (buffer-name) (eemacs-remote--label host)))))
      (when (and buffer-file-name (equal (eemacs-remote-host buffer-file-name) host) (get-buffer-window b t) (fboundp 'eemacs--maybe-eglot))
        (ignore-errors (eemacs--maybe-eglot))))))

(defun eemacs-remote-reconnect (&optional host)
  "Connect to this project's server again."
  (interactive)
  (let ((host (or host (eemacs-remote--current))))
    (if (not host) (message "This project is on this computer")
      (eemacs-remote--connect host)
      (eemacs-remote--back host))))
(defun eemacs-remote-disconnect (&optional host)
  "Leave this project's server.  Files that are open stay on screen."
  (interactive)
  (let* ((host (or host (eemacs-remote--current))) (l (and host (gethash host eemacs-remote--links))))
    (if (not l) (message "Not connected to a server")
      (setf (eemacs-remote--link-wanted l) nil)
      (when (eemacs-remote--link-timer l) (cancel-timer (eemacs-remote--link-timer l)) (setf (eemacs-remote--link-timer l) nil))
      (setq eemacs-remote--tramp (delete host eemacs-remote--tramp))
      (cl-pushnew host eemacs-remote--left :test #'equal)
      (eemacs--remote-detach host)
      (when (process-live-p (eemacs-remote--link-master l)) (delete-process (eemacs-remote--link-master l)))
      (message "Disconnected from %s" (eemacs-remote--label host)))))

;;; ── Choosing where ──────────────────────────────────────────────────────

(defun eemacs-remote--current ()
  "The host this window's project (or this buffer) is on, or nil."
  (or (eemacs-remote-host) (eemacs-remote-host (default-value 'default-directory))))

(defun eemacs-remote--config-hosts (&optional file depth)
  "The computers ~/.ssh/config names (FILE, and those it includes)."
  (let ((file (or file "~/.ssh/config")) hosts)
    (when (and (file-readable-p file) (< (or depth 0) 5))
      (with-temp-buffer
        (insert-file-contents file)
        (while (re-search-forward "^[ \t]*\\(host\\|include\\)[ \t=]+\\(.*\\)$" nil t)
          (let ((include (string-equal-ignore-case (match-string 1) "include")))
            (dolist (w (split-string (replace-regexp-in-string "#.*\\|\"" "" (match-string 2)) nil t))
              (cond (include (save-match-data
                               (dolist (f (file-expand-wildcards (expand-file-name w "~/.ssh/") t))
                                 (setq hosts (append (reverse (eemacs-remote--config-hosts f (1+ (or depth 0)))) hosts)))))
                    ((string-match-p "[*?!]" w))
                    (t (push w hosts))))))))
    (delete-dups (nreverse hosts))))

(defun eemacs-remote-place-label (dir)
  "DIR, on a host, as it is shown to people: \"box: ~/src/app\"."
  (let ((at (save-match-data (eemacs-remote--split (abbreviate-file-name (directory-file-name dir))))))
    (if at (format "%s: %s" (eemacs-remote--label (cadr at)) (cddr at)) (abbreviate-file-name dir))))

(defun eemacs-remote--read-name (text)
  "What a person typed for a computer, as (HOST . PATH): \"me@box\", \"box:2222\",
\"box:~/src\", \"ssh me@box -p 2222\", \"ssh://me@box:2222/src\"."
  (let ((s (string-trim text)) port path)
    (setq s (string-remove-prefix "ssh " s))
    (when (string-match "[ \t]*-p[ \t]*\\([0-9]+\\)[ \t]*" s) (setq port (match-string 1 s) s (string-trim (replace-match " " t t s))))
    (when (string-match "\\`/?ssh:\\(//\\)?" s) (setq s (substring s (match-end 0))))
    (when (string-match "\\`\\([^/]*?\\):\\([0-9]+\\)\\(/.*\\)?\\'" s)
      (let ((h (match-string 1 s)) (p (match-string 2 s)) (rest (match-string 3 s))) (setq port p path rest s h)))
    (when (string-match "\\`\\([^/:]+\\):?\\([/~].*\\)\\'" s)
      (let ((h (match-string 1 s)) (p (match-string 2 s))) (setq path p s h)))
    (setq s (string-remove-suffix ":" s))
    (unless (or (string-empty-p s) (string-match-p "[ \t|/:]" s))
      (cons (if port (concat s "#" port) s) path))))

(defun eemacs-remote-open (&optional where)
  "Work on another computer over ssh: choose it, then a folder of it."
  (interactive)
  (let* ((recent (mapcar (lambda (d) (cons (eemacs-remote-place-label d) d)) (seq-filter #'eemacs-remote-host (eemacs--projects))))
         (pick (or where (completing-read "Connect to a server (me@computer): " (append (mapcar #'car recent) (eemacs-remote--config-hosts))))))
    (if-let* ((dir (cdr (assoc pick recent)))) (eemacs--switch-project dir)
      (let* ((at (or (eemacs-remote--read-name pick) (user-error "A server is written me@computer"))) (host (car at)) (prefix (format "/ssh:%s:" host)))
        (eemacs-remote--connect host)
        (let ((name (and (cdr at) (expand-file-name (concat prefix (cdr at))))))
          (cond ((and name (file-directory-p name)) (eemacs--switch-project name))
                ((and name (file-exists-p name)) (eemacs--switch-project (or (vc-root-dir) (file-name-directory name))) (find-file name))
                (t (eemacs-remote-open-folder host))))))))

(defun eemacs-remote-open-folder (&optional host)
  "Open another folder of this project's server."
  (interactive)
  (let ((host (or host (eemacs-remote--current) (user-error "This project is on this computer"))))
    (eemacs-remote--connect host)
    (eemacs--switch-project
     (let ((eemacs-complete-folder t) (home (expand-file-name (format "/ssh:%s:~/" host))))
       (read-directory-name (format "Open a folder on %s: " (eemacs-remote--label host)) home home t)))))

;;; ── Ports ───────────────────────────────────────────────────────────────

(defun eemacs-remote--forward (host there here)
  "Make this computer's port HERE be HOST's port THERE; nil if HERE is taken."
  (let ((default-directory temporary-file-directory))
    (zerop (apply #'call-process (car (eemacs-remote--ssh host)) nil nil nil
                  (cdr (append eemacs-remote-ssh
                               (list "-S" (eemacs-remote--link-control (eemacs-remote--link host)) "-O" "forward" "-L" (format "127.0.0.1:%d:localhost:%d" here there))
                               (eemacs-remote--to host)))))))
(defun eemacs-remote-port (host there)
  "The port of this computer that is HOST's port THERE, forwarded now if it wasn't."
  (let* ((l (eemacs-remote--link host)) (had (assq there (eemacs-remote--link-forwards l))) (here there) (tries 0))
    (or (cdr had)
        (progn
          (when (< here 1024) (setq here (+ here 8000)))
          (while (and (< tries 20) (not (eemacs-remote--forward host there here))) (setq here (1+ here) tries (1+ tries)))
          (if (= tries 20) (user-error "%s's port %d can't be forwarded" (eemacs-remote--label host) there)
            (push (cons there here) (eemacs-remote--link-forwards l))
            here)))))
(defun eemacs-remote-forward-port ()
  "Reach a port of this project's server from this computer: a web app that
runs there opens in the browser here."
  (interactive)
  (let ((host (or (eemacs-remote--current) (user-error "This project is on this computer"))) choices)
    (let ((r (eemacs--remote-ask host "Looking for ports" host '("ports"))))
      (while r (push (cons (if (string-empty-p (cadr r)) (car r) (format "%s  %s" (car r) (cadr r))) (string-to-number (car r))) choices)
             (setq r (cddr r))))
    (setq choices (nreverse choices))
    (let* ((pick (completing-read (format "Port of %s to open here: " (eemacs-remote--label host)) (mapcar #'car choices)))
           (there (or (cdr (assoc pick choices)) (string-to-number pick))))
      (unless (< 0 there 65536) (user-error "A port is a number"))
      (let ((url (format "http://localhost:%d/" (eemacs-remote-port host there))))
        (kill-new url)
        (message "%s is port %d of %s (copied)" url there (eemacs-remote--label host))))))
(defun eemacs-remote--stop-forward (host there)
  (let* ((l (eemacs-remote--link host)) (f (assq there (eemacs-remote--link-forwards l))) (default-directory temporary-file-directory))
    (when f
      (setf (eemacs-remote--link-forwards l) (delq f (eemacs-remote--link-forwards l)))
      (apply #'call-process (car eemacs-remote-ssh) nil nil nil
             (append (cdr eemacs-remote-ssh)
                     (list "-S" (eemacs-remote--link-control l) "-O" "cancel" "-L" (format "127.0.0.1:%d:localhost:%d" (cdr f) there))
                     (eemacs-remote--to host)))
      (message "Port %d is no longer forwarded" there))))
(defun eemacs-remote-browse (url &optional host)
  "URL, from a program on HOST: one that is about \"localhost\" there opens here."
  (let ((host (or host (eemacs-remote--current))))
    (browse-url
     (if (and host (string-match "\\`\\(https?\\)://\\(?:localhost\\|127\\.0\\.0\\.1\\|0\\.0\\.0\\.0\\|\\[::1?\\]\\)\\(?::\\([0-9]+\\)\\)?\\(.*\\)\\'" url))
         (let* ((scheme (match-string 1 url)) (rest (match-string 3 url))
                (there (if (match-string 2 url) (string-to-number (match-string 2 url)) (if (equal scheme "https") 443 80))))
           (format "%s://localhost:%d%s" scheme (eemacs-remote-port host there) rest))
       url))))

(defun eemacs-remote--shown-state ()
  "How the project's server is: 0 reached through TRAMP, 1 being connected to
again, 2 left or lost, nil when its link says it all."
  (when-let* ((host (eemacs-remote-host (default-value 'default-directory))))
    (cond ((member host eemacs-remote--tramp) 0)
          ((memq (eemacs--remote-state host) '(up connecting)) nil)
          ((when-let* ((l (gethash host eemacs-remote--links))) (eemacs-remote--link-wanted l)) 1)
          (t 2))))

(defvar eemacs-remote--left-running nil "((HOST (TOKEN PROJECT FOLDER WHAT)...)...): terminals nobody has open, as last asked.")
(defun eemacs-remote--terminal-again (host term)
  "TERM, a terminal that still runs on HOST, is a tab of the panel again."
  (let ((b (eemacs--terminal-create)))
    (eemacs--terminal-run-native b (format "/ssh:%s:%s" host (file-name-as-directory (nth 1 term))) (car term))
    b))
(defun eemacs-remote--program-label (line)
  "LINE, a command line with NULs between its words, as people call it: \"python3 tick.py\" is tick."
  (let* ((words (split-string line "\0" t)) (name (and words (file-name-nondirectory (car words))))
         (script (and name (string-match-p "\\`-?\\(?:python\\|node\\|ruby\\|perl\\|deno\\|bun\\|bash\\|sh\\|zsh\\|fish\\)[0-9.]*\\'" name)
                      (cadr words) (not (string-prefix-p "-" (cadr words))) (cadr words))))
    (if script (file-name-base script) name)))
(defun eemacs-remote--terminals-back (&optional again)
  "The terminals left running in this project (the window closed, or this
computer did) are the panel's again.  AGAIN: this is the second look, for one
that a window which is only just gone still had."
  (when-let* ((host (eemacs-remote-host (default-value 'default-directory))) ((bound-and-true-p eemacs-native-terminal)) (eemacs-beginner))
    (let ((root (file-remote-p (file-name-as-directory (expand-file-name (default-value 'default-directory))) 'localname)))
      (unless again
        (let ((dir (default-value 'default-directory)))
          (run-with-timer 4 nil (lambda () (when (equal dir (default-value 'default-directory)) (eemacs-remote--terminals-back t))))))
      (eemacs-remote--post
       host '("terms")
       (lambda (f)
         (let ((ours (delq nil (mapcar (lambda (b) (buffer-local-value 'eemacs--terminal-token b)) (buffer-list)))) here other)
           (while f
             (let ((term (list (nth 0 f) (nth 1 f) (nth 2 f) (eemacs-remote--program-label (nth 3 f)))))
               (cond ((member (car term) ours))
                     ((string-prefix-p root (file-name-as-directory (nth 1 term))) (push term here))
                     (t (push term other))))
             (setq f (nthcdr 5 f)))
           (setf (alist-get host eemacs-remote--left-running nil nil #'equal) (nreverse other))
           (when here
             (dolist (term (nreverse here)) (eemacs-remote--terminal-again host term))
             (when-let* ((w (eemacs--terminal-window))) (eemacs--terminal-show w (eemacs--terminal-buffer)))
             (let ((what (delete-dups (delq nil (mapcar (lambda (term) (nth 3 term)) here)))))
               (message "%s still open on %s: %s shows %s"
                        (cond (what (concat (string-join what ", ") (if (cdr what) " are" " is")))
                              ((cdr here) (format "%d terminals are" (length here))) (t "Your terminal is"))
                        (eemacs-remote--label host) (if eemacs-beginner "Ctrl+`" "C-`") (if (or (cdr here) (cdr what)) "them" "it"))))))))))

;;; ── Its name at the bottom ────────────────────────────────────────────

(defun eemacs-remote--short (host path)
  "PATH of HOST, from its home when it is in it: \"~/src\"."
  (file-remote-p (abbreviate-file-name (format "/ssh:%s:%s" host path)) 'localname))

(defun eemacs-remote-menu ()
  "What can be done about this project's server: a click on its name."
  (interactive)
  (let* ((host (or (eemacs-remote--current) (user-error "This project is on this computer"))) (l (eemacs-remote--link host))
         (state (eemacs--remote-state host)) (info (eemacs--remote-info host)) (m (make-sparse-keymap)) (n 0)
         (add (lambda (label fn)
                (define-key-after m (vector (intern (format "i%d" (setq n (1+ n)))))
                  (if label `(menu-item ,label ,(and fn (lambda () (interactive) (funcall fn))) :enable ,(and fn t)) '(menu-item "--"))))))
    (eemacs--remote-ping host)
    (funcall add (pcase state
                   ('up (format "Connected to %s%s" (eemacs-remote--label host)
                                (let ((ms (nth 7 info))) (if (and ms (> ms 0)) (format " (%s ms away)" (if (< ms 10) (format "%.1f" ms) (round ms))) ""))))
                   (_ (if (member host eemacs-remote--tramp) (format "Connected to %s (no Python there: slower)" (eemacs-remote--label host))
                        (format "Not connected to %s" (eemacs-remote--label host)))))
             nil)
    (funcall add nil nil)
    (when (eq state 'up)
      (funcall add "Open Another Folder There…" (lambda () (eemacs-remote-open-folder host)))
      (funcall add "Forward a Port…" #'eemacs-remote-forward-port)
      (dolist (f (reverse (eemacs-remote--link-forwards l)))
        (funcall add (format "Stop Forwarding Port %d" (car f)) (lambda () (eemacs-remote--stop-forward host (car f)))))
      (dolist (term (cdr (assoc host eemacs-remote--left-running)))   ; (of other folders: this one's are in the panel)
        (funcall add (format "Terminal in %s%s" (eemacs-remote--short host (nth 2 term)) (if (nth 3 term) (concat ": " (nth 3 term)) ""))
                 (lambda ()
                   (setf (alist-get host eemacs-remote--left-running nil nil #'equal) (delq term (cdr (assoc host eemacs-remote--left-running))))
                   (let ((b (eemacs-remote--terminal-again host term)))
                     (when-let* ((w (or (eemacs--terminal-window) (eemacs--terminal-display b)))) (eemacs--terminal-show w b) (select-window w))))))
      (funcall add nil nil))
    (funcall add "Connect to Another Server…" #'eemacs-remote-open)
    (funcall add nil nil)
    (if (eq state 'up) (funcall add "Disconnect" (lambda () (eemacs-remote-disconnect host)))
      (funcall add "Reconnect" (lambda () (eemacs-remote-reconnect host))))
    (setq eemacs--menu (list m nil (vconcat (eemacs--menu-items m))))))

(provide 'eemacs-remote)
;;; eemacs-remote.el ends here
