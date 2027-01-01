;;; eemacs-extensions.el --- the Extensions page, over package.el  -*- lexical-binding: t -*-

;; Zed's Extensions page over package.el.  Every package of GNU ELPA, NonGNU
;; ELPA and MELPA, found as you type; one click installs or removes it (in a
;; child process: the editor never waits on the network), and one more uses
;; its theme or switches its mode on -- remembered, with no Lisp to write.
;;
;; The page is a buffer ("Extensions") like Welcome and Settings: the window
;; draws it from `eemacs-ext--state'; a terminal, and Emacs Mode, read the
;; same list as text.  Its keys are a search box's: type to narrow, the
;; arrows move, Enter installs or removes, Tab changes the list.

(require 'cl-lib)
(require 'seq)
(defvar eemacs-beginner) (defvar eemacs--installer) (defvar eemacs-gui-theme)
(defvar package-archives) (defvar package-archive-contents) (defvar package-alist) (defvar package-user-dir)
(defvar package-check-signature) (defvar package--initialized) (defvar package--activated)

(defcustom eemacs-extensions-on nil
  "Modes of installed extensions switched on at startup: (MODE . KIND),
KIND `global' (one switch for the editor) or `code' (on in every code file)."
  :group 'eemacs :type '(alist :key-type symbol :value-type symbol))
(defcustom eemacs-extensions-theme nil
  "The theme of an installed extension in use, or nil for the editor's own."
  :group 'eemacs :type '(choice (const nil) symbol))

(defconst eemacs-ext--buffer "Extensions")
(defconst eemacs-ext--filters '("All" "Installed" "Themes" "Languages"))
(defconst eemacs-ext--limit 60 "Rows shown at most: typing narrows the rest.")
(defconst eemacs-ext--featured
  '((catppuccin-theme . "Soft pastel themes, one light and three dark")
    (doom-themes . "A large pack of polished dark and light themes")
    (ef-themes . "Colourful, very readable themes, light and dark")
    (magit . "A complete Git client: log, branches, rebase, stash")
    (git-timemachine . "Step through the older versions of a file")
    (evil . "Vim's keys and modes")
    (multiple-cursors . "More commands for editing in many places at once")
    (yasnippet-snippets . "Ready-made snippets for dozens of languages")
    (rainbow-delimiters . "Brackets coloured by how deep they are")
    (olivetti . "Text in a calm column in the middle, for writing")
    (org-modern . "A cleaner look for Org notes")
    (org-roam . "Linked notes: a personal wiki in plain files")
    (elfeed . "Read news feeds (RSS and Atom)")
    (nov . "Read EPUB books")
    (restclient . "Send HTTP requests from a text file and see the answers")
    (docker . "See and manage Docker containers and images")
    (gptel . "Chat with language models in any file")
    (agent-shell . "Run AI coding agents in a tab of the editor")
    (haskell-mode . "Haskell") (julia-mode . "Julia") (clojure-mode . "Clojure") (zig-mode . "Zig") (nix-mode . "Nix")
    (terraform-mode . "Terraform files") (gdscript-mode . "Godot's GDScript") (solidity-mode . "Solidity contracts")
    (graphql-mode . "GraphQL schemas and queries") (just-mode . "Justfiles") (csv-mode . "Tables in CSV files, in columns"))
  "(PACKAGE . WHAT IT IS), what most people come for: all the page shows, with
what is installed, while nothing is typed (the rest is thousands).  Only what
the editor doesn't do itself.")

(defun eemacs-ext--rank (sym)
  "Where SYM is among the featured, or nil."
  (seq-position eemacs-ext--featured sym (lambda (f s) (eq (car f) s))))

(defvar eemacs-ext--query "")
(defvar eemacs-ext--filter 0 "Index into `eemacs-ext--filters'.")
(defvar eemacs-ext--selected 0)
(defvar eemacs-ext--catalogue nil "Every extension: (NAME SYMBOL VERSION SUMMARY SOURCE HAYSTACK KIND), by name.")
(defvar eemacs-ext--rows nil "The catalogue entries shown now.")
(defvar eemacs-ext--view nil "`eemacs-ext--rows' as the frontends draw them (`eemacs-ext--row').")
(defvar eemacs-ext--total 0)
(defvar eemacs-ext--picks nil "Non-nil while only the featured (and the installed) are shown.")
(defvar eemacs-ext--busy nil "((SYMBOL . install) ...): being installed.")
(defvar eemacs-ext--fetching nil "The process reading the catalogue again, if any.")
(defvar eemacs-ext--note "" "One line under the search box: what just happened.")
(defvar eemacs-ext--facts (make-hash-table :test 'eq) "SYMBOL -> (THEMES . SWITCH) of an installed extension.")
(defvar eemacs-ext--tick 0)
(defvar eemacs-ext--reported -1)
(defvar-local eemacs-ext--here nil "Non-nil in the Extensions buffer: its keys are the search box's.")

;;; ── The catalogue ───────────────────────────────────────────────────────

(defun eemacs-ext--archives ()
  "Where extensions come from: the user's archives, and MELPA too for a beginner."
  (require 'package)
  (when (and (bound-and-true-p eemacs-beginner) (not (assoc "melpa" package-archives)))
    (setq package-archives (append package-archives '(("melpa" . "https://melpa.org/packages/")))))
  package-archives)

(defun eemacs-ext--version (v)
  "Version list V as text; MELPA's build stamps (20240131.1502) as a date."
  (let ((s (if v (package-version-join v) "")))
    (if (string-match "\\`\\([0-9]\\{4\\}\\)\\([0-9]\\{2\\}\\)\\([0-9]\\{2\\}\\)\\.[0-9]+\\'" s)
        (format "%s-%s-%s" (match-string 1 s) (match-string 2 s) (match-string 3 s))
      s)))

(defun eemacs-ext--entry (d)
  (let* ((sym (package-desc-name d)) (name (symbol-name sym))
         (sum (or (package-desc-summary d) ""))
         (kw (cdr (assq :keywords (package-desc-extras d)))))
    (when (string-prefix-p "No description" sum) (setq sum ""))
    (list name sym (eemacs-ext--version (package-desc-version d)) sum (or (package-desc-archive d) "")
          (downcase (concat name " " sum))
          (cond ((string-match-p "-themes?\\'" name) 'theme)
                ((and (string-match-p "-mode\\'" name) (member "languages" kw)) 'language)))))

(defun eemacs-ext--build ()
  "Read the catalogue the archives last sent (on disk) and what is installed."
  (eemacs-ext--archives)
  (if (bound-and-true-p package--initialized)
      (ignore-errors (package-read-all-archive-contents))
    (package-initialize t))   ; what is installed, and the archives' lists
  (let ((seen (make-hash-table :test 'eq)) out)
    (dolist (e package-archive-contents)
      (puthash (car e) t seen)
      (push (eemacs-ext--entry (cadr e)) out))
    (dolist (e package-alist)
      (unless (gethash (car e) seen) (push (eemacs-ext--entry (cadr e)) out)))
    (clrhash eemacs-ext--facts)
    (setq eemacs-ext--catalogue (sort out (lambda (a b) (string< (car a) (car b)))))))

(defun eemacs-ext--stale-p ()
  "Is an archive's list missing, or more than a day old?"
  (seq-some (lambda (a)
              (let ((f (expand-file-name (format "archives/%s/archive-contents" (car a)) package-user-dir)))
                (or (not (file-exists-p f))
                    (> (float-time (time-subtract nil (file-attribute-modification-time (file-attributes f)))) 86400))))
            package-archives))

(defun eemacs-ext--setup ()
  "What a child process needs to see the same packages."
  `((require 'package)
    (setq package-user-dir ,package-user-dir
          package-archives ',package-archives
          package-check-signature ',(bound-and-true-p package-check-signature))))

(defvar eemacs-extensions-offline nil
  "Non-nil: look, don't touch -- no downloads, and nothing installed is
removed or switched.  For tests, which click on everything.")

(defun eemacs-ext--child (form done)
  "Evaluate FORM in a fresh process, then call DONE with its exit status and
the last line it printed.  The process, or nil if this host can't start one."
  (when (and (bound-and-true-p eemacs--installer) (not eemacs-extensions-offline))
    (make-process
     :name "eemacs-extensions" :buffer (generate-new-buffer " *eemacs-extensions*") :noquery t :connection-type 'pipe
     :command (append eemacs--installer (list (let ((print-length nil) (print-level nil)) (prin1-to-string form))))
     :sentinel (lambda (proc _event)
                 (unless (process-live-p proc)
                   (let ((status (process-exit-status proc))
                         (last (with-current-buffer (process-buffer proc)
                                 (car (last (split-string (buffer-string) "\n" t))))))
                     (kill-buffer (process-buffer proc))
                     (funcall done status (string-trim (or last "")))))))))

(defun eemacs-ext-refresh ()
  "Ask the archives for their lists again, without holding up the editor."
  (interactive)
  (unless (process-live-p eemacs-ext--fetching)
    (eemacs-ext--archives)
    (setq eemacs-ext--fetching
          (eemacs-ext--child `(progn ,@(eemacs-ext--setup) (package-refresh-contents))
                             (lambda (status last)
                               (setq eemacs-ext--fetching nil)
                               (eemacs-ext--build)
                               (setq eemacs-ext--note
                                     (cond ((= status 0) "")
                                           (eemacs-ext--catalogue "Couldn't update the list (offline?). Showing the last one.")
                                           (t (format "Couldn't reach the extension list: %s" last))))
                               (eemacs-ext--changed))))
    (setq eemacs-ext--note (cond (eemacs-ext--fetching
                                  (if eemacs-ext--catalogue "Updating the list\u2026" "Fetching the extension list\u2026"))
                                 (eemacs-ext--catalogue "")
                                 (t "This build can't download extensions")))
    (eemacs-ext--changed)))

;;; ── What an installed extension offers ──────────────────────────────────

(defun eemacs-ext--installed-p (sym) (and (assq sym package-alist) t))

(defun eemacs-ext--mode-kind (m)
  "How mode function M is switched on: `global', `code' (a minor mode of a buffer), or nil."
  (when (and (fboundp m) (commandp m))
    (let* ((f (symbol-function m))
           (doc (if (autoloadp f) (nth 2 f) (ignore-errors (documentation m t)))))
      (cond ((string-prefix-p "global-" (symbol-name m)) 'global)
            ((not (stringp doc)) nil)
            ((string-match-p "This is a global minor mode" doc) 'global)
            ((string-match-p "This is a minor mode" doc) 'code)))))

(defun eemacs-ext--facts-of (sym)
  "(THEMES . SWITCH) of installed SYM: the themes it brings, and (MODE . KIND)
of the mode that switches it on, or nil."
  (or (gethash sym eemacs-ext--facts)
      (puthash sym
               (let* ((d (cadr (assq sym package-alist)))
                      (dir (and d (package-desc-dir d)))
                      (themes (and dir (file-directory-p dir)
                                   (mapcar (lambda (f) (intern (string-remove-suffix "-theme.el" f)))
                                           (directory-files dir nil "-theme\\.el\\'"))))
                      (base (string-remove-suffix "-mode" (symbol-name sym)))
                      (switch (and (not themes)
                                   (seq-some (lambda (name)
                                               (let* ((m (intern-soft name)) (k (and m (eemacs-ext--mode-kind m))))
                                                 (and k (cons m k))))
                                             (list (concat "global-" base "-mode") (concat base "-global-mode")
                                                   (concat base "-mode"))))))
                 (cons themes switch))
               eemacs-ext--facts)))

(defun eemacs-ext--save (var value)
  "Set VAR to VALUE and keep it (custom.el), as Settings does."
  (set-default var value)
  (when (bound-and-true-p custom-file)
    (require 'cus-edit)
    (let ((user-init-file (or user-init-file custom-file)))
      (with-demoted-errors "Couldn't save extensions: %S"
        (customize-save-variable var value)))))

(defun eemacs-ext--set-mode (m kind on)
  (pcase kind
    ('global (funcall m (if on 1 -1)))
    (_ (if on (add-hook 'prog-mode-hook m) (remove-hook 'prog-mode-hook m))
       (dolist (b (buffer-list))
         (with-current-buffer b
           (when (derived-mode-p 'prog-mode) (ignore-errors (funcall m (if on 1 -1)))))))))

(defun eemacs-ext--switch-off (sym)
  "Before SYM goes: its mode off, its theme out of use."
  (let* ((facts (eemacs-ext--facts-of sym)) (sw (cdr facts)))
    (when (and sw (assq (car sw) eemacs-extensions-on))
      (ignore-errors (eemacs-ext--set-mode (car sw) (cdr sw) nil))
      (eemacs-ext--save 'eemacs-extensions-on (assq-delete-all (car sw) (copy-sequence eemacs-extensions-on))))
    (when (memq (car custom-enabled-themes) (car facts)) (eemacs-ext--own-theme))))

(defun eemacs-ext--own-theme ()
  "Back to the editor's own theme."
  (eemacs-ext--save 'eemacs-extensions-theme nil)
  (mapc #'disable-theme custom-enabled-themes)
  (when (and (bound-and-true-p eemacs-gui-theme) (fboundp 'eemacs-load-theme))
    (ignore-errors (eemacs-load-theme eemacs-gui-theme))))

(defun eemacs-ext--theme-chosen (theme)
  "Any theme chosen elsewhere (Settings, the theme picker) ends an extension's."
  (when (and eemacs-extensions-theme (not (eq theme eemacs-extensions-theme)))
    (eemacs-ext--save 'eemacs-extensions-theme nil)
    (eemacs-ext--changed)))
(advice-add 'eemacs-load-theme :after #'eemacs-ext--theme-chosen)

;;; ── Startup: what was installed and switched on is there again ──────────

(declare-function eemacs--at-hand-newer "eemacs-at-hand")
(defun eemacs-ext--activate ()
  "Before init.el: make installed extensions loadable (their autoloads), if any are."
  (let ((dir (if (boundp 'package-user-dir) package-user-dir (locate-user-emacs-file "elpa"))))
    (when (and (not (bound-and-true-p package--activated)) (file-directory-p dir))
      ;; (loaded by the user's Lisp, that is, not by the editor's: eemacs-at-hand.el)
      (if (and (featurep 'package) (not (memq 'package (bound-and-true-p eemacs--at-hand))))
          (with-demoted-errors "Extensions: %S" (package-activate-all))
        (eemacs-ext--read-autoloads dir)))))

(defun eemacs-ext--read-autoloads (dir)
  "Make the packages installed in DIR loadable, without package.el (whose
loading was a good part of starting up): an installed package is a folder
NAME-VERSION that holds NAME-autoloads.el, and reading that file, of the
newest version there, is all activating it does."
  (let ((newest nil))
    (dolist (d (directory-files dir nil "-[0-9][0-9.]*\\'" t))
      (when (string-match "\\`\\(.+\\)-\\([0-9][0-9.]*\\)\\'" d)
        (let* ((name (match-string 1 d)) (version (match-string 2 d)) (had (assoc name newest)))
          (cond ((null had) (push (list name version d) newest))
                ((ignore-errors (version< (nth 1 had) version)) (setcdr had (list version d)))))))
    (dolist (p newest)
      (let ((in (expand-file-name (nth 2 p) dir)))
        (when (file-directory-p in)
          (add-to-list 'load-path in)
          (with-demoted-errors "Extensions: %S"
            (load (expand-file-name (concat (car p) "-autoloads") in) t t)))))
    (when newest (eemacs--at-hand-newer (mapcar (lambda (p) (intern (car p))) newest)))))

(defun eemacs-ext--restore ()
  "After init.el: the modes switched on from the Extensions page, and its theme."
  (dolist (e eemacs-extensions-on)
    (when (fboundp (car e))
      (with-demoted-errors "Extensions: %S" (eemacs-ext--set-mode (car e) (cdr e) t))))
  (when (and eemacs-extensions-theme (not custom-enabled-themes))
    (with-demoted-errors "Extensions: %S" (load-theme eemacs-extensions-theme t))))
(add-hook 'after-init-hook #'eemacs-ext--restore)

;;; ── The list shown ──────────────────────────────────────────────────────

(defun eemacs-ext--row (e)
  "Entry E for the frontends: (NAME VERSION SUMMARY SOURCE STATE EXTRA ON).
STATE 0 to install, 1 installed, 2 installing, 4 part of the editor;
EXTRA `theme' (a theme to use) or `switch' (a mode to turn on), ON whether it is."
  (let* ((sym (nth 1 e))
         (state (cond ((assq sym eemacs-ext--busy) 2)
                      ((eemacs-ext--installed-p sym) 1)
                      ((package-built-in-p sym) 4)
                      (t 0)))
         extra on)
    (when (= state 1)
      (let ((facts (eemacs-ext--facts-of sym)))
        ;; (in use when it was chosen here: the editor's own Dracula is not the package's `dracula')
        (cond ((car facts) (setq extra 'theme on (and (memq eemacs-extensions-theme (car facts)) (memq (car custom-enabled-themes) (car facts)))))
              ((cdr facts) (setq extra 'switch on (assq (cadr facts) eemacs-extensions-on))))))
    (list (car e) (nth 2 e) (or (and (bound-and-true-p eemacs-beginner) (cdr (assq sym eemacs-ext--featured))) (nth 3 e))
          (nth 4 e) state extra (and on t))))

(defun eemacs-ext--boost (entries)
  "ENTRIES with the featured first, then the installed, each in the order they came."
  (let (a b c)
    (dolist (e entries)
      (cond ((assq (nth 1 e) eemacs-ext--featured) (push e a))
            ((assq (nth 1 e) package-alist) (push e b))
            (t (push e c))))
    (nconc (nreverse a) (nreverse b) (nreverse c))))

(defun eemacs-ext--changed ()
  "Something the page shows changed: work the rows out again and say so."
  (let* ((q (downcase (string-trim eemacs-ext--query)))
         (words (split-string q " +" t))
         (filter eemacs-ext--filter)
         (picks (and (null words) (= filter 0) (seq-some (lambda (e) (assq (nth 1 e) eemacs-ext--featured)) eemacs-ext--catalogue)))
         (tiers (make-vector 4 nil)) (n 0))
    (setq eemacs-ext--picks (and picks t))
    (dolist (e eemacs-ext--catalogue)
      (when (and (pcase filter
                   (1 (assq (nth 1 e) package-alist))
                   (2 (eq (nth 6 e) 'theme))
                   (3 (eq (nth 6 e) 'language))
                   (_ (or (not picks) (assq (nth 1 e) eemacs-ext--featured) (assq (nth 1 e) package-alist))))
                 (let ((hay (nth 5 e)) (ok t))
                   (dolist (w words) (unless (string-search w hay) (setq ok nil)))
                   ok))
        (setq n (1+ n))
        (let ((tier (cond ((null words) (if (assq (nth 1 e) eemacs-ext--featured) 0 3))
                          ((equal (car e) q) 0)
                          ((string-prefix-p q (car e)) 1)
                          ((string-search q (car e)) 2)
                          (t 3))))
          (aset tiers tier (cons e (aref tiers tier))))))
    (let ((first (nreverse (aref tiers 0)))
          (rest (mapcar (lambda (i) (let ((l (nreverse (aref tiers i)))) (if words (eemacs-ext--boost l) l))) '(1 2 3))))
      (unless words   ; the featured, in the order they are listed
        (setq first (sort first (lambda (a b) (< (eemacs-ext--rank (nth 1 a)) (eemacs-ext--rank (nth 1 b)))))))
      (setq eemacs-ext--total n
            eemacs-ext--rows (seq-take (apply #'append first rest) eemacs-ext--limit)
            eemacs-ext--view (mapcar #'eemacs-ext--row eemacs-ext--rows)
            eemacs-ext--selected (max 0 (min eemacs-ext--selected (1- (length eemacs-ext--rows))))
            eemacs-ext--tick (1+ eemacs-ext--tick))))
  (eemacs-ext--render))

(defun eemacs-ext--thousands (n) "N as \"6,812\"."
  (if (< n 1000) (number-to-string n) (format "%s,%03d" (eemacs-ext--thousands (/ n 1000)) (% n 1000))))

(defun eemacs-ext--count ()
  (let ((shown (length eemacs-ext--rows)))
    (cond ((and (= eemacs-ext--total 0) (or (null eemacs-ext--catalogue) (process-live-p eemacs-ext--fetching))) "")
          ((= eemacs-ext--total 0) (if (string-empty-p eemacs-ext--query) "Nothing here yet" "No extension matches"))
          (eemacs-ext--picks (format "Recommended \u2014 type to search all %s" (eemacs-ext--thousands (length eemacs-ext--catalogue))))
          ((< shown eemacs-ext--total) (format "%d of %d \u2014 type to narrow" shown eemacs-ext--total))
          ((= shown 1) "1 extension")
          (t (format "%d extensions" shown)))))

(defun eemacs-ext--state ()
  "(TICK PAGE): PAGE, (QUERY FILTER SELECTED NOTE COUNT ROWS FILTERS), only
when it changed since last sent and the page is on screen."
  (if (or (= eemacs-ext--reported eemacs-ext--tick) (not (get-buffer-window eemacs-ext--buffer)))
      (list eemacs-ext--tick nil)
    (setq eemacs-ext--reported eemacs-ext--tick)
    (list eemacs-ext--tick
          (list eemacs-ext--query eemacs-ext--filter eemacs-ext--selected eemacs-ext--note (eemacs-ext--count)
                eemacs-ext--view eemacs-ext--filters))))

(defun eemacs-ext--render ()
  "The page as text: what a terminal shows, and Emacs Mode."
  (when-let* ((b (get-buffer eemacs-ext--buffer)))
    (with-current-buffer b
      (let ((inhibit-read-only t) (i 0) at)
        (erase-buffer)
        (insert "Extensions\n\nSearch: " eemacs-ext--query "\n\n")
        (seq-do-indexed (lambda (f n) (insert (if (= n eemacs-ext--filter) (concat "[" f "]") (concat " " f " ")) " "))
                        eemacs-ext--filters)
        (insert "\n" (eemacs-ext--count)
                (if (string-empty-p eemacs-ext--note) "" (concat "   " eemacs-ext--note)) "\n\n")
        (dolist (r eemacs-ext--view)
          (when (= i eemacs-ext--selected) (setq at (point)))
          (insert (if (= i eemacs-ext--selected) "> " "  ") (nth 0 r) "  " (nth 1 r) "   "
                  (pcase (nth 4 r) (0 "[Install]") (1 "Installed  [Remove]") (2 "Installing\u2026") (_ "Built in"))
                  (pcase (nth 5 r)
                    ('theme (if (nth 6 r) "  [In Use]" "  [Use Theme]"))
                    ('switch (if (nth 6 r) "  [On]" "  [Off]"))
                    (_ ""))
                  "\n")
          (unless (string-empty-p (nth 2 r)) (insert "      " (nth 2 r) "\n"))
          (setq i (1+ i)))
        (insert "\nType to search.  Enter installs or removes, Ctrl+Enter uses a theme or switches a mode on,\n"
                "Tab changes the list, F5 fetches the list again.\n")
        (set-buffer-modified-p nil)
        (goto-char (or at (point-min)))
        (dolist (w (get-buffer-window-list b nil t)) (set-window-point w (point)))))))

;;; ── What the page does ──────────────────────────────────────────────────

(defun eemacs-ext--note (fmt &rest args)
  (setq eemacs-ext--note (apply #'format fmt args))
  (message "%s" eemacs-ext--note))

(defvar eemacs-ext-installed-functions nil "Called with an extension's name when installing it is over.")
(defun eemacs-ext--install (sym)
  (if (or eemacs-extensions-offline (not (bound-and-true-p eemacs--installer)))
      (eemacs-ext--note "This build can't download extensions")
    (push (cons sym 'install) eemacs-ext--busy)
    (setq eemacs-ext--note (format "Installing %s\u2026" sym))
    (eemacs-ext--child
     `(progn ,@(eemacs-ext--setup)
             (package-initialize)
             ;; the list on disk can be a day old: a version that is gone is fetched again
             (condition-case nil (package-install ',sym)
               (error (package-refresh-contents) (package-install ',sym))))
     (lambda (_status last)
       (setq eemacs-ext--busy (assq-delete-all sym eemacs-ext--busy))
       (with-demoted-errors "Extensions: %S"   ; the folder again, and the newcomer made loadable
         (setq package-alist nil)
         (package-load-all-descriptors)
         (package-activate sym))
       (clrhash eemacs-ext--facts)
       ;; (its switch was left on the last time it was here: it is on again, as the switch says)
       (when-let* ((sw (cdr (ignore-errors (eemacs-ext--facts-of sym)))) ((assq (car sw) eemacs-extensions-on)))
         (ignore-errors (eemacs-ext--set-mode (car sw) (cdr sw) t)))
       (run-hook-with-args 'eemacs-ext-installed-functions sym)
       (if (eemacs-ext--installed-p sym) (eemacs-ext--note "Installed %s" sym)
         (eemacs-ext--note "Couldn't install %s: %s" sym last))
       (eemacs-ext--changed)))))

(defun eemacs-ext--remove (sym)
  (let ((d (cadr (assq sym package-alist))))
    (condition-case err
        (progn (eemacs-ext--switch-off sym)
               (let ((inhibit-message t)) (package-delete d))
               (clrhash eemacs-ext--facts)
               (eemacs-ext--note "Removed %s" sym))
      (error (eemacs-ext--note "Couldn't remove %s: %s" sym (error-message-string err))))))

(defun eemacs-ext-act (&optional i)
  "Install the extension on row I (the selected one), or remove it if it is installed."
  (interactive)
  (when i (setq eemacs-ext--selected i))
  (when-let* ((e (nth eemacs-ext--selected eemacs-ext--rows)) (sym (nth 1 e)))
    (cond ((assq sym eemacs-ext--busy) nil)
          (eemacs-extensions-offline (eemacs-ext--note "This build can't download extensions"))
          ((eemacs-ext--installed-p sym) (eemacs-ext--remove sym))
          ((package-built-in-p sym) (eemacs-ext--note "%s is part of the editor" sym))
          (t (eemacs-ext--install sym)))
    (eemacs-ext--changed)))

(defun eemacs-ext-extra (&optional i)
  "Row I's second button: use its theme (or stop), switch its mode on (or off)."
  (interactive)
  (when i (setq eemacs-ext--selected i))
  (when-let* ((e (nth eemacs-ext--selected eemacs-ext--rows)) (sym (nth 1 e))
              ((eemacs-ext--installed-p sym)) ((not eemacs-extensions-offline)))
    (let* ((facts (eemacs-ext--facts-of sym)) (themes (car facts)) (sw (cdr facts)))
      (cond
       (themes
        (if (memq (car custom-enabled-themes) themes) (eemacs-ext--own-theme)
          (let ((pick (if (cdr themes)
                          (intern (completing-read "Theme: " (mapcar #'symbol-name themes) nil t))
                        (car themes))))
            (condition-case err
                (progn (if (fboundp 'eemacs-load-theme) (eemacs-load-theme pick)
                         (mapc #'disable-theme custom-enabled-themes) (load-theme pick t))
                       (eemacs-ext--save 'eemacs-extensions-theme pick)
                       (eemacs-ext--note "Using %s" pick))
              (error (eemacs-ext--note "Couldn't use %s: %s" pick (error-message-string err)))))))
       (sw
        (let ((on (not (assq (car sw) eemacs-extensions-on))))
          (condition-case err
              (progn (eemacs-ext--set-mode (car sw) (cdr sw) on)
                     (eemacs-ext--save 'eemacs-extensions-on
                                       (if on (cons sw eemacs-extensions-on)
                                         (assq-delete-all (car sw) (copy-sequence eemacs-extensions-on))))
                     (eemacs-ext--note (if on "%s is on" "%s is off") sym))
            (error (eemacs-ext--note "Couldn't switch %s: %s" sym (error-message-string err))))))))
    (eemacs-ext--changed)))

(defun eemacs-ext-select (i)
  "A click on row I."
  (setq eemacs-ext--selected i)
  (eemacs-ext--changed))

(defun eemacs-ext-set-filter (n)
  (setq eemacs-ext--filter (mod n (length eemacs-ext--filters)) eemacs-ext--selected 0)
  (eemacs-ext--changed))
(defun eemacs-ext-next-filter () "The next list." (interactive) (eemacs-ext-set-filter (1+ eemacs-ext--filter)))
(defun eemacs-ext-previous-filter () "The list before." (interactive) (eemacs-ext-set-filter (1- eemacs-ext--filter)))

(defvar eemacs-ext--all nil "Non-nil: all of the search box is selected (Ctrl+A); what is typed next takes its place.")
(defun eemacs-ext--search (query)
  (setq eemacs-ext--query query eemacs-ext--selected 0 eemacs-ext--all nil)
  (eemacs-ext--changed))
(defun eemacs-ext-select-all () "All of what is in the search box." (interactive)
  (setq eemacs-ext--all (not (string-empty-p eemacs-ext--query))))
(defun eemacs-ext-type ()
  "A character typed on the page goes to its search box."
  (interactive)
  (when (characterp last-command-event)
    (eemacs-ext--search (concat (if eemacs-ext--all "" eemacs-ext--query) (string last-command-event)))))
(defun eemacs-ext-backspace () "Take the last character back." (interactive)
  (unless (string-empty-p eemacs-ext--query)
    (eemacs-ext--search (if eemacs-ext--all "" (substring eemacs-ext--query 0 -1)))))
(defun eemacs-ext-clear () "Empty the search box." (interactive) (eemacs-ext--search ""))
(defun eemacs-ext-paste () "Search for what was copied." (interactive)
  (eemacs-ext--search (concat (if eemacs-ext--all "" eemacs-ext--query)
                              (car (split-string (or (ignore-errors (current-kill 0 t)) "") "\n")))))

(defun eemacs-ext--move (n)
  (setq eemacs-ext--selected (max 0 (min (1- (length eemacs-ext--rows)) (+ eemacs-ext--selected n))))
  (eemacs-ext--changed))
(defun eemacs-ext-next () "The next extension." (interactive) (eemacs-ext--move 1))
(defun eemacs-ext-previous () "The extension above." (interactive) (eemacs-ext--move -1))
(defun eemacs-ext-page-down () "Further down the list." (interactive) (eemacs-ext--move 8))
(defun eemacs-ext-page-up () "Back up the list." (interactive) (eemacs-ext--move -8))

(defvar eemacs-ext-map
  (let ((m (make-sparse-keymap)))
    (define-key m [remap self-insert-command] #'eemacs-ext-type)
    (define-key m [remap yank] #'eemacs-ext-paste)
    (dolist (b '(("DEL" . eemacs-ext-backspace) ("<backspace>" . eemacs-ext-backspace)
                 ("C-<backspace>" . eemacs-ext-clear) ("<escape>" . eemacs-ext-clear)
                 ("C-a" . eemacs-ext-select-all) ("s-a" . eemacs-ext-select-all) ("<delete>" . eemacs-ext-backspace)
                 ("<down>" . eemacs-ext-next) ("<up>" . eemacs-ext-previous)
                 ("<next>" . eemacs-ext-page-down) ("<prior>" . eemacs-ext-page-up)
                 ("RET" . eemacs-ext-act) ("<return>" . eemacs-ext-act)
                 ("C-<return>" . eemacs-ext-extra) ("C-RET" . eemacs-ext-extra)
                 ("TAB" . eemacs-ext-next-filter) ("<tab>" . eemacs-ext-next-filter)
                 ("<backtab>" . eemacs-ext-previous-filter) ("S-<tab>" . eemacs-ext-previous-filter)
                 ("<f5>" . eemacs-ext-refresh)))
      (define-key m (kbd (car b)) (cdr b)))
    m)
  "The Extensions page's keys, ahead of the editor's own: a search box's.")
;; (this file loads last, so the entry is first: ahead of `eemacs-zed-map')
(add-to-list 'emulation-mode-map-alists `((eemacs-ext--here . ,eemacs-ext-map)))

(defun eemacs-ext--load ()
  "Read the catalogue (once the page is up), and ask for a newer one if it is a day old."
  (eemacs-ext--build)
  (setq eemacs-ext--note "")
  (eemacs-ext--changed)
  (when (and (eemacs-ext--stale-p) (not (process-live-p eemacs-ext--fetching)))
    (eemacs-ext-refresh)))

(defun eemacs-extensions ()
  "Browse extensions: install one, remove one, use its theme or switch it on."
  (interactive)
  (let ((b (get-buffer-create eemacs-ext--buffer)))
    (with-current-buffer b
      (unless eemacs-ext--here
        (setq eemacs-ext--here t buffer-read-only t buffer-undo-list t truncate-lines t)))
    (if (fboundp 'eemacs-show-page) (eemacs-show-page eemacs-ext--buffer) (switch-to-buffer b))
    ;; the page first, the list a moment later: reading 6000 descriptions is not instant
    (setq eemacs-ext--note (if eemacs-ext--catalogue "" "Loading\u2026"))
    (eemacs-ext--changed)
    (if eemacs-ext--catalogue
        (when (and (eemacs-ext--stale-p) (not (process-live-p eemacs-ext--fetching))) (eemacs-ext-refresh))
      (run-with-timer 0 nil #'eemacs-ext--load))))

(provide 'eemacs-extensions)
;;; eemacs-extensions.el ends here
