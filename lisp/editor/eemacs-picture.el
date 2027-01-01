;;; eemacs-picture.el --- looking through pictures  -*- lexical-binding: t -*-
;;;
;;; The frontend shows them, turns them and has their keys; here are the menu
;;; of the bar over a picture, and what is done with its file.

(require 'cl-lib)
(declare-function eemacs--menu-of "eemacs-frame-menus") (declare-function eemacs--shell-ask "eemacs-terminal")
(declare-function eemacs--window "eemacs-frame-state") (declare-function eemacs-reveal-file "eemacs-files")
(declare-function eemacs-copy-path "eemacs-files") (declare-function eemacs-panel-rename-file "eemacs-frame-files")
(defvar eemacs--files-changed) (defvar eemacs--picture-came) (defvar eemacs-picture-files)

(defun eemacs-picture (id what &optional with)
  "Tell the picture in window ID to do WHAT (WITH: a file, words): viewers.cpp has them all."
  (apply #'eemacs--shell-ask "picture" (number-to-string id) (format "%s" what) (and with (list (format "%s" with)))))

(defun eemacs-picture-open (id file)
  "Show FILE in window ID, in place of the picture there."
  (when-let* ((w (eemacs--window id)) ((or (file-exists-p file) (progn (eemacs-picture id 'again) nil))))   ; (gone meanwhile)
    (select-window w)
    (let ((old (current-buffer)))
      (find-file file)
      (unless (or (eq old (current-buffer)) (buffer-modified-p old) (not (with-current-buffer old (derived-mode-p 'image-mode))) (get-buffer-window old t))
        (kill-buffer old)))))

(defun eemacs-picture-save (id)
  "Ask, and save the picture in window ID as it is turned: a JPEG in place, any other as a copy."
  (when-let* ((w (eemacs--window id)) (file (buffer-file-name (window-buffer w))))
    (if (not (string-match-p "\\.jp\\(?:e?g\\|e\\)\\'" (downcase file))) (eemacs-picture-save-as id t)
      (when (y-or-n-p (format "Save %s turned this way? " (file-name-nondirectory file)))
        (eemacs-picture id 'save)))))
(defun eemacs-picture-save-as (id &optional turned)
  "Ask for a name, and save the picture in window ID as a PNG; TURNED: suggest one that says so."
  (when-let* ((w (eemacs--window id)) (file (buffer-file-name (window-buffer w))))
    (let* ((name (concat (file-name-base file) (cond (turned " turned") ((string-suffix-p ".png" file t) " copy") (t "")) ".png"))
           (to (expand-file-name (let ((eemacs-complete-writing t))   ; (a name to give, not a file to find)
                                   (read-file-name "Save as a PNG: " (file-name-directory file) nil nil name)))))
      (unless (string-suffix-p ".png" to t) (setq to (concat to ".png")))
      (when (or (not (file-exists-p to)) (y-or-n-p (format "Replace %s? " (file-name-nondirectory to))))
        (eemacs-picture id 'save-as to)))))
(defun eemacs-picture-saved (file)
  "FILE was written by the frontend: its buffer knows."
  (when-let* ((b (get-file-buffer file))) (with-current-buffer b (set-visited-file-modtime)))
  (setq eemacs--picture-came t))

(defun eemacs--picture-beside (file)
  "The picture after FILE in its folder, or the one before."
  (let* ((case-fold-search t)
         (all (sort (directory-files (file-name-directory file) t eemacs-picture-files) #'string-version-lessp))
         (rest (member file all)))
    (or (cadr rest) (car (last (butlast all (length rest)))))))

(defvar eemacs--picture-trashed nil "(FILE . WHERE IT IS IN THE TRASH) of those moved there, the last first.")

(defun eemacs--trashed-at (file)
  "Where FILE, just moved to the trash, is there: (IT . WHAT SAYS SO)."
  (let ((dir (expand-file-name "Trash" (or (getenv "XDG_DATA_HOME") "~/.local/share"))) best)
    (dolist (info (ignore-errors (directory-files (expand-file-name "info" dir) t (concat "\\`" (regexp-quote (file-name-base file)))))
                  best)
      (with-temp-buffer
        (insert-file-contents info)
        (when (and (re-search-forward "^Path=\\(.*\\)$" nil t)
                   (equal (decode-coding-string (url-unhex-string (match-string 1)) 'utf-8) file)
                   (or (null best) (file-newer-than-file-p info (cdr best))))
          (setq best (cons (expand-file-name (file-name-base info) (expand-file-name "files" dir)) info)))))))

(defun eemacs-picture-trash (id)
  "Move the picture in window ID to the trash and show the next; Ctrl+Z puts it back."
  (when-let* ((w (eemacs--window id)) (file (buffer-file-name (window-buffer w))))
    (require 'url-util)
    (let ((next (eemacs--picture-beside file)) (old (window-buffer w)) (name (file-name-nondirectory file)))
      (move-file-to-trash file)
      (when-let* ((at (eemacs--trashed-at file))) (push (cons file at) eemacs--picture-trashed))
      (cl-incf eemacs--files-changed)
      (when next (eemacs-picture-open id next))
      (when (buffer-live-p old) (kill-buffer old))
      (message "Moved %s to the trash%s" name (if (equal (caar eemacs--picture-trashed) file) " (Ctrl+Z puts it back)" ""))
      (when next (eemacs-picture id 'said (format "%s is in the trash: Ctrl+Z puts it back" name))))))

(defun eemacs-picture-put-back ()
  "The picture last moved to the trash is where it was again, and shown."
  (interactive)
  (if (null eemacs--picture-trashed) (message "Nothing was moved to the trash from here")
    (pcase-let ((`(,file ,at . ,info) (pop eemacs--picture-trashed)))
      (cond ((not (file-exists-p at)) (message "%s isn't in the trash any more" (file-name-nondirectory file)))
            ((file-exists-p file) (message "There is another %s now" (file-name-nondirectory file)))
            (t (rename-file at file) (ignore-errors (delete-file info))
               (cl-incf eemacs--files-changed)
               (eemacs-picture-open (eemacs--window-id (selected-window)) file)
               (message "%s is back" (file-name-nondirectory file)))))))

(defcustom eemacs-picture-seconds 5 "How long a slideshow shows each picture." :type 'integer :group 'eemacs)
(defun eemacs-picture-slides (id) "Begin a slideshow in window ID." (eemacs-picture id 'slides eemacs-picture-seconds))
(defun eemacs-picture-pace (id)
  "Choose how long a slideshow shows each picture, and begin it in window ID."
  (let ((n (read-number "Seconds for each picture: " eemacs-picture-seconds)))
    (customize-save-variable 'eemacs-picture-seconds (max 1 (round n)))
    (eemacs-picture-slides id)))

(defun eemacs-picture-menu (id turned)
  "Open the menu of the picture in window ID; TURNED: it could be saved so."
  (let ((tell (lambda (what) (lambda () (eemacs-picture id what))))
        (there (lambda (f) (lambda () (with-selected-window (eemacs--window id) (call-interactively f))))))
    (eemacs--menu-of
     `(("The Whole Screen" ,(funcall tell 'whole) "F") ("Slideshow" ,(lambda () (eemacs-picture-slides id)) "S")
       (,(format "Slideshow Speed (%d s)…" eemacs-picture-seconds) ,(lambda () (eemacs-picture-pace id)))
       ("All of This Folder" ,(funcall tell 'grid) "G")
       nil
       ("Turn Right" ,(funcall tell 'right) "R") ("Turn Left" ,(funcall tell 'left) "Shift+R")
       ("Mirror" ,(funcall tell 'mirror) "H") ("Upside Down" ,(funcall tell 'flip) "V")
       ,@(when turned `(("Save It Turned…" ,(lambda () (eemacs-picture-save id)))))
       nil
       ("Its Own Size" ,(funcall tell 'own) "1") ("Fill the Window" ,(funcall tell 'fill) "2") ("Another Background" ,(funcall tell 'ground) "B")
       nil
       ("Copy Picture" ,(funcall tell 'copy) "Ctrl+C") ("Copy Path" ,(funcall there 'eemacs-copy-path)) ("Save as PNG…" ,(lambda () (eemacs-picture-save-as id)))
       ("Rename…" ,(funcall there 'eemacs-panel-rename-file)) ("Show in File Manager" ,(funcall there 'eemacs-reveal-file))
       ("Move to Trash" ,(lambda () (eemacs-picture-trash id)) "Delete")
       ,@(when eemacs--picture-trashed `((,(format "Put %s Back" (file-name-nondirectory (caar eemacs--picture-trashed))) eemacs-picture-put-back "Ctrl+Z")))
       nil
       ("About This Picture" ,(funcall tell 'info) "I") ("Keys" eemacs-picture-keys "?")))))

(defun eemacs-picture-keys ()
  "The keys of a picture."
  (interactive)
  (with-help-window (get-buffer-create "*Keys*")
    (princ "Pictures\n\n")
    (dolist (k '(("Left, Right" "the picture before, the next (larger than the window: move about)") ("P, N, Page Up, Page Down" "the picture before, the next")
                 ("Home, End" "the first in the folder, the last") ("+ -, Ctrl+wheel" "larger, smaller") ("0, 1, 2" "whole, its own size, fill the window")
                 ("R, Shift+R" "turn right, left") ("H, V" "mirror, upside down") ("I" "what the file says of itself, the colour under the pointer")
                 ("F, Escape" "the whole screen, and back") ("S, Space" "a slideshow, pause it") ("G" "all of the folder, small") ("B" "another background")
                 ("Ctrl+C" "copy the picture") ("Delete, Ctrl+Z" "move to the trash, put it back")))
      (princ (format "  %-26s%s\n" (car k) (cadr k))))))

(provide 'eemacs-picture)
;;; eemacs-picture.el ends here
