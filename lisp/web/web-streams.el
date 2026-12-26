;;; web-streams.el --- streams, and watching elements  -*- lexical-binding: t -*-

;;; Streams are written in JavaScript, as pages would write them for a browser
;;; without: compiled once, and run in a page when it first asks for one.
;;; Below them, ResizeObserver and IntersectionObserver: what they watch is
;;; looked at after each layout and scroll, and told when it has changed.

(require 'web-dom)

(defconst wst--source "(()=>{
class ReadableStreamDefaultReader{constructor(s){if(s._reader)throw new TypeError('This stream is locked to a reader');this._s=s;s._reader=this;this.closed=s._done}
read(){return this._s?this._s._read():Promise.reject(new TypeError('This reader has been released'))}releaseLock(){if(this._s){this._s._reader=null;this._s=null}}cancel(r){return this._s._cancel(r)}}
class ReadableStream{constructor(src,opt){src=src||{};this._q=[];this._w=[];this._st='open';this._src=src;this._end=false;this._reader=null;this._busy=false;this._again=false;this._done=new Promise((k,j)=>{this._k=k;this._j=j});this._done.catch(()=>{});
const s=this;this._c={enqueue(v){if(s._st!=='open'||s._end)throw new TypeError('The stream is closed');const w=s._w.shift();if(w)w[0]({value:v,done:false});else s._q.push(v)},close(){if(s._end)return;s._end=true;if(!s._q.length)s._finish()},
error(e){if(s._st!=='open')return;s._st='error';s._e=e;s._q=[];s._j(e);for(const w of s._w.splice(0))w[1](e)},get desiredSize(){return s._st==='open'?1-s._q.length:s._st==='error'?null:0},byobRequest:null};
this._ready=false;let r;r=src.start?src.start(this._c):undefined;Promise.resolve(r).then(()=>{this._ready=true;this._pull()},e=>this._c.error(e))}
_finish(){this._st='closed';this._k();for(const w of this._w.splice(0))w[0]({value:undefined,done:true})}
_pull(){if(!this._ready||!this._src.pull||this._st!=='open'||this._end)return;if(this._q.length&&!this._w.length)return;if(this._busy){this._again=true;return}this._busy=true;let r;try{r=this._src.pull(this._c)}catch(e){this._c.error(e);return}Promise.resolve(r).then(()=>{this._busy=false;if(this._again){this._again=false;this._pull()}},e=>this._c.error(e))}
_read(){if(this._q.length){const v=this._q.shift();if(this._end&&!this._q.length)this._finish();else this._pull();return Promise.resolve({value:v,done:false})}if(this._st==='closed')return Promise.resolve({value:undefined,done:true});if(this._st==='error')return Promise.reject(this._e);return new Promise((k,j)=>{this._w.push([k,j]);this._pull()})}
_cancel(r){if(this._st!=='open')return Promise.resolve();this._q=[];this._end=true;this._finish();return Promise.resolve(this._src.cancel&&this._src.cancel(r)).then(()=>undefined)}
get locked(){return !!this._reader}getReader(){return new ReadableStreamDefaultReader(this)}cancel(r){return this.locked?Promise.reject(new TypeError('The stream is locked')):this._cancel(r)}
tee(){const r=this.getReader(),c=[];let on=false;const pull=async()=>{if(on)return;on=true;try{const x=await r.read();on=false;for(const k of c)x.done?k.close():k.enqueue(x.value)}catch(e){for(const k of c)k.error(e)}};const mk=()=>new ReadableStream({start(k){c.push(k)},pull});return [mk(),mk()]}
async pipeTo(d,o){const r=this.getReader(),w=d.getWriter();try{for(;;){const x=await r.read();if(x.done)break;await w.write(x.value)}if(!(o&&o.preventClose))await w.close()}catch(e){if(!(o&&o.preventAbort))w.abort(e);throw e}finally{r.releaseLock();w.releaseLock()}}
pipeThrough(t,o){this.pipeTo(t.writable,o).catch(()=>{});return t.readable}
async*values(){const r=this.getReader();try{for(;;){const x=await r.read();if(x.done)return;yield x.value}}finally{r.releaseLock()}}[Symbol.asyncIterator](){return this.values()}
static from(it){const i=(it[Symbol.asyncIterator]||it[Symbol.iterator]).call(it);return new ReadableStream({async pull(c){const x=await i.next();x.done?c.close():c.enqueue(await x.value)}})}}
class WritableStream{constructor(k){this._k=k||{};this._locked=false;this._st='open';this._closed=new Promise(r=>{this._r=r});const s=this;this._c={error(e){s._st='error';s._e=e}};this._p=Promise.resolve(this._k.start&&this._k.start(this._c))}
get locked(){return this._locked}_do(f){if(this._st==='error')return Promise.reject(this._e);const p=this._p.then(f);this._p=p.catch(e=>{this._c.error(e)});return p}
getWriter(){if(this._locked)throw new TypeError('This stream is locked to a writer');this._locked=true;const s=this;return{get ready(){return s._p.then(()=>undefined)},closed:s._closed,desiredSize:1,write(v){return s._do(()=>s._k.write&&s._k.write(v,s._c)).then(()=>undefined)},close(){return s.close()},abort(e){return s.abort(e)},releaseLock(){s._locked=false}}}
close(){return this._do(()=>this._k.close&&this._k.close(this._c)).then(()=>{this._st='closed';this._r()})}abort(e){this._st='error';this._e=e;return Promise.resolve(this._k.abort&&this._k.abort(e))}}
class TransformStream{constructor(t){t=t||{};let c;this.readable=new ReadableStream({start(k){c=k}});const k={enqueue:v=>c.enqueue(v),error:e=>c.error(e),terminate:()=>c.close(),get desiredSize(){return c.desiredSize}};
this.writable=new WritableStream({start:()=>t.start&&t.start(k),write:v=>t.transform?t.transform(v,k):k.enqueue(v),close:async()=>{if(t.flush)await t.flush(k);c.close()},abort:e=>c.error(e)})}}
class TextDecoderStream extends TransformStream{constructor(l){let left=[];super({transform(v,c){let b=[...left,...new Uint8Array(v.buffer?v.buffer.slice(v.byteOffset,v.byteOffset+v.byteLength):v)];let n=b.length,i=n-1,k=0;while(i>=0&&k<3&&(b[i]&0xC0)===0x80){i--;k++}if(i>=0){const h=b[i],w=h>=0xF0?4:h>=0xE0?3:h>=0xC0?2:1;if(w>n-i)n=i}left=b.slice(n);const s=new TextDecoder(l).decode(new Uint8Array(b.slice(0,n)));if(s)c.enqueue(s)},flush(c){if(left.length)c.enqueue(new TextDecoder(l).decode(new Uint8Array(left)))}});this.encoding='utf-8'}}
class TextEncoderStream extends TransformStream{constructor(){super({transform(v,c){c.enqueue(new TextEncoder().encode(String(v)))}});this.encoding='utf-8'}}
class DecompressionStream extends TransformStream{constructor(f){const b=[];super({transform(v){b.push(...new Uint8Array(v.buffer?v.buffer.slice(v.byteOffset,v.byteOffset+v.byteLength):v))},flush(c){c.enqueue(__inflate(new Uint8Array(b),f))}})}}
class ByteLengthQueuingStrategy{constructor(o){this.highWaterMark=o.highWaterMark}size(c){return c.byteLength}}class CountQueuingStrategy{constructor(o){this.highWaterMark=o.highWaterMark}size(){return 1}}
return{ReadableStream,ReadableStreamDefaultReader,WritableStream,TransformStream,TextDecoderStream,TextEncoderStream,DecompressionStream,ByteLengthQueuingStrategy,CountQueuingStrategy}})()")
(defconst wst--names '("ReadableStream" "ReadableStreamDefaultReader" "WritableStream" "TransformStream" "TextDecoderStream" "TextEncoderStream" "DecompressionStream" "ByteLengthQueuingStrategy" "CountQueuingStrategy"))
(defvar wst--code nil)

(defun wst--inflate (_ bytes &optional _how &rest _)
  (let ((b (or (wjs-bytes bytes) "")))
    (wjs-typed-array 'Uint8Array (with-temp-buffer (set-buffer-multibyte nil) (insert b) (if (and (fboundp 'zlib-decompress-region) (zlib-decompress-region (point-min) (point-max))) (append (buffer-string) nil) (wjs-type-error "The compressed data was not valid"))))))
(defun wst--get (name)
  "Global NAME, one of the streams' classes: they are all made now."
  (wjs-set-global "__inflate" #'wst--inflate)
  (let ((all (funcall (or wst--code (setq wst--code (wjs-compile wst--source))) wjs--global)))
    (dolist (n wst--names) (wjs--define-slot wjs--global (wjs-key n) (record 'wjs-slot (wjs-get all (wjs-key n)) nil nil 6)))
    (wjs-get all (wjs-key name))))
(defun wst-of-bytes (bytes)
  "A stream that gives BYTES, a unibyte string, and ends."
  (let ((given (string-empty-p bytes)) (class (wjs-get wjs--global (wjs-k "ReadableStream"))))
    (wjs-new class (wjs-object (wjs-k "pull") (lambda (_ c &rest _) (unless given (setq given t) (wjs-call (wjs-get c (wjs-k "enqueue")) c (wjs-typed-array 'Uint8Array (append bytes nil)))) (wjs-call (wjs-get c (wjs-k "close")) c) nil)))))
(defun wst--bytes (s) (if (multibyte-string-p s) (encode-coding-string s 'utf-8) s))

;;; ── Watching ────────────────────────────────────────────────────────────

(defvar wst-watched nil "What observers of the page at work watch: [OBSERVER NODE LAST]...; an observer's data is [FUNCTION ROOT MARGINS THRESHOLDS].")
(defvar wst--soon nil "Non-nil: what is watched will be looked at in a moment.")
(defun wst-look-soon () (when (and wst-watched (not wst--soon)) (setq wst--soon t) (wdm-host :timer 0 (lambda (&rest _) (setq wst--soon nil) (wst-look)) nil)))
(defun wst--size (n)
  "[WIDTH HEIGHT X Y BORDER-WIDTH BORDER-HEIGHT] of the inside of N."
  (let ((b (and (wd-connected-p n) (wdm-host :rect n) (wd-boxes n))))
    (if (null b) [0 0 0 0 0 0] (vector (max 0 (- (wb-w b) (wl--ibw b))) (max 0 (- (wb-h b) (wl--ibh b))) (wb-pl b) (wb-pt b) (wb-w b) (wb-h b)))))
(defun wst--seen (n o)
  "(RATIO RECT SEEN BOUNDS) of N in what observer O looks at, each rect (X Y W H) in the window."
  (let* ((s (wdm-host :scrolled nil)) (size (wdm-host :size)) (at (lambda (m) (let ((r (wdm-host :rect m))) (and r (list (- (nth 0 r) (car s)) (- (nth 1 r) (cdr s)) (nth 2 r) (nth 3 r)))))) (r (and (wd-connected-p n) (funcall at n))) (root (aref o 1))
         (bounds (if root (or (funcall at root) '(0 0 0 0)) (list 0 0 (car size) (cdr size)))) (m (mapcar (lambda (i) (or (wc-used (nth i (aref o 2)) (nth (if (memq i '(0 2)) 3 2) bounds)) 0)) '(0 1 2 3)))
         (bounds (list (- (nth 0 bounds) (nth 3 m)) (- (nth 1 bounds) (nth 0 m)) (+ (nth 2 bounds) (nth 1 m) (nth 3 m)) (+ (nth 3 bounds) (nth 0 m) (nth 2 m)))) (x0 (nth 0 bounds)) (y0 (nth 1 bounds)) (x1 (+ x0 (nth 2 bounds))) (y1 (+ y0 (nth 3 bounds))))
    (if (null r) (list nil '(0 0 0 0) '(0 0 0 0) bounds)
      ;; what cuts N on the way cuts what is seen of it
      (let ((p (wd-parent n)))
        (while (and p (eq (wd-type p) 1) (not (eq p root)))
          (let ((b (wd-boxes p))) (when (and b (wd-style p) (not (memq (wd-tag p) '(html body))) (not (memq (wb-kind b) '(inline text))) (not (memq (wc-get (wd-style p) overflow-y) '(visible))))
                                    (let ((q (funcall at p))) (when q (setq x0 (max x0 (nth 0 q)) y0 (max y0 (nth 1 q)) x1 (min x1 (+ (nth 0 q) (nth 2 q))) y1 (min y1 (+ (nth 1 q) (nth 3 q))))))))
          (setq p (wd-parent p))))
      (let* ((a (max x0 (nth 0 r))) (b (max y0 (nth 1 r))) (c (min x1 (+ (nth 0 r) (nth 2 r)))) (d (min y1 (+ (nth 1 r) (nth 3 r)))) (in (and (>= c a) (>= d b))) (area (* 1.0 (nth 2 r) (nth 3 r))))
        (list (and in (if (> area 0) (min 1.0 (/ (* (- c a) (- d b)) area)) 1)) r (if in (list a b (- c a) (- d b)) '(0 0 0 0)) bounds)))))
(defun wst--rect (r)
  (cl-flet ((n (v) (wjs-integral (float v)))) (pcase-let ((`(,x ,y ,w ,h) r)) (wjs-object (wjs-k "x") (n x) (wjs-k "y") (n y) (wjs-k "left") (n x) (wjs-k "top") (n y) (wjs-k "width") (n w) (wjs-k "height") (n h) (wjs-k "right") (n (+ x w)) (wjs-k "bottom") (n (+ y h))))))
(defun wst-look ()
  "Tell observers what has changed of what they watch."
  (when wst-watched
    (wdm-host :flush)
    (let (news)
      (dolist (w (reverse wst-watched))
        (let* ((o (aref w 0)) (n (aref w 1)) (e nil))
          (if (eq (aref o 3) 'ResizeObserver)
              (let ((z (wst--size n)))
                (unless (and (aref w 2) (cl-every (lambda (i) (< (abs (- (aref z i) (aref (aref w 2) i))) 0.01)) '(0 1)))
                  (aset w 2 z)
                  (cl-flet ((box (a b k) (wjs-array (wjs-object (wjs-k "inlineSize") (wjs-integral (* k 1.0 a)) (wjs-k "blockSize") (wjs-integral (* k 1.0 b))))))
                    (setq e (wjs-object (wjs-k "target") n (wjs-k "contentRect") (wst--rect (list (aref z 2) (aref z 3) (aref z 0) (aref z 1))) (wjs-k "contentBoxSize") (box (aref z 0) (aref z 1) 1) (wjs-k "borderBoxSize") (box (aref z 4) (aref z 5) 1) (wjs-k "devicePixelContentBoxSize") (box (aref z 0) (aref z 1) wc-scale))))))
            (let* ((s (wst--seen n (aref o 4))) (ratio (car s)) (step (if ratio (1+ (cl-count-if (lambda (th) (and (> th 0) (>= ratio th))) (aref (aref o 4) 3))) 0)))
              (unless (eql step (aref w 2))
                (aset w 2 step)
                (setq e (wjs-object (wjs-k "target") n (wjs-k "isIntersecting") (wjs-bool (and ratio (or (= ratio 0) (seq-some (lambda (th) (>= ratio th)) (aref (aref o 4) 3))))) (wjs-k "intersectionRatio") (wjs-integral (float (or ratio 0))) (wjs-k "boundingClientRect") (wst--rect (nth 1 s)) (wjs-k "intersectionRect") (wst--rect (nth 2 s)) (wjs-k "rootBounds") (wst--rect (nth 3 s)) (wjs-k "time") (wdm--now))))))
          (when e (push e (cdr (or (assq o news) (car (push (list o) news))))))))
      (dolist (x (nreverse news)) (when (seq-some (lambda (w) (eq (aref w 0) (car x))) wst-watched) (wdm-call (aref (aref (car x) 4) 0) (car x) (wjs-list-array (nreverse (cdr x))) (car x)))))))

(defun wst--margins (s)
  (let* ((l (mapcar (lambda (p) (or (wc-length p) 0)) (wc-split (or s "")))) (l (or l '(0)))) (pcase l (`(,a) (list a a a a)) (`(,a ,b) (list a b a b)) (`(,a ,b ,c) (list a b c b)) (_ (seq-take l 4)))))
(defun wst--entry (type url from to sent size why)
  "What performance.getEntries says of URL, got between FROM and TO."
  (let ((o (wjs-make (if (equal type "navigation") 'PerformanceNavigationTiming 'PerformanceResourceTiming))))
    (cl-flet ((put (names v) (dolist (n names) (wjs--put-raw o (wjs-key n) v))))
      (put '("name") url) (put '("entryType") type) (put '("initiatorType") why) (put '("duration") (- to from)) (put '("transferSize") sent) (put '("encodedBodySize") (max 0 (- sent 300))) (put '("decodedBodySize") size) (put '("nextHopProtocol") "h2") (put '("responseStatus") 200) (put '("deliveryType" "renderBlockingStatus") "")
      (put '("startTime" "fetchStart" "domainLookupStart" "domainLookupEnd" "connectStart" "secureConnectionStart" "connectEnd" "requestStart") from) (put '("responseStart" "firstInterimResponseStart" "finalResponseHeadersStart" "responseEnd") to)
      (put '("workerStart" "redirectStart" "redirectEnd" "redirectCount") 0) (put '("serverTiming") (wjs-array))
      (when (equal type "navigation") (put '("type") "navigate") (put '("activationStart" "unloadEventStart" "unloadEventEnd") 0) (put '("domInteractive" "domContentLoadedEventStart" "domContentLoadedEventEnd" "domComplete" "loadEventStart" "loadEventEnd") to))
      (wjs--put-raw o (wjs-key "toJSON") (lambda (this &rest _) this)))
    o))
(defun wst-install ()
  (dolist (c '((PerformanceEntry) (PerformanceResourceTiming PerformanceEntry) (PerformanceNavigationTiming PerformanceResourceTiming))) (wjs-constructor (car c) 0 (cadr c) #'wdm--illegal))
  (dolist (n wst--names)
    (wjs-define-hidden-getter wjs--global (wjs-key n) (lambda (&rest _) (wst--get n)))
    (wjs-define-hidden-setter wjs--global (wjs-key n) (lambda (_ &optional v &rest _) (wjs--define-slot wjs--global (wjs-key n) (record 'wjs-slot v nil nil 6)) nil)))
  (wdm-props (wjs-prototype 'Response) ("body" (let ((r (aref this 4))) (if (plist-get r :opaque) :null (or (plist-get r :stream) (let ((s (wst-of-bytes (wst--bytes (or (plist-get r :body) ""))))) (aset this 4 (append r (list :stream s))) s))))))
  (wjs-defs (wjs-prototype 'Blob) ("stream" () (wst-of-bytes (wst--bytes (car (aref this 4))))) ("arrayBuffer" () (wjs-resolved (wjs-make 'ArrayBuffer (vconcat (wst--bytes (car (aref this 4))))))) ("bytes" () (wjs-resolved (wjs-typed-array 'Uint8Array (append (wst--bytes (car (aref this 4))) nil)))))
  (dolist (c '(IntersectionObserver ResizeObserver))
    (wjs-constructor c 1 nil (lambda (_ &optional f o &rest _)
                               (let ((get (lambda (k) (and (wjs-object-p o) (wdm-nil (wjs-get o (wjs-key k)))))))
                                 (wjs-make c (vector f (let ((r (funcall get "root"))) (and (recordp r) (wd-node-p r) (eq (wd-type r) 1) r)) (wst--margins (let ((m (funcall get "rootMargin"))) (and m (wjs-string m)))) (let ((th (funcall get "threshold"))) (cond ((null th) '(0)) ((numberp th) (list th)) (t (mapcar #'wjs-to-number (wjs-array-list th))))))))))
    (wjs-defs (wjs-prototype c)
      ("observe" (n) (when (and (recordp n) (wd-node-p n) (not (seq-some (lambda (w) (and (eq (aref w 0) this) (eq (aref w 1) n))) wst-watched))) (push (vector this n nil) wst-watched) (wst-look-soon)) nil)
      ("unobserve" (n) (setq wst-watched (seq-remove (lambda (w) (and (eq (aref w 0) this) (eq (aref w 1) n))) wst-watched)) nil)
      ("disconnect" () (setq wst-watched (seq-remove (lambda (w) (eq (aref w 0) this)) wst-watched)) nil) ("takeRecords" () (wjs-array))))
  (wdm-props (wjs-prototype 'IntersectionObserver) ("root" (or (aref (aref this 4) 1) :null)) ("rootMargin" "0px 0px 0px 0px") ("thresholds" (wjs-list-array (copy-sequence (aref (aref this 4) 3)))))
  (let ((perf (wjs-get wjs--global (wjs-k "performance"))))
    (cl-flet ((entries (&optional kind name)
                (wjs-list-array (delq nil (mapcar (lambda (r)
                                                    (pcase-let ((`(,type ,url ,from ,to ,sent ,size ,why) r))
                                                      (when (and (or (null kind) (equal kind type)) (or (null name) (equal name url)))
                                                        (wst--entry type url from to sent size why))))
                                                  (wdm-host :fetched))))))
      (wjs-defs perf ("getEntriesByType" (k) (entries (wjs-string k))) ("getEntriesByName" (n) (entries nil (wjs-string n))) ("getEntries" () (entries))))))

(add-hook 'wdm-install-hook #'wst-install)
(provide 'web-streams)
;;; web-streams.el ends here
