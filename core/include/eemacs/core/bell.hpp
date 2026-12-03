#pragma once
// eemacs::core — a doorbell between threads. The engine rings it when it
// publishes (EngineLink::set_on_publish, on the Lisp thread); a frontend's
// task waits on it and wakes its loop. Both frontends use this one.

#include <condition_variable>
#include <mutex>
#include <stop_token>

namespace eemacs::core {

/// ring() from anywhere; wait() returns once it rang (rings while nobody
/// waits coalesce into one) or false on stop.
struct Bell {
    std::mutex                  m;
    std::condition_variable_any cv;
    bool                        rung = false;
    void ring() {
        { std::lock_guard lk(m); rung = true; }
        cv.notify_one();
    }
    bool wait(std::stop_token st) {
        std::unique_lock lk(m);
        if (!cv.wait(lk, st, [&] { return rung; })) return false;
        rung = false;
        return true;
    }
};

} // namespace eemacs::core
