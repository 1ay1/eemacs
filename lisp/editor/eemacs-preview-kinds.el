;;; eemacs-preview-kinds.el --- what notebooks, fonts, songs and films are shown as  -*- lexical-binding: t -*-

;;; What `eemacs-previews' names in :text and :html: each makes Markdown or
;;; HTML of a file (eemacs-preview.el).

(require 'cl-lib)
(require 'subr-x)

(defvar eemacs--preview-acts) (defvar eemacs-program)
(declare-function eemacs--preview-cache "eemacs-preview") (declare-function eemacs--preview-url "eemacs-preview") (declare-function eemacs--start "eemacs-files")
(declare-function eemacs--viewer-show "eemacs-preview") (declare-function eemacs-reveal-file "eemacs-files")

;;; ── Jupyter notebooks ───────────────────────────────────────────────────

(defun eemacs--nb-text (v)
  "V, a notebook's text: a string, or its lines."
  (cond ((stringp v) v) ((null v) "") ((vectorp v) (mapconcat #'identity v "")) (t "")))
(defun eemacs--nb-fence (text &optional lang)
  "TEXT as a block of code; its fence is longer than any in it."
  (let ((n 3) (i 0))
    (while (string-match "^[ ]\\{0,3\\}\\(`\\{3,\\}\\)" text i) (setq n (max n (1+ (length (match-string 1 text)))) i (match-end 0)))
    (let ((f (make-string n ?`))) (concat f (or lang "") "\n" (string-trim-right text "[\n]+") "\n" f "\n"))))
(defun eemacs--nb-plain (text)
  "TEXT a program printed, as its terminal left it: no colours, and of a line written over only the last."
  (let ((s (replace-regexp-in-string "\e\\[[0-9;?]*[A-Za-z]\\|\e\\][^\a\e]*\\(?:\a\\|\e\\\\\\)" "" text t t)))
    (if (string-search "\r" s) (replace-regexp-in-string "^[^\n]*\r\\([^\r\n]\\)" "\\1" (string-replace "\r\n" "\n" s)) s)))
(defconst eemacs--nb-most 400 "Lines of one output that are shown.")
(defun eemacs--nb-short (text)
  (let ((n (cl-count ?\n text)))
    (if (<= n eemacs--nb-most) text
      (let ((i 0)) (dotimes (_ eemacs--nb-most) (setq i (1+ (string-search "\n" text i))))
           (concat (substring text 0 i) (format "… %d more lines\n" (- n eemacs--nb-most)))))))
(defun eemacs--nb-picture (data type)
  "DATA, a picture of TYPE, in a file of its own: Markdown that shows it."
  (let* ((svg (equal type "svg")) (file (expand-file-name (concat "nb-" (md5 data nil nil 'utf-8) "." type) (eemacs--preview-cache))))
    (unless (file-exists-p file)
      (let ((coding-system-for-write (if svg 'utf-8-unix 'no-conversion)))
        (write-region (if svg data (base64-decode-string (replace-regexp-in-string "[ \n\r]+" "" data t t))) nil file nil 'quiet)))
    (format "![](<%s>)\n" file)))
(defun eemacs--nb-data (data)
  "What a cell gave back, in the richest of the forms DATA has it in."
  (cl-flet ((it (k) (let ((v (gethash k data))) (and v (eemacs--nb-text v)))))
    (cond ((it "image/png") (eemacs--nb-picture (it "image/png") "png"))
          ((it "image/svg+xml") (eemacs--nb-picture (it "image/svg+xml") "svg"))
          ((it "image/jpeg") (eemacs--nb-picture (it "image/jpeg") "jpg"))
          ((it "image/gif") (eemacs--nb-picture (it "image/gif") "gif"))
          ((it "text/markdown") (concat (it "text/markdown") "\n"))
          ((it "text/latex") (let ((s (string-trim (it "text/latex")))) (if (string-match-p "\\`\\$" s) (concat s "\n") (concat "$$\n" s "\n$$\n"))))
          ((it "text/plain") (eemacs--nb-fence (eemacs--nb-short (eemacs--nb-plain (it "text/plain")))))
          (t ""))))
(defun eemacs--nb-outputs (outputs)
  (let ((out nil) (printed nil))
    (cl-flet ((flush () (when printed (push (eemacs--nb-fence (eemacs--nb-short (eemacs--nb-plain (apply #'concat (nreverse printed))))) out) (setq printed nil))))
      (seq-doseq (o outputs)
        (pcase (gethash "output_type" o)
          ("stream" (push (eemacs--nb-text (gethash "text" o)) printed))
          ("error" (flush) (push (eemacs--nb-fence (eemacs--nb-short (eemacs--nb-plain (let ((tb (gethash "traceback" o)))
                                                                                      (if (and (vectorp tb) (> (length tb) 0)) (mapconcat #'identity tb "\n")
                                                                                        (format "%s: %s" (gethash "ename" o) (gethash "evalue" o))))))) out))
          (_ (flush) (when-let* ((d (gethash "data" o)) ((hash-table-p d))) (push (eemacs--nb-data d) out)))))
      (flush)
      (mapconcat #'identity (nreverse out) "\n"))))

(defun eemacs--notebook-document ()
  "This buffer's Jupyter notebook as Markdown: its words, its code and what the code gave."
  (goto-char (point-min))
  (let* ((nb (condition-case nil (json-parse-buffer :null-object nil :false-object nil) (error (error "This isn't a whole notebook: its JSON ends early or is broken"))))
         (cells (or (gethash "cells" nb) (let ((ws (gethash "worksheets" nb))) (and (vectorp ws) (> (length ws) 0) (gethash "cells" (aref ws 0)))) []))
         (meta (or (gethash "metadata" nb) (make-hash-table)))
         (lang (or (when-let* ((i (gethash "language_info" meta))) (gethash "name" i)) (when-let* ((k (gethash "kernelspec" meta))) (gethash "language" k)) "python"))
         (parts nil) (line 1) (at (point-min)))
    (seq-doseq (c cells)
      ;; where the file has it: a key's quotes are never escaped, so no text is taken for one
      (goto-char at)
      (when (re-search-forward "\"source\"[ \t\n]*:\\|\"input\"[ \t\n]*:" nil t)
        (setq line (+ line (count-lines at (match-beginning 0)) (if (save-excursion (goto-char (match-beginning 0)) (bolp)) 0 -1)) at (line-beginning-position)))
      (let* ((source (eemacs--nb-text (or (gethash "source" c) (gethash "input" c))))
             (text (pcase (gethash "cell_type" c)
                     ("code" (if (string-blank-p source) "" (eemacs--nb-fence source lang)))
                     ("raw" (eemacs--nb-fence source))
                     ("heading" (concat (make-string (or (gethash "level" c) 1) ?#) " " source "\n"))
                     (_ (concat (string-trim-right source) "\n"))))
             (gave (eemacs--nb-outputs (or (gethash "outputs" c) []))))
        (setq at (line-end-position) line line)
        (unless (string-empty-p text) (push (propertize text 'eemacs-line line) parts))
        (unless (string-empty-p gave) (push gave parts))))
    (if parts (mapconcat #'identity (nreverse parts) "\n") "*This notebook is empty.*\n")))

;;; ── Songs and films ─────────────────────────────────────────────────────

(defvar-local eemacs--media-player nil)
(defun eemacs--media-time (s)
  (let ((s (round s))) (if (>= s 3600) (format "%d:%02d:%02d" (/ s 3600) (/ (% s 3600) 60) (% s 60)) (format "%d:%02d" (/ s 60) (% s 60)))))
(defun eemacs--media-player-command (film)
  "How this machine plays a song, or a FILM, without a file manager; nil when it can't."
  (cond ((executable-find "mpv") (if film '("mpv" "--force-window=yes" "--") '("mpv" "--no-video" "--really-quiet" "--")))
        ((and (not film) (executable-find "ffplay")) '("ffplay" "-nodisp" "-autoexit" "-loglevel" "quiet"))
        ((and (not film) (executable-find "afplay")) '("afplay"))))
(defun eemacs--media-play (film)
  "Play this buffer's file, or stop it."
  (if (process-live-p eemacs--media-player) (delete-process eemacs--media-player)
    (let ((command (eemacs--media-player-command film)) (b (current-buffer)) (file buffer-file-name))
      (if (not command) (eemacs--start (if (eq system-type 'darwin) "open" "xdg-open") file)
        (setq eemacs--media-player
              (make-process :name "eemacs-play" :command (append command (list file)) :connection-type 'pipe :noquery t
                            :sentinel (lambda (p _e) (when (and (memq (process-status p) '(exit signal)) (buffer-live-p b)) (with-current-buffer b (eemacs--viewer-show))))))
        (add-hook 'kill-buffer-hook (lambda () (when (process-live-p eemacs--media-player) (delete-process eemacs--media-player))) nil t)
        (eemacs--viewer-show)))))

(defvar-local eemacs--media-info 'unasked "What ffprobe says of this buffer's file: a hash table; `coming'; nil when it can't say.")
(defvar-local eemacs--media-picture 'unasked "A picture of it: its file; `coming'; nil.")
(defun eemacs--media-run (program args then)
  "Run PROGRAM on the side; THEN is called in this buffer with what it printed, or nil if it failed."
  (let ((b (current-buffer)) (out (generate-new-buffer " *media*")))
    (condition-case nil
        (make-process :name "eemacs-media" :buffer out :command (cons program args) :connection-type 'pipe :noquery t :coding 'utf-8-unix
                      :sentinel (lambda (p _e)
                                  (when (memq (process-status p) '(exit signal))
                                    (let ((said (and (eql 0 (process-exit-status p)) (with-current-buffer out (buffer-string)))))
                                      (kill-buffer out)
                                      (when (buffer-live-p b) (with-current-buffer b (funcall then said) (eemacs--viewer-show)))))))
      (error (kill-buffer out) (funcall then nil)))))
(defun eemacs--media-stream (type)
  "The first stream of TYPE in this buffer's file; a cover isn't a film."
  (and (hash-table-p eemacs--media-info)
       (seq-find (lambda (s) (and (equal (gethash "codec_type" s) type) (not (eql 1 (let ((d (gethash "disposition" s))) (and d (gethash "attached_pic" d)))))))
                 (gethash "streams" eemacs--media-info))))
(defun eemacs--media-look (film sound long)
  "Have a picture made of this buffer's file: a frame of a FILM, the waves of a SOUND; it is LONG seconds."
  (let* ((file buffer-file-name) (key (md5 (format "%s %s" file (format-time-string "%s" (file-attribute-modification-time (file-attributes file))))))
         (to (expand-file-name (concat "media-" key (if film ".jpg" ".png")) (eemacs--preview-cache))))
    (cond ((not (or film sound)) (setq eemacs--media-picture nil))
          ((file-exists-p to) (setq eemacs--media-picture to))
          (t (setq eemacs--media-picture 'coming)
             (eemacs--media-run "ffmpeg" (append '("-v" "quiet" "-nostdin" "-y") (and film (list "-ss" (format "%.2f" (min 10 (* long 0.1))))) (list "-i" file)
                                                 (if film '("-frames:v" "1" "-vf" "scale='min(1280,iw)':-2" "-q:v" "4")
                                                   '("-filter_complex" "aformat=channel_layouts=mono,showwavespic=s=1400x220:colors=#8f8fa8" "-frames:v" "1"))
                                                 (list to))
                                (lambda (said) (setq eemacs--media-picture (and said (file-exists-p to) to))))))))
(defun eemacs--media-document ()
  "This buffer's song or film: a picture of it, what is known about it, and a way to play it.
What takes a program comes when that is done: nothing waits for it."
  (when (eq eemacs--media-info 'unasked)
    (if (not (executable-find "ffprobe")) (setq eemacs--media-info nil)
      (setq eemacs--media-info 'coming)
      (eemacs--media-run "ffprobe" (list "-v" "quiet" "-of" "json" "-show_format" "-show_streams" buffer-file-name)
                         (lambda (said) (setq eemacs--media-info (and said (ignore-errors (json-parse-string said :null-object nil :false-object nil))))))))
  (let* ((info (and (hash-table-p eemacs--media-info) eemacs--media-info)) (all (and info (gethash "format" info)))
         (film (eemacs--media-stream "video")) (sound (eemacs--media-stream "audio"))
         (long (string-to-number (or (and all (gethash "duration" all)) "0")))
         (tags (and all (gethash "tags" all)))
         (tag (lambda (k) (when-let* ((v (and tags (or (gethash k tags) (gethash (upcase k) tags))))) (replace-regexp-in-string "[][*_`<>|#\n\\]" " " v)))))
    (when (and info (eq eemacs--media-picture 'unasked)) (eemacs--media-look film sound long))
    (setq eemacs--preview-acts (list (cons "play" (lambda () (eemacs--media-play film)))))
    (concat "# " (or (funcall tag "title") (file-name-nondirectory buffer-file-name)) "\n\n"
            (if-let* ((l (delq nil (mapcar tag '("artist" "album" "date"))))) (concat (mapconcat #'identity l "  ·  ") "\n\n") "")
            (if (stringp eemacs--media-picture) (format "![](<%s>)\n\n" eemacs--media-picture) "")
            (if (process-live-p eemacs--media-player) "**[Stop](eemacs:play)**" "**[Play](eemacs:play)**") "\n\n"
            (mapconcat #'identity
                       (delq nil (list (and (> long 0) (eemacs--media-time long))
                                       (and film (format "%s × %s %s" (gethash "width" film) (gethash "height" film) (gethash "codec_name" film)))
                                       (and sound (format "%s %s Hz %s" (gethash "codec_name" sound) (gethash "sample_rate" sound)
                                                          (pcase (gethash "channels" sound) (1 "mono") (2 "stereo") (n (format "%s channels" n)))))
                                       (file-size-human-readable (file-attribute-size (file-attributes buffer-file-name)) 'si " " "B")))
                       "  ·  ")
            "\n"
            (if eemacs--media-info "" "\nInstall `ffmpeg` to see its length and a picture of it.\n"))))

;;; ── Fonts ───────────────────────────────────────────────────────────────

(defun eemacs--font-page ()
  "A page that shows this buffer's font: its letters, and a line to try it with."
  (let ((url (eemacs--preview-url buffer-file-name)) (name (file-name-base buffer-file-name)) (try "The quick brown fox jumps over the lazy dog"))
    (concat "<!doctype html><meta charset=utf-8><meta name=color-scheme content='light dark'><title>" (file-name-nondirectory buffer-file-name) "</title>
<style>@font-face{font-family:shown;src:url(\"" url "\")}
:root{color-scheme:light dark} body{margin:32px 40px;font:14px sans-serif;color:#222;background:#fff}
@media (prefers-color-scheme:dark){body{color:#ddd;background:#1b1b1f} input{color:#eee;border-color:#555}}
h1{font:600 20px sans-serif;margin:0 0 20px} .s{font-family:shown;white-space:nowrap;overflow:hidden;margin:2px 0 14px} small{opacity:.55}
input{font-family:shown;font-size:44px;width:100%;box-sizing:border-box;border:0;border-bottom:1px solid #ccc;background:transparent;padding:6px 0;margin-bottom:26px;outline:0}
.g{font-family:shown;font-size:30px;line-height:1.5;word-break:break-all;margin-top:18px}</style>
<h1>" name "</h1><input id=t value=\"" try "\" aria-label='Try it'>"
            (mapconcat (lambda (n) (format "<small>%d</small><div class=s style='font-size:%dpx'>%s</div>" n n try)) '(12 16 24 36 60) "\n")
            "<div class=g>ABCDEFGHIJKLMNOPQRSTUVWXYZ<br>abcdefghijklmnopqrstuvwxyz<br>0123456789<br>!?&amp;@#%()[]{}/\\*+-=&lt;&gt;.,:;“”‘’«»—–…•€£¥§©®™<br>ÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÑÒÓÔÕÖØÙÚÛÜÝßàáâãäåæçèéêëìíîïñòóôõöøùúûüýÿ<br>ΑΒΓΔΕΖΗΘ αβγδεζηθ АБВГДЕЖЗ абвгдежз</div>
<script>var t=document.getElementById('t');t.addEventListener('input',function(){document.querySelectorAll('.s').forEach(function(d){d.textContent=t.value})})</script>")))

(provide 'eemacs-preview-kinds)
;;; eemacs-preview-kinds.el ends here
