// eemacs::elisp — the engine: the Lisp thread, its host, and snapshots.
//
// Threads: the UI calls send/keys/eval/snapshot from any thread; everything
// that touches Lisp runs on the engine's Lisp thread. They meet in a queue
// (events and jobs) guarded by a mutex, a pipe whose read end is readable
// while the queue is non-empty (elispp polls it while timers run, so a key
// is never held for a poll tick), and the published snapshot.

#include <eemacs/elisp/engine.hpp>

#include <chrono>
#include <cstdlib>
#include <condition_variable>
#include <deque>
#include <fcntl.h>
#include <mutex>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <variant>

#include <elispp/elispp.hpp>

// elispp internals: the bridge is part of the engine's world
#include "core/value.hpp"
#include "editor/buffer.hpp"
#include "editor/textprop.hpp"
#include "gc/heap.hpp"
#include "host/frame.hpp"
#include "runtime/runtime.hpp"

#include "mirror.hpp"
#include <eemacs/core/display.hpp>

namespace el {
extern std::uint64_t timer_runs;   // host/process.cpp: timer functions run so far
}

namespace eemacs::elisp {

namespace {

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
#endif
constexpr char k_init_driver[] = {
#embed "../lisp/eemacs-init.el"
    , 0};
constexpr char k_frontend_driver[] = {
#embed "../lisp/eemacs-frontend.el"
    , 0};
constexpr char k_complete_driver[] = {
#embed "../lisp/eemacs-complete.el"
    , 0};
constexpr char k_code_driver[] = {
#embed "../lisp/eemacs-code.el"
    , 0};
constexpr char k_keys_driver[] = {
#embed "../lisp/eemacs-keys.el"
    , 0};
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

// Emacs's modifier bits on character events (lisp.h CHAR_*).
constexpr std::int64_t k_alt = 0x0400000, k_super = 0x0800000, k_hyper = 0x1000000, k_shift = 0x2000000,
                       k_ctrl = 0x4000000, k_meta = 0x8000000;

[[nodiscard]] std::vector<char32_t> decode_utf8(std::string_view s) {
    std::vector<char32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        char32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
        for (int k = 1; k < n && i + static_cast<std::size_t>(k) < s.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]) & 0x3F);
        out.push_back(cp);
        i += static_cast<std::size_t>(n);
    }
    return out;
}

[[nodiscard]] std::string lisp_string(std::string_view v) {
    std::string s = "\"";
    for (const char c : v) {
        if (c == '"' || c == '\\') s += '\\';
        s += c;
    }
    return s + "\"";
}

[[nodiscard]] std::string str(el::Value v) {
    return el::stringp(v) ? std::string(el::xstring(v)->sv()) : std::string();
}
[[nodiscard]] std::int64_t num(el::Value v, std::int64_t fallback = 0) {
    return el::fixnump(v) ? el::xfixnum(v) : fallback;
}
[[nodiscard]] el::Value nth(el::Value l, int n);
/// (KEY TYPE FILE DATA W H MAXW MAXH SCALE) from eemacs--image-of.
[[nodiscard]] eemacs::core::ImageSpec image_spec(el::Value im) {
    eemacs::core::ImageSpec s;
    s.key = static_cast<std::uint64_t>(num(nth(im, 0)));
    s.type = str(nth(im, 1));
    if (s.type == "nil") s.type.clear();
    s.file = str(nth(im, 2));
    if (const el::Value d = nth(im, 3); el::stringp(d)) s.data = std::make_shared<const std::string>(str(d));
    s.width = static_cast<int>(num(nth(im, 4)));
    s.height = static_cast<int>(num(nth(im, 5)));
    s.max_width = static_cast<int>(num(nth(im, 6)));
    s.max_height = static_cast<int>(num(nth(im, 7)));
    if (const el::Value k = nth(im, 8); el::floatp(k)) s.scale = static_cast<float>(el::xfloat(k));
    return s;
}
[[nodiscard]] el::Value nth(el::Value l, int n) {
    for (; n > 0 && el::consp(l); --n) l = el::XCDR(l);
    return el::consp(l) ? el::XCAR(l) : Qnil;
}
[[nodiscard]] std::size_t utf8_len(char lead) noexcept {
    const auto c = static_cast<unsigned char>(lead);
    return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
}
[[nodiscard]] std::int64_t utf8_chars(std::string_view s) noexcept {
    std::int64_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

/// The driver's records back into an InitResult (see eemacs-run-init).
void parse_init_records(std::string_view out, core::InitResult& r) {
    while (!out.empty()) {
        const auto nl = out.find('\n');
        const std::string_view line = out.substr(0, nl);
        out = nl == std::string_view::npos ? std::string_view{} : out.substr(nl + 1);
        const bool failure = !line.empty() && line.front() == '\x1e';
        const std::string_view rec = failure ? line.substr(1) : line;
        const auto a = rec.find('\x1f');
        if (a == std::string_view::npos) continue;
        if (failure) {
            r.error = core::InitError{std::stoi(std::string(rec.substr(0, a))), std::string(rec.substr(a + 1))};
            continue;
        }
        const auto b = rec.find('\x1f', a + 1);
        if (b == std::string_view::npos) continue;
        r.sets.insert_or_assign(std::string(rec.substr(0, a)),
                                core::InitSetting{std::string(rec.substr(b + 1)),
                                                  std::stoi(std::string(rec.substr(a + 1, b - a - 1)))});
    }
}

/// kill-emacs unwinds the Lisp thread with this (nothing catches it).
struct KillEmacs {};

} // namespace

// ── Impl ────────────────────────────────────────────────────────────────

struct Engine::Impl final : elispp::Host, elispp::BufferObserver {
    using Job = std::function<void()>;
    struct Item {
        std::variant<Key, Job> what;
        std::uint64_t          seq = 0;
    };

    EngineOptions opt;
    std::thread   thread;
    elispp::Runtime* rt = nullptr;   // the Lisp thread's, while it runs

    // ── shared state (guarded by m) ──
    mutable std::mutex              m;
    std::condition_variable         cv;       // queue / snapshot / startup changes
    std::deque<Item>                queue;
    std::uint64_t                   next_seq = 0;      // last seq handed out
    std::uint64_t                   idle_seq = 0;      // events consumed, as of the last idle publish
    bool                            idle = false;      // Lisp waits for input with nothing queued
    std::uint64_t                   timer_runs_seen = 0;   // el::timer_runs at the last check
    std::shared_ptr<const Snapshot> snap = std::make_shared<Snapshot>();
    enum class State : std::uint8_t { starting, running, failed, dead } state = State::starting;
    std::function<void()>           on_publish;
    std::string                     last_state_error;   // the frame state's last failure, reported once
    int                             pipe_r = -1, pipe_w = -1;

    // ── Lisp-thread state ──
    std::unordered_map<el::BufferObj*, Mirror> mirrors;
    std::uint64_t                              popped = 0;     // seq of the last event read
    bool                                       dirty = true;
    std::string                                echo;
    std::vector<std::string>*                  init_messages = nullptr;

    explicit Impl(EngineOptions o) : opt(std::move(o)), on_publish(opt.on_publish) {
        int fds[2];
        if (::pipe(fds) == 0) {
            pipe_r = fds[0];
            pipe_w = fds[1];
            ::fcntl(pipe_r, F_SETFL, ::fcntl(pipe_r, F_GETFL) | O_NONBLOCK);
            ::fcntl(pipe_r, F_SETFD, FD_CLOEXEC);
            ::fcntl(pipe_w, F_SETFD, FD_CLOEXEC);
        }
    }
    ~Impl() override {
        if (pipe_r >= 0) ::close(pipe_r);
        if (pipe_w >= 0) ::close(pipe_w);
    }

    // ── the queue ──
    // The pipe is readable exactly while the queue is non-empty: a byte is
    // written when it becomes non-empty and drained when it becomes empty,
    // both under the lock (unlocked, a pop could beat the write and leave a
    // byte behind for good: "input pending" forever, and Lisp's idle loop
    // would never read process output again).
    std::uint64_t push(std::variant<Key, Job> what) {
        std::uint64_t seq;
        {
            std::lock_guard lk(m);
            seq = ++next_seq;
            const bool was_empty = queue.empty();
            queue.push_back({std::move(what), seq});
            idle = false;
            el::gc_abort_idle.store(true, std::memory_order_relaxed);   // a key never waits for the collector
            if (was_empty && pipe_w >= 0) {
                const char b = 1;
                [[maybe_unused]] const auto n = ::write(pipe_w, &b, 1);
            }
        }
        cv.notify_all();
        return seq;
    }
    /// Called with `m` held, after a pop.
    void drain_if_empty() {
        if (!queue.empty() || pipe_r < 0) return;
        char buf[64];
        while (::read(pipe_r, buf, sizeof buf) > 0) {}
    }

    /// Run `f` on the Lisp thread and wait for it (or for the engine to die).
    template <class F> auto on_lisp(F&& f) -> decltype(f()) {
        using R = decltype(f());
        auto done = std::make_shared<bool>(false);
        std::optional<std::conditional_t<std::is_void_v<R>, bool, R>> result;
        push(Job([&, done] {
            struct Finish {
                Impl* self;
                std::shared_ptr<bool> done;
                ~Finish() {
                    // unwinding (kill-emacs): the engine's death wakes the
                    // waiter, after the snapshot says so
                    if (std::uncaught_exceptions() > 0) return;
                    { std::lock_guard lk(self->m); *done = true; }
                    self->cv.notify_all();
                }
            } finish{this, done};
            if constexpr (std::is_void_v<R>) { f(); result = true; }
            else result = f();
        }));
        std::unique_lock lk(m);
        cv.wait(lk, [&] { return *done || state == State::dead || state == State::failed; });
        if constexpr (!std::is_void_v<R>) return result ? std::move(*result) : R{};
    }

    [[nodiscard]] bool dead() const {
        std::lock_guard lk(m);
        return state == State::dead || state == State::failed;
    }

    // ── Host ──
    void message(std::string_view text) override {
        echo.assign(text);
        if (init_messages && !text.empty()) init_messages->emplace_back(text);
        dirty = true;
    }
    void clear_message() override {
        if (!echo.empty()) dirty = true;
        echo.clear();
    }
    bool print(std::string_view text) override {
        echo.append(text);   // standard-output t is the echo area, interactively
        dirty = true;
        return true;
    }
    void redisplay(bool) override { publish(false); }
    /// load-theme, set-face-attribute, a background-mode flip: hundreds of
    /// calls in one command, so only note it; publish re-reads the faces.
    void face_changed(el::Value, el::Value) override { faces_dirty = true; dirty = true; }

    bool                                 faces_dirty = true;
    std::uint64_t                        face_tick = 0;
    std::shared_ptr<const core::FaceSet> faces = std::make_shared<core::FaceSet>();

    /// (THEME STOCK ((FACE FG BG) ...)) from eemacs--face-state.
    std::shared_ptr<const core::FaceSet> read_faces() {
        const el::Value st = el::funcall_lisp(el::intern("eemacs--face-state"), {});
        el::GcRoot keep(st);
        auto fs = std::make_shared<core::FaceSet>();
        fs->tick = ++face_tick;
        if (const el::Value th = nth(st, 0); el::symbolp(th) && !el::nilp(th)) fs->theme = str(el::xsymbol(th)->name);
        fs->stock = !el::nilp(nth(st, 1));
        for (el::Value l = nth(st, 2); el::consp(l); l = el::XCDR(l)) {
            const el::Value r = el::XCAR(l);
            if (!el::consp(r)) continue;
            core::FaceColor c{.face = str(el::xsymbol(nth(r, 0))->name)};
            if (const el::Value fg = nth(r, 1); el::fixnump(fg)) c.fg = static_cast<std::uint32_t>(el::xfixnum(fg)), c.has_fg = true;
            if (const el::Value bg = nth(r, 2); el::fixnump(bg)) c.bg = static_cast<std::uint32_t>(el::xfixnum(bg)), c.has_bg = true;
            fs->faces.push_back(std::move(c));
        }
        return fs;
    }
    bool input_pending() override {
        std::lock_guard lk(m);
        return !queue.empty();
    }
    int input_fd() override { return pipe_r; }
    void kill_emacs(int) override { throw KillEmacs{}; }

    // ── images: the frontend measures, Lisp's image-size answers ──
    std::mutex                       image_m;
    core::EngineLink::ImageMeasure   image_measure;
    float                            cell_w = 8, cell_h = 16;
    bool text_frames_show_images() override {
        std::lock_guard lk(image_m);
        return static_cast<bool>(image_measure);
    }
    el::Value image_query(el::Value op, el::Value spec, el::Value frame, el::Value arg) override {
        const std::string_view o = el::symbolp(op) ? el::symbol_name(op) : "";
        if (o == "cache-size") return el::make_fixnum(0);
        if (o != "size") return Qnil;   // mask-p, metadata, flush...: nothing to say
        (void)frame;
        core::EngineLink::ImageMeasure measure;
        float cw, ch;
        {
            std::lock_guard lk(image_m);
            measure = image_measure;
            cw = cell_w, ch = cell_h;
        }
        if (!measure) return Qnil;
        const el::Value im = el::funcall_lisp(el::intern("eemacs--image-of"), {spec});
        if (!el::consp(im)) return Qnil;
        const auto spec_ = image_spec(im);
        const auto nat = measure(spec_);
        if (!nat) el::xsignal1(el::intern("error"), el::make_string_auto("Invalid image"));
        const auto [w, h] = core::image_display_size(spec_, nat->first, nat->second);
        if (!el::nilp(arg))   // pixels
            return el::cons(el::make_fixnum(static_cast<std::int64_t>(w)), el::make_fixnum(static_cast<std::int64_t>(h)));
        return el::cons(el::make_float(w / cw), el::make_float(h / ch));
    }

    std::optional<el::Value> read_event(double timeout_s) override {
        using clock = std::chrono::steady_clock;
        const auto deadline = clock::now() + std::chrono::duration<double>(timeout_s < 0 ? 1e9 : timeout_s);
        run_deferred();
        for (;;) {
            Item item;
            {
                std::unique_lock lk(m);
                if (queue.empty()) {
                    lk.unlock();
                    // a timer ran (which-key's popup, eldoc, show-paren): it may
                    // have changed what the frame shows
                    if (el::timer_runs != timer_runs_seen) { timer_runs_seen = el::timer_runs; dirty = true; }
                    publish(true);   // Emacs redisplays before it waits for input
                    // The frame is out: now is when a collection costs nothing
                    // the user sees. Only between commands, never mid-command.
                    // Clear the abort flag before looking at the queue: a key
                    // pushed after this point aborts the collection.
                    if (between_commands() && el::gc_wanted()) {
                        el::gc_abort_idle.store(false, std::memory_order_relaxed);
                        if (input_pending()) ++el::gc_idle_aborts;   // the key won before it began: stepped aside
                        else el::gc_idle_point();
                    }
                    lk.lock();
                    if (queue.empty() && between_commands()) {
                        idle_seq = popped;
                        idle = true;
                        cv.notify_all();
                    }
                    if (!cv.wait_until(lk, deadline, [&] { return !queue.empty(); })) return std::nullopt;
                }
                item = std::move(queue.front());
                queue.pop_front();
                drain_if_empty();
                idle = false;
            }
            dirty = true;
            // before it runs, never after: a job that asks a question reads
            // later events itself, and must not wind the count back past them
            popped = item.seq;
            if (auto* job = std::get_if<Job>(&item.what)) {
                const KeepThisCommand keep;
                (*job)();
                continue;   // a job isn't input: keep waiting
            }
            return to_lisp(std::get<Key>(item.what));
        }
    }

    /// A job isn't a command: one that asked a question leaves the answer's
    /// `exit-minibuffer' in this-command, and Lisp would look busy for good.
    struct KeepThisCommand {
        el::Value  was = el::find_symbol_value(el::intern("this-command"));
        el::GcRoot root{was};
        KeepThisCommand() = default;
        KeepThisCommand(const KeepThisCommand&) = delete;
        KeepThisCommand& operator=(const KeepThisCommand&) = delete;
        ~KeepThisCommand() { el::set_internal(el::intern("this-command"), was == el::Qunbound ? Qnil : was); }
    };

    /// What a click asked for while a prompt was open: leaving the prompt
    /// throws past the click, so Lisp queues the rest (`eemacs--leave-prompt')
    /// and it runs here, back in the command loop.
    void run_deferred() {
        const el::Value v = el::find_symbol_value(el::intern("eemacs--deferred"));
        if (!el::consp(v)) return;
        const KeepThisCommand keep;
        guarded([] { el::funcall_lisp(el::intern("eemacs--run-deferred"), {}); });
        dirty = true;
    }

    /// Run `f`; an error goes to the echo area and eemacs's error log.
    template <class F> void guarded(F&& f) {
        try {
            f();
        } catch (const el::LispSignal& e) {
            const el::Value err = el::cons(e.sym, e.data);
            const el::GcRoot root(err);
            el::funcall_lisp(el::intern("eemacs--report-error"), {err});
        }
    }

    /// The command loop waits for a command (not a command waiting inside,
    /// for a server's reply or a timeout): the command loop clears
    /// this-command before it reads the next key; a command sets it.
    [[nodiscard]] static bool between_commands() {
        const el::Value v = el::find_symbol_value(el::intern("this-command"));
        return el::nilp(v) || v == el::Qunbound;
    }

    [[nodiscard]] static el::Value to_lisp(const Key& k) {
        if (!k.name.empty()) {
            std::string sym;
            if (k.alt) sym += "A-";
            if (k.ctrl) sym += "C-";
            if (k.hyper) sym += "H-";
            if (k.meta) sym += "M-";
            if (k.shift) sym += "S-";
            if (k.super) sym += "s-";
            return el::intern(sym + k.name);
        }
        std::int64_t c = k.ch;
        std::int64_t bits = 0;
        if (k.shift && c >= 'a' && c <= 'z') c -= 'a' - 'A';   // Shift+k is K (and C-S-k below)
        if (k.ctrl) {
            if (c >= 'a' && c <= 'z') c -= 'a' - 1;
            else if (c >= '@' && c <= '_') { if (c >= 'A' && c <= 'Z') bits |= k_shift; c -= '@'; }
            else if (c == ' ') bits |= k_ctrl;   // C-SPC, as a window-system Emacs reads it (global-map binds C-@ too)
            else bits |= k_ctrl;   // C-? too: `undo-redo', not DEL
        }
        if (k.meta) bits |= k_meta;
        if (k.super) bits |= k_super;
        if (k.hyper) bits |= k_hyper;
        if (k.alt) bits |= k_alt;
        return el::make_fixnum(c | bits);
    }

    // ── BufferObserver ──
    void on_change(const elispp::BufferChange& c) override {
        const auto it = mirrors.find(c.buffer);
        if (it == mirrors.end()) return;
        std::string inserted;
        const auto& text = c.buffer->text;
        const auto from = static_cast<std::size_t>(c.start - 1);
        const auto n = static_cast<std::size_t>(c.new_end - c.start);
        if (from + n <= text.size()) append_utf8(inserted, text.data() + from, n);
        it->second.change(c.start, c.old_end, inserted);
        dirty = true;
    }
    void on_buffer_killed(el::BufferObj* b) override {
        mirrors.erase(b);
        dirty = true;
    }

    Mirror& mirror_of(el::Value buffer) {
        auto* b = el::native_of<el::BufferObj>(buffer);
        if (const auto it = mirrors.find(b); it != mirrors.end()) return it->second;
        std::string utf8;
        append_utf8(utf8, b->text.data(), b->text.size());
        const std::string file = str(el::funcall_lisp(el::intern("buffer-file-name"), {buffer}));
        const std::string name = str(el::funcall_lisp(el::intern("buffer-name"), {buffer}));
        auto [it, _] = mirrors.try_emplace(b, utf8, core::lang_for(file.empty() ? name : file));
        rt->watch_buffer(buffer);
        return it->second;
    }

    // ── snapshots ──
    int visible_lines = 80;   // the frame's height in lines (resize)
    struct DisplayCache {
        std::vector<core::DisplayEdit>          edits;
        core::Document                          doc;
        std::shared_ptr<const core::DisplayMap> map;
    };
    std::unordered_map<int, DisplayCache> display_cache;   // by window id
    std::shared_ptr<const core::Snapshot::CustomPage> custom_page;   // last page Lisp sent

    /// What a face draws as. Font-lock's faces (and treesit's, which are
    /// the same) map onto core's syntax classes; other faces are plain text
    /// until buffers draw arbitrary faces.
    std::unordered_map<const void*, core::Syntax> face_syntax;
    [[nodiscard]] core::Syntax syntax_of_symbol(el::Value face) {
        const void* key = el::xsymbol(face);
        if (const auto it = face_syntax.find(key); it != face_syntax.end()) return it->second;
        const std::string_view n = el::symbol_name(face);
        using S = core::Syntax;
        auto has = [&](std::string_view x) { return n.find(x) != std::string_view::npos; };
        S s = S::text;
        if (n.starts_with("font-lock-")) {
            if (has("keyword") || has("warning") || has("negation")) s = S::keyword;
            else if (has("type")) s = S::type;
            else if (has("function")) s = S::function;
            else if (has("number")) s = S::number;
            else if (has("comment") || has("doc")) s = S::comment;
            else if (has("string") || has("regexp")) s = S::string;
            else if (has("constant") || has("escape")) s = S::constant;
            else if (has("builtin")) s = S::builtin;
            else if (has("preprocessor")) s = S::preproc;
            else if (has("variable") || has("property")) s = S::property;
            else if (has("operator")) s = S::op;
            else if (has("punctuation") || has("bracket") || has("delimiter")) s = S::punct;
        } else if (n.starts_with("outline-") || n.starts_with("org-level-") || has("header") || has("heading")) {
            s = S::heading;
        }
        face_syntax.emplace(key, s);
        return s;
    }
    /// A `face' property value (a face, a list of faces, an anonymous face).
    [[nodiscard]] core::Syntax syntax_of(el::Value face) {
        if (el::nilp(face)) return core::Syntax::text;
        if (el::symbolp(face)) return syntax_of_symbol(face);
        for (el::Value l = face; el::consp(l); l = el::XCDR(l)) {
            const el::Value f = el::XCAR(l);
            if (el::symbolp(f) && !el::nilp(f) && el::symbol_name(f)[0] != ':')
                if (const auto s = syntax_of_symbol(f); s != core::Syntax::text) return s;
            if (el::symbolp(f) && el::symbol_name(f).starts_with(":")) l = el::consp(el::XCDR(l)) ? el::XCDR(l) : l;   // skip a plist value
        }
        return core::Syntax::text;
    }

    /// Lines [first, first + n) of `mi` take their runs from buffer `b`'s
    /// face properties. Unchanged lines cost a compare (Document::with_syntax).
    // Face values that aren't font-lock's (magit, org, dired, propertize ...)
    // draw with Lisp's realized attributes: each distinct style gets an id
    // (SyntaxSpan::face) into FaceSet::styles. Values are cached by identity
    // (rooted, so an address is never reused under the cache); styles are
    // shared by value. A face change resets the table.
    std::vector<core::FaceStyle>                    styles{1};   // [0]: no style
    std::unordered_map<std::uint64_t, std::uint16_t> style_of_value;
    el::Value                                       style_keys = Qnil;   // roots the cached values
    bool                                            style_keys_rooted = false;
    bool                                            styles_grew = false;
    void reset_styles() {
        styles.assign(1, core::FaceStyle{});
        style_of_value.clear();
        style_keys = Qnil;
        styles_grew = true;
    }
    [[nodiscard]] std::uint16_t style_id(el::Value face, bool font_lock_too = false) {
        if (el::nilp(face)) return 0;
        if (!font_lock_too && el::symbolp(face) && el::symbol_name(face).starts_with("font-lock-")) return 0;   // the theme's syntax colours
        // a separate cache key for the forced lookups
        const std::uint64_t key = face.bits ^ (font_lock_too ? 0x8000000000000000ULL : 0);
        if (const auto it = style_of_value.find(key); it != style_of_value.end()) return it->second;
        if (!style_keys_rooted) { el::staticpro(&style_keys); style_keys_rooted = true; }
        if (style_of_value.size() > 50000) { style_of_value.clear(); style_keys = Qnil; }
        core::FaceStyle fs;
        try {
            static const el::Value fn = el::intern("eemacs--face-style");
            const el::Value r = el::funcall_lisp(fn, {face});
            if (const el::Value v = nth(r, 0); el::fixnump(v)) fs.fg = static_cast<std::uint32_t>(el::xfixnum(v)), fs.has_fg = true;
            if (const el::Value v = nth(r, 1); el::fixnump(v)) fs.bg = static_cast<std::uint32_t>(el::xfixnum(v)), fs.has_bg = true;
            fs.bold = !el::nilp(nth(r, 2));
            fs.italic = !el::nilp(nth(r, 3));
            fs.underline = !el::nilp(nth(r, 4));
            fs.strike = !el::nilp(nth(r, 5));
        } catch (const el::LispSignal&) {
        }
        std::uint16_t id = 0;
        if (!(fs == core::FaceStyle{})) {
            const auto same = std::find(styles.begin() + 1, styles.end(), fs);
            if (same != styles.end()) id = static_cast<std::uint16_t>(same - styles.begin());
            else if (styles.size() < 0xFFFF) {
                id = static_cast<std::uint16_t>(styles.size());
                styles.push_back(fs);
                styles_grew = true;
            }
        }
        style_of_value.emplace(key, id);
        style_keys = el::cons(face, style_keys);
        return id;
    }

    /// A string from format-mode-line: its text and face runs.
    [[nodiscard]] std::optional<core::FormatLine> format_line(el::Value v) {
        if (el::symbolp(v) && !el::nilp(v)) return core::FormatLine{.none = true};
        if (!el::stringp(v)) return std::nullopt;
        static const el::Value q_face = el::intern("face");
        core::FormatLine fl{.text = str(v)};
        for (auto& c : fl.text) if (c == '\n' || c == '\t') c = ' ';
        // char offsets -> byte offsets of the UTF-8 text
        std::vector<std::uint32_t> byte_at{0};
        for (std::size_t b = 0; b < fl.text.size();) {
            b += utf8_len(fl.text[b]);
            byte_at.push_back(static_cast<std::uint32_t>(std::min(b, fl.text.size())));
        }
        const auto at = [&](std::int64_t ch) { return byte_at[static_cast<std::size_t>(std::clamp<std::int64_t>(ch, 0, std::int64_t(byte_at.size()) - 1))]; };
        for (el::Value l = el::xstring(v)->plist; el::consp(l);) {
            const el::Value a = nth(l, 0), b = nth(l, 1), plist = nth(l, 2);
            for (int k = 0; k < 3 && el::consp(l); ++k) l = el::XCDR(l);
            if (!el::fixnump(a) || !el::fixnump(b)) continue;
            const std::uint16_t id = style_id(el::textget(plist, q_face), true);
            if (id) fl.runs.push_back({at(el::xfixnum(a)), at(el::xfixnum(b)), core::Syntax::text, id});
            static const el::Value q_lmap = el::intern("local-map"), q_kmap = el::intern("keymap"),
                                   q_help = el::intern("help-echo");
            if (!el::nilp(el::textget(plist, q_lmap)) || !el::nilp(el::textget(plist, q_kmap))) {
                const el::Value h = el::textget(plist, q_help);
                fl.clicks.push_back({at(el::xfixnum(a)), at(el::xfixnum(b)), static_cast<int>(el::xfixnum(a)),
                                     el::stringp(h) ? str(h) : std::string()});
            }
        }
        return fl;
    }

    void sync_faces(el::BufferObj* b, Mirror& mi, int first, int n) {
        static const el::Value q_face = el::intern("face");
        const int last = std::min(mi.doc.line_count(), first + n);
        if (first >= last) return;
        const auto& runs = b->props.runs;
        std::vector<std::vector<core::SyntaxSpan>> spans(static_cast<std::size_t>(last - first));
        for (int l = first; l < last; ++l) {
            if (runs.empty()) break;
            const std::int64_t ls = mi.index.start_of(l);                 // 0-based char offset
            const std::string_view text = mi.doc.line(l);
            const std::int64_t le = ls + utf8_chars(text);
            auto& out = spans[static_cast<std::size_t>(l - first)];
            auto it = std::upper_bound(runs.begin(), runs.end(), ls, [](std::int64_t p, const el::PropRun& r) { return p < r.end; });
            // walk runs over the line, converting char columns to bytes
            std::size_t byte = 0;
            std::int64_t col = ls;
            for (; it != runs.end() && it->start < le; ++it) {
                const el::Value fv = el::textget(it->plist, q_face);
                const core::Syntax sy = syntax_of(fv);
                const std::uint16_t fid = style_id(fv);
                const std::int64_t a = std::max(it->start, ls), z = std::min(it->end, le);
                while (col < a && byte < text.size()) { byte += utf8_len(text[byte]); ++col; }
                const std::size_t ba = byte;
                while (col < z && byte < text.size()) { byte += utf8_len(text[byte]); ++col; }
                if ((sy == core::Syntax::text && fid == 0) || byte == ba) continue;
                if (!out.empty() && out.back().syntax == sy && out.back().face == fid && out.back().end == ba)
                    out.back().end = static_cast<std::uint32_t>(byte);
                else out.push_back({static_cast<std::uint32_t>(ba), static_cast<std::uint32_t>(byte), sy, fid});
            }
        }
        mi.doc = mi.doc.with_syntax(first, std::move(spans));
    }

    static Layout layout_of(el::Value l) {
        Layout out;
        const std::string_view kind = el::symbolp(nth(l, 0)) ? el::symbol_name(nth(l, 0)) : "window";
        if (kind == "window") {
            out.window = static_cast<int>(num(nth(l, 1)));
            out.cols = static_cast<int>(num(nth(l, 2)));
            out.lines = static_cast<int>(num(nth(l, 3)));
            return out;
        }
        out.kind = kind == "stacked" ? Layout::Kind::stacked : Layout::Kind::side_by_side;
        el::Value k = el::consp(l) ? el::XCDR(l) : Qnil;
        if (el::consp(k) && el::consp(el::XCAR(k)) && !el::symbolp(el::XCAR(el::XCAR(k)))) {   // (COLS . LINES)
            out.cols = static_cast<int>(num(el::XCAR(el::XCAR(k))));
            out.lines = static_cast<int>(num(el::XCDR(el::XCAR(k))));
            k = el::XCDR(k);
        }
        for (; el::consp(k); k = el::XCDR(k))
            out.kids.push_back(layout_of(el::XCAR(k)));
        return out;
    }

    void publish(bool at_idle) {
        if (!dirty) return;
        dirty = false;
        auto s = std::make_shared<Snapshot>();
        s->seq = popped;
        s->echo = echo;
        try {
            el::Value st = el::funcall_lisp(el::intern("eemacs--frame-state"), {});
            el::GcRoot keep(st);
            s->selected = static_cast<int>(num(nth(st, 0)));
            s->layout = layout_of(nth(st, 1));
            // Buffers are coloured by Lisp, as in Emacs (font-lock off: no
            // colours): mirrors stop lexing, and each window's visible lines
            // take their runs from the buffer's `face' properties (fontified
            // just now). A face change first resets the style table.
            if (faces_dirty) reset_styles();
            for (el::Value b = nth(st, 3); el::consp(b); b = el::XCDR(b)) {
                const el::Value r = el::XCAR(b);
                Mirror& mi = mirror_of(nth(r, 0));
                if (!mi.doc.external_syntax()) mi.doc = mi.doc.with_external_syntax();
                mi.font_lock = true;
            }
            for (el::Value w = nth(st, 2); el::consp(w); w = el::XCDR(w)) {
                const el::Value r = el::XCAR(w);
                auto* bo = el::native_of<el::BufferObj>(nth(r, 1));
                Mirror& mi = mirror_of(nth(r, 1));
                if (mi.font_lock) {
                    // the lines the window shows: folded / collapsed text (org,
                    // magit sections) takes no rows, so the shown lines reach
                    // further down the buffer; sync each shown stretch
                    std::vector<std::pair<int, int>> hidden;   // [a, b] buffer lines
                    for (el::Value d = nth(r, 6); el::consp(d); d = el::XCDR(d)) {
                        const el::Value dv = el::XCAR(d);
                        const auto a = mi.pos(num(nth(dv, 0), 1)), z = mi.pos(num(nth(dv, 1), 1));
                        if (z.line > a.line) {
                            if (a.col == 0 && z.col == 0 && str(nth(dv, 2)).empty()) hidden.emplace_back(a.line, z.line - 1);
                            else hidden.emplace_back(a.line + 1, z.line);
                        }
                    }
                    std::sort(hidden.begin(), hidden.end());
                    int line = mi.pos(num(nth(r, 3), 1)).line, todo = visible_lines + 4;
                    for (const auto& [ha, hb] : hidden) {
                        if (todo <= 0) break;
                        if (hb < line) continue;
                        const int n = std::min(todo, std::max(0, ha - line));
                        if (n > 0) sync_faces(bo, mi, line, n);
                        todo -= n;
                        line = std::max(line, hb + 1);
                    }
                    if (todo > 0) sync_faces(bo, mi, line, todo);
                }
            }
            for (el::Value b = nth(st, 3); el::consp(b); b = el::XCDR(b)) {
                const el::Value r = el::XCAR(b);
                const el::Value buf = nth(r, 0);
                Mirror& mi = mirror_of(buf);
                BufferView bv{.id = el::native_of<el::BufferObj>(buf)->serial,
                              .name = str(nth(r, 1)),
                              .file = str(nth(r, 2)),
                              .modified = !el::nilp(nth(r, 3)),
                              .read_only = !el::nilp(nth(r, 4)),
                              .mode = str(nth(r, 5)),
                              .doc = mi.doc,
                              .lsp = !el::nilp(nth(r, 7))};
                bv.special = !el::nilp(nth(r, 10));
                bv.no_trailing = !el::nilp(nth(r, 11));
                if (el::symbolp(nth(r, 12)) && !el::nilp(nth(r, 12))) {
                    const std::string_view c = el::symbol_name(nth(r, 12));
                    using C = BufferView::Cursor;
                    bv.cursor = c == "none" ? C::none : c == "bar" ? C::bar : c == "underline" ? C::underline : C::block;
                }
                if (el::symbolp(nth(r, 9)) && !el::nilp(nth(r, 9))) {
                    const std::string_view n = el::symbol_name(nth(r, 9));
                    using N = BufferView::Numbers;
                    bv.numbers = n == "off" ? N::off : n == "relative" ? N::relative : N::absolute;
                }
                for (el::Value d = nth(r, 6); el::consp(d); d = el::XCDR(d)) {
                    const el::Value dv = el::XCAR(d);
                    const std::string_view sev = el::symbolp(nth(dv, 2)) ? el::symbol_name(nth(dv, 2)) : "";
                    using S = core::DiagnosticView::Severity;
                    bv.diagnostics.push_back({mi.pos(num(nth(dv, 0), 1)), mi.pos(num(nth(dv, 1), 1)),
                                              sev == "error" ? S::error : sev == "warning" ? S::warning : S::note,
                                              str(nth(dv, 3))});
                }
                s->buffers.push_back(std::move(bv));
            }
            for (el::Value w = nth(st, 2); el::consp(w); w = el::XCDR(w)) {
                const el::Value r = el::XCAR(w);
                const el::Value buf = nth(r, 1);
                const Mirror& mi = mirror_of(buf);
                WindowView v{.id = static_cast<int>(num(nth(r, 0))),
                             .buffer = el::native_of<el::BufferObj>(buf)->serial,
                             .point = mi.pos(num(nth(r, 2), 1)),
                             .start_line = mi.pos(num(nth(r, 3), 1)).line};
                if (el::fixnump(nth(r, 4))) v.mark = mi.pos(num(nth(r, 4)));
                for (el::Value o = nth(r, 5); el::consp(o); o = el::XCDR(o)) {
                    const el::Value ov = el::XCAR(o);
                    const std::string_view k = el::symbolp(nth(ov, 2)) ? el::symbol_name(nth(ov, 2)) : "";
                    using K = core::OverlayKind;
                    const K kind = k == "current_match" ? K::current_match : k == "paren" ? K::paren
                                 : k == "error" ? K::error : k == "warning" ? K::warning
                                 : k == "note" ? K::note : k == "cursor" ? K::cursor : k == "region" ? K::region
                                 : K::search;
                    const auto a = mi.pos(num(nth(ov, 0), 1)), z = mi.pos(num(nth(ov, 1), 1));
                    v.overlays.push_back({a.line, a.col, z.line, z.col, kind});
                }
                if (el::consp(nth(r, 6))) {
                    std::vector<core::DisplayEdit> edits;
                    for (el::Value d = nth(r, 6); el::consp(d); d = el::XCDR(d)) {
                        const el::Value dv = el::XCAR(d);
                        if (const el::Value mk = nth(dv, 4); el::consp(mk)) {   // a margin / fringe mark
                            const auto beg = mi.pos(num(nth(dv, 0), 1));
                            const el::Value side = nth(mk, 0), kind = nth(mk, 1), pay = nth(mk, 2);
                            v.marks.push_back({.line = beg.line,
                                               .right = el::symbolp(side) && el::symbol_name(side) == "right",
                                               .fringe = el::symbolp(kind) && el::symbol_name(kind) == "fringe",
                                               .text = el::stringp(pay) ? str(pay)
                                                       : el::symbolp(pay) && !el::nilp(pay) ? std::string(el::symbol_name(pay)) : "",
                                               .face = style_id(nth(mk, 3), true)});
                            if (num(nth(dv, 1), 1) > num(nth(dv, 0), 1))   // the text it's on isn't shown
                                edits.push_back({.beg = beg, .end = mi.pos(num(nth(dv, 1), 1)), .text = ""});
                            continue;
                        }
                        core::DisplayEdit de{.beg = mi.pos(num(nth(dv, 0), 1)), .end = mi.pos(num(nth(dv, 1), 1)),
                                             .text = str(nth(dv, 2)), .face = style_id(nth(dv, 3))};
                        if (const el::Value im = nth(dv, 5); el::consp(im)) {   // an image
                            v.images.push_back(image_spec(im));
                            de.image = static_cast<int>(v.images.size());
                        }
                        edits.push_back(std::move(de));
                    }
                    // the same edits over the same text: the same map (rows stay cached)
                    auto& prev = display_cache[v.id];
                    if (prev.map && prev.edits == edits && prev.doc.same(mi.doc)) v.display = prev.map;
                    else prev = {edits, mi.doc, v.display = core::DisplayMap::build(edits, mi.doc)};
                } else {
                    display_cache.erase(v.id);
                }
                if (const el::Value fl = nth(r, 7); el::consp(fl)) {
                    v.mode_line = format_line(nth(fl, 0));
                    v.header_line = format_line(nth(fl, 1));
                    v.tab_line = format_line(nth(fl, 2));
                }
                v.scrolled = static_cast<int>(num(nth(r, 10)));
                if (const el::Value mg = nth(r, 9); el::consp(mg)) {   // (LEFT . RIGHT) columns
                    v.left_margin = static_cast<int>(std::max<std::int64_t>(0, num(el::XCAR(mg))));
                    v.right_margin = static_cast<int>(std::max<std::int64_t>(0, num(el::XCDR(mg))));
                }
                for (el::Value h = nth(r, 8); el::consp(h); h = el::XCDR(h)) {
                    const el::Value hv = el::XCAR(h);
                    const el::Value mf = nth(hv, 2);
                    core::WindowView::HoverRegion hr{.beg = mi.pos(num(nth(hv, 0), 1)), .end = mi.pos(num(nth(hv, 1), 1)),
                                                    .highlight = !el::nilp(mf), .help = str(nth(hv, 3))};
                    static const el::Value q_highlight = el::intern("highlight");
                    if (!el::nilp(mf) && !(mf == q_highlight)) hr.face = style_id(mf, true);   // highlight: the theme's wash
                    v.hover.push_back(std::move(hr));
                }
                s->windows.push_back(std::move(v));
            }
            if (const el::Value mb = nth(st, 4); el::consp(mb)) {
                MinibufferView v{.prompt = str(nth(mb, 0)), .input = str(nth(mb, 1)),
                                 .cursor = static_cast<int>(num(nth(mb, 2)))};
                if (const el::Value ls = nth(mb, 4); el::consp(ls)) {   // another completion UI's lines
                    for (el::Value l = nth(ls, 0); el::consp(l); l = el::XCDR(l))
                        if (auto fl = format_line(el::XCAR(l))) v.lines.push_back(std::move(*fl));
                    v.cursor_line = static_cast<int>(num(nth(ls, 1)));
                    v.cursor_col = static_cast<int>(num(nth(ls, 2)));
                }
                if (const el::Value si = nth(mb, 5); el::fixnump(si)) v.shown_in = static_cast<int>(el::xfixnum(si));
                else if (!el::nilp(si)) v.shown_in = -1;
                if (const el::Value c = nth(mb, 3); el::consp(c)) {
                    v.completing = true;
                    v.total = static_cast<int>(num(nth(c, 0)));
                    v.selected = static_cast<int>(num(nth(c, 1), -1));
                    v.offset = static_cast<int>(num(nth(c, 2)));
                    v.category = str(nth(c, 3));
                    for (el::Value r = nth(c, 4); el::consp(r); r = el::XCDR(r)) {
                        const el::Value row = el::XCAR(r);
                        core::CandidateView cv{.text = str(nth(row, 0)), .annotation = str(nth(row, 1)),
                                               .keys = str(nth(row, 2))};
                        for (el::Value i = nth(row, 3); el::consp(i); i = el::XCDR(i))
                            cv.matches.push_back(static_cast<int>(num(el::XCAR(i))));
                        v.rows.push_back(std::move(cv));
                    }
                }
                s->minibuffer = std::move(v);
            }
            for (el::Value t = nth(st, 5); el::consp(t); t = el::XCDR(t))
                s->tabs.push_back({str(nth(el::XCAR(t), 0)), !el::nilp(nth(el::XCAR(t), 1))});
            if (const el::Value c = nth(st, 6); el::consp(c)) {
                s->clipboard_seq = static_cast<std::uint64_t>(num(el::XCAR(c)));
                s->clipboard = str(el::XCDR(c));
            }
            for (el::Value r = nth(st, 7); el::consp(r); r = el::XCDR(r)) s->recent.push_back(str(el::XCAR(r)));
            for (el::Value t = nth(st, 8); el::consp(t); t = el::XCDR(t)) {
                if (!el::nilp(nth(el::XCAR(t), 1))) s->workspace = static_cast<int>(s->workspaces.size());
                s->workspaces.push_back(str(nth(el::XCAR(t), 0)));
            }
            for (el::Value b = nth(st, 9); el::consp(b); b = el::XCDR(b))
                s->all_buffers.push_back({str(nth(el::XCAR(b), 0)), !el::nilp(nth(el::XCAR(b), 1)), str(nth(el::XCAR(b), 2))});
            if (const el::Value p = nth(st, 10); el::consp(p)) {
                core::PopupView pv{.total = static_cast<int>(num(nth(p, 3))), .selected = static_cast<int>(num(nth(p, 1))),
                                   .offset = static_cast<int>(num(nth(p, 2)))};
                for (el::Value r = nth(p, 4); el::consp(r); r = el::XCDR(r))
                    pv.rows.push_back({str(nth(el::XCAR(r), 0)), str(nth(el::XCAR(r), 1)), str(nth(el::XCAR(r), 2))});
                s->popup = std::move(pv);
            }
            if (const el::Value f = nth(st, 11); el::consp(f))
                s->find = core::Snapshot::Find{.query = str(nth(f, 0)), .current = static_cast<int>(num(nth(f, 1))),
                                               .total = static_cast<int>(num(nth(f, 2))), .failing = !el::nilp(nth(f, 3)),
                                               .replace = el::stringp(nth(f, 4)) ? std::optional<std::string>(str(nth(f, 4)))
                                                                                 : std::nullopt};
            if (const el::Value ms = nth(st, 13); el::consp(ms)) {
                s->context_menu_mode = !el::nilp(nth(ms, 0));
                for (el::Value x = nth(ms, 2); el::consp(x); x = el::XCDR(x))
                    if (el::symbolp(nth(el::XCAR(x), 0)))
                        s->menu_bar_extras.emplace_back(std::string(el::symbol_name(nth(el::XCAR(x), 0))), str(nth(el::XCAR(x), 1)));
                if (el::consp(nth(ms, 1))) {
                    std::vector<core::Snapshot::MenuItemView> items;
                    for (el::Value l = nth(ms, 1); el::consp(l); l = el::XCDR(l)) {
                        const el::Value it = el::XCAR(l);
                        using MI = core::Snapshot::MenuItemView;
                        const std::string_view k = el::symbolp(nth(it, 0)) ? el::symbol_name(nth(it, 0)) : "item";
                        const std::string_view c = el::symbolp(nth(it, 4)) && !el::nilp(nth(it, 4)) ? el::symbol_name(nth(it, 4)) : "";
                        items.push_back({.kind = k == "submenu" ? MI::Kind::submenu : k == "separator" ? MI::Kind::separator : MI::Kind::item,
                                         .label = str(nth(it, 1)), .keys = str(nth(it, 2)), .enabled = !el::nilp(nth(it, 3)),
                                         .check = c == "on" ? MI::Check::on : c == "off" ? MI::Check::off
                                                : c == "radio-on" ? MI::Check::radio_on : c == "radio-off" ? MI::Check::radio_off : MI::Check::none});
                    }
                    s->lisp_menu = std::move(items);
                }
            }
            if (const el::Value cs = nth(st, 14); el::consp(cs)) {
                if (const el::Value pg = nth(cs, 1); el::consp(pg)) {
                    auto cp = std::make_shared<core::Snapshot::CustomPage>();
                    cp->tick = static_cast<std::uint64_t>(num(nth(cs, 0)));
                    for (el::Value g = nth(pg, 0); el::consp(g); g = el::XCDR(g))
                        if (el::symbolp(nth(el::XCAR(g), 0)))
                            cp->groups.emplace_back(std::string(el::symbol_name(nth(el::XCAR(g), 0))), str(nth(el::XCAR(g), 1)));
                    if (el::symbolp(nth(pg, 1)) && !el::nilp(nth(pg, 1))) cp->group = std::string(el::symbol_name(nth(pg, 1)));
                    for (el::Value l = nth(pg, 2); el::consp(l); l = el::XCDR(l)) {
                        const el::Value it = el::XCAR(l);
                        using K = core::Snapshot::CustomPage::Item::Kind;
                        const std::string_view k = el::symbolp(nth(it, 3)) ? el::symbol_name(nth(it, 3)) : "";
                        core::Snapshot::CustomPage::Item ci{.symbol = std::string(el::symbol_name(nth(it, 0))),
                                                            .title = str(nth(it, 1)), .doc = str(nth(it, 2)),
                                                            .kind = k == "switch" ? K::toggle : k == "choice" ? K::choice : K::other,
                                                            .value = static_cast<int>(num(nth(it, 5))), .text = str(nth(it, 6)),
                                                            .changed = !el::nilp(nth(it, 7)), .lisp = str(nth(it, 8))};
                        for (el::Value o = nth(it, 4); el::consp(o); o = el::XCDR(o)) ci.options.push_back(str(el::XCAR(o)));
                        cp->items.push_back(std::move(ci));
                    }
                    custom_page = std::move(cp);
                }
            }
            s->custom = custom_page;
            if (const el::Value ch = nth(st, 15); el::consp(ch)) {
                s->panel_toggles = static_cast<int>(num(nth(ch, 0)));
                s->files_changed = static_cast<int>(num(nth(ch, 1)));
            }
            if (const el::Value hd = nth(st, 16); el::consp(hd))
                s->hover_doc = core::Snapshot::HoverDoc{.window = static_cast<int>(num(nth(hd, 0))),
                                                        .line = static_cast<int>(num(nth(hd, 1))),
                                                        .col = static_cast<int>(num(nth(hd, 2))),
                                                        .text = str(nth(hd, 3))};
            if (const el::Value bl = nth(st, 17); el::consp(bl))
                s->blame = core::Snapshot::LineNote{.window = static_cast<int>(num(nth(bl, 0))),
                                                    .line = static_cast<int>(num(nth(bl, 1))),
                                                    .text = str(nth(bl, 2))};
            if (const el::Value sg = nth(st, 18); el::consp(sg))
                s->signature = core::Snapshot::Signature{.window = static_cast<int>(num(nth(sg, 0))),
                                                         .text = str(nth(sg, 1)),
                                                         .active_beg = static_cast<int>(num(nth(sg, 2), -1)),
                                                         .active_end = static_cast<int>(num(nth(sg, 3), -1))};
            s->beginner = !el::nilp(nth(st, 19));
            for (el::Value c = nth(st, 12); el::consp(c); c = el::XCDR(c)) {
                const el::Value cv = el::XCAR(c);
                s->child_frames.push_back({.window = static_cast<int>(num(nth(cv, 0))),
                                           .left = static_cast<int>(num(nth(cv, 1))), .top = static_cast<int>(num(nth(cv, 2))),
                                           .width = static_cast<int>(num(nth(cv, 3))), .height = static_cast<int>(num(nth(cv, 4))),
                                           .border = static_cast<int>(num(nth(cv, 5), 1)),
                                           .anchor = static_cast<int>(num(nth(nth(cv, 6), 0))),
                                           .dx = static_cast<int>(num(nth(nth(cv, 6), 1))),
                                           .dy = static_cast<int>(num(nth(nth(cv, 6), 2)))});
            }
            if (faces_dirty) {
                faces_dirty = false;
                faces = read_faces();
            }
            if (styles_grew) {
                // new styles extend the table; ids already drawn keep their meaning
                auto fs = std::make_shared<core::FaceSet>(*faces);
                fs->styles = styles;
                faces = std::move(fs);
                styles_grew = false;
            }
            s->faces = faces;
        } catch (const el::LispSignal& e) {
            // a broken frame state must not take the editor down: keep the last
            // picture, and say why (once per error) instead of failing silently
            const std::string why = rt->prin1(el::cons(e.sym, e.data));
            if (why != last_state_error) {
                last_state_error = why;
                std::fprintf(stderr, "eemacs: eemacs--frame-state failed: %s\n", why.c_str());
            }
            return;
        }
        std::function<void()> wake;
        {
            std::lock_guard lk(m);
            snap = std::move(s);
            wake = on_publish;
        }
        cv.notify_all();
        if (wake) wake();
        (void)at_idle;
    }

    // ── init.el ──
    core::InitResult run_init(const std::filesystem::path& file) {
        core::InitResult r;
        std::vector<std::string> msgs;
        init_messages = &msgs;
        std::string syms = "(quote (";
        for (const auto& x : core::init_symbols()) syms += x + " ";
        syms += "))";
        bool ok = false;
        try {
            const el::Value v = rt->eval("(eemacs-run-init " + lisp_string(file.string()) + " " + syms + ")");
            parse_init_records(str(v), r);
            ok = true;
        } catch (const el::LispSignal&) {
            // a fault in the driver, not init.el (the driver catches those)
        }
        init_messages = nullptr;
        r.messages = std::move(msgs);
        r.evaluated = ok;
        return r;
    }

    // ── the Lisp thread ──
    int body() {
        try {
            rt->bootstrap();
            el::gc_defer_to_idle = true;   // collect between commands, not during them
            if (rt->eval_to_string("(and (fboundp 'advice-add) (fboundp 'add-variable-watcher))") != "t") {
                std::lock_guard lk(m);
                state = State::failed;
                cv.notify_all();
                return 1;
            }
            rt->eval("(setq noninteractive nil)");
            // an interactive Emacs fontifies: global-font-lock-mode's default
            // was computed while batch (noninteractive) loaded it
            rt->eval("(unless (getenv \"EEMACS_NO_FONT_LOCK\") (global-font-lock-mode 1))");
            // eemacs's own Lisp: a fault in one is a broken build, not a missing
            // Emacs, so say which file and the error (startup then fails)
            const auto driver = [&](const char* name, const char* src) {
                try {
                    rt->eval(src);
                } catch (const el::LispSignal& e) {
                    std::fprintf(stderr, "eemacs: %s failed to load: %s\n", name,
                                 rt->eval_to_string("(error-message-string (quote " + rt->prin1(el::cons(e.sym, e.data)) + "))").c_str());
                    throw;
                }
            };
            driver("eemacs-init.el", k_init_driver);
            driver("eemacs-frontend.el", k_frontend_driver);
            driver("eemacs-complete.el", k_complete_driver);
            driver("eemacs-code.el", k_code_driver);
            driver("eemacs-keys.el", k_keys_driver);
            rt->add_buffer_observer(this);
            {
                std::lock_guard lk(m);
                state = State::running;
            }
            cv.notify_all();
            rt->eval("(eemacs--command-loop)");
        } catch (const KillEmacs&) {
        } catch (...) {
        }
        rt->remove_buffer_observer(this);
        std::function<void()> wake;
        {
            std::lock_guard lk(m);
            const bool failed = state == State::starting;
            state = failed ? State::failed : State::dead;
            auto s = std::make_shared<Snapshot>(*snap);
            s->alive = false;
            snap = std::move(s);
            wake = on_publish;
        }
        cv.notify_all();
        // the frontend quits on a dead snapshot: tell it one is there (it was
        // never woken, so the window stayed up on a dead engine after C-x C-c)
        if (wake) wake();
        return 0;
    }

    void start() {
        thread = std::thread([this] {
            elispp::Options o;
            o.noninteractive = false;
            elispp::Runtime runtime(o, this);
            rt = &runtime;
            runtime.run([this] { return body(); });
            rt = nullptr;
        });
    }

    bool wait_started() {
        std::unique_lock lk(m);
        cv.wait(lk, [&] { return state != State::starting; });
        return state == State::running;
    }
};

// ── Engine ──────────────────────────────────────────────────────────────

Engine::Engine(EngineOptions opt) : impl_(std::make_unique<Impl>(std::move(opt))) { impl_->start(); }

Engine::~Engine() {
    if (!impl_->dead()) impl_->push(Impl::Job([] { el::funcall_lisp(el::intern("kill-emacs"), {}); }));
    // a command stuck in a loop must not hang the exit: give it a moment
    {
        std::unique_lock lk(impl_->m);
        impl_->cv.wait_for(lk, std::chrono::seconds(3), [&] {
            return impl_->state == Impl::State::dead || impl_->state == Impl::State::failed;
        });
    }
    if (impl_->dead()) impl_->thread.join();
    else impl_->thread.detach();
}

bool Engine::ok() { return impl_->wait_started(); }

core::InitResult Engine::run_init(const std::filesystem::path& file) {
    if (!ok()) return {};
    return impl_->on_lisp([&] { return impl_->run_init(file); });
}

std::uint64_t Engine::send(const Key& k) { return impl_->push(k); }

std::uint64_t Engine::type(std::string_view utf8) {
    std::uint64_t seq = 0;
    for (const char32_t c : decode_utf8(utf8)) seq = send(Key{.ch = c == '\n' ? U'\r' : c});
    return seq;
}

std::uint64_t Engine::keys(std::string_view kbd) {
    std::uint64_t seq = 0;
    while (!kbd.empty()) {
        const auto sp = kbd.find(' ');
        const std::string_view tok = kbd.substr(0, sp);
        kbd = sp == std::string_view::npos ? std::string_view{} : kbd.substr(sp + 1);
        if (tok.empty()) continue;
        if (auto k = Key::parse(tok)) seq = send(*k);
        else seq = type(tok);   // "/tmp/a.c": its characters, as kbd reads them
    }
    return seq;
}

std::shared_ptr<const Snapshot> Engine::snapshot() const {
    std::lock_guard lk(impl_->m);
    return impl_->snap;
}

bool Engine::wait_for(std::uint64_t seq, double timeout_s) {
    std::unique_lock lk(impl_->m);
    return impl_->cv.wait_for(lk, std::chrono::duration<double>(timeout_s), [&] {
        return impl_->state == Impl::State::dead || impl_->state == Impl::State::failed ||
               (impl_->idle && impl_->idle_seq >= seq);
    }) && impl_->state == Impl::State::running;
}

bool Engine::wait_idle(double timeout_s) {
    std::uint64_t seq;
    {
        std::lock_guard lk(impl_->m);
        seq = impl_->next_seq;
    }
    return wait_for(seq, timeout_s);
}

std::string Engine::eval(std::string_view source, bool* ok_out) {
    if (!ok()) {
        if (ok_out) *ok_out = false;
        return "eemacs: Emacs Lisp isn't available";
    }
    const std::string src(source);
    bool good = false;
    std::string out = impl_->on_lisp([&] { return impl_->rt->eval_to_string(src, &good); });
    if (ok_out) *ok_out = good;
    return out;
}

std::uint64_t Engine::post(std::string source) {
    return impl_->push(Impl::Job([this, src = std::move(source)] {
        impl_->guarded([&] { (void)impl_->rt->eval(src); });
    }));
}

void Engine::resize(int columns, int lines, int text_columns, int text_left) {
    impl_->push(Impl::Job([this, columns, lines, text_columns, text_left] {
        impl_->visible_lines = std::max(10, lines);
        try {
            const el::Value frame = el::funcall_lisp(el::intern("selected-frame"), {});
            // the windows get the columns their text has on screen, from where
            // it starts; the frame (and the minibuffer) keep the whole width
            if (el::pvecp(frame, el::PVec::Frame)) {
                auto* fo = el::native_of<el::FrameObj>(frame);
                fo->host_inset_cols = text_columns > 0 ? std::max(0, columns - text_columns) : 0;
                fo->host_inset_left = text_columns > 0 ? std::clamp(text_left, 0, columns - text_columns) : 0;
            }
            el::funcall_lisp(el::intern("set-frame-size"), {frame, el::make_fixnum(columns), el::make_fixnum(lines)});
        } catch (const el::LispSignal&) {
        }
    }));
}

void Engine::set_image_measure(core::EngineLink::ImageMeasure f, float cell_w, float cell_h) {
    std::lock_guard lk(impl_->image_m);
    impl_->image_measure = std::move(f);
    impl_->cell_w = std::max(1.0f, cell_w);
    impl_->cell_h = std::max(1.0f, cell_h);
}

void Engine::set_on_publish(std::function<void()> f) {
    std::lock_guard lk(impl_->m);
    impl_->on_publish = std::move(f);
}

namespace {
struct Link final : core::EngineLink {
    Engine& e;
    explicit Link(Engine& en) : e(en) {}
    void send(const Key& k) override { (void)e.send(k); }
    void type(std::string_view utf8) override { (void)e.type(utf8); }
    std::shared_ptr<const Snapshot> snapshot() const override { return e.snapshot(); }
    void resize(int columns, int lines, int text_columns, int text_left) override { e.resize(columns, lines, text_columns, text_left); }
    void set_on_publish(std::function<void()> f) override { e.set_on_publish(std::move(f)); }
    void post(std::string lisp) override { (void)e.post(std::move(lisp)); }
    void set_image_measure(ImageMeasure f, float cw, float ch) override { e.set_image_measure(std::move(f), cw, ch); }
};
} // namespace

core::EngineLink& Engine::link() {
    if (!link_) link_ = std::make_unique<Link>(*this);
    return *link_;
}

// ── the process's engine ────────────────────────────────────────────────

namespace {
std::atomic<Engine*> g_engine{nullptr};
std::mutex           g_engine_m;
} // namespace

Engine& engine(const EngineOptions& opt) {
    if (Engine* e = g_engine.load()) return *e;
    std::lock_guard lk(g_engine_m);
    if (Engine* e = g_engine.load()) return *e;
    // never destroyed: the Lisp thread waits for input until the process ends
    auto* e = new Engine(opt);
    g_engine.store(e);
    // ... but it must stop before exit() destroys elispp's statics, or the
    // Lisp thread walks freed process tables (SIGBUS in reap_children).
    // Programs call shutdown_engine() before main returns; this is the backstop.
    static const int registered = std::atexit([] { shutdown_engine(); });
    (void)registered;
    return *e;
}

bool engine_started() noexcept { return g_engine.load() != nullptr; }

void shutdown_engine() noexcept {
    // ~Engine runs kill-emacs on the Lisp thread and joins it (giving a
    // stuck command a few seconds); afterwards no Lisp runs in the process.
    if (Engine* e = g_engine.exchange(nullptr)) delete e;
}

} // namespace eemacs::elisp
