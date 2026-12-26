;;; web-input.el --- what the mouse and the keys do to a page  -*- lexical-binding: t -*-

;;; Each press, move and key becomes the page's events first; what it means
;;; without a script (a link followed, a box ticked, a letter typed, the page
;;; scrolled) happens if no script has said otherwise.

(require 'web-page)

;;; ── The mouse ───────────────────────────────────────────────────────────

(defvar wpg-hit-function #'ignore "Called with (PAGE X Y), in the window: (NODE . DETAIL) under it, or nil (web-paint.el).")
(defun wpg-hit (page x y) (wpg-flush page) (or (funcall wpg-hit-function page x y) (let ((h (wpg--html page))) (and h (cons h nil)))))
(defun wpg--ancestors (n) (let (l) (while n (when (eq (wd-type n) 1) (push n l)) (setq n (or (wd-parent n) (plist-get (wd-state n) :host)))) (nreverse l)))
(defun wpg--mouse-event (page type n x y mods &rest more)
  (let ((e (apply #'wdm-event (cond ((string-prefix-p "pointer" type) 'PointerEvent) ((equal type "wheel") 'WheelEvent) (t 'MouseEvent)) type "bubbles" (wjs-bool (not (member type '("mouseenter" "mouseleave" "pointerenter" "pointerleave")))) "cancelable" t more))
        (x (round x)) (y (round y)) (r (and n (wpg-rect page n))))
    (cl-flet ((put (k v) (wjs--put-raw e (wjs-key k) v)))
      (dolist (k '("clientX" "screenX" "x")) (put k x)) (dolist (k '("clientY" "screenY" "y")) (put k y))
      (put "pageX" (round (+ x (wpg-sx page)))) (put "pageY" (round (+ y (wpg-sy page))))
      (when r (put "offsetX" (round (- (+ x (wpg-sx page)) (nth 0 r)))) (put "offsetY" (round (- (+ y (wpg-sy page)) (nth 1 r)))))
      (put "ctrlKey" (wjs-bool (memq 'control mods))) (put "shiftKey" (wjs-bool (memq 'shift mods))) (put "altKey" (wjs-bool (memq 'meta mods))) (put "metaKey" (wjs-bool (memq 'super mods)))
      (when (string-prefix-p "pointer" type) (put "pointerId" 1) (put "pointerType" "mouse") (put "isPrimary" t) (put "pressure" 0) (put "width" 1) (put "height" 1)))
    e))
(defun wpg--fire-mouse (page types n x y mods &rest more)
  "Send N an event of each of TYPES; nil if one was prevented."
  (let ((ok t)) (dolist (type types) (unless (wdm-dispatch n (apply #'wpg--mouse-event page type n x y mods more)) (setq ok nil))) ok))
(defun wpg--hover (page n)
  "The pointer is in N now (nil: nowhere)."
  (let ((new (wpg--ancestors n)) (old wc-hovered))
    (setq wc-hovered new)
    (when (wc-engine-hover wc-engine)
      (dolist (x old) (unless (memq x new) (wpg-state-mark page x 'hover)))
      (dolist (x new) (unless (memq x old) (wpg-state-mark page x 'hover))))))
(defun wpg--focus-moved (page old new)
  "The keys went from OLD to NEW (either may be nil)."
  (wpg-repaint page)
  (dolist (n (list old new)) (when n (wpg-state-mark page n 'focus) (wpg-state-mark page n 'focus-visible) (dolist (a (wpg--ancestors n)) (wpg-state-mark page a 'focus-within)))))
(defun wpg-move (page x y mods)
  "The pointer moved.  The cursor's shape there, a symbol."
  (wpg-with page
    (setf (wpg-pointer page) (cons x y))
    (let* ((h (wpg-hit page x y)) (n (car h)) (was wc-hovered) (old (car was)))
      (unless (eq n old)
        (wpg--hover page n)
        (when (and old (wd-connected-p old)) (wpg--fire-mouse page '("pointerout" "mouseout") old x y mods "relatedTarget" (or n :null)))
        (dolist (o was) (unless (or (memq o wc-hovered) (not (wd-connected-p o))) (wpg--fire-mouse page '("pointerleave" "mouseleave") o x y mods "relatedTarget" (or n :null))))
        (when n
          (wpg--fire-mouse page '("pointerover" "mouseover") n x y mods "relatedTarget" (or old :null))
          (dolist (o (reverse wc-hovered)) (unless (memq o was) (wpg--fire-mouse page '("pointerenter" "mouseenter") o x y mods "relatedTarget" (or old :null))))))
      (when n (wpg--fire-mouse page '("pointermove" "mousemove") n x y mods "buttons" (if wc-active 1 0)))
      (wpg-cursor n h))))
(defun wpg-leave (page)
  (wpg-with page
    (let ((was wc-hovered))
      (when was (wpg--hover page nil) (wpg--fire-mouse page '("pointerout" "mouseout") (car was) -1 -1 nil) (dolist (o was) (wpg--fire-mouse page '("pointerleave" "mouseleave") o -1 -1 nil))))))
(defun wpg--link-p (n) (and (memq (wd-tag n) '(a area)) (wd-attr n 'href)))
(defun wpg-link-at (page x y)
  "The address of the link at X, Y, or nil."
  (let ((a (wdm-closest (car (wpg-hit page x y)) #'wpg--link-p))) (and a (condition-case nil (wdm-url (wd-attr a 'href) (wpg-base page)) (error nil)))))
(defun wpg-cursor (n h)
  (let ((c (and n (wd-style n) (wc-get (wd-style n) cursor))))
    (cond ((null n) 'default) ((not (memq c '(nil auto))) c) ((wdm-closest n #'wpg--link-p) 'pointer) ((wpg-field-p n) 'text) ((eq (car-safe (cdr h)) 'text) 'text) (t 'default))))

(defun wpg--input-type (n) (downcase (or (wd-attr n 'type) "text")))
(defun wpg-field-p (n) "Is N a control text is typed into?"
  (and n (pcase (wd-tag n) ('textarea t) ('input (not (member (wpg--input-type n) '("checkbox" "radio" "submit" "button" "reset" "image" "file" "hidden" "range" "color"))))) (not (wc--disabled-p n)) t))
(defun wpg--focusable-p (n)
  (and (not (wc--disabled-p n)) (or (memq (wd-tag n) '(input select textarea button summary)) (wpg--link-p n) (wd-attr n 'tabindex)) (not (equal (wd-attr n 'type) "hidden"))))
(defun wpg-focus (page n)
  "Give N the keys (nil: no one)."
  (let ((old wc-focused))
    (unless (or (eq n old) (and n (not (wpg--focusable-p n))))
      (setq wc-focused n)
      (when old
        (when (and (wpg-field-p old) (not (equal (plist-get (wd-state old) :was) (wdm-value old)))) (wdm-dispatch old (wdm-event 'Event "change" "bubbles" t)))
        (wdm-dispatch old (wdm-event 'FocusEvent "blur" "relatedTarget" (or n :null))) (wdm-dispatch old (wdm-event 'FocusEvent "focusout" "bubbles" t "relatedTarget" (or n :null)))
        )
      (when n
        (when (wpg-field-p n) (let ((v (wdm-value n))) (setf (wd-state n) (plist-put (wd-state n) :was v)) (unless (plist-get (wd-state n) :caret) (wpg--caret n (length v)))))
        (wdm-dispatch n (wdm-event 'FocusEvent "focus" "relatedTarget" (or old :null))) (wdm-dispatch n (wdm-event 'FocusEvent "focusin" "bubbles" t "relatedTarget" (or old :null)))
        )
      (wpg--focus-moved page old n))))

(defvar wpg-select-function #'ignore "Called with (PAGE HIT X Y COUNT EXTEND) when a press starts a selection (web-paint.el).")
(defun wpg-selection-p (page) (let ((s (wpg-selection page))) (and s (not (equal (car s) (cdr s))))))
(defun wpg-down (page x y button count mods)
  "BUTTON (0 left, 1 middle, 2 right) goes down, for the COUNTth time there."
  (wpg-with page
    (let* ((h (wpg-hit page x y)) (n (car h)))
      (setf (wpg-pressed page) (list n button x y))
      (setq wc-active (wpg--ancestors n)) (when (wc-engine-hover wc-engine) (dolist (a wc-active) (wpg-state-mark page a 'active)))
      (when (and n (wpg--fire-mouse page '("pointerdown" "mousedown") n x y mods "button" button "buttons" (pcase button (0 1) (1 4) (_ 2)) "detail" count))
        (let ((f (wdm-closest n #'wpg--focusable-p)) (label (wdm-closest n (lambda (m) (eq (wd-tag m) 'label)))))
          (unless (and (null f) label) (wpg-focus page f))
          ;; (a button's words aren't text to select: a double click on one is two clicks)
          (when (eq button 0) (cond ((wpg-field-p f) (wpg--caret-at page f x y count (memq 'shift mods)))
                                    ((and f (memq (wd-tag f) '(button select summary input))) (setf (wpg-selection page) nil))
                                    (t (funcall wpg-select-function page h x y count (memq 'shift mods))))))))))
(defun wpg-up (page x y button count mods)
  (wpg-with page
    (let* ((n (car (wpg-hit page x y))) (pressed (wpg-pressed page)) (down (car pressed)) (more (list "button" button "buttons" 0 "detail" count))
           ;; a selection dragged out is no click; one a double click made is (and a click always was one)
           (dragged (and (wpg-selection-p page) (nth 2 pressed) (> (+ (abs (- x (nth 2 pressed))) (abs (- y (nth 3 pressed)))) 4))))
      (setf (wpg-pressed page) nil)
      (let ((was wc-active)) (setq wc-active nil) (when (wc-engine-hover wc-engine) (dolist (a was) (wpg-state-mark page a 'active))))
      (when n
        (apply #'wpg--fire-mouse page '("pointerup" "mouseup") n x y mods more)
        (when (and down (wd-connected-p down))
          ;; what is clicked is the nearest both are in
          (let ((c n))
            (while (and c (not (wd-contains c down))) (setq c (wd-parent c)))
            (when (and c (eq (wd-type c) 1))
              (pcase button
                (0 (unless dragged (wpg-click page c x y mods count)) (when (= count 2) (apply #'wpg--fire-mouse page '("dblclick") c x y mods more)))
                (1 (when (apply #'wpg--fire-mouse page '("auxclick") c x y mods more) (let ((u (wpg-link-at page x y))) (when u (wpg-tell page :navigate u 'new)))))))))))))
(defun wpg-context (page x y mods)
  "Right click: nil if the page has its own menu."
  (wpg-with page (let ((n (car (wpg-hit page x y)))) (or (null n) (wpg--fire-mouse page '("contextmenu") n x y mods "button" 2)))))
(defun wpg-wheel (page x y dx dy mods)
  "The wheel turns over X, Y: nil if a script has taken it."
  (wpg-with page (let ((n (car (wpg-hit page x y)))) (or (null n) (wpg--fire-mouse page '("wheel") n x y mods "deltaX" (round dx) "deltaY" (round dy) "deltaMode" 0)))))

;;; ── A click ─────────────────────────────────────────────────────────────

(defun wpg--tell-changed (n) (dolist (type '("input" "change")) (wdm-dispatch n (wdm-event 'Event type "bubbles" t))))
(defun wpg-click (page n &optional x y mods count)
  "Click N, and do what that means."
  (unless (wc--disabled-p n)
    (let* ((box (wdm-closest n (lambda (m) (and (eq (wd-tag m) 'input) (member (wpg--input-type m) '("checkbox" "radio")))))) (was (and box (wd-checked-p box))) (e (wpg--mouse-event page "click" n (or x 0) (or y 0) mods "detail" (or count 1) "button" 0)))
      (when box (wdm-check box (or (equal (wpg--input-type box) "radio") (not was))))
      (if (not (wdm-dispatch n e)) (when box (wdm-check box was))
        (when (and box (not (eq was (wd-checked-p box)))) (wpg--tell-changed box))
        (wpg--default page n mods)))))
(defun wpg--default (page n mods)
  "What a click on N does when no script has said otherwise."
  (let* ((m (wdm-closest n (lambda (m) (or (memq (wd-tag m) '(button select summary label input)) (wpg--link-p m))))) (form (and m (wpg--form-of m))))
    (when m
      (pcase (wd-tag m)
        ((or 'a 'area) (wpg-navigate page (wd-attr m 'href) (and (or (memq 'control mods) (memq 'super mods) (equal (downcase (or (wd-attr m 'target) "")) "_blank")) 'new)))
        ((or 'button 'input)
         (pcase (if (eq (wd-tag m) 'button) (downcase (or (wd-attr m 'type) "submit")) (wpg--input-type m))
           ((or "submit" "image") (when form (wpg-submit page form m)))
           ("reset" (when form (wjs-call (wjs-get form (wjs-k "reset")) form)))))
        ('select (wpg--open-select page m))
        ('summary (let ((d (wd-parent m))) (when (and d (eq (wd-tag d) 'details)) (if (assq 'open (wd-attrs d)) (wd-remove-attr d 'open) (wd-set-attr d 'open "")) (wdm-dispatch d (wdm-event 'Event "toggle")))))
        ('label (let ((c (wdm-label-control m))) (when (and c (not (wd-contains c n))) (wpg-focus page c) (unless (or (wpg-field-p c) (eq (wd-tag c) 'select)) (wpg-click page c)))))))))
(defun wpg--form-of (n) (let ((id (wd-attr n 'form))) (if id (wd-by-id id) (wdm-closest n (lambda (m) (eq (wd-tag m) 'form))))))
(defun wpg--choose (n o) (unless (or (wc--disabled-p o) (eq o (wdm--selected n))) (wdm-choose n o) (wpg--tell-changed n)))
(defun wpg--open-select (page n)
  "Offer what is in <select> N: (TEXT CHOSEN CHOOSE DISABLED)..."
  (let (items (now (wdm--selected n)))
    (dolist (o (wdm--options n))
      (unless (assq 'hidden (wd-attrs o))
        (push (list (string-trim (replace-regexp-in-string "[ \t\n]+" " " (or (wd-attr o 'label) (wd-text-content o)))) (eq o now) (lambda () (wpg-with page (wpg--choose n o))) (and (wc--disabled-p o) t)) items)))
    (wpg-tell page :menu (nreverse items) (wpg-rect page n))))

(defun wpg-submit (page form submitter &optional quiet)
  "Send FORM.  QUIET: its scripts aren't asked."
  (when (or quiet (wdm-dispatch form (wdm-event 'SubmitEvent "submit" "bubbles" t "cancelable" t "submitter" (or submitter :null))))
    (let* ((at (lambda (a b) (or (and submitter (wd-attr submitter a)) (wd-attr form b) ""))) (action (funcall at 'formaction 'action)) (method (upcase (funcall at 'formmethod 'method))) (type (downcase (funcall at 'formenctype 'enctype)))
           (data (wdm-form-data form submitter)) (to (wdm-url (if (string-empty-p action) (wpg-url page) action) (wpg-base page))) (new (and (equal (downcase (funcall at 'formtarget 'target)) "_blank") 'new)))
      (cond ((equal method "DIALOG") (let ((d (wdm-closest form (lambda (m) (eq (wd-tag m) 'dialog))))) (when d (wd-remove-attr d 'open) (wdm-dispatch d (wdm-event 'Event "close")))))
            ((not (equal method "POST")) (wpg-tell page :navigate (concat (substring to 0 (string-match "[?#]" to)) "?" (wdm-url-encode data)) new))
            ((string-search "multipart" type)
             (let ((b (format "----eemacs%08x%08x" (random #xffffffff) (random #xffffffff))))
               (wpg-tell page :navigate to new
                         (list :method "POST" :headers (list (cons "content-type" (concat "multipart/form-data; boundary=" b)))
                               :body (concat (mapconcat (lambda (p) (format "--%s\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n%s\r\n" b (car p) (replace-regexp-in-string "\r?\n" "\r\n" (cdr p) t t))) data "") "--" b "--\r\n")))))
            (t (wpg-tell page :navigate to new (list :method "POST" :headers '(("content-type" . "application/x-www-form-urlencoded")) :body (wdm-url-encode data))))))))

;;; ── The keys ────────────────────────────────────────────────────────────

(defconst wpg--key-names '((return "Enter" 13) (tab "Tab" 9) (backtab "Tab" 9) (backspace "Backspace" 8) (delete "Delete" 46) (escape "Escape" 27) (up "ArrowUp" 38) (down "ArrowDown" 40) (left "ArrowLeft" 37) (right "ArrowRight" 39) (home "Home" 36) (end "End" 35) (prior "PageUp" 33) (next "PageDown" 34)))
(defun wpg--key-event (type key mods)
  (let* ((e (assq key wpg--key-names)) (char (characterp key)) (up (and char (upcase key))) (press (equal type "keypress")) (ev (wdm-event 'KeyboardEvent type "bubbles" t "cancelable" t))
         (number (cond (e (nth 2 e)) ((not char) 0) (press key) (t up))))
    (cl-flet ((put (k v) (wjs--put-raw ev (wjs-key k) v)))
      (put "key" (cond (e (nth 1 e)) (char (string key)) (t (capitalize (symbol-name key)))))
      (put "code" (cond (e (nth 1 e)) ((null up) (capitalize (symbol-name key))) ((<= ?A up ?Z) (format "Key%c" up)) ((<= ?0 up ?9) (format "Digit%c" up)) (t (or (cdr (assq up '((?\s . "Space") (?/ . "Slash") (?. . "Period") (?, . "Comma") (?- . "Minus") (?= . "Equal")))) ""))))
      (put "keyCode" number) (put "which" number) (put "charCode" (if (and press char) key 0)) (put "location" 0) (put "isComposing" :false)
      (put "ctrlKey" (wjs-bool (memq 'control mods))) (put "shiftKey" (wjs-bool (or (memq 'shift mods) (eq key 'backtab) (and char (/= key (downcase key)))))) (put "altKey" (wjs-bool (memq 'meta mods))) (put "metaKey" (wjs-bool (memq 'super mods))))
    ev))
(defun wpg-key (page key mods)
  "KEY (a character or a symbol: return, up...) with MODS; nil if it means nothing to the page."
  (wpg-with page
    (let* ((to (or wc-focused (wpg--body page) (wpg-document page))) (go (wdm-dispatch to (wpg--key-event "keydown" key mods))) (r t))
      (when (and go (or (characterp key) (eq key 'return)) (not (memq 'control mods)) (not (memq 'meta mods))) (setq go (wdm-dispatch to (wpg--key-event "keypress" key mods))))
      (when go (setq r (if (wpg-field-p wc-focused) (wpg--edit page wc-focused key mods) (wpg--page-key page key mods))))
      (wdm-dispatch (or wc-focused to) (wpg--key-event "keyup" key mods))
      r)))
(defun wpg--page-key (page key mods)
  "A key no field gets: moving about, pressing what has the keys."
  (let* ((f wc-focused) (h (wpg-height page)) (line 60) (space (eq key ?\s)))
    (cl-flet ((by (d) (let ((n (wpg--scroller page))) (wpg-scroll page n nil (+ (cdr (wpg-scrolled page n)) d))) t))
      (cond
       ((or (memq 'control mods) (memq 'meta mods)) nil)
       ((and f (or (eq key 'return) (and space (not (memq (wd-tag f) '(a area))))) (memq (wd-tag f) '(a area button input select summary))) (wpg-click page f) t)
       ((and f (eq (wd-tag f) 'select) (memq key '(up down))) (let* ((l (wdm--options f)) (i (or (seq-position l (wdm--selected f)) 0)) (o (nth (max 0 (+ i (if (eq key 'up) -1 1))) l))) (when o (wpg--choose f o))) t)
       ((memq key '(tab backtab)) (wpg-next-field page (or (eq key 'backtab) (memq 'shift mods))) t)
       ((eq key 'down) (by line)) ((eq key 'up) (by (- line)))
       ((eq key 'right) (wpg-scroll page nil (+ (wpg-sx page) line) nil) t) ((eq key 'left) (wpg-scroll page nil (- (wpg-sx page) line) nil) t)
       ((or (eq key 'next) (and space (not (memq 'shift mods)))) (by (* 0.9 h))) ((or (eq key 'prior) space) (by (* -0.9 h)))
       ((eq key 'home) (wpg-scroll page nil nil 0) t) ((eq key 'end) (wpg-scroll page nil nil 1e9) t)
       ((and (eq key 'escape) f) (wpg-focus page nil) t)
       ((and (eq key 'escape) (wpg-selection page)) (setf (wpg-selection page) nil) (wpg-repaint page) t)))))
(defun wpg--scroller (page)
  "The box the keys scroll: the page (nil), or when that can't be, the one the pointer is in or the biggest."
  (unless (> (cdr (wpg-extent page)) (+ 1 (wpg-height page)))
    (or (seq-find (lambda (n) (and (not (wpg--root-node-p n)) (> (cdr (wpg--room n)) 0))) wc-hovered)
        (let (best (most 0)) (wd-walk (wpg-document page) (lambda (n) (when (and (eq (wd-type n) 1) (wd-boxes n) (not (wpg--root-node-p n)) (> (cdr (wpg--room n)) 0)) (let ((a (* (wb-w (wd-boxes n)) (wb-h (wd-boxes n))))) (when (> a most) (setq best n most a)))))) best))))
(defun wpg-next-field (page back)
  (let (all)
    (wd-walk (wpg-document page) (lambda (n) (when (and (eq (wd-type n) 1) (wpg--focusable-p n) (not (equal (wd-attr n 'tabindex) "-1")) (wpg-rect page n) (not (eq (wc-get (wd-style n) visibility) 'hidden))) (push n all))))
    (unless back (setq all (nreverse all)))
    (let ((to (or (cadr (memq wc-focused all)) (car all))))
      (when to (wpg-focus page to) (when (wpg-field-p to) (wpg--caret to (length (wdm-value to)) 0)) (wpg-scroll-to page to t)))))

;;; ── Typing into a field ─────────────────────────────────────────────────

(defun wpg--caret (n at &optional from) (setf (wd-state n) (plist-put (plist-put (wd-state n) :caret at) :anchor (or from at))))
(defun wpg--ends (n) (let* ((v (length (wdm-value n))) (c (min v (or (plist-get (wd-state n) :caret) v))) (a (min v (or (plist-get (wd-state n) :anchor) c)))) (cons (min a c) (max a c))))
(defun wpg--put-text (page n s &optional ends type)
  "Put S over the selection (or ENDS) of field N, as typing it would."
  (let* ((v (wdm-value n)) (e (or ends (wpg--ends n))) (most (wd-attr n 'maxlength)) (s (if (eq (wd-tag n) 'input) (replace-regexp-in-string "[\n\r]+" " " s) s)) (data (if (string-empty-p s) :null s)) (type (or type "insertText")))
    (when (and most (string-match-p "\\`[0-9]+\\'" most)) (setq s (substring s 0 (max 0 (min (length s) (- (string-to-number most) (- (length v) (- (cdr e) (car e)))))))))
    (when (and (not (assq 'readonly (wd-attrs n))) (wdm-dispatch n (wdm-event 'InputEvent "beforeinput" "bubbles" t "cancelable" t "data" data "inputType" type)))
      (setf (wd-state n) (plist-put (wd-state n) :undo (seq-take (cons (list v (car e) (cdr e)) (plist-get (wd-state n) :undo)) 200)))
      (wdm-set-state n :value (concat (substring v 0 (car e)) s (substring v (cdr e))))
      (wpg--caret n (+ (car e) (length s)))
      (wdm-dispatch n (wdm-event 'InputEvent "input" "bubbles" t "data" data "inputType" type)))
    t))
(defun wpg-paste (page s)
  "Paste S into the field that has the keys."
  (wpg-with page
    (when (wpg-field-p wc-focused)
      (let ((data (wjs-object))) (wjs--put-raw data (wjs-k "getData") (lambda (&rest _) s))
           (when (wdm-dispatch wc-focused (wdm-event 'ClipboardEvent "paste" "bubbles" t "cancelable" t "clipboardData" data)) (wpg--put-text page wc-focused s nil "insertFromPaste")))
      t)))
(defun wpg-field-text (page &optional cut)
  "What is selected in the field that has the keys, or nil; CUT: and take it out."
  (wpg-with page
    (when (wpg-field-p wc-focused)
      (let* ((e (wpg--ends wc-focused)) (s (substring (wdm-value wc-focused) (car e) (cdr e))))
        (unless (string-empty-p s) (when cut (wpg--put-text page wc-focused "" nil "deleteByCut")) s)))))
(defun wpg--word (v c d)
  "Where the word at C of V ends, going D."
  (let ((p c) (len (length v)))
    (cl-flet ((in (i) (string-match-p "[[:alnum:]_]" (substring v i (1+ i)))))
      (if (> d 0) (progn (while (and (< p len) (not (in p))) (setq p (1+ p))) (while (and (< p len) (in p)) (setq p (1+ p))))
        (while (and (> p 0) (not (in (1- p)))) (setq p (1- p))) (while (and (> p 0) (in (1- p))) (setq p (1- p)))))
    p))
(defun wpg--line-start (v p) (while (and (> p 0) (/= (aref v (1- p)) ?\n)) (setq p (1- p))) p)
(defun wpg--line-end (v p) (or (string-search "\n" v p) (length v)))
(defun wpg--edit (page n key mods)
  "KEY in field N; nil when it is not for a field."
  (let* ((v (wdm-value n)) (len (length v)) (e (wpg--ends n)) (some (/= (car e) (cdr e))) (c (min len (or (plist-get (wd-state n) :caret) len))) (ctrl (or (memq 'control mods) (memq 'meta mods))) (shift (memq 'shift mods)) (many (eq (wd-tag n) 'textarea)))
    (cl-flet ((to (p) (wpg--caret n (max 0 (min len p)) (and shift (or (plist-get (wd-state n) :anchor) c))) (wpg-repaint page) t)
              (cut (from to type) (cond (some (wpg--put-text page n "" nil type)) ((/= from to) (wpg--put-text page n "" (cons from to) type))) t))
      (pcase key
        ((and (pred characterp) (guard (not ctrl))) (wpg--put-text page n (string key)))
        ((and (or ?a ?A) (guard ctrl)) (wpg--caret n len 0) (wpg-repaint page) t)
        ((and (or ?z ?Z) (guard ctrl)) (let* ((l (plist-get (wd-state n) :undo)) (u (car l))) (when u (setf (wd-state n) (plist-put (wd-state n) :undo (cdr l))) (wdm-set-state n :value (car u)) (wpg--caret n (nth 2 u) (nth 1 u)) (wdm-dispatch n (wdm-event 'InputEvent "input" "bubbles" t "inputType" "historyUndo")))) t)
        ('backspace (cut (if ctrl (wpg--word v c -1) (max 0 (1- c))) c "deleteContentBackward")) ('delete (cut c (if ctrl (wpg--word v c 1) (min len (1+ c))) "deleteContentForward"))
        ('left (to (cond ((and some (not shift)) (car e)) (ctrl (wpg--word v c -1)) (t (1- c))))) ('right (to (cond ((and some (not shift)) (cdr e)) (ctrl (wpg--word v c 1)) (t (1+ c)))))
        ('home (to (if (and many (not ctrl)) (wpg--line-start v c) 0))) ('end (to (if (and many (not ctrl)) (wpg--line-end v c) len)))
        ('up (let ((s (wpg--line-start v c))) (to (if (or (not many) (= s 0)) 0 (min (+ (wpg--line-start v (1- s)) (- c s)) (1- s))))))
        ('down (let ((s (wpg--line-start v c)) (x (wpg--line-end v c))) (to (if (or (not many) (= x len)) len (min (+ x 1 (- c s)) (wpg--line-end v (1+ x)))))))
        ('return (if many (wpg--put-text page n "\n") (wpg--entered page n)) t)
        ((or 'tab 'backtab) (wpg-next-field page (or (eq key 'backtab) shift)) t)
        ('escape (wpg-focus page nil) t)
        ((or 'prior 'next) (wpg--page-key page key mods))))))
(defun wpg--entered (page n)
  "Enter in a one-line field sends its form, as its first button would."
  (unless (equal (plist-get (wd-state n) :was) (wdm-value n)) (setf (wd-state n) (plist-put (wd-state n) :was (wdm-value n))) (wdm-dispatch n (wdm-event 'Event "change" "bubbles" t)))
  (let ((form (wpg--form-of n)) b)
    (when form
      (wd-walk form (lambda (m) (when (and (null b) (not (wc--disabled-p m)) (or (and (eq (wd-tag m) 'button) (equal (downcase (or (wd-attr m 'type) "submit")) "submit")) (and (eq (wd-tag m) 'input) (member (wpg--input-type m) '("submit" "image"))))) (setq b m))))
      (if b (wpg-click page b) (wpg-submit page form nil)))))
(defvar wpg-caret-function #'ignore "Called with (PAGE FIELD X Y): the character of its text at X, Y (web-paint.el).")
(defun wpg--caret-at (page n x y count extend)
  "Put the caret of field N where it was pressed; a word at the second press, all at the third."
  (let* ((v (wdm-value n)) (len (length v)) (at (max 0 (min len (or (funcall wpg-caret-function page n x y) len)))))
    (pcase count
      (1 (wpg--caret n at (if extend (or (plist-get (wd-state n) :anchor) at) at)))
      (2 (wpg--caret n (wpg--word v at 1) (wpg--word v (min len (1+ at)) -1)))
      (_ (wpg--caret n len 0)))
    (wpg-repaint page)))
(defun wpg-drag-field (page x y)
  "The pointer moves with the button held in the field that has the keys."
  (wpg-with page (when (wpg-field-p wc-focused) (let ((at (funcall wpg-caret-function page wc-focused x y))) (when at (wpg--caret wc-focused (max 0 (min (length (wdm-value wc-focused)) at)) (plist-get (wd-state wc-focused) :anchor)) (wpg-repaint page))) t)))

(setq wnet-join-function #'wdm-url)
(provide 'web-input)
;;; web-input.el ends here
