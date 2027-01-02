;;; eemacs-encoding.el --- what a file's letters and line ends are written in  -*- lexical-binding: t -*-

;;; ── Encodings, in plain words ────────────────────────────────────────────

(require 'cl-lib)
(require 'seq)
(declare-function eemacs--menu-of "eemacs-frame-menus")
(declare-function eemacs-save "eemacs-keys-commands")

(defconst eemacs--encodings
  '(("UTF-8" . utf-8) ("UTF-8 with BOM" . utf-8-with-signature)
    ("UTF-16 LE" . utf-16le-with-signature) ("UTF-16 BE" . utf-16be-with-signature)
    ("Western (Windows-1252)" . windows-1252) ("Western (ISO 8859-1)" . iso-latin-1) ("Western (ISO 8859-15)" . iso-latin-9)
    ("Western (Mac Roman)" . mac-roman) ("DOS (CP 437)" . cp437)
    ("Central European (Windows-1250)" . windows-1250) ("Central European (ISO 8859-2)" . iso-latin-2)
    ("Cyrillic (Windows-1251)" . windows-1251) ("Cyrillic (KOI8-R)" . koi8-r) ("Cyrillic (KOI8-U)" . koi8-u) ("Cyrillic (DOS, CP 866)" . cp866)
    ("Greek (Windows-1253)" . windows-1253) ("Turkish (Windows-1254)" . windows-1254) ("Hebrew (Windows-1255)" . windows-1255)
    ("Arabic (Windows-1256)" . windows-1256) ("Baltic (Windows-1257)" . windows-1257) ("Vietnamese (Windows-1258)" . windows-1258)
    ("Thai (TIS-620)" . thai-tis620)
    ("Japanese (Shift JIS)" . japanese-shift-jis) ("Japanese (EUC-JP)" . japanese-iso-8bit) ("Japanese (ISO-2022-JP)" . iso-2022-jp)
    ("Chinese, Simplified (GB 18030)" . chinese-gb18030) ("Chinese, Simplified (GBK)" . chinese-gbk) ("Chinese, Traditional (Big5)" . chinese-big5)
    ("Korean (EUC-KR)" . korean-iso-8bit))
  "(NAME . CODING-SYSTEM) for each encoding there is to choose.")

(defun eemacs--encoding-of (coding)
  "CODING's entry of `eemacs--encodings', or nil."
  (when-let* ((base (and coding (coding-system-base coding))))
    (seq-find (lambda (e) (and (coding-system-p (cdr e)) (eq (coding-system-base (cdr e)) base))) eemacs--encodings)))

(defvar eemacs--coding-names nil "(CODING . (NAME . EOL)) for each coding system a window has shown.")
(defun eemacs--coding-name ()
  "(ENCODING . EOL) of this buffer for the status bar; EOL is 0 LF, 1 CRLF, 2 CR."
  (let ((cs buffer-file-coding-system))
    (cdr (or (assq cs eemacs--coding-names)
             (car (push
                   (cons cs
                         (let* ((base (and cs (coding-system-base cs))) (eol (and cs (coding-system-eol-type cs)))
                                (known (and (not (memq base '(nil undecided prefer-utf-8 us-ascii))) (car (eemacs--encoding-of cs)))))
                           (cons (cond ((memq base '(nil utf-8 undecided prefer-utf-8 us-ascii utf-8-emacs)) "UTF-8")
                                       ((memq base '(no-conversion raw-text)) "Bytes")
                                       ;; (the bar has room for its name, not for whose it is)
                                       ((and known (string-match "(\\(.*\\))" known)) (match-string 1 known))
                                       (known)
                                       (t (upcase (symbol-name base))))
                                 (if (integerp eol) eol 0))))
                   eemacs--coding-names))))))

(defun eemacs--read-encoding (prompt)
  (let* ((names (mapcar #'car (seq-filter (lambda (e) (coding-system-p (cdr e))) eemacs--encodings)))
         (completion-ignore-case t))
    (cdr (assoc (completing-read prompt (lambda (s p a) (if (eq a 'metadata) '(metadata (display-sort-function . identity))
                                                          (complete-with-action a names s p)))
                                 nil t)
                eemacs--encodings))))

(defun eemacs--encoding-file ()
  (unless (and buffer-file-name (not (derived-mode-p 'special-mode)))
    (user-error "This isn't a text file you edit")))

(defun eemacs--encoding-read-as (coding)
  "The file's text again, its bytes read as CODING."
  (let ((coding-system-for-read coding) (inhibit-read-only t) (ro buffer-read-only))
    (let ((buffer-undo-list t)) (insert-file-contents buffer-file-name t nil nil t))
    (setq buffer-read-only ro buffer-undo-list nil)
    (set-buffer-modified-p nil)
    (after-insert-file-set-coding (buffer-size) t)))

(defun eemacs-reopen-encoding ()
  "Read this file again, as written in another encoding: for when its letters are wrong."
  (interactive)
  (eemacs--encoding-file)
  (when (buffer-modified-p) (user-error "Save or undo your changes first: the file is read again"))
  (when-let* ((coding (eemacs--read-encoding "Read this file as: ")))
    (eemacs--encoding-read-as coding)
    (message "Read as %s" (car (eemacs--encoding-of coding)))))

(defun eemacs-save-encoding ()
  "Save this file in another encoding."
  (interactive)
  (eemacs--encoding-file)
  (when-let* ((coding (eemacs--read-encoding "Save this file as: "))
              (name (car (eemacs--encoding-of coding))))
    (when-let* ((at (save-restriction (widen) (unencodable-char-position (point-min) (point-max) coding))))
      (goto-char at)
      (user-error "%s can't write “%c” (line %d): the file is as it was" name (char-after at) (line-number-at-pos at t)))
    (set-buffer-file-coding-system coding)   ; (the line ends stay as they are)
    (set-buffer-modified-p t)
    (eemacs-save)
    (unless (buffer-modified-p) (message "Saved as %s" name))))

(defun eemacs--set-line-ends (eol)
  (eemacs--encoding-file)
  (barf-if-buffer-read-only)
  (let ((cs (or buffer-file-coding-system 'utf-8)))
    (unless (eq (coding-system-eol-type cs) (pcase eol ('unix 0) ('dos 1)))
      (set-buffer-file-coding-system (coding-system-change-eol-conversion (if (eq (coding-system-base cs) 'undecided) 'utf-8 cs) eol) t)
      (set-buffer-modified-p t)))
  (message (if (eq eol 'dos) "Lines end as on Windows (CRLF) from the next save" "Lines end as on Linux and macOS (LF) from the next save")))
(defun eemacs-line-ends-lf () "End this file's lines with LF, as Linux and macOS do." (interactive) (eemacs--set-line-ends 'unix))
(defun eemacs-line-ends-crlf () "End this file's lines with CRLF, as Windows does." (interactive) (eemacs--set-line-ends 'dos))

(defun eemacs--encoding-menu ()
  (let ((eol (cdr (eemacs--coding-name))))
    (eemacs--menu-of
     `(("Reopen with Encoding…" eemacs--encoding-reopen-cmd) ("Save with Encoding…" eemacs--encoding-save-cmd)
       nil
       ("Line Ends: LF (Linux, macOS)" eemacs-line-ends-lf nil ,(eq eol 0))
       ("Line Ends: CRLF (Windows)" eemacs-line-ends-crlf nil ,(eq eol 1))))))
(defun eemacs--encoding-reopen-cmd () (call-interactively #'eemacs-reopen-encoding))
(defun eemacs--encoding-save-cmd () (call-interactively #'eemacs-save-encoding))

;;; ── A file that doesn't say what it is in ────────────────────────────────

;;; Emacs reads what isn't UTF-8 as Latin-1 (a Chinese, Russian or Japanese
;;; file as "ÄãºÃ", a UTF-8 one with a single bad byte as "Ã©"), and some
;;; Japanese as its own old `emacs-mule', which it then saves with other bytes.
;;; A beginner's file is looked at again: each encoding's reading of it is
;;; weighed by how many of its letters are the ones that language uses most.

(defconst eemacs--encoding-letters
  `((japanese-shift-jis . ,(concat (number-sequence #x3041 #x3093) (number-sequence #x30a1 #x30fc) "、。「」日本一人大年会国中出時行見月分生上間者事合前社物地方場定部代"))
    (japanese-iso-8bit . ,(concat (number-sequence #x3041 #x3093) (number-sequence #x30a1 #x30fc) "、。「」日本一人大年会国中出時行見月分生上間者事合前社物地方場定部代"))
    (chinese-gb18030 . "，。、：；（）“”的一是不了在人有我他这个们中来上大为和国地到以说时要就出会可也你对生能而子那得于着下自之年过发后作里用道行所然家种事成方多经么去法学如都同现当没动面起看定天分还进好小部其些主样理心她本前开但因只从想实日军者意无力它与长把机十民第公此已工使情明性知全三又关点正业外将两高间由问很最重并物手应战向头文体政美相见被利什二等产或新己制身果加西斯月话合回特代内信表化老给世位次度门任常先海通教儿原东声提立及比员解水名真论处走义各入几口认条平系气题活尔更别打女变四神总何电数安少报才结反受目太量再感建务做接必场件计管期市直德资命山金指克许统区保至队形社便空决治展马科司五基眼书非则听白却界达光放强即像难且权思王象完设式色路记南品住告类求据程北边死张该交规万取拉格望觉术领共确传师观清今切院让识候带导争运测试您请输")
    (chinese-big5 . "，。、：；（）「」的一是不了在人有我他這個們中來上大為和國地到以說時要就出會可也你對生能而子那得於著下自之年過發後作裡用道行所然家種事成方多經麼去法學如都同現當沒動面起看定天分還進好小部其些主樣理心她本前開但因只從想實日軍者意無力它與長把機十民第公此已工使情明性知全三又關點正業外將兩高間由問很最重並物手應戰向頭文體政美相見被利什二等產或新己制身果加西斯月話合回特代內信表化老給世位次度門任常先海通教兒原東聲提立及比員解水名真論處走義各入幾口認條平系氣題活爾更別打女變四神總何電數安少報才結反受目太量再感建務做接必場件計管期市直德資命山金指克許統區保至隊形社便空決治展馬科司五基眼書非則聽白卻界達光放強即像難且權思王象完設式色路記南品住告類求據程北邊死張該交規萬取拉格望覺術領共確傳師觀清今切院讓識候帶導爭運測試您請輸")
    (korean-iso-8bit . "이다는의가을에고하지한로기사리을를은도서자어인그나아대있부시수보제일정해과라었장상만전스원구조것들면게여했신인안주무우공비생경화소성와연문국동중으개계당선실발관용학위모진까마방세유치오적물간요산식합행영회물입각강현니미내려거체통분드없되할때년러저속였습글테트크말")
    (windows-1251 . "оеаинтсрвлкмдпуяыьгзбчйхжшюцщэфіїєґ") (koi8-r . "оеаинтсрвлкмдпуяыьгзбчйхжшюцщэф") (cp866 . "оеаинтсрвлкмдпуяыьгзбчйхжшюцщэф")
    (windows-1253 . "αοιετσνηυρπκμλωςγδχθφβξζψάίόέήύώ") (windows-1255 . "יוהלאתרבמשנעדקחפגצטסזכךםןףץ") (windows-1256 . "الينتمرودبعسفهكقحجطشصخةىذضزءأإئؤ،")
    ;; one letter at a time among a word's plain ones
    (windows-1252 . "éèêëàâáãäåæçíìîïñóòôöõøœúùûüýÿßÉÈÊÀÂÁÃÄÅÆÇÍÎÑÓÔÖÕØŒÚÜ‘’“”–—…•€£©®°«»·¿¡§ºª±²³½¼¾×µ™")
    (windows-1250 . "ěščřžýáíéůúťďňąćęłńóśźżőűăâîşţäöüßôĺľŕđĚŠČŘŽĆŁŚŻŹĐ„”“–—…")
    (windows-1254 . "ışğİöüçâîÖÜÇŞĞ’“”–—…"))
  "(CODING . LETTERS): the letters beyond ASCII that the languages written in CODING use most.")

;; (an alphabet's: in the order of how common they are)
(defun eemacs--encoding-weigh (sample coding letters)
  "How much of SAMPLE, some bytes, is LETTERS when read as CODING: 0.0 to 1.0."
  (let ((text (decode-coding-string sample coding)) (set (make-hash-table :test 'eq :size 1024))
        (latin (memq coding '(windows-1252 windows-1250 windows-1254)))
        (alphabet (memq coding '(windows-1251 koi8-r cp866 windows-1253 windows-1255 windows-1256)))
        (n 0) (good 0.0) (run 0) (i 0) (before nil))
    (mapc (lambda (c) (puthash c (if (and alphabet (>= (setq i (1+ i)) 12)) 0.5 1.0) set)) letters)
    (mapc (lambda (c)
            (if (< c 128) (setq run 0)
              (setq n (1+ n) run (1+ run))
              (cond ((or (<= 128 c 159) (> c #x3fff7f)) (setq good (- good 3)))   ; no letter at all: not this one
                    ;; (accents stand alone among plain letters; no word is half Cyrillic)
                    ((and latin (> run 2)))
                    ((and alphabet before (<= ?a (logior before 32) ?z)))
                    ((gethash c set) (setq good (+ good (gethash c set))))))
            (setq before c))
          text)
    (if (= n 0) 0.0 (/ good n))))

(defun eemacs--encoding-guess (bytes)
  "The coding system BYTES (not all of them UTF-8) is likeliest written in, or nil."
  (let ((high 0) (whole 0) (at 0) (case-fold-search nil)
        (sample (mapconcat #'identity
                           ;; only the lines with something to tell, and not too many
                           (let ((n 0)) (seq-take-while (lambda (l) (< (setq n (+ n (length l))) 12000))
                                                        (seq-filter (lambda (l) (string-match-p "[\x80-\xff]" l)) (split-string bytes "\n"))))
                           "\n")))
    (when (string= sample "") (setq sample (substring bytes 0 (min (length bytes) 12000))))
    (while (string-match "[\x80-\xff]+" sample at) (setq high (+ high (- (match-end 0) (match-beginning 0))) at (match-end 0)))
    (setq at 0)
    (while (string-match "[\xc2-\xdf][\x80-\xbf]\\|[\xe0-\xef][\x80-\xbf][\x80-\xbf]\\|[\xf0-\xf4][\x80-\xbf][\x80-\xbf][\x80-\xbf]" sample at)
      (setq whole (+ whole (- (match-end 0) (match-beginning 0))) at (match-end 0)))
    (cond ((= high 0) nil)
          ;; UTF-8 with a bad byte in it: the rest still reads
          ((>= whole (- high whole)) 'utf-8)
          (t (let ((best nil) (most 0.0) (west (eemacs--encoding-weigh sample 'windows-1252 (cdr (assq 'windows-1252 eemacs--encoding-letters)))))
               (dolist (e eemacs--encoding-letters)
                 (when (coding-system-p (car e))
                   (let ((v (eemacs--encoding-weigh sample (car e) (cdr e))))
                     (when (> v (+ most 0.001)) (setq best (car e) most v)))))
               ;; (Western unless another is plainly better: a lone é is in many of them)
               (cond ((and best (>= most 0.35) (> most (+ west 0.15))) best)
                     ((>= west 0.35) 'windows-1252)))))))

(defun eemacs--encoding-look ()
  "A file Emacs took for Latin-1, for its own old format or for bytes: read it as what it is."
  (when (and (bound-and-true-p eemacs-beginner) buffer-file-name (not coding-system-for-read) (not (buffer-modified-p))
             (not (derived-mode-p 'special-mode)) (not (file-remote-p buffer-file-name)) (< (buffer-size) 20000000)
             buffer-file-coding-system
             (memq (coding-system-base buffer-file-coding-system)
                   '(iso-latin-1 emacs-mule raw-text no-conversion chinese-iso-8bit iso-2022-8bit-ss2 iso-2022-7bit-lock in-is13194-devanagari chinese-big5))
             ;; (one that says its own encoding knows)
             (not (save-excursion (goto-char (point-min)) (ignore-errors (find-auto-coding buffer-file-name (buffer-size))))))
    (let* ((bytes (let ((f buffer-file-name))
                    (with-temp-buffer (set-buffer-multibyte nil) (insert-file-contents-literally f nil 0 400000) (buffer-string))))
           (now (coding-system-base buffer-file-coding-system))
           (guess (and (not (string-search "\0" bytes)) (eemacs--encoding-guess bytes))))
      (when (and guess (not (eq (coding-system-base guess) now))) (eemacs--encoding-read-as guess)))))
(add-hook 'find-file-hook #'eemacs--encoding-look -95)

(provide 'eemacs-encoding)
;;; eemacs-encoding.el ends here
