// eemacs::elisp — the engine: the Lisp thread, its host, and snapshots.
//
// Threads: the UI calls send/keys/eval/snapshot from any thread; everything
// that touches Lisp runs on the engine's Lisp thread. They meet in a queue
// (events and jobs) guarded by a mutex, a pipe whose read end is readable
// while the queue is non-empty (elispp polls it while timers run, so a key
// is never held for a poll tick), and the published snapshot.

#include <eemacs/elisp/engine.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <condition_variable>
#include <deque>
#include <csignal>
#include <cstring>
#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <mutex>
#include <thread>
#include <unistd.h>
#ifdef __linux__
#  include <sys/resource.h>
#  include <sys/syscall.h>
#endif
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

#include "drivers.hpp"
#include "js_parse.hpp"
#include "mirror.hpp"
#include "remote_lisp.hpp"
#include <eemacs/core/display.hpp>
#include <eemacs/core/file_index.hpp>
#include <eemacs/core/keylat.hpp>
#include <eemacs/core/language_words.hpp>
#include <eemacs/core/markdown.hpp>
#include <eemacs/core/word_diff.hpp>
#include <eemacs/core/scopes.hpp>
#include <elispp/defun.hpp>

namespace el {
void timer_start_idle();           // host/process.cpp: the pause idle timers count
void timer_stop_idle();
double current_idle_seconds();
extern std::uint64_t timer_runs;   // host/process.cpp: timer functions run so far
}

namespace el { Value function_owner(Value fn); Value function_owner_in_handler(Value fn); }   // runtime/obarray.cpp

namespace eemacs::elisp {

namespace {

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
/// (KEY TYPE FILE DATA W H MAXW MAXH SCALE INK GROUND) from eemacs--image-of.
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
    s.ink = str(nth(im, 9));
    s.ground = str(nth(im, 10));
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

/// (NAME ID LINE OPEN CLOSE) of a language: what it is called and how it writes a comment.
[[nodiscard]] el::Value facts_list(const core::LanguageFacts& f) {
    el::Value l = Qnil;
    el::GcRoot keep(l);
    for (const auto s : {f.close, f.open, f.line, f.id, f.name}) l = el::cons(el::make_string_auto(std::string(s)), l);
    return l;
}

/// kill-emacs unwinds the Lisp thread with this (nothing catches it).
// EEMACS_STALL=MS: when Lisp has kept the keys waiting MS milliseconds, say
// what it is in, there and then: the Lisp functions on its stack (innermost
// first) and the machine's. "slow Lisp: a timer took 5099 ms" says that it
// happened; this says where, which nothing that looks afterwards can.
namespace stall {
std::atomic<std::int64_t> g_busy_ns{0};
std::atomic<std::int64_t> g_told_ns{0};
pthread_t                 g_lisp{};
std::atomic<bool>         g_watched{false};   // that thread is there to ask
std::atomic<bool>         g_telling{false};   // it is saying where it is

void say(const char* text) { [[maybe_unused]] const auto n = ::write(STDERR_FILENO, text, std::strlen(text)); }

void on_signal(int) {
    struct Told { ~Told() { g_telling = false; } } told;
    say("eemacs: stalled in (innermost first):\n");
    int n = 0;
    for (const el::BtFrame* f = el::bt_top; f != nullptr && f-- > el::bt_base && n < 28; ++n) {
        // (a compiled function by the symbol it is the definition of: a walk of the
        // symbol table, remembered in a fixed table; nothing here may allocate)
        const el::Value who = el::symbolp(f->fn) ? f->fn : el::function_owner_in_handler(f->fn);
        if (el::symbolp(who) && !el::nilp(who)) {
            const std::string_view name = el::symbol_name(who);
            say("  ");
            [[maybe_unused]] const auto w = ::write(STDERR_FILENO, name.data(), name.size());
            say("\n");
        } else say("  <lambda>\n");
    }
    // the machine's frames only when asked (EEMACS_STALL_NATIVE=1): the unwinder is
    // not for signal handlers, and one that lands in a throw can wait on it for ever
    static const bool native = [] { const char* v = std::getenv("EEMACS_STALL_NATIVE"); return v && *v && *v != '0'; }();
    if (!native) return;
    void* frames[40];
    const int got = ::backtrace(frames, 40);
    ::backtrace_symbols_fd(frames, got, STDERR_FILENO);
}

void watch() {
    const char* v = std::getenv("EEMACS_STALL");
    const long ms = v != nullptr ? std::atol(v) : 0;
    if (ms <= 0) return;
    g_lisp = ::pthread_self();
    g_watched = true;
    {   // the unwinder is loaded at its first use, with malloc: now, not inside the handler
        void* warm[2];
        (void)::backtrace(warm, 2);
    }
    struct sigaction sa{};
    sa.sa_handler = &on_signal;
    sa.sa_flags = SA_RESTART;
    ::sigaction(SIGUSR2, &sa, nullptr);
    // EEMACS_STALL_EVERY=MS: and again every MS while the same stall lasts (a
    // profile of it by hand: count the frames)
    const char* e = std::getenv("EEMACS_STALL_EVERY");
    const long every = e != nullptr ? std::atol(e) : 0;
    std::thread([ms, every] {
        std::int64_t told_at = 0;
        bool         telling = false;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(every > 0 ? std::min(every, 25L) : 25));
            const std::int64_t since = g_busy_ns.load(std::memory_order_relaxed);
            if (since == 0) continue;
            const std::int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            // (from the end of the last report: one that takes longer than EVERY
            // was followed by the next at once, and Lisp never got on)
            if (g_telling) { telling = true; continue; }
            if (telling) { telling = false; told_at = now; }
            if (since == g_told_ns.load(std::memory_order_relaxed)) {
                if (every <= 0 || now - told_at < every * 1'000'000) continue;
            } else if (now - since < ms * 1'000'000) continue;
            g_told_ns.store(since, std::memory_order_relaxed);
            told_at = now;
            if (g_watched) { g_telling = true; ::pthread_kill(g_lisp, SIGUSR2); }
        }
    }).detach();
}
} // namespace stall

struct KillEmacs {};

/// Every click and key is answered by this thread: on a machine busy with
/// builds it runs ahead of them, one step behind the window's own thread
/// (mayag's raise_ui_thread). As far as RLIMIT_NICE allows; reset on fork, so
/// language servers and compilers Lisp starts stay ordinary.
void raise_lisp_thread() noexcept {
#ifdef __linux__
    rlimit lim{};
    if (::getrlimit(RLIMIT_NICE, &lim) != 0) return;
    const int want = std::max(-5, 20 - static_cast<int>(std::min<rlim_t>(lim.rlim_cur, 40)));
    if (want >= ::getpriority(PRIO_PROCESS, 0)) return;
    struct {   // struct sched_attr, version 0
        std::uint32_t size, policy;
        std::uint64_t flags;
        std::int32_t  nice;
        std::uint32_t priority;
        std::uint64_t runtime, deadline, period;
    } attr{};
    attr.size  = sizeof attr;
    attr.flags = 1;   // SCHED_FLAG_RESET_ON_FORK
    attr.nice  = want;
    (void)::syscall(SYS_sched_setattr, 0, &attr, 0);
#endif
}

/// glibc opens a thread's heap a page at a time, each time with a system call
/// that every other thread's memory waits for: a thousand of them in a start.
/// What one needs is opened here at once (and not touched: it takes no memory).
void open_heap() {
#ifdef __GLIBC__
    void* volatile p[48];   // (each under what malloc maps by itself)
    for (auto& x : p) x = std::malloc(120 << 10);
    for (auto& x : p) std::free(x);
#endif
}

} // namespace

void prepare_for(std::string_view file) {
    file = file.substr(file.rfind('/') + 1);
    file = file.substr(0, file.find(':'));   // (FILE:LINE)
    const auto dot = file.rfind('.');
    if (dot == file.npos || dot + 1 == file.size() || file.size() - dot > 12) return;
    std::filesystem::path base;
    if (const char* x = std::getenv("XDG_CACHE_HOME"); x && *x) base = x;
    else if (const char* h = std::getenv("HOME"); h && *h) base = std::filesystem::path(h) / ".cache";
    else return;
    elispp::prepare_queries((base / "eemacs" / "queries" / file.substr(dot + 1)).string());
}

// ── Impl ────────────────────────────────────────────────────────────────

struct Engine::Impl final : elispp::Host, elispp::BufferObserver {
    using Job = std::function<void()>;
    struct Item {
        std::variant<Key, Job> what;
        std::uint64_t          seq = 0;
        std::string            label;   // what it is, for the slow-Lisp report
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
    std::chrono::steady_clock::time_point      busy_since{};   // when Lisp last stopped waiting for input
    std::string                                busy_with;      // ... and for what
    bool                                       dirty = true;
    std::string                                echo;
    bool                                       in_command = false;   // Lisp is running what a key or a click asked for (under `m`):
                                                                      // not reading, not drawing, not at a timer
    std::uint64_t                              messages = 0;   // said so far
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
    std::uint64_t push(std::variant<Key, Job> what, std::string label = "Lisp") {
        std::uint64_t seq;
        {
            std::lock_guard lk(m);
            seq = ++next_seq;
            // C-g while Lisp is running (not waiting for a key): the loop it is in stops
            // at its next turn, as in Emacs. Waiting, the key itself does the quitting.
            if (const Key* k = std::get_if<Key>(&what); k && k->ctrl && !k->meta && k->ch == U'g' && in_command)
                el::quit_pending.store(true, std::memory_order_relaxed);
            const bool was_empty = queue.empty();
            queue.push_back({std::move(what), seq, std::move(label)});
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
    /// Quick Open's files, by project root (eemacs-files.el... in eemacs-complete.el).
    void install_primitives() override {
        static std::unordered_map<std::string, core::FileIndex> indexes;   // the Lisp thread's
        install_remote_primitives([this](std::string form) {
            push(Job([this, src = std::move(form)] { guarded([&] { (void)rt->eval(src); }); }), "remote");
        });
        using el::Value;
        // (ROOT LIST): LIST, the root's files each ending in a NUL, is what it has now
        DEFUN("eemacs--index-files", (Value root, Value list) -> std::int64_t {
            auto& ix = indexes[str(root)] = core::FileIndex(str(list));
            return static_cast<std::int64_t>(ix.size());
        });
        // (LINE COLS TAB) → (INDENT START...): where LINE's wrapped rows after the first start
        DEFUN("eemacs--wrap-rows", (Value line, Value cols, Value tab) -> Value {
            const auto doc = core::Document::from(str(line), core::Lang::plain);
            const auto map = core::DisplayMap::build({}, doc, static_cast<int>(num(tab, 8)))->with_cells()->with_wrap(static_cast<int>(num(cols, 80)));
            const auto& rows = map->rows(0);
            Value out = Qnil;
            el::GcRoot keep(out);
            for (auto r = rows.next.rbegin(); r != rows.next.rend(); ++r) out = el::cons(el::make_fixnum(r->col), out);
            return el::cons(el::make_fixnum(rows.indent), out);
        });
        // (FILE) → the keywords, types and constants of FILE's language (or of the language called FILE), where the lexer has its table
        DEFUN("eemacs--language-words", (Value file) -> Value {
            Value out = Qnil;
            el::GcRoot keep(out);
            if (!el::stringp(file)) return out;
            const auto words = core::language_words(str(file));
            for (auto w = words.rbegin(); w != words.rend(); ++w) out = el::cons(el::make_string_auto(std::string(*w)), out);
            return out;
        });
        // (TEXT TITLE DIR): Markdown as a page of HTML; DIR: where its pictures are, put in the page itself (nil: only named)
        DEFUN("eemacs--markdown-page", (Value text, Value title, Value dir) -> Value {
            if (!el::stringp(text)) return Qnil;
            core::markdown::PageOptions o;
            if (el::stringp(title)) o.title = str(title);
            if (el::stringp(dir)) o.picture = [at = str(dir)](std::string_view name) { return core::markdown::picture_data(at, name); };
            return el::make_string(core::markdown::page(str(text), o), true);
        });
        // (A B) → (GONE . COME): which words of A aren't in B and of B not in A, ((BEG . END)...) each, in characters from 0
        DEFUN("eemacs--word-diff", (Value a, Value b) -> Value {
            if (!el::stringp(a) || !el::stringp(b)) return Qnil;
            const std::string x = str(a), y = str(b);
            const auto d = core::word_diff(x, y);
            const auto list = [](const std::string& s, const core::WordDiff::Ranges& all) {
                Value out = Qnil;
                el::GcRoot keep(out);
                std::vector<std::int64_t> ends;
                std::int64_t at = 0;
                std::size_t byte = 0;
                const auto walk = [&](std::size_t to) {
                    for (; byte < to; ++byte) at += (static_cast<unsigned char>(s[byte]) & 0xC0) != 0x80;
                    return at;
                };
                for (const auto& [from, to] : all) ends.push_back(walk(from)), ends.push_back(walk(to));
                for (std::size_t i = ends.size(); i >= 2; i -= 2) out = el::cons(el::cons(el::make_fixnum(ends[i - 2]), el::make_fixnum(ends[i - 1])), out);
                return out;
            };
            Value gone = list(x, d.gone);
            el::GcRoot keep(gone);
            Value come = list(y, d.come);
            return el::cons(gone, come);
        });
        // (LANGUAGE TEXT) → ((BEG END . KIND)...): what the lexer makes of TEXT read as LANGUAGE (a name:
        // "python", "c++", "kt", or a file's path with a / in it), in characters from 0, KIND a core::Syntax; nil for a language it has no words for
        DEFUN("eemacs--lex", (Value lang, Value text) -> Value {
            Value out = Qnil;
            el::GcRoot keep(out);
            if (!el::stringp(lang) || !el::stringp(text)) return out;
            const std::string named = str(lang);
            const std::size_t slash = named.rfind('/');   // (a file's path: the language of that)
            const core::Lang l = slash == std::string::npos ? core::lang_named(named) : core::lang_for(std::string_view(named).substr(slash + 1));
            if (l == core::Lang::plain || (l == core::Lang::markdown && slash == std::string::npos)) return out;
            const std::string s = str(text);
            const auto doc = core::Document::from(s, l);
            // each line's first character, counted once; a run's ends are counted along its line
            std::vector<std::int64_t> starts(static_cast<std::size_t>(doc.line_count()));
            std::int64_t at = 0;
            for (int i = 0; i < doc.line_count(); ++i) {
                starts[static_cast<std::size_t>(i)] = at;
                for (const char ch : doc.line(i)) at += (static_cast<unsigned char>(ch) & 0xC0) != 0x80;
                ++at;   // the newline
            }
            for (int i = doc.line_count() - 1; i >= 0; --i) {
                const std::string_view line = doc.line(i);
                const auto spans = doc.syntax(i);
                // (from the line's end back: the list is built by its head)
                std::vector<std::pair<std::int64_t, std::int64_t>> ends(spans.size());
                std::int64_t col = 0;
                std::size_t byte = 0, k = 0;
                const auto walk = [&](std::size_t to) {
                    for (; byte < to && byte < line.size(); ++byte) col += (static_cast<unsigned char>(line[byte]) & 0xC0) != 0x80;
                    return col;
                };
                for (const auto& sp : spans) {
                    ends[k].first = walk(sp.beg);
                    ends[k].second = walk(sp.end);
                    ++k;
                }
                for (std::size_t q = spans.size(); q-- > 0;) {
                    const std::int64_t base = starts[static_cast<std::size_t>(i)];
                    out = el::cons(el::cons(el::make_fixnum(base + ends[q].first),
                                            el::cons(el::make_fixnum(base + ends[q].second),
                                                     el::make_fixnum(static_cast<int>(spans[q].syntax)))),
                                   out);
                }
            }
            return out;
        });
        // (NAME) → what the lexer calls the language of a file or a mode's id ("kotlin", "code-slash"), nil for plain text
        DEFUN("eemacs--language-of", (Value name) -> Value {
            if (!el::stringp(name)) return Qnil;
            const std::string s = str(name);
            core::Lang l = core::lang_for(s);
            if (l == core::Lang::plain) l = core::lang_named(s);
            const std::string_view id = core::lang_id(l);
            return id.empty() ? Qnil : el::make_string_auto(std::string(id));
        });
        // (FILE) → what a file no mode is told of is: a mode's name, (NAME ID LINE OPEN CLOSE) of a language, or nil
        DEFUN("eemacs--file-language", (Value file) -> Value {
            if (!el::stringp(file)) return Qnil;
            const std::string f = str(file);
            if (const auto mode = core::mode_of_file(f); !mode.empty()) return el::make_string_auto(std::string(mode));
            const auto l = core::facts_of(core::lang_for(f));
            return l ? facts_list(*l) : Qnil;
        });
        // (NAME) → the same of any language, by an id, an ending or what a ```fence calls it; nil: none is known
        DEFUN("eemacs--language-facts", (Value name) -> Value {
            const auto l = el::stringp(name) ? core::facts_named(str(name)) : std::nullopt;
            return l ? facts_list(*l) : Qnil;
        });
        // every language of the rest, as (NAME ID LINE OPEN CLOSE)
        DEFUN("eemacs--more-languages", () -> Value {
            Value out = Qnil;
            el::GcRoot keep(out);
            const auto all = core::more_languages();
            for (auto it = all.rbegin(); it != all.rend(); ++it) out = el::cons(facts_list(*it), out);
            return out;
        });
        // the browser's own Lisp, not loaded here: ((NAME . SOURCE)...) in load order
        DEFUN("eemacs--web-modules", () -> Value {
            Value out = Qnil;
            el::GcRoot keep(out);
            for (std::size_t i = k_web_module_count; i-- > 0;)
                out = el::cons(el::cons(el::make_string(k_web_modules[i].name, false), el::make_string(k_web_modules[i].source, true)), out);
            return out;
        });
        // (TEXT FAMILY SIZE WEIGHT ITALIC) → how wide the frontend draws it, or nil (it can't say)
        DEFUN("eemacs--web-measure", (Value text, Value family, Value size, Value weight, Value italic) -> Value {
            if (!g_text_width) return Qnil;
            const double px = el::floatp(size) ? el::xfloat(size) : static_cast<double>(num(size));
            const int w = el::floatp(weight) ? static_cast<int>(el::xfloat(weight)) : static_cast<int>(num(weight, 400));
            return el::make_float(g_text_width(str(text), str(family), px, w, !el::nilp(italic)));
        });
        // (FAMILY WEIGHT ITALIC) → (ASCENT DESCENT GAP X-HEIGHT ZERO-WIDTH) of its face for a size of 1, or nil
        DEFUN("eemacs--web-metrics", (Value family, Value weight, Value italic) -> Value {
            if (!g_text_metrics) return Qnil;
            const TextMetrics t = g_text_metrics(str(family), static_cast<int>(num(weight, 400)), !el::nilp(italic));
            Value out = Qnil;
            el::GcRoot keep(out);
            for (const double v : {t.zero, t.x_height, t.gap, t.descent, t.ascent}) out = el::cons(el::make_float(v), out);
            return out;
        });
        // (BYTES) → the font in them as an sfnt, or nil
        DEFUN("eemacs--web-font", (Value bytes) -> Value {
            if (!g_unpack_font) return Qnil;
            const std::string font = g_unpack_font(std::string(el::xstring(bytes)->sv()));
            return font.empty() ? Qnil : el::make_string(font, false);
        });
        // the program that keeps a tab's connections, or nil
        DEFUN("eemacs--web-net-program", () -> Value { return g_web_net.empty() ? Qnil : el::make_string(g_web_net, true); });
        // (TEXT MODULE) → the tree of a script (js_parse.cpp)
        DEFUN("eemacs--js-parse", (Value text, Value module) -> Value {
            const auto* s = el::xstring(text);
            const std::string_view raw = s->sv();
            std::string wide;
            bool ascii = std::ranges::all_of(raw, [](char c) { return static_cast<unsigned char>(c) < 0x80; });
            if (!ascii && !s->multibyte())   // its bytes are characters
                for (const char c : raw) {
                    const auto b = static_cast<unsigned char>(c);
                    if (b < 0x80) wide += c;
                    else { wide += static_cast<char>(0xC0 | b >> 6); wide += static_cast<char>(0x80 | (b & 63)); }
                }
            std::string what;
            std::int64_t at = 0;
            {
                struct Still { bool was = std::exchange(el::gc_inhibit, true); ~Still() { el::gc_inhibit = was; } } still;
                try {
                    return parse_js(wide.empty() ? raw : std::string_view(wide), ascii, !el::nilp(module));
                } catch (const JsSyntax& e) {
                    what = e.what;
                    at = e.at;
                }
            }
            el::xsignal2(el::intern("web-js-syntax"), el::make_string_auto(what), el::make_fixnum(at));
        });
        // (ID OPS ASK): draw on a page's canvas (web-canvas.el); the bytes ASK is for, or nil
        DEFUN("eemacs--web-canvas", (Value id, Value ops, Value ask) -> Value {
            if (!g_canvas) return Qnil;
            std::vector<CanvasOp> all;
            for (Value l = ops; el::consp(l); l = el::XCDR(l)) {
                Value o = el::XCAR(l);
                if (!el::consp(o)) continue;
                CanvasOp& op = all.emplace_back();
                op.kind = static_cast<int>(num(el::XCAR(o), -1));
                for (o = el::XCDR(o); el::consp(o); o = el::XCDR(o)) {
                    const Value v = el::XCAR(o);
                    if (el::stringp(v)) op.text = str(v);
                    else op.n.push_back(el::floatp(v) ? el::xfloat(v) : static_cast<double>(num(v)));
                }
            }
            const std::string out = g_canvas(static_cast<int>(num(id)), all, str(ask));
            return out.empty() ? Qnil : el::make_string(out, false);
        });
        // a timer's word that it did nothing anyone can see: no frame is made for it
        DEFUN("eemacs--nothing-to-show", () -> Value { if (el::timer_runs > 0) --el::timer_runs; return Qnil; });
        DEFUN("eemacs--indexed-p", (Value root) -> bool { return indexes.contains(str(root)); });
        // (ROOT QUERY LIMIT) → ((PATH MATCH...)...), best first
        DEFUN("eemacs--rank-files", (Value root, Value query, Value limit) -> Value {
            const auto it = indexes.find(str(root));
            if (it == indexes.end()) return Qnil;
            const auto hits = it->second.rank(str(query), static_cast<std::size_t>(std::clamp<std::int64_t>(num(limit, 300), 0, 5000)));
            Value out = Qnil;
            el::GcRoot keep(out);
            for (auto h = hits.best.rbegin(); h != hits.best.rend(); ++h) {
                Value row = Qnil;
                el::GcRoot keep_row(row);
                for (auto m = h->matches.rbegin(); m != h->matches.rend(); ++m) row = el::cons(el::make_fixnum(*m), row);
                row = el::cons(el::make_string_auto(std::string(h->path)), row);
                out = el::cons(row, out);
            }
            return out;
        });
    }
    void message(std::string_view text) override {
        echo_printing = false;
        echo.assign(text);
        ++messages;
        if (init_messages && !text.empty()) init_messages->emplace_back(text);
        dirty = true;
    }
    void clear_message() override {
        if (!echo.empty()) dirty = true;
        echo.clear();
        echo_printing = false;
    }
    bool                                 echo_printing = false;   // what `echo` holds was printed, not a message
    bool print(std::string_view text) override {
        // standard-output t is the echo area, interactively: what is printed
        // follows what was printed before it, and takes a message's place
        // (xdisp.c setup_echo_area_for_printing)
        if (g_headless) return false;
        if (!std::exchange(echo_printing, true)) echo.clear();
        echo.append(text);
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

    [[nodiscard]] static double thread_cpu_ms() {
        timespec ts{};
        ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
        return double(ts.tv_sec) * 1e3 + double(ts.tv_nsec) / 1e6;
    }
    double busy_cpu = 0;
    static constexpr const char* kTimers = "a timer or a process";
    void busy(std::string with) {
        busy_since = std::chrono::steady_clock::now();
        busy_cpu = thread_cpu_ms();
        busy_with = std::move(with);
        stall::g_busy_ns.store(std::chrono::duration_cast<std::chrono::nanoseconds>(busy_since.time_since_epoch()).count(),
                               std::memory_order_relaxed);
    }
    /// Lisp is about to wait for input again. Clicks and keys queued behind
    /// whatever ran until now: say so when a person would have noticed (as
    /// mayag does for a slow update). Never onto a terminal being drawn on.
    void rested() {
        if (busy_since == std::chrono::steady_clock::time_point{}) return;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - busy_since).count();
        busy_since = {};
        stall::g_busy_ns.store(0, std::memory_order_relaxed);
        static const bool log = ::isatty(STDERR_FILENO) == 0;
        // (how much of it this thread worked: the rest it waited, for a process's
        // answer or for its turn on a busy machine; a child process, which installs a
        // package, keeps nobody waiting: its last line is why it failed). Between timers
        // it waits for a process or a key, whichever is first: held up is only who came.
        const double worked = thread_cpu_ms() - busy_cpu;
        if (ms >= 100 && log && (worked >= 100 || busy_with != kTimers || input_pending()) && el::find_symbol_value(el::intern("noninteractive")) != Qt)
            std::fprintf(stderr, "eemacs: slow Lisp: %.120s took %.0f ms (%.0f ms of work) -- input waited for it\n", busy_with.c_str(), ms, worked);
    }

    /// A command asked the frame for something of its own (`eemacs--run-in-frontend':
    /// Choose Theme's list, the panel's filter) and the frame has not said it did
    /// it (`eemacs--frontend-answered').  Keys typed since are for what that opens,
    /// not for the file: they wait, a quarter of a second at most -- a frame that
    /// is stuck, or one that never answers (the terminal's), holds nothing up.
    /// What the frame does about the request (it says where that begins: kAnswering)
    /// runs ahead of them; everything else keeps its place in the queue.
    static constexpr std::string_view     kAnswering = "(setq eemacs--frontend-answering t)";
    std::int64_t                          held_for = -1;
    std::chrono::steady_clock::time_point held_until{};
    std::uint64_t                         answer_seq = 0;   // the last of the frame's answer that ran (0: none yet)
    [[nodiscard]] bool awaiting_frame() {
        static const el::Value asked = el::intern("eemacs--frontend-request"), answered = el::intern("eemacs--frontend-answered");
        const el::Value a = el::find_symbol_value(answered);
        const el::Value r = el::find_symbol_value(asked);
        if (!el::fixnump(a) || !el::consp(r) || !el::fixnump(el::XCAR(r))) return false;
        const std::int64_t want = el::xfixnum(el::XCAR(r));
        if (want == el::xfixnum(a)) return false;
        const auto now = std::chrono::steady_clock::now();
        if (held_for != want) { held_for = want; held_until = now + std::chrono::milliseconds(250); }
        return now < held_until;
    }

    std::optional<el::Value> read_event(double timeout_s) override {
        using clock = std::chrono::steady_clock;
        // A headless child (the installer, a browser tab) has nobody to press a key:
        // a question there is an error, as it is in a batch Emacs, not a wait for ever.
        if (g_headless && timeout_s < 0)
            el::xsignal1(el::intern("error"), el::make_string_auto("A question was asked where nobody can answer (a background process)"));
        const auto deadline = clock::now() + std::chrono::duration<double>(timeout_s < 0 ? 1e9 : timeout_s);
        {   // back to read: what ran is over, and a C-g meant for it has nothing left to stop
            std::lock_guard lk(m);
            in_command = false;
            el::quit_pending.store(false, std::memory_order_relaxed);
        }
        run_deferred();
        for (;;) {
            Item item;
            const bool hold = awaiting_frame();
            if (!hold) answer_seq = 0;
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
                    rested();
                    lk.lock();
                    if (queue.empty() && between_commands()) {
                        idle_seq = popped;
                        idle = true;
                        cv.notify_all();
                    }
                    const bool got = cv.wait_until(lk, deadline, [&] { return !queue.empty(); });
                    if (!got) {
                        busy(kTimers);
                        return std::nullopt;
                    }
                }
                auto next = queue.begin();
                if (hold && std::holds_alternative<Key>(next->what)) {
                    // the frame's answer: from where it says it begins, each thing it asks in turn
                    const auto answers = [&](const Item& i) {
                        return answer_seq ? i.seq > answer_seq && std::holds_alternative<Job>(i.what) : i.label == kAnswering;
                    };
                    next = std::ranges::find_if(queue, answers);
                    if (next == queue.end()) {
                        lk.unlock();
                        publish(false);   // the frame answers what it has seen
                        lk.lock();
                        const auto has_answer = [&] { return std::ranges::any_of(queue, answers); };
                        if (deadline < held_until) cv.wait_until(lk, deadline, has_answer);
                        else cv.wait_until(lk, held_until, has_answer);
                        if (clock::now() >= deadline) {
                            lk.unlock();
                            busy(kTimers);
                            return std::nullopt;
                        }
                        continue;
                    }
                    answer_seq = next->seq;
                } else if (hold && (next->label == kAnswering || (answer_seq && std::holds_alternative<Job>(next->what)))) {
                    answer_seq = next->seq;   // (the answer was first in line: where it has got to, for a key that comes now)
                }
                item = std::move(*next);
                queue.erase(next);
                in_command = true;
                drain_if_empty();
                idle = false;
            }
            rested();
            dirty = true;
            // before it runs, never after: a job that asks a question reads
            // later events itself, and must not wind the count back past them
            popped = std::max(popped, item.seq);
            echo_printing = false;   // what this prints takes the place of what the last one did
            busy(std::move(item.label));
            if (auto* job = std::get_if<Job>(&item.what)) {
                const KeepThisCommand keep;
                (*job)();
                {
                    std::lock_guard lk(m);
                    in_command = false;
                    el::quit_pending.store(false, std::memory_order_relaxed);
                }
                continue;   // a job isn't input: keep waiting
            }
            core::keylat::taken(item.seq);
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
        // an overlay moved, a property set (hl-line at every key): same text
        const std::int64_t gen = (c.buffer->base ? c.buffer->base : c.buffer)->text_gen;
        if (std::exchange(it->second.gen, gen) == gen) { dirty = true; return; }
        dirty = true;
        const auto& text = c.buffer->text;
        Mirror& mi = it->second;
        if (mi.stale) return;
        // each change costs tens of microseconds here, reading the text again a
        // few nanoseconds a character: past this many it's cheaper to start over
        if (++mi.burst > 32 + text.size() / 20000) { mi.stale = true; return; }
        std::string inserted;
        const auto from = static_cast<std::size_t>(c.start - 1);
        const auto n = static_cast<std::size_t>(c.new_end - c.start);
        if (from + n <= text.size()) {
            std::u32string held;
            append_utf8(inserted, text.slice(from, n, held).data(), n);
        }
        it->second.change(c.start, c.old_end, inserted);
        dirty = true;
    }
    void on_buffer_killed(el::BufferObj* b) override {
        mirrors.erase(b);
        dirty = true;
    }

    [[nodiscard]] static std::shared_ptr<const std::string> utf8_text(el::BufferObj* b) {
        if (auto same = b->text.shared()) return same;   // (ASCII, and not edited yet)
        std::vector<std::u32string_view> wide;
        std::vector<std::string_view> ascii;
        b->text.each(0, b->text.size(), [&]<class C>(const C* p, std::size_t n) {
            if constexpr (sizeof(C) == 1) ascii.emplace_back(p, n);
            else wide.emplace_back(p, n);
        });
        return std::make_shared<const std::string>(wide.empty() ? utf8_of(ascii) : utf8_of(wide));
    }
    /// The mirror of `buffer`, made when there is none (`external`: of one Lisp colours).
    Mirror& mirror_of(el::Value buffer, bool external = false) {
        auto* b = el::native_of<el::BufferObj>(buffer);
        if (const auto it = mirrors.find(b); it != mirrors.end()) {
            Mirror& mi = it->second;
            mi.burst = 0;
            if (mi.stale) {   // what it missed: the text as it is now
                mi = Mirror(mi, utf8_text(b));
            }
            return mi;
        }
        const std::string file = str(el::funcall_lisp(el::intern("buffer-file-name"), {buffer}));
        const std::string name = str(el::funcall_lisp(el::intern("buffer-name"), {buffer}));
        auto [it, _] = mirrors.try_emplace(b, utf8_text(b), core::lang_for(file.empty() ? name : file), external);
        it->second.gen = (b->base ? b->base : b)->text_gen;
        rt->watch_buffer(buffer);
        return it->second;
    }

    // ── snapshots ──
    int visible_lines = 80;   // the frame's height in lines (resize)
    struct DisplayCache {
        std::vector<core::DisplayEdit>          edits;
        core::Document                          doc;
        int                                     tab = 8;
        std::shared_ptr<const core::DisplayMap> map;
    };
    std::unordered_map<int, DisplayCache> display_cache;   // by window id
    [[nodiscard]] static int tab_width_of(el::Value buf) {
        static const el::Value fn = el::intern("buffer-local-value"), var = el::intern("tab-width");
        const el::Value w = el::funcall_lisp(fn, {var, buf});
        return el::fixnump(w) ? static_cast<int>(std::clamp<std::int64_t>(el::xfixnum(w), 1, 64)) : 8;
    }
    std::shared_ptr<const core::Snapshot::CustomPage> custom_page;   // last page Lisp sent
    std::shared_ptr<const core::Snapshot::Extensions> extensions_page;   // likewise
    std::shared_ptr<const core::Snapshot::FindPage>   find_page;         // likewise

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
        } else if (n.starts_with("eglot-semantic-")) {
            // What the language server says a name IS (its token type). The
            // modifiers beside it (declaration, static ...) say nothing of
            // its class; a namespace keeps what the grammar gave it.
            const std::string_view k = n.substr(15);
            const auto is = [&](std::initializer_list<std::string_view> xs) { return std::find(xs.begin(), xs.end(), k) != xs.end(); };
            if (is({"type", "class", "enum", "interface", "struct", "typeParameter", "decorator"})) s = S::type;
            else if (is({"parameter", "variable", "event", "property"})) s = S::property;
            else if (is({"enumMember"})) s = S::constant;
            else if (is({"function", "method"})) s = S::function;
            else if (is({"macro"})) s = S::preproc;
            else if (is({"keyword", "modifier"})) s = S::keyword;
            else if (is({"comment"})) s = S::comment;
            else if (is({"string", "regexp"})) s = S::string;
            else if (is({"number"})) s = S::number;
            else if (is({"operator"})) s = S::op;
        } else if (n.starts_with("message-header") || n.starts_with("gnus-header") || n.starts_with("rmail-header")) {
            // a mail's To and Subject: a header, not a heading
        } else if (n.starts_with("outline-") || n.starts_with("org-level-") || has("header") || has("heading")) {
            s = S::heading;
        }
        face_syntax.emplace(key, s);
        return s;
    }
    /// A `face' value made of the theme's own faces alone (font-lock's, and
    /// the language server's tokens over them): the theme colours it by
    /// class, and Lisp isn't asked. `inactive`: code the server says the
    /// compiler skips (an #if branch not taken) -- it reports that as a
    /// comment over text the grammar coloured as code. It keeps its colours,
    /// dimmed, as an editor shows it.
    struct Themed {
        bool all = false, inactive = false, deprecated = false;
    };
    [[nodiscard]] Themed themed(el::Value face) {
        static const el::Value q_comment = el::intern("eglot-semantic-comment"), q_old = el::intern("eglot-semantic-deprecated");
        Themed t{.all = true};
        bool said_comment = false, is_comment = false;
        const auto one = [&](el::Value f) {
            if (!el::symbolp(f) || el::nilp(f)) { t.all = false; return; }
            const std::string_view n = el::symbol_name(f);
            if (f == q_comment) said_comment = true;
            else if (f == q_old) t.deprecated = true;
            else if (n.starts_with("font-lock-")) is_comment |= syntax_of_symbol(f) == core::Syntax::comment;
            else if (!n.starts_with("eglot-semantic-")) t.all = false;
        };
        if (el::consp(face)) for (el::Value l = face; el::consp(l) && t.all; l = el::XCDR(l)) one(el::XCAR(l));
        else one(face);
        t.inactive = t.all && said_comment && !is_comment;
        return t;
    }
    /// A `face' property value (a face, a list of faces, an anonymous face).
    [[nodiscard]] core::Syntax syntax_of(el::Value face) {
        if (el::nilp(face)) return core::Syntax::text;
        const bool inactive = themed(face).inactive;
        static const el::Value q_comment = el::intern("eglot-semantic-comment");
        if (el::symbolp(face)) return inactive ? core::Syntax::text : syntax_of_symbol(face);
        for (el::Value l = face; el::consp(l); l = el::XCDR(l)) {
            const el::Value f = el::XCAR(l);
            if (el::symbolp(f) && !el::nilp(f) && el::symbol_name(f)[0] != ':' && !(inactive && f == q_comment))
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
        if (const Themed t = font_lock_too ? Themed{} : themed(face); t.all) {
            fs.dim = t.inactive;
            fs.strike = t.deprecated;
        } else try {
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
        static const el::Value q_face = el::intern("face"), q_fontified = el::intern("fontified");
        const int last = std::min(mi.doc.line_count(), first + n);
        if (first >= last) return;
        const auto& runs = b->props.runs;
        std::vector<std::vector<core::SyntaxSpan>> spans(static_cast<std::size_t>(last - first)), meanwhile;
        if (mi.parsing) meanwhile = mi.doc.lexed(first, last - first);
        for (int l = first; l < last; ++l) {
            if (runs.empty()) break;
            const std::int64_t ls = mi.index.start_of(l);                 // 0-based char offset
            const std::string_view text = mi.doc.line(l);
            const std::int64_t le = ls + utf8_chars(text);
            auto& out = spans[static_cast<std::size_t>(l - first)];
            auto it = std::upper_bound(runs.begin(), runs.end(), ls, [](std::int64_t p, const el::PropRun& r) { return p < r.end; });
            // (Lisp coloured it, plain as it may be: the file's opening)
            if (!meanwhile.empty() && it != runs.end() && it->start <= ls && !el::nilp(el::textget(it->plist, q_fontified)))
                meanwhile[static_cast<std::size_t>(l - first)].clear();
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
        for (std::size_t k = 0; k < meanwhile.size(); ++k)
            if (spans[k].empty()) spans[k] = std::move(meanwhile[k]);
        mi.doc = mi.over ? mi.doc.with_syntax_over(first, std::move(spans)) : mi.doc.with_syntax(first, std::move(spans));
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
                static const el::Value q_lexer = el::intern("lexer"), q_parsing = el::intern("parsing");
                const bool lexer = nth(r, 8) == q_lexer;
                Mirror& mi = mirror_of(nth(r, 0), !lexer && !el::nilp(nth(r, 8)));
                mi.parsing = nth(r, 8) == q_parsing;
                // The language is the mode's where a small mode names it (Change
                // Language, a file with no ending), else the file's name's: as
                // it is now, not as it was when the buffer was first shown
                // (Save As gave an untitled buffer its name).
                {
                    const std::string hint = str(nth(r, 15)), file = str(nth(r, 2));
                    core::Lang want = hint.empty() ? core::Lang::plain : core::lang_named(hint);
                    if (want == core::Lang::plain) want = core::lang_for(file.empty() ? str(nth(r, 1)) : file);
                    if (want != mi.doc.lang()) {
                        Mirror fresh(utf8_text(el::native_of<el::BufferObj>(nth(r, 0))), want, mi.doc.external_syntax());
                        fresh.font_lock = mi.font_lock;
                        fresh.parsing = mi.parsing;
                        fresh.gen = mi.gen;
                        mi = std::move(fresh);
                    }
                }
                // ...but a file Emacs has no mode for (its grammar is still being built,
                // or nobody wrote one) is not left white: the mirror's lexer knows
                // its strings, numbers, comments and words until Lisp does. What Lisp
                // does colour there (a language server's semantic tokens) is drawn
                // over the lexer's colours, not instead of them.
                if ((lexer || el::nilp(nth(r, 8))) && mi.doc.lang() != core::Lang::plain) {
                    if (lexer && mi.doc.external_syntax()) {   // (it had a mode of Emacs's before this one)
                        Mirror fresh(utf8_text(el::native_of<el::BufferObj>(nth(r, 0))), mi.doc.lang(), false);
                        fresh.gen = mi.gen;
                        mi = std::move(fresh);
                    }
                    if (!mi.doc.external_syntax()) {
                        mi.font_lock = false;
                        mi.over = lexer;
                        continue;
                    }
                }
                mi.over = false;
                if (!mi.doc.external_syntax()) mi.doc = mi.doc.with_external_syntax();
                mi.font_lock = true;
            }
            for (el::Value w = nth(st, 2); el::consp(w); w = el::XCDR(w)) {
                const el::Value r = el::XCAR(w);
                auto* bo = el::native_of<el::BufferObj>(nth(r, 1));
                Mirror& mi = mirror_of(nth(r, 1));
                if (mi.font_lock || mi.over) {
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
                    // The lines sticky scroll pins over the window open the
                    // blocks its first line is in: drawn, yet never on screen,
                    // so Lisp is asked to colour them (once: until they change)
                    if (const int top = mi.pos(num(nth(r, 3), 1)).line; mi.font_lock && top > 0 && hidden.empty()) {
                        if (mi.pinned_top != top || mi.pinned_gen != mi.gen || !mi.pinned_done) {
                            mi.pinned = core::sticky_lines(mi.doc, top, tab_width_of(nth(r, 1)), 5);
                            mi.pinned_top = top;
                            mi.pinned_gen = mi.gen;
                            mi.pinned_done = true;
                            if (!mi.pinned.empty()) {
                                el::Value lines = Qnil;
                                for (auto it = mi.pinned.rbegin(); it != mi.pinned.rend(); ++it)
                                    lines = el::cons(el::make_fixnum(mi.index.start_of(*it) + 1), lines);
                                el::GcRoot keep_lines(lines);
                                static const el::Value fn = el::intern("eemacs--fontify-lines");
                                try { mi.pinned_done = !el::nilp(el::funcall_lisp(fn, {nth(r, 1), lines})); } catch (const el::LispSignal&) {}
                            }
                        }
                        for (const int li : mi.pinned) sync_faces(bo, mi, li, 1);
                    }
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
                if (const el::Value c = nth(r, 17); el::consp(c)) bv.encoding = str(el::XCAR(c)), bv.eol = static_cast<int>(num(el::XCDR(c)));
                bv.no_trailing = !el::nilp(nth(r, 11));
                bv.wrap = !el::nilp(nth(r, 13));
                if (el::symbolp(nth(r, 14)) && !el::nilp(nth(r, 14))) {
                    const std::string_view k = el::symbol_name(nth(r, 14));
                    bv.preview = k == "document", bv.picture = k == "picture", bv.table = k == "table", bv.pages = k == "pages", bv.media = k == "media";
                }
                if (el::symbolp(nth(r, 16)) && !el::nilp(nth(r, 16))) {
                    using Offer = eemacs::core::BufferView::Offer;
                    const std::string_view k = el::symbol_name(nth(r, 16));
                    bv.offer = k == "beside" ? Offer::beside : k == "shown" ? Offer::shown : k == "text" ? Offer::text : Offer::none;
                }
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
                                 : k == "occurrence" ? K::occurrence : k == "unused" ? K::unused
                                 : k == "deprecated" ? K::deprecated : k == "scope" ? K::scope
                                 : k == "face" ? K::face
                                 : K::search;
                    const auto a = mi.pos(num(nth(ov, 0), 1)), z = mi.pos(num(nth(ov, 1), 1));
                    std::uint16_t face = 0;
                    if (kind == K::face) {   // only what has a background is drawn
                        face = style_id(nth(ov, 3), true);
                        if (!face || !styles[face].has_bg) continue;
                    }
                    v.overlays.push_back({a.line, a.col, z.line, z.col, kind, face});
                }
                {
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
                    const int tab = tab_width_of(buf);
                    if (prev.map && prev.tab == tab && prev.edits == edits && prev.doc.same(mi.doc)) v.display = prev.map;
                    else prev = {edits, mi.doc, tab, v.display = core::DisplayMap::build(edits, mi.doc, tab)};
                }
                if (const el::Value fl = nth(r, 7); el::consp(fl)) {
                    v.mode_line = format_line(nth(fl, 0));
                    v.header_line = format_line(nth(fl, 1));
                    v.tab_line = format_line(nth(fl, 2));
                }
                v.scrolled = static_cast<int>(num(nth(r, 10)));
                if (el::fixnump(nth(r, 11))) v.bracket_depth = static_cast<int>(std::clamp<std::int64_t>(num(nth(r, 11)), 0, 60000));
                v.more_cursors = static_cast<int>(num(nth(r, 12)));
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
                if (const el::Value mk = nth(mb, 6); el::fixnump(mk)) v.mark = static_cast<int>(el::xfixnum(mk));
                if (const el::Value c = nth(mb, 3); el::consp(c)) {
                    v.completing = true;
                    v.total = static_cast<int>(num(nth(c, 0)));
                    v.selected = static_cast<int>(num(nth(c, 1), -1));
                    v.offset = static_cast<int>(num(nth(c, 2)));
                    v.category = str(nth(c, 3));
                    for (el::Value r = nth(c, 4); el::consp(r); r = el::XCDR(r)) {
                        const el::Value row = el::XCAR(r);
                        core::CandidateView cand{.text = str(nth(row, 0)), .annotation = str(nth(row, 1)),
                                               .keys = str(nth(row, 2))};
                        cand.recent = !el::nilp(nth(row, 4));
                        cand.title = str(nth(row, 5));
                        for (el::Value i = nth(row, 3); el::consp(i); i = el::XCDR(i))
                            cand.matches.push_back(static_cast<int>(num(el::XCAR(i))));
                        v.rows.push_back(std::move(cand));
                    }
                }
                s->minibuffer = std::move(v);
            }
            for (el::Value t = nth(st, 5); el::consp(t); t = el::XCDR(t))
                s->tabs.push_back({str(nth(el::XCAR(t), 0)), !el::nilp(nth(el::XCAR(t), 1)), !el::nilp(nth(el::XCAR(t), 2)),
                                   !el::nilp(nth(el::XCAR(t), 3))});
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
                if (el::stringp(nth(p, 5))) pv.doc = str(nth(p, 5));
                if (el::stringp(nth(p, 6))) pv.typed = str(nth(p, 6));
                s->popup = std::move(pv);
            }
            if (const el::Value f = nth(st, 11); el::consp(f))
                s->find = core::Snapshot::Find{.query = str(nth(f, 0)), .current = static_cast<int>(num(nth(f, 1))),
                                               .total = static_cast<int>(num(nth(f, 2))), .failing = !el::nilp(nth(f, 3)),
                                               .replace = el::stringp(nth(f, 4)) ? std::optional<std::string>(str(nth(f, 4)))
                                                                                 : std::nullopt,
                                               .replace_active = !el::nilp(nth(f, 5)), .asking = !el::nilp(nth(f, 6)),
                                               .in_selection = !el::nilp(nth(f, 7)),
                                               .note = el::stringp(nth(f, 8)) ? str(nth(f, 8)) : std::string(),
                                               .plain = !el::nilp(nth(f, 11)),
                                               .caret = el::fixnump(nth(f, 9)) ? static_cast<int>(num(nth(f, 9))) : -1,
                                               .mark = el::fixnump(nth(f, 10)) ? static_cast<int>(num(nth(f, 10))) : -1};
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
                s->frontend_requests = static_cast<int>(num(nth(ch, 2)));
                s->host_state = static_cast<int>(num(nth(ch, 5), -1));
                s->frontend_command = str(nth(ch, 3));
                for (el::Value r = nth(ch, 4); el::consp(r); r = el::XCDR(r))
                    if (const el::Value one = el::XCAR(r); el::consp(one))
                        s->shell_requests.emplace_back(static_cast<int>(num(el::XCAR(one))), str(el::XCDR(one)));
            }
            if (const el::Value hd = nth(st, 16); el::consp(hd))
                s->hover_doc = core::Snapshot::HoverDoc{.window = static_cast<int>(num(nth(hd, 0))),
                                                        .line = static_cast<int>(num(nth(hd, 1))),
                                                        .col = static_cast<int>(num(nth(hd, 2))),
                                                        .text = str(nth(hd, 3)),
                                                        .markdown = !el::nilp(nth(hd, 4))};
            if (const el::Value bl = nth(st, 17); el::consp(bl))
                s->blame = core::Snapshot::LineNote{.window = static_cast<int>(num(nth(bl, 0))),
                                                    .line = static_cast<int>(num(nth(bl, 1))),
                                                    .text = str(nth(bl, 2))};
            if (const el::Value sg = nth(st, 18); el::consp(sg))
                s->signature = core::Snapshot::Signature{.window = static_cast<int>(num(nth(sg, 0))),
                                                         .text = str(nth(sg, 1)),
                                                         .active_beg = static_cast<int>(num(nth(sg, 2), -1)),
                                                         .active_end = static_cast<int>(num(nth(sg, 3), -1))};
            if (s->signature)
                for (el::Value w = nth(st, 2); el::consp(w); w = el::XCDR(w))
                    if (const el::Value r = el::XCAR(w); num(nth(r, 0)) == s->signature->window && !el::nilp(nth(nth(st, 18), 4)))
                        s->signature->open = mirror_of(nth(r, 1)).pos(num(nth(nth(st, 18), 4), 1));
            s->beginner = !el::nilp(nth(st, 19));
            if (const el::Value z = nth(st, 20); el::consp(z)) {
                if (const el::Value p = nth(z, 0); el::consp(p)) {
                    using P = core::Snapshot::SidePanel;
                    P panel{.kind = str(nth(p, 0)), .title = str(nth(p, 1)), .empty = str(nth(p, 2)), .rows = {}, .buttons = {}};
                    for (el::Value l = nth(p, 3); el::consp(l); l = el::XCDR(l)) {
                        const el::Value r = el::XCAR(l);
                        const std::string_view k = el::symbolp(nth(r, 0)) ? el::symbol_name(nth(r, 0)) : "";
                        const std::string letter = str(nth(r, 4));
                        panel.rows.push_back({.kind = k == "header" ? P::Row::Kind::header : k == "file" ? P::Row::Kind::file : k == "leaf" ? P::Row::Kind::leaf
                                                      : k == "open" ? P::Row::Kind::open : k == "closed" ? P::Row::Kind::closed : P::Row::Kind::item,
                                              .depth = static_cast<int>(num(nth(r, 1))), .label = str(nth(r, 2)), .detail = str(nth(r, 3)),
                                              .letter = letter.empty() ? char{0} : letter[0],
                                              .check = static_cast<int>(num(nth(r, 5), -1)), .current = !el::nilp(nth(r, 6))});
                    }
                    for (el::Value l = nth(p, 4); el::consp(l); l = el::XCDR(l))
                        panel.buttons.push_back({str(nth(el::XCAR(l), 0)), !el::nilp(nth(el::XCAR(l), 1))});
                    s->panel = std::move(panel);
                }
                s->can_go_back = !el::nilp(nth(z, 1));
                s->can_go_forward = !el::nilp(nth(z, 2));
                s->debugging = !el::nilp(nth(z, 6));
                for (el::Value l = nth(z, 7); el::consp(l); l = el::XCDR(l))
                    for (auto& w : s->windows)
                        if (w.id == static_cast<int>(num(el::XCAR(el::XCAR(l)))))
                            for (el::Value t = el::XCDR(el::XCAR(l)); el::consp(t); t = el::XCDR(t)) {
                                if (!el::consp(el::XCAR(t))) { w.panel = true; continue; }
                                w.tabs.push_back({str(nth(el::XCAR(t), 0)), !el::nilp(nth(el::XCAR(t), 1)), !el::nilp(nth(el::XCAR(t), 2)),
                                                  !el::nilp(nth(el::XCAR(t), 3))});
                            }
                if (const el::Value f = nth(z, 3); s->find && el::consp(f)) {
                    s->find->match_case = !el::nilp(nth(f, 0));
                    s->find->whole_word = !el::nilp(nth(f, 1));
                    s->find->regexp = !el::nilp(nth(f, 2));
                }
                for (el::Value l = nth(z, 4); el::consp(l); l = el::XCDR(l))
                    for (auto& w : s->windows)
                        if (w.id == static_cast<int>(num(el::XCAR(el::XCAR(l)))))
                            for (el::Value f = el::XCDR(el::XCAR(l)); el::consp(f); f = el::XCDR(f))
                                w.folds.emplace_back(static_cast<int>(num(el::XCAR(el::XCAR(f)))), !el::nilp(el::XCDR(el::XCAR(f))));
                for (el::Value l = nth(z, 5); el::consp(l); l = el::XCDR(l))
                    for (auto& w : s->windows)
                        if (w.id == static_cast<int>(num(el::XCAR(el::XCAR(l)))))
                            for (el::Value f = el::XCDR(el::XCAR(l)); el::consp(f); f = el::XCDR(f))
                                w.debug.emplace_back(static_cast<int>(num(el::XCAR(el::XCAR(f)))), static_cast<int>(num(el::XCDR(el::XCAR(f)))));
                // the Extensions page: (TICK PAGE), PAGE only when it changed
                if (const el::Value x = nth(nth(z, 8), 1); el::consp(x)) {
                    auto ep = std::make_shared<core::Snapshot::Extensions>();
                    ep->tick = static_cast<std::uint64_t>(num(nth(nth(z, 8), 0)));
                    ep->query = str(nth(x, 0));
                    ep->filter = static_cast<int>(num(nth(x, 1)));
                    ep->selected = static_cast<int>(num(nth(x, 2)));
                    ep->note = str(nth(x, 3));
                    ep->count = str(nth(x, 4));
                    for (el::Value l = nth(x, 5); el::consp(l); l = el::XCDR(l)) {
                        const el::Value r = el::XCAR(l);
                        const std::string_view extra = el::symbolp(nth(r, 5)) && !el::nilp(nth(r, 5)) ? el::symbol_name(nth(r, 5)) : "";
                        ep->rows.push_back({.name = str(nth(r, 0)), .version = str(nth(r, 1)), .summary = str(nth(r, 2)),
                                            .source = str(nth(r, 3)), .state = static_cast<int>(num(nth(r, 4))),
                                            .extra = extra == "theme" ? 1 : extra == "switch" ? 2 : 0, .on = !el::nilp(nth(r, 6))});
                    }
                    for (el::Value l = nth(x, 6); el::consp(l); l = el::XCDR(l)) ep->filters.push_back(str(el::XCAR(l)));
                    extensions_page = std::move(ep);
                }
                // Find in Project: (TICK PAGE) likewise; its rows only when they changed
                if (const el::Value x = nth(nth(z, 9), 1); el::consp(x)) {
                    auto fp = std::make_shared<core::Snapshot::FindPage>();
                    fp->tick = static_cast<std::uint64_t>(num(nth(nth(z, 9), 0)));
                    fp->query = str(nth(x, 0)), fp->replace = str(nth(x, 1)), fp->files = str(nth(x, 2));
                    fp->field = static_cast<int>(num(nth(x, 3))), fp->at = static_cast<int>(num(nth(x, 4)));
                    fp->all = !el::nilp(nth(x, 5));
                    fp->match_case = !el::nilp(nth(x, 6)), fp->whole_word = !el::nilp(nth(x, 7)), fp->regexp = !el::nilp(nth(x, 8));
                    fp->replacing = !el::nilp(nth(x, 9));
                    fp->scope = str(nth(x, 10)), fp->note = str(nth(x, 11));
                    fp->selected = static_cast<int>(num(nth(x, 12)));
                    fp->rows_tick = static_cast<std::uint64_t>(num(nth(x, 13)));
                    if (const el::Value rows = nth(x, 14); el::consp(rows) || el::nilp(rows)) {
                        auto out = std::make_shared<std::vector<core::Snapshot::FindPage::Row>>();
                        core::Lang lang = core::Lang::plain;
                        for (el::Value l = rows; el::consp(l); l = el::XCDR(l)) {
                            const el::Value r = el::XCAR(l);
                            core::Snapshot::FindPage::Row row{.file = num(nth(r, 0)) == 0, .text = str(nth(r, 1)), .detail = str(nth(r, 2)),
                                                              .closed = !el::nilp(nth(r, 3)), .spans = {}};
                            for (el::Value sp = nth(r, 4); el::consp(sp); sp = el::XCDR(sp))
                                row.spans.emplace_back(static_cast<int>(num(nth(el::XCAR(sp), 0))), static_cast<int>(num(nth(el::XCAR(sp), 1))));
                            if (row.file) lang = core::lang_for(std::string_view(row.text).substr(row.text.rfind('/') + 1));
                            else row.colours = core::colours_of(lang, row.text);
                            out->push_back(std::move(row));
                        }
                        fp->rows = std::move(out);
                    } else if (find_page) fp->rows = find_page->rows;
                    find_page = std::move(fp);
                }
                for (el::Value l = nth(z, 10); el::consp(l); l = el::XCDR(l)) {
                    const el::Value r = el::XCAR(l);
                    for (auto& w : s->windows)
                        if (w.id == static_cast<int>(num(nth(r, 0))))
                            w.web = core::WindowView::Web{str(nth(r, 1)), str(nth(r, 2)), !el::nilp(nth(r, 3)), !el::nilp(nth(r, 4)),
                                                          !el::nilp(nth(r, 5)), str(nth(r, 6))};
                }
                for (el::Value l = nth(z, 11); el::consp(l); l = el::XCDR(l))   // the bars over apps
                    for (auto& w : s->windows)
                        if (w.id == static_cast<int>(num(el::XCAR(el::XCAR(l)))))
                            for (el::Value b = el::XCDR(el::XCAR(l)); el::consp(b); b = el::XCDR(b)) {
                                const el::Value r = el::XCAR(b);
                                w.app_bar.push_back({str(nth(r, 0)), str(nth(r, 1)), str(nth(r, 4)), !el::nilp(nth(r, 2)), !el::nilp(nth(r, 3))});
                            }
            }
            s->extensions = extensions_page;
            s->find_page = find_page;
            // (only when a key typed now starts a command: not while one reads its own keys)
            if (const el::Value pk = nth(st, 21); el::consp(pk) && el::stringp(el::XCAR(pk)) && between_commands()) {
                s->plain_chars = str(el::XCAR(pk));
                s->plain_erase = !el::nilp(el::XCDR(pk));
            }
            for (el::Value c = nth(st, 12); el::consp(c); c = el::XCDR(c)) {
                const el::Value cf = el::XCAR(c);
                s->child_frames.push_back({.window = static_cast<int>(num(nth(cf, 0))),
                                           .left = static_cast<int>(num(nth(cf, 1))), .top = static_cast<int>(num(nth(cf, 2))),
                                           .width = static_cast<int>(num(nth(cf, 3))), .height = static_cast<int>(num(nth(cf, 4))),
                                           .border = static_cast<int>(num(nth(cf, 5), 1)),
                                           .anchor = static_cast<int>(num(nth(nth(cf, 6), 0))),
                                           .dx = static_cast<int>(num(nth(nth(cf, 6), 1))),
                                           .dy = static_cast<int>(num(nth(nth(cf, 6), 2)))});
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
        core::keylat::published(popped);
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
    /// eemacs's own Lisp, over Emacs's. It is kept in the snapshot, so a module may do nothing
    /// as it is loaded that is this process's alone: that goes in `eemacs--at-start-hook'.
    void preload() {
        if (rt->eval_to_string("(and (fboundp 'advice-add) (fboundp 'add-variable-watcher))") != "t") return;   // no Emacs: body says so
        rt->eval("(setq noninteractive nil)");
        // nothing a key asks of a parser waits for it (elispp: treesit_ensure_parsed)
        rt->eval("(setq treesit-defer-slow-parses t)");
        // an interactive Emacs fontifies: global-font-lock-mode's default
        // was computed while batch (noninteractive) loaded it
        rt->eval("(unless (getenv \"EEMACS_NO_FONT_LOCK\") (global-font-lock-mode 1))");
        rt->eval("(defvar eemacs--at-start-hook nil \"What each start does of its own: it is not in the snapshot.\")"
                 "(defun eemacs--at-start () (run-hooks 'eemacs--at-start-hook))");
        // a fault in one is a broken build, not a missing Emacs, so say which
        // file and the error (startup then fails)
        for (std::size_t i = 0; i < k_driver_count; ++i) {
            try {
                rt->eval(k_drivers[i].source);
            } catch (const el::LispSignal& e) {
                std::fprintf(stderr, "eemacs: %s failed to load: %s\n", k_drivers[i].name,
                             rt->eval_to_string("(error-message-string (quote " + rt->prin1(el::cons(e.sym, e.data)) + "))").c_str());
                throw;
            }
        }
        rt->eval("(provide 'eemacs-preloaded)");
        if (!g_preload_lisp.empty()) rt->eval(g_preload_lisp);
    }
    int body() {
        open_heap();
        stall::watch();
        try {
            // MAYAG_STARTUP=1: where the engine's own start goes
            const auto t0 = std::chrono::steady_clock::now();
            const bool timed = [] { const char* v = std::getenv("MAYAG_STARTUP"); return v && *v && *v != '0'; }();
            const auto mark = [&](const char* what) {
                if (timed) std::fprintf(stderr, "eemacs: engine  %8.1f ms  %s\n",
                                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), what);
            };
            rt->bootstrap();   // Emacs's own Lisp and eemacs's (preload), out of the snapshot of the first start
            el::gc_defer_to_idle = true;   // collect between commands, not during them
            if (rt->eval_to_string("(featurep 'eemacs-preloaded)") != "t") {
                std::lock_guard lk(m);
                state = State::failed;
                cv.notify_all();
                return 1;
            }
            mark("bootstrap (the snapshot of Emacs's own Lisp, and eemacs's)");
            rt->eval("(eemacs--at-start)");   // what is this process's: its PATH, the time
            mark("eemacs's Lisp");
            rt->add_buffer_observer(this);
            {
                std::lock_guard lk(m);
                state = State::running;
            }
            cv.notify_all();
            // The top level. Only `kill-emacs' ends it: whatever else comes out of the
            // command loop (an error raised while an error was being reported, a throw
            // to a tag nobody catches) is said, and the loop is entered again. An editor
            // that vanishes with the work in it because a command failed is the worst bug
            // there is.
            for (int escapes = 0;; ++escapes) {
                std::string why;
                try {
                    rt->eval("(eemacs--command-loop)");
                    break;
                } catch (const KillEmacs&) {
                    throw;
                } catch (const el::LispSignal& e) {
                    why = rt->eval_to_string("(error-message-string (quote " + rt->prin1(el::cons(e.sym, e.data)) + "))");
                } catch (const el::LispThrow& t) {
                    why = "No catch for " + rt->prin1(t.tag);
                }
                std::fprintf(stderr, "eemacs: back at the top level: %s\n", why.c_str());
                if (escapes > 200) break;   // (something is throwing at every turn: nothing to go back to)
                try {
                    rt->eval("(ignore-errors (when (> (minibuffer-depth) 0) (abort-minibuffers)))");
                } catch (...) {}
                try {
                    rt->call("message", {el::make_string_auto("%s"), el::make_string_auto(why)});
                } catch (...) {}
                dirty = true;
            }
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
            o.preload = [this] { preload(); };
            o.preload_key = "eemacs" + g_preload_lisp;   // (its own Lisp is in the program, which the snapshot is of)
            elispp::Runtime runtime(o, this);
            rt = &runtime;
            runtime.run([this] {
                raise_lisp_thread();   // here: the runtime runs Lisp on a thread of its own
                const int rc = body();
                stall::g_watched = false;
                return rc;
            });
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
    else {
        // it still runs, over statics exit() is about to destroy: leave without that
        impl_->thread.detach();
        (void)impl_.release();
#ifdef __GLIBC__
        ::on_exit([](int rc, void*) { std::fflush(nullptr); std::_Exit(rc); }, nullptr);
#else
        std::atexit([] { std::fflush(nullptr); std::_Exit(0); });
#endif
    }
}

bool Engine::ok() { return impl_->wait_started(); }

core::InitResult Engine::run_init(const std::filesystem::path& file) {
    if (!ok()) return {};
    return impl_->on_lisp([&] { return impl_->run_init(file); });
}

std::uint64_t Engine::send(const Key& k) {
    const auto seq = impl_->push(k, "a key");
    core::keylat::sent(seq);
    return seq;
}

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
    std::string label = source.substr(0, 80);
    // (the frame's notes on what it was asked, awaiting_frame, are no click: no pause ends with them)
    const bool input = !source.starts_with("(setq eemacs--frontend-answer");
    return impl_->push(Impl::Job([this, input, src = std::move(source)] {
        const auto said = impl_->messages;
        impl_->guarded([&] { (void)impl_->rt->eval(src); });
        if (!input) return;
        // a click is input: the pause it ends, and the one after it, count as a key's
        impl_->guarded([&] {
            static const el::Value moved = el::intern("eemacs--moved-p");
            if (el::nilp(el::xsymbol(moved)->function) || el::nilp(el::funcall_lisp(moved, {}))) return;
            if (impl_->messages == said) impl_->clear_message();   // what was said before it, as at a key
            if (el::current_idle_seconds() >= 0) {
                el::timer_stop_idle();
                el::timer_start_idle();
            }
        });
    }), std::move(label));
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
    void send(const Key& k) override { all = keyed = e.send(k); }
    void type(std::string_view utf8) override { if (const auto seq = e.type(utf8)) all = keyed = seq; }
    [[nodiscard]] std::uint64_t keys_sent() const override { return keyed; }
    [[nodiscard]] std::uint64_t sent() const override { return all; }
    std::uint64_t keyed = 0, all = 0;
    std::shared_ptr<const Snapshot> snapshot() const override { return e.snapshot(); }
    void resize(int columns, int lines, int text_columns, int text_left) override { e.resize(columns, lines, text_columns, text_left); }
    void set_on_publish(std::function<void()> f) override { e.set_on_publish(std::move(f)); }
    void post(std::string lisp) override { all = e.post(std::move(lisp)); }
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

bool js_name_char(std::uint32_t c) {
    el::Value args[] = {el::make_fixnum(static_cast<std::int64_t>(c)), el::intern("general-category")};
    const el::Value v = el::funcall(el::intern("get-char-code-property"), args, 2);
    if (!el::symbolp(v)) return false;
    static constexpr std::string_view kKinds[] = {"Lu", "Ll", "Lt", "Lm", "Lo", "Nl", "Mn", "Mc", "Nd", "Pc"};
    return std::ranges::find(kKinds, el::symbol_name(v)) != std::end(kKinds);
}

} // namespace eemacs::elisp
