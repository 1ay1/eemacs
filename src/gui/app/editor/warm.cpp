// eemacs::app — warm.hpp.

#include "editor/warm.hpp"

#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

namespace eemacs::app {

namespace {

using clock_ = std::chrono::steady_clock;

[[nodiscard]] std::int64_t now_ns() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(clock_::now().time_since_epoch()).count();
}

#if defined(__linux__)
/// Is the computer running from its own battery? (A mouse's or a headset's
/// battery is a "Device": not that.)
[[nodiscard]] bool on_battery() {
    namespace fs = std::filesystem;
    std::error_code ec;
    for (fs::directory_iterator it("/sys/class/power_supply", ec), end; !ec && it != end; it.increment(ec)) {
        const auto read = [&](const char* name) {
            std::ifstream f(it->path() / name);
            std::string s;
            std::getline(f, s);
            return s;
        };
        if (read("type") == "Battery" && read("scope") != "Device" && read("status") == "Discharging") return true;
    }
    return false;
}

struct Spinners {
    std::mutex              m;
    std::condition_variable cv;
    std::atomic<std::int64_t> until{0};   // spin while the clock is before this
    std::atomic<bool>       battery{false};
    std::int64_t            battery_read = 0;
    std::jthread            threads[2];

    Spinners() {
        for (auto& t : threads)
            t = std::jthread([this](std::stop_token st) {
                // below every other thread of the machine: it runs only on a core with nothing to do
                sched_param none{};
                (void)pthread_setschedparam(pthread_self(), SCHED_IDLE, &none);
                std::stop_callback wake(st, [this] { cv.notify_all(); });
                while (!st.stop_requested()) {
                    {
                        std::unique_lock lk(m);
                        cv.wait(lk, [&] { return st.stop_requested() || now_ns() < until.load(std::memory_order_relaxed); });
                    }
                    while (!st.stop_requested() && now_ns() < until.load(std::memory_order_relaxed))
                        for (int i = 0; i < 4096; ++i) {
#if defined(__x86_64__) || defined(__i386__)
                            __builtin_ia32_pause();
#else
                            std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
                        }
                }
            });
    }

    void touch() {
        const std::int64_t now = now_ns();
        if (g_warm_mode.load(std::memory_order_relaxed) == static_cast<int>(Warm::on_mains)) {
            if (now - battery_read > 30'000'000'000LL || battery_read == 0) {   // looked at twice a minute at most
                battery_read = now;
                battery.store(on_battery(), std::memory_order_relaxed);
            }
            if (battery.load(std::memory_order_relaxed)) return;
        }
        const bool asleep = until.load(std::memory_order_relaxed) <= now;
        until.store(now + 350'000'000LL, std::memory_order_relaxed);   // a typist's keys are closer together than this
        if (asleep) {
            { std::lock_guard lk(m); }
            cv.notify_all();
        }
    }
};
#endif

} // namespace

void warm_touch() noexcept {
#if defined(__linux__)
    if (!g_warm_allowed.load(std::memory_order_relaxed) || g_warm_mode.load(std::memory_order_relaxed) == static_cast<int>(Warm::off)) return;
    static Spinners spinners;   // the UI thread's, made at the first key
    spinners.touch();
#endif
}

} // namespace eemacs::app
