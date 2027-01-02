;;; preview.el --- files shown as what they are: what the previews' Lisp makes of them  -*- lexical-binding: t -*-
;; engine_tests.inc loads this with `rig-root' (an empty folder) set.  Its value: what went wrong.
(require 'cl-lib)
(defvar rig-root) (defvar pv-bad nil) (defvar eemacs-beginner) (defvar eemacs--tui-pictures)
(defun pv-is (name what want) (unless (equal what want) (push (format "%s: %S\n not %S\n" name what want) pv-bad)))
(defun pv-file (name text) (let ((f (expand-file-name name rig-root)) (coding-system-for-write 'utf-8-unix)) (write-region text nil f nil 'quiet) f))
(defmacro pv-with (name text &rest body)
  "BODY in the buffer of the file NAME that says TEXT."
  (declare (indent 2))
  `(let ((b (let ((eemacs-beginner t)) (find-file-noselect (pv-file ,name ,text))))) (unwind-protect (with-current-buffer b ,@body) (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b))))

;; which file is shown as what; one's own comes first
(pv-is "kinds" (mapcar (lambda (f) (plist-get (eemacs--preview-for f) :shows)) '("a.md" "b.CSV" "c.tsv" "d.html" "e.ipynb" "f.pdf" "g.mmd" "h.el" "i.svg" "j.mp3"))
       '(document table table page document pages document nil picture media))
(let ((eemacs-previews eemacs-previews))
  (eemacs-add-preview "\\.log\\'" :text #'ignore)
  (eemacs-add-preview "\\.csv\\'" :shows 'document)
  (pv-is "one's own" (list (eemacs--preview-for "x.log") (plist-get (eemacs--preview-for "x.csv") :shows)) '((:shows document :text ignore) document)))
(pv-is "a mode" (plist-get (eemacs--preview-for nil 'eemacs-markdown-mode) :shows) 'document)

;; the preview says what the file says after any edit, though only what changed is copied
(pv-with "t.csv" "a,b\n1,2\n"
  (let* ((eemacs-beginner t) (p (eemacs--preview-buffer b (eemacs--preview-for buffer-file-name))) (says (lambda () (with-current-buffer p (buffer-string)))))
    (unwind-protect
        (progn
          (eemacs--document-refresh b p)
          (pv-is "first" (funcall says) "a,b\n1,2\n")
          (pv-is "shown as" (buffer-local-value 'eemacs--shown-as p) 'table)
          (random "previews")
          (dotimes (_ 300)
            (dotimes (_ (1+ (random 3)))
              (let ((at (+ (point-min) (random (1+ (buffer-size))))))
                (pcase (random 4)
                  (0 (goto-char at) (insert (nth (random 5) '("x" "\n" "é日" "long text here," "\"q\""))))
                  (1 (delete-region at (min (point-max) (+ at (random 6)))))
                  (2 (goto-char at) (insert "zz") (delete-region at (1+ at)))
                  (_ (save-restriction (narrow-to-region at (min (point-max) (+ at 5))) (goto-char (point-max)) (insert "n"))))))
            (eemacs--document-refresh b p)
            (unless (equal (funcall says) (buffer-string)) (push (format "after an edit: %S\n not %S\n" (funcall says) (buffer-string)) pv-bad)))
          (undo-boundary)
          (erase-buffer) (eemacs--document-refresh b p)
          (pv-is "emptied" (funcall says) ""))
      (kill-buffer p))))

;; what the button in a file's tabs does, wherever the file is
(pv-with "b.csv" "a,b\n1,2\n"
  (let ((eemacs-beginner t) (offers (lambda () (with-current-buffer (window-buffer) (eemacs--preview-offer)))) p)
    (save-window-excursion
      (delete-other-windows)
      (switch-to-buffer b)
      (pv-is "offered" (funcall offers) 'beside)
      (eemacs-preview)
      (setq p (current-buffer))
      (pv-is "in its place" (list (eq p b) (funcall offers)) '(nil text))
      (eemacs-preview)
      (pv-is "back" (list (eq (window-buffer) b) (buffer-live-p p) (funcall offers)) '(t nil beside))
      (eemacs-preview t)
      (pv-is "beside" (list (length (window-list)) (eq (window-buffer) b) (funcall offers)) '(2 t shown))
      (pv-is "the preview's own" (with-current-buffer (window-buffer (next-window)) (eemacs--preview-offer)) nil)
      (eemacs-preview-pane (eemacs--window-id (selected-window)))
      (pv-is "closed" (list (length (window-list)) (eq (window-buffer) b) (funcall offers)) '(1 t beside)))))
(with-temp-buffer (let ((eemacs-beginner t)) (pv-is "nothing to show" (eemacs--preview-offer) nil)))

;; a picture is one by its name, whatever its bytes (no line ends in the first 20,000: not "a file whose lines are too long")
(let ((eemacs--tui-pictures t) (long (make-string 50000 ?x)))
  (dolist (name '("a.tiff" "b.BMP" "c.jxl" "d.heic" "e.svg"))
    (pv-with name long (pv-is name major-mode 'image-mode)))
  (pv-with "f.js" long (pv-is "minified" major-mode 'eemacs-plain-mode)))

;; a cell written back as its file writes cells
(pv-is "quoted" (mapcar (lambda (v) (eemacs--table-quoted v ",")) '("a" "a,b" "say \"hi\"" "a\nb" " a" "a;b")) '("a" "\"a,b\"" "\"say \"\"hi\"\"\"" "\"a\nb\"" "\" a\"" "a;b"))

;; notebooks
(defun pv-notebook (json) (with-temp-buffer (insert json) (eemacs--notebook-document)))
(defun pv-cells (&rest cells) (json-serialize (list :cells (vconcat cells) :metadata '(:language_info (:name "julia")))))
(pv-is "notebook" (substring-no-properties
                   (pv-notebook (pv-cells '(:cell_type "markdown" :source ["# Hi\n" "there"])
                                          '(:cell_type "code" :source "x = 1" :outputs [(:output_type "stream" :text ["\e[31mred\e[0m\n" "1%\r2%\n"]) (:output_type "stream" :text "more\n")])
                                          '(:cell_type "code" :source ["s = '''\n" "```\n" "'''"] :outputs [(:output_type "error" :ename "E" :evalue "v" :traceback ["\e[0;31mE\e[0m: v"])]))))
       "# Hi\nthere\n\n```julia\nx = 1\n```\n\n```\nred\n2%\nmore\n```\n\n````julia\ns = '''\n```\n'''\n````\n\n```\nE: v\n```\n")
(pv-is "empty notebook" (pv-notebook "{\"cells\":[]}") "*This notebook is empty.*\n")
(pv-is "older notebook" (substring-no-properties (pv-notebook "{\"worksheets\":[{\"cells\":[{\"cell_type\":\"heading\",\"level\":2,\"source\":[\"Old\"]},{\"cell_type\":\"code\",\"language\":\"python\",\"input\":[\"y\"],\"outputs\":[]}]}]}"))
       "## Old\n\n```python\ny\n```\n")
(pv-is "half a notebook" (condition-case e (pv-notebook "{\"cells\":[") (error (car e))) 'error)
(pv-is "many lines" (cl-count ?\n (eemacs--nb-short (mapconcat #'identity (make-list 1000 "x") "\n"))) 401)
;; which line of the file a cell is on
(let ((s (pv-notebook "{\n \"cells\": [\n  {\n   \"cell_type\": \"markdown\",\n   \"source\": [\n    \"one\"\n   ]\n  },\n  {\n   \"cell_type\": \"code\",\n   \"source\": \"two\",\n   \"outputs\": []\n  }\n ]\n}\n")))
  (pv-is "lines" (list (get-text-property 0 'eemacs-line s) (get-text-property (string-search "two" s) 'eemacs-line s)) '(5 11)))

;; a diagram's file is the diagram
(pv-is "diagram" (with-temp-buffer (insert "pie\n \"a\": 1\n") (substring-no-properties (eemacs--diagram-document))) "```mermaid\npie\n \"a\": 1 \n```\n")

;; a link can ask only for what the document's own maker put there
(with-temp-buffer
  (let ((did nil) (inhibit-message t))
    (setq-local eemacs--preview-acts (list (cons "play" (lambda () (setq did 'played)))))
    (eemacs-follow-link "eemacs:play")
    (pv-is "act" did 'played)
    (setq did nil)
    (eemacs-follow-link "eemacs:shell-command")
    (pv-is "no act" did nil)))

;; a file that is no text is never read in
(pv-with "s.mp3" (make-string 5000 ?x)
  (pv-is "viewer" (list major-mode eemacs--shown-as buffer-read-only (buffer-modified-p) (not (string-search "xxxx" (buffer-string)))) '(eemacs-viewer-mode document t nil t)))

;; a film or a song: the frontend plays it where it can
(let ((eemacs-native-player t))
  (pv-with "t.opus" "x" (pv-is "player" (list major-mode eemacs--shown-as buffer-read-only) '(eemacs-viewer-mode media t))))
(pv-is "times" (mapcar #'eemacs--media-seconds '("1:23" "1:02:09" "90" "1h2m" "2m 5s" "soon" "")) '(83 3729 90 3720 125 nil nil))
(let ((eemacs--menu nil))
  (eemacs-media-menu 1 'more '(:film t)) (pv-is "menu" (> (length (nth 2 eemacs--menu)) 5) t))
(pv-is "said" (eemacs--media-lines "1\n00:00:01,500 --> 00:00:03,000\n<i>Hello</i>\nthere\n\n2\n01:02:03,000 --> 01:02:04,000\n{\\an8}Up here\n\n3\n00:00:09,000 --> 00:00:10,000\n \n") '((1.5 . "Hello there") (3723.0 . "Up here")))
(eemacs-media 7 'go 83)
(pv-is "asked" (cdr (car eemacs--shell-requests)) "media\t7\tgo\t83")

;; a file of 40 GB (all hole) opens at once, whatever its name: it is looked at a piece at a time
;; (by this program, which a test doesn't have: another eemacs is never started for it)
(dolist (name '("huge.bin" "huge.txt" "huge.md"))
  (let ((f (pv-file name "text, it says")) (eemacs-beginner t))
    (call-process "truncate" nil nil nil "-s" "40G" f)
    (let ((b (find-file-noselect f)))
      (unwind-protect (with-current-buffer b (pv-is name (list (derived-mode-p 'eemacs-viewer-mode) (< (buffer-size) 5000000) (get-process "eemacs-office")) '(eemacs-viewer-mode t nil))) (kill-buffer b) (delete-file f)))))
;; in Emacs Mode too, and when it is asked for as it is; there nothing asks "really open?" first
(dolist (raw '(nil t))
  (let ((f (pv-file "huge.iso2" "x")) (eemacs-beginner nil) (inhibit-interaction t))
    (call-process "truncate" nil nil nil "-s" "40G" f)
    (when raw (rename-file f (concat f ".1")) (make-symbolic-link (concat f ".1") f))   ; (and through a link)
    (let ((b (find-file-noselect f nil raw)))
      (unwind-protect (with-current-buffer b (pv-is "huge in Emacs Mode" (list (derived-mode-p 'eemacs-viewer-mode) (< (buffer-size) 5000000)) '(eemacs-viewer-mode t))) (kill-buffer b) (delete-file f) (ignore-errors (delete-file (concat f ".1")))))))
(let ((f (pv-file "whole" (make-string 70000 ?é))))
  (pv-is "all of a file" (with-temp-buffer (insert-file-contents f) (list (buffer-size) (char-before (point-max)))) '(70000 ?é)))
(let ((f (pv-file "part" "0123456789")))
  (pv-is "a part of a file" (with-temp-buffer (insert-file-contents f nil 3 6) (list (buffer-string) (progn (erase-buffer) (cadr (insert-file-contents f nil 8 100))) (progn (erase-buffer) (cadr (insert-file-contents f nil 20 30))))) '("345" 2 0)))
;; a log of 30 MB is text when its memory is there, twice its size; bytes when it isn't; one that isn't all ASCII takes more; a large file gets no tree there is no room for
(let* ((line (concat (make-string 99 ?x) "\n")) (f (pv-file "large.log" (apply #'concat (make-list 300000 line)))) (g (pv-file "large.txt" (concat (apply #'concat (make-list 300000 line)) "é")))
       (with (lambda (free file) (cl-letf (((symbol-function (quote eemacs--bytes-free)) (lambda () (and free (* free 1000000))))) (eemacs--bytes-too-large-p file)))))
  (pv-is "large as text" (mapcar (lambda (c) (and (funcall with (car c) (cdr c)) t)) `((70 . ,f) (60 . ,f) (220 . ,g) (200 . ,g) (nil . ,f)))
         '(nil t nil t nil))
  (with-temp-buffer
    (insert-file-contents f)
    (let ((major-mode-remap-alist '((a . json-ts-mode) (b . c-mode) (c . c-ts-mode))) seen)
      (dolist (free '(1000 2000)) (cl-letf (((symbol-function 'eemacs--bytes-free) (lambda () (* free 1000000)))) (eemacs--ts-within-memory (lambda () (push (mapcar #'car major-mode-remap-alist) seen)))))
      (pv-is "a tree for a large file: code, with the memory for it; never JSON" seen '((b c) (b)))))
  (delete-file f) (delete-file g))
(with-temp-buffer
  (insert "{\"k\": [1.5, \"v: 2\"]}")
  (js-json-mode)
  (font-lock-ensure)
  (pv-is "JSON's colours without a tree" (mapcar (lambda (p) (get-text-property p 'face)) '(1 3 5 8 14 18))
         '(font-lock-bracket-face font-lock-property-name-face font-lock-delimiter-face font-lock-number-face font-lock-string-face font-lock-string-face)))

(mapconcat #'identity (nreverse pv-bad) "\n")
