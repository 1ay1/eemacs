#pragma once
// eemacs::core::keylat — EEMACS_KEYLAT=1: where a key's time goes, a line a
// key on stderr, from the frame reading it to the frame having Lisp's answer:
//
//   key 812 at 332843.8898: queued 0.04  lisp 1.21  woke 0.09  folded 0.71  = 2.05 ms  (drawn in its own frame)
//
// queued  until Lisp took it up (it was in something else: a server's
//         answer, a timer)
// lisp    the command, its hooks and the frame Lisp made of it
// woke    until the window's thread heard of that frame
// folded  the frame made part of what is drawn (drawing follows: mayag's
//         MAYAG_SLOW_MS and MAYAG_PHOTON=3 say that part, on the same clock)
// One key at a time: the first not yet answered. "drawn in its own frame":
// the window put the letter in the text itself, in the frame the key came
// in (ahead.cpp); the rest of the line is then how long Lisp's own frame of
// it took, which nobody waited for.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace eemacs::core::keylat {

inline std::atomic<std::uint64_t> g_seq{0};
inline std::atomic<std::int64_t>  g_sent{0}, g_taken{0}, g_published{0};
inline std::atomic<bool>          g_ahead{false};

[[nodiscard]] inline bool on() noexcept {
    static const bool v = [] { const char* e = std::getenv("EEMACS_KEYLAT"); return e && *e && *e != '0'; }();
    return v;
}
[[nodiscard]] inline std::int64_t now() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
/// The window's thread sent key `seq`.
inline void sent(std::uint64_t seq) noexcept {
    if (!on() || g_seq.load(std::memory_order_relaxed) != 0) return;
    g_sent.store(now(), std::memory_order_relaxed);
    g_taken.store(0, std::memory_order_relaxed);
    g_published.store(0, std::memory_order_relaxed);
    g_ahead.store(false, std::memory_order_relaxed);
    g_seq.store(seq, std::memory_order_release);
}
/// ... and drew it itself, without waiting for Lisp.
inline void ahead(std::uint64_t seq) noexcept {
    if (on() && g_seq.load(std::memory_order_acquire) == seq) g_ahead.store(true, std::memory_order_relaxed);
}
/// Lisp took `seq` off its queue.
inline void taken(std::uint64_t seq) noexcept {
    if (on() && g_seq.load(std::memory_order_acquire) == seq) g_taken.store(now(), std::memory_order_relaxed);
}
/// Lisp published a frame that has every key up to `seq`.
inline void published(std::uint64_t seq) noexcept {
    if (!on()) return;
    const auto want = g_seq.load(std::memory_order_acquire);
    if (want != 0 && seq >= want && g_published.load(std::memory_order_relaxed) == 0) g_published.store(now(), std::memory_order_release);
}
/// The window's thread, around folding a frame in: `woke` when it began.
inline void folded(std::int64_t woke) noexcept {
    if (!on() || g_seq.load(std::memory_order_acquire) == 0) return;
    const auto pub = g_published.load(std::memory_order_acquire);
    if (pub == 0 || pub > woke) return;   // this frame is from before the key
    const auto s = g_sent.load(std::memory_order_relaxed), t = g_taken.load(std::memory_order_relaxed), end = now();
    const auto ms = [](std::int64_t a, std::int64_t b) { return static_cast<double>(b - a) / 1e6; };
    std::fprintf(stderr, "key %llu at %.4f: queued %.2f  lisp %.2f  woke %.2f  folded %.2f  = %.2f ms%s\n",
                 static_cast<unsigned long long>(g_seq.load(std::memory_order_relaxed)), static_cast<double>(s) / 1e9, ms(s, t ? t : pub),
                 ms(t ? t : pub, pub), ms(pub, woke), ms(woke, end), ms(s, end),
                 g_ahead.load(std::memory_order_relaxed) ? "  (drawn in its own frame)" : "");
    g_seq.store(0, std::memory_order_release);
}

} // namespace eemacs::core::keylat
