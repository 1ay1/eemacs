// eemacs::app — the project's folders, watched (watch.hpp).

#include "editor/watch.hpp"

#include <algorithm>
#include <atomic>
#include <map>

#include <eemacs/core/remote.hpp>

namespace eemacs::app::watch {

namespace {

/// The folders on a server, told to its helper every time (a connection made
/// again knows nothing of the last one's); what is left is this computer's.
[[nodiscard]] std::vector<std::string> watch_far(std::vector<std::string> dirs) {
    std::map<std::string, std::vector<std::string>> far;
    std::erase_if(dirs, [&](const std::string& d) {
        const auto at = eemacs::core::remote::place(d);
        if (at) far[at->host].push_back(at->path);
        return at.has_value();
    });
    for (const auto& [host, paths] : far) eemacs::core::remote::watch(host, paths);
    return dirs;
}

} // namespace

} // namespace eemacs::app::watch

#ifdef __linux__

#include <chrono>
#include <cstdint>
#include <mutex>
#include <set>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <poll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <unistd.h>

namespace eemacs::app::watch {

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::uint32_t kEvents = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_CLOSE_WRITE | IN_ONLYDIR | IN_DONT_FOLLOW;
constexpr std::size_t   kMost = 8192;   // the system lends every program of this user so many between them

std::mutex               g_mu;
std::vector<std::string> g_dirs;         // (g_mu)
bool                     g_new = false;  // (g_mu)
std::atomic<bool>        g_far{false};   // something changed in a server's project

/// Rung when the folders change, or to stop. Lives as long as the program.
int bell() {
    static const int fd = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    return fd;
}
void ring() {
    const std::uint64_t one = 1;
    (void)!::write(bell(), &one, sizeof one);
}

} // namespace

void folders(std::vector<std::string> dirs) {
    if (dirs.size() > kMost) dirs.resize(kMost);
    dirs = watch_far(std::move(dirs));
    {
        std::lock_guard lk(g_mu);
        if (dirs == g_dirs) return;
        g_dirs = std::move(dirs);
        g_new = true;
    }
    ring();
}

void run(std::stop_token st, const std::function<void()>& changed) {
    const int in = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (in < 0 || bell() < 0) {
        if (in >= 0) ::close(in);
        return;
    }
    std::stop_callback stop(st, ring);
    eemacs::core::remote::on_changed([] { g_far.store(true); ring(); });
    {
        std::lock_guard lk(g_mu);
        g_new = true;   // (a run before this one had them)
    }
    std::unordered_map<std::string, int> watched;
    bool pending = false;
    Clock::time_point first{}, last{};
    while (!st.stop_requested()) {
        std::vector<std::string> dirs;
        bool fresh = false;
        {
            std::lock_guard lk(g_mu);
            if ((fresh = std::exchange(g_new, false))) dirs = g_dirs;
        }
        if (fresh) {
            const std::set<std::string_view> want(dirs.begin(), dirs.end());
            std::erase_if(watched, [&](const auto& w) {
                if (want.contains(w.first)) return false;
                ::inotify_rm_watch(in, w.second);
                return true;
            });
            for (const auto& d : dirs)
                if (!watched.contains(d))
                    if (const int id = ::inotify_add_watch(in, d.c_str(), kEvents); id >= 0) watched.emplace(d, id);
        }
        int wait = -1;
        if (pending) {
            using std::chrono::milliseconds;
            const auto due = std::min(last + milliseconds(200), first + milliseconds(1000));
            wait = static_cast<int>(std::max<std::int64_t>(0, std::chrono::ceil<milliseconds>(due - Clock::now()).count()));
            if (wait == 0) {
                pending = false;
                changed();
                continue;
            }
        }
        pollfd fds[2] = {{in, POLLIN, 0}, {bell(), POLLIN, 0}};
        if (::poll(fds, 2, wait) <= 0) continue;
        if (fds[1].revents & POLLIN) {
            std::uint64_t n;
            (void)!::read(bell(), &n, sizeof n);
            if (g_far.exchange(false)) {
                last = Clock::now();
                if (!std::exchange(pending, true)) first = last;
            }
        }
        if (!(fds[0].revents & POLLIN)) continue;
        alignas(inotify_event) char buf[16 * 1024];
        for (ssize_t n; (n = ::read(in, buf, sizeof buf)) > 0;)
            for (ssize_t at = 0; at < n;) {
                const auto& e = *reinterpret_cast<const inotify_event*>(buf + at);
                at += static_cast<ssize_t>(sizeof(inotify_event) + e.len);
                const std::string_view name = e.len ? std::string_view(e.name) : std::string_view{};
                if (e.mask & IN_IGNORED) {   // the folder went: made again, it is watched again
                    std::erase_if(watched, [&](const auto& w) { return w.second == e.wd; });
                    continue;
                }
                // lock files and an editor's scratch: gone before anyone looks
                if (name.ends_with(".lock") || name.starts_with(".#") || (name.starts_with("#") && name.ends_with("#")) || name.ends_with("~")) continue;
                last = Clock::now();
                if (!std::exchange(pending, true)) first = last;
            }
    }
    eemacs::core::remote::on_changed({});
    ::close(in);
}

} // namespace eemacs::app::watch

#else

namespace eemacs::app::watch {
void folders(std::vector<std::string> dirs) { (void)watch_far(std::move(dirs)); }
void run(std::stop_token, const std::function<void()>& changed) { eemacs::core::remote::on_changed(changed); }
} // namespace eemacs::app::watch

#endif
