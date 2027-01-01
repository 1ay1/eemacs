;;; eemacs-media.el --- films and songs, played in their window  -*- lexical-binding: t -*-
;;;
;;; The frontend plays them (src/media, with mpv's library) and draws the bar;
;;; here are its menus, the commands, and what a key asks for in words.
;;; `eemacs-media' tells the player in a window what to do.

(require 'seq)
(defvar eemacs-program) (defvar eemacs--document-of)
(declare-function eemacs--menu-of "eemacs-frame-menus") (declare-function eemacs--shell-ask "eemacs-terminal")
(declare-function eemacs--window "eemacs-frame-state") (declare-function eemacs--window-id "eemacs-frame-state")
(declare-function eemacs--start "eemacs-files") (declare-function eemacs-reveal-file "eemacs-files")

(defun eemacs-media (id what &optional with)
  "Tell the player in window ID to do WHAT, WITH a string or number.
WHAT is one of toggle, whole, go (seconds), speed, film, sound, words (a
track's number, 0 none), words-late, sound-late (seconds), add-words (a file),
turn (degrees), again, part, picture, about, panel (words, sound, film, play), set (\"PROPERTY=VALUE\" of mpv's)."
  (eemacs--shell-ask "media" (number-to-string id) (format "%s" what) (if with (format "%s" with) "")))

(defun eemacs--media-window ()
  "The selected window's id, if a player is in it."
  (if (eq (bound-and-true-p eemacs--shown-as) 'media) (eemacs--window-id (selected-window))
    (user-error "This isn't a film or a song")))
(defun eemacs-media-play () "Play the film or song in this window, or pause it." (interactive) (eemacs-media (eemacs--media-window) 'toggle))
(defun eemacs-media-full-screen () "Show the film in this window on the whole screen, or stop that." (interactive) (eemacs-media (eemacs--media-window) 'whole))
(defun eemacs-media-screenshot () "Save the picture on screen beside the film." (interactive) (eemacs-media (eemacs--media-window) 'picture))

(defun eemacs-media-open (id file)
  "Show FILE in window ID, in place of the film or song there."
  (when-let* ((w (eemacs--window id)))
    (select-window w)
    (let ((old (current-buffer)))
      (find-file file)
      (unless (or (eq old (current-buffer)) (not (eq (buffer-local-value 'eemacs--shown-as old) 'media)) (get-buffer-window old t)) (kill-buffer old)))))

(defun eemacs-media-outside (id)
  "Open window ID's file in the system's player."
  (when-let* ((w (eemacs--window id)))
    (eemacs--start (if (eq system-type 'darwin) "open" "xdg-open") (buffer-file-name (window-buffer w)))))

(defun eemacs--media-seconds (s)
  "\"1:02:09\", \"3:07\", \"90\" or \"1h2m\" as seconds; nil when S is no time."
  (setq s (string-trim s))
  (cond ((string-match-p "\\`[0-9]+\\(?::[0-9]+\\)*\\(?:\\.[0-9]*\\)?\\'" s)
         (seq-reduce (lambda (all p) (+ (* 60 all) (string-to-number p))) (split-string s ":") 0))
        ((string-match "\\`\\(?:\\([0-9]+\\)h\\)? *\\(?:\\([0-9]+\\)m\\)? *\\(?:\\([0-9]+\\)s?\\)?\\'" s)
         (let ((n (lambda (i) (string-to-number (or (match-string i s) "0"))))) (and (not (equal s "")) (+ (* 3600 (funcall n 1)) (* 60 (funcall n 2)) (funcall n 3)))))))
(defun eemacs-media-go (id)
  "Ask for a time, and go there in window ID."
  (when-let* ((w (eemacs--window id)))
    (let* ((said (read-string "Go to (like 1:23): ")) (at (eemacs--media-seconds said)))
      (if at (eemacs-media id 'go at) (unless (string-empty-p (string-trim said)) (message "\"%s\" isn't a time: try 1:23" said))))))

(defun eemacs-media-add-subtitles (id)
  "Ask for a file of subtitles for window ID's film."
  (let ((f (read-file-name "Subtitles: " nil nil t nil (lambda (n) (or (file-directory-p n) (string-match-p "\\.\\(?:srt\\|ass\\|ssa\\|vtt\\|sub\\|sup\\|idx\\|lrc\\)\\'" n))))))
    (unless (file-directory-p f) (eemacs-media id 'add-words (expand-file-name f)))))

;;; ── What was said, and when ─────────────────────────────────────────────

(defun eemacs--media-lines (text)
  "The lines of TEXT, subtitles as SubRip has them: (SECONDS . WORDS) each."
  (let (out)
    (dolist (block (split-string (string-replace "\r" "" text) "\n\n+" t))
      (when (string-match "\\([0-9]+\\):\\([0-9]+\\):\\([0-9]+\\)[,.]\\([0-9]+\\) *-->.*\n" block)
        (let ((at (+ (* 3600 (string-to-number (match-string 1 block))) (* 60 (string-to-number (match-string 2 block)))
                     (string-to-number (match-string 3 block)) (/ (string-to-number (match-string 4 block)) 1000.0)))
              (words (string-trim (replace-regexp-in-string "<[^>]*>\\|{\\\\[^}]*}" "" (string-replace "\n" " " (substring block (match-end 0)))))))
          (unless (string-empty-p words) (push (cons at words) out)))))
    (nreverse out)))
(defvar eemacs--media-said nil "((FILE STREAM CHANGED) . LINES), of the subtitles last looked through.")
(defun eemacs--media-pick-line (id lines)
  "Ask for one of LINES, and go there in window ID."
  (if (null lines) (message "There are no words in these subtitles")
    (let* ((long (>= (caar (last lines)) 3600)) (said (mapcar (lambda (l) (cons (format "%s  %s" (if long (format-seconds "%h:%.2m:%.2s" (car l)) (format-seconds "%m:%.2s" (car l))) (cdr l)) (car l))) lines))
           (completion-styles '(substring flex)) (completion-ignore-case t)
           (picked (completing-read "What was said: " (lambda (s p a) (if (eq a 'metadata) '(metadata (display-sort-function . identity)) (complete-with-action a said s p))) nil t)))
      (when-let* ((l (assoc picked said))) (eemacs-media id 'go (cdr l))))))
(defun eemacs-media-find-line (id file stream)
  "Look for words in the subtitles that are STREAM of FILE, and go to them in window ID."
  (let ((key (list file stream (file-attribute-modification-time (file-attributes file)))))
    (cond ((equal key (car eemacs--media-said)) (eemacs--media-pick-line id (cdr eemacs--media-said)))
          ((not (executable-find "ffmpeg")) (message "Finding a line needs ffmpeg, which isn't installed"))
          (t (message "Reading the subtitles…")
             (let ((out (generate-new-buffer " *subtitles*")))
               (make-process :name "eemacs-subtitles" :buffer out :connection-type 'pipe :noquery t :coding 'utf-8-unix :stderr (get-buffer-create " *subtitles-said*")
                             :command (list "ffmpeg" "-nostdin" "-v" "error" "-i" file "-map" (format "0:%d" stream) "-f" "srt" "-")
                             :sentinel (lambda (p _e)
                                         (when (memq (process-status p) '(exit signal))
                                           (let ((lines (eemacs--media-lines (with-current-buffer out (buffer-string)))))
                                             (kill-buffer out) (message nil)
                                             (setq eemacs--media-said (cons key lines))
                                             (when (eemacs--window id) (run-at-time 0 nil #'eemacs--media-pick-line id lines)))))))))))

(defun eemacs-media-about (name said)
  "Show what NAME is made of: SAID, a line of \"WHAT\\tVALUE\" for each."
  (with-help-window (get-buffer-create "*About this file*")
    (princ (concat name "\n\n"))
    (dolist (l (split-string said "\n" t)) (let ((p (split-string l "\t"))) (princ (format "%-18s%s\n" (car p) (or (nth 1 p) "")))))))

(defun eemacs-media-keys ()
  "The keys of a film or a song."
  (interactive)
  (with-help-window (get-buffer-create "*Keys*")
    (princ "Films and songs\n\n")
    (dolist (k '(("Space, K" "play or pause") ("Left, Right" "5 seconds back, on (Shift: 1, Ctrl: 60)") ("J, L" "10 seconds back, on") ("0 to 9" "to that tenth of it")
                 ("G" "to a time") (", ." "one frame back, on") ("Page Up, Page Down" "the chapter before, the next (without chapters: 10 minutes)")
                 ("Up, Down, wheel" "louder, quieter") ("M" "sound off, on") ("[ ]" "slower, faster") ("F, double click" "the whole screen") ("W" "fill the pane, or show all of the picture") ("C" "the next subtitles")
                 ("V" "subtitles, sound, picture: everything there is to set") ("H" "hear that line again") ("Z, X" "subtitles earlier, later") ("A" "the next sound") ("P, N" "the file before, the next") ("R" "over and over") ("B" "a part over and over: from here, to here, no more")
                 ("S" "save the picture on screen") ("T" "the time that is left") ("I" "what it is made of")))
      (princ (format "  %-20s%s\n" (car k) (cadr k))))))

(defun eemacs-media-menu (id _which has)
  "Open the menu of the player in window ID, which HAS what it says: what isn't in its panel."
  (let* ((film (plist-get has :film)) (tell (lambda (what &optional with) (lambda () (eemacs-media id what with)))))
    (eemacs--menu-of
     `(,@(when film `(("Subtitles…" ,(funcall tell 'panel "words") "V")))
       ("Sound…" ,(funcall tell 'panel "sound"))
       ,@(when film `(("Picture…" ,(funcall tell 'panel "film"))))
       ("Speed, Chapters, Repeating…" ,(funcall tell 'panel "play")) nil
       ("Go to a Time…" ,(lambda () (eemacs-media-go id)) "G")
       ,@(when film `(("Save This Picture" ,(funcall tell 'picture) "S"))) nil
       ("About This File" ,(funcall tell 'about) "I") ("Keys" eemacs-media-keys "?")
       ("Open in the System's Player" ,(lambda () (eemacs-media-outside id)))
       ("Show in File Manager" ,(lambda () (with-current-buffer (window-buffer (eemacs--window id)) (eemacs-reveal-file))))))))

(provide 'eemacs-media)
;;; eemacs-media.el ends here
