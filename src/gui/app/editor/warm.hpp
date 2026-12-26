#pragma once
// eemacs::app — a key shows sooner on a processor that is already at speed.
//
// An idle desktop parks its cores at their lowest frequency, and a core takes
// several milliseconds of work to come back up: the same keystroke measured
// 6.9 ms from key to frame on an idle 12400F and 1.6 ms on a busy one. So
// while keys arrive (and for a moment after) two threads spin at the lowest
// priority there is. They never delay anything (SCHED_IDLE runs only when a
// core has nothing else), they keep two cores awake, and the scheduler wakes
// the UI and Lisp threads on exactly such cores.
//
// It costs power while you type, so it is a setting (Keyboard > Instant
// typing), by default not on battery; nothing spins while you read.

#include <atomic>
#include <chrono>
#include <cstdint>

namespace eemacs::app {

enum class Warm : int { off, on_mains, always };

/// Set by the real program only (a test must not start threads that spin).
inline std::atomic<bool> g_warm_allowed{false};
inline std::atomic<int>  g_warm_mode{static_cast<int>(Warm::on_mains)};

/// A key was pressed: keep the cores warm for a little longer.
void warm_touch() noexcept;

} // namespace eemacs::app
