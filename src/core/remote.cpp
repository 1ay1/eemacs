// eemacs::core::remote — one link a host (remote.hpp). The other end is remote_helper.py.
//
// A thread a link reads and writes its pipes; everything else meets it under
// the link's lock. What is known: folders, each a map of its names, true for
// as long as the helper watches the folder (it tells every change, before the
// answer to whatever made it), or for two seconds where nothing can (a network
// disk, a Mac).

#include <eemacs/core/remote.hpp>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace eemacs::core::remote {

namespace {

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
#endif
constexpr char k_helper[] = {
#embed "remote_helper.py"
};
constexpr char k_hub[] = {
#embed "remote_hub.py"
};
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr std::size_t      kPiece = 1u << 20;
constexpr std::size_t      kAhead = 4u << 20;   // a file no longer than this is read before it is asked for
constexpr auto             kUnwatched = 2s;
constexpr std::string_view kHello{"\0eemacs-helper-1\0", 17};
constexpr std::string_view kNoPython{"\0eemacs-no-python\0", 18};

// What the host runs: the first Python there is, reading the helper from its input. (In single quotes, with
// none inside: every login shell passes it on as it is.)
constexpr std::string_view kStart =
    "exec /bin/sh -c 'for p in python3 /usr/libexec/platform-python /usr/local/bin/python3 /opt/homebrew/bin/python3 "
    "python3.13 python3.12 python3.11 python3.10 python3.9 python3.8 python3.7 python3.6; do "
    "if command -v \"$p\" >/dev/null 2>&1 && \"$p\" -c \"import sys; sys.exit(sys.version_info < (3, 6))\" </dev/null >/dev/null 2>&1; then "
    "exec \"$p\" -c \"import sys; b = sys.stdin.buffer; n = int(b.readline()); exec(compile(b.read(n), \\\"eemacs-helper\\\", \\\"exec\\\"))\"; "
    "fi; done; printf \"\\000eemacs-no-python\\000\"'";

void put_u32(std::string& out, std::size_t n) {
    for (const int s : {24, 16, 8, 0}) out += static_cast<char>(n >> s & 0xFF);
}
[[nodiscard]] std::size_t get_u32(std::string_view b) {
    std::size_t n = 0;
    for (int i = 0; i < 4; ++i) n = n << 8 | static_cast<unsigned char>(b[static_cast<std::size_t>(i)]);
    return n;
}

template <class T> [[nodiscard]] T number(std::string_view s, T fallback = {}) {
    T v = fallback;
    (void)std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

[[nodiscard]] Record parse(std::string_view s) {
    Record r;
    if (s.empty()) return r;
    std::string_view f[14];
    for (int i = 0; i < 13; ++i) {
        const auto t = s.find('\t');
        f[i] = s.substr(0, t);
        s = t == std::string_view::npos ? std::string_view() : s.substr(t + 1);
    }
    r.mode = number<std::uint32_t>(f[0]);
    r.follow = number<std::uint32_t>(f[1]);
    r.links = number<std::int64_t>(f[2]);
    r.uid = number<std::int64_t>(f[3]);
    r.gid = number<std::int64_t>(f[4]);
    r.size = number<std::int64_t>(f[5]);
    r.modified = number<std::int64_t>(f[6]);
    r.changed = number<std::int64_t>(f[7]);
    r.accessed = number<std::int64_t>(f[8]);
    r.inode = number<std::uint64_t>(f[9]);
    r.device = number<std::uint64_t>(f[10]);
    r.user = f[11];
    r.group = f[12];
    r.target = s;
    return r;
}

/// No slash at the end (but "/"), none doubled.
[[nodiscard]] std::string tidy(std::string_view p) {
    std::string out;
    for (const char c : p)
        if (c != '/' || out.empty() || out.back() != '/') out += c;
    while (out.size() > 1 && out.back() == '/') out.pop_back();
    return out.empty() ? "/" : out;
}
[[nodiscard]] std::string parent(const std::string& p) {
    const auto at = p.rfind('/');
    return at == 0 || at == std::string::npos ? "/" : p.substr(0, at);
}
[[nodiscard]] std::string_view base(std::string_view p) { return p.substr(p.rfind('/') + 1); }
[[nodiscard]] std::string under(const std::string& dir, std::string_view name) {
    return (dir == "/" ? dir : dir + "/") + std::string(name);
}

struct Folder {
    bool   watched = false, big = false;
    bool   none = false;   // it can't be read: `error` says why
    int    error = 0;
    Record self;
    std::map<std::string, Record, std::less<>> names;
    std::map<std::string, std::pair<Record, Clock::time_point>, std::less<>> asked;   // big: the names asked about
    Clock::time_point read{};
    [[nodiscard]] bool fresh() const { return watched || Clock::now() - read < kUnwatched; }
};

struct Ahead { std::string record; std::shared_ptr<const std::string> bytes; Clock::time_point read{}; };

struct Waiting {
    bool  done = false;
    Reply reply;
    std::function<void(Reply)> then;
    Clock::time_point asked = Clock::now();
    bool  quick = false;   // its time is the network's
};

} // namespace

// ── the link ────────────────────────────────────────────────────────────

namespace {

std::mutex g_mu;   // the table and the listeners
std::function<void(const std::string&, State)> g_on_state;
std::function<void()>                          g_on_changed;

struct Link : std::enable_shared_from_this<Link> {
    std::string              host;
    std::vector<std::string> ssh;
    pid_t pid = -1;
    int   to = -1, from = -1, said = -1;
    int   bell[2] = {-1, -1};

    std::mutex              m;
    std::condition_variable cv;
    State                   state = State::connecting;
    bool                    leaving = false;
    std::string             why;
    std::deque<std::string> out;       // to be written
    std::uint64_t           next = 1;
    std::map<std::uint64_t, std::shared_ptr<Waiting>> waiting;
    Info                    info;
    std::vector<std::string> env;
    std::unordered_map<std::string, std::string> programs;   // name → its folder
    std::unordered_map<std::string, Folder> folders;
    std::set<std::string>   reading;   // folders asked for and not here yet
    std::unordered_map<std::string, Ahead> ahead;
    std::set<std::string>   ahead_asked;
    std::set<std::string>   ahead_changed;   // of those, the ones that changed while they were read: what comes is old
    std::set<std::string>   project;

    std::mutex  hub_m;                    // one at a time: the way to the terminals there
    std::string hub;                      // (hub_m) the socket here that leads to them, once there is one
    bool        no_hub = false;           // (hub_m) it was tried, and can't be

    ~Link() {
        for (const int fd : {to, from, said, bell[0], bell[1]})
            if (fd >= 0) ::close(fd);
    }

    void ring() const { (void)!::write(bell[1], "x", 1); }

    // (m held)
    std::uint64_t queue(const std::vector<std::string>& request, std::shared_ptr<Waiting> w) {
        const std::uint64_t id = next++;
        std::string body;
        const auto add = [&](std::string_view f) { put_u32(body, f.size()); body += f; };
        add(std::to_string(id));
        for (const auto& f : request) add(f);
        std::string head;
        put_u32(head, body.size());
        const std::string& what = request.front();
        if (w) {
            w->quick = body.size() < 4096 && (what == "ping" || what == "stat" || what == "access");
            waiting.emplace(id, std::move(w));
        }
        out.push_back(std::move(head));
        out.push_back(std::move(body));
        ring();
        return id;
    }

    // ── what is told ──
    void told(std::vector<std::string>& f, bool& project_changed) {   // (m held)
        const std::string& what = f[1];
        if (what == "hello" && f.size() >= 11) {
            info.home = f[2];
            info.user = f[3];
            info.node = f[4];
            info.system = f[5];
            info.machine = f[6];
            info.shell = f[7];
            info.uid = number<std::int64_t>(f[8], -1);
            for (std::string_view g = f[9]; !g.empty();) {
                const auto sp = g.find(' ');
                info.groups.push_back(number<std::int64_t>(g.substr(0, sp)));
                g = sp == std::string_view::npos ? std::string_view() : g.substr(sp + 1);
            }
            state = State::up;
        } else if (what == "env" && f.size() >= 3) {
            for (std::string_view rest = f[2]; !rest.empty();) {
                const auto end = rest.find('\0');
                env.emplace_back(rest.substr(0, end));
                rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
            }
            for (std::size_t i = 3; i + 1 < f.size(); i += 2) programs.insert_or_assign(std::move(f[i]), std::move(f[i + 1]));
        } else if (what == "forget" && f.size() >= 3) {
            if (f[2].empty()) folders.clear(), ahead.clear(), ahead_changed = ahead_asked;
            else {   // the folder went: with everything known under it
                const std::string at = f[2] + "/";
                std::erase_if(folders, [&](const auto& kv) { return kv.first == f[2] || kv.first.starts_with(at); });
                std::erase_if(ahead, [&](const auto& kv) { return kv.first.starts_with(at); });
                for (const auto& p : ahead_asked) if (p.starts_with(at)) ahead_changed.insert(p);
            }
            project_changed = project_changed || f[2].empty() || project.contains(f[2]);
        } else if (what == "changed" && f.size() >= 5) {
            const std::string& dir = f[2];
            const auto it = folders.find(dir);
            bool real = false;
            for (std::size_t i = 5; i + 1 < f.size(); i += 2) {
                const std::string_view n = f[i];
                if (it != folders.end()) {
                    Record r = parse(f[i + 1]);
                    if (it->second.big) it->second.asked.erase(f[i]);
                    else if (r.there()) it->second.names.insert_or_assign(f[i], std::move(r));
                    else it->second.names.erase(f[i]);
                }
                ahead.erase(under(dir, n));
                if (const auto p = under(dir, n); ahead_asked.contains(p)) ahead_changed.insert(p);
                // lock files and an editor's scratch: gone before anyone looks
                real = real || !(n.ends_with(".lock") || n.starts_with(".#") || (n.starts_with("#") && n.ends_with("#")) || n.ends_with("~"));
            }
            if (it != folders.end()) it->second.self = parse(f[4]);
            if (const auto up = folders.find(parent(dir)); up != folders.end() && dir != "/")
                if (const auto me = up->second.names.find(base(dir)); me != up->second.names.end() && !me->second.link()) me->second = parse(f[4]);
            if (real && f[3] == "1" && project.contains(dir)) project_changed = true;
        }
    }

    void answered(std::vector<std::string>& f, std::vector<std::pair<std::function<void(Reply)>, Reply>>& calls) {   // (m held)
        const auto it = waiting.find(number<std::uint64_t>(f[0]));
        if (it == waiting.end()) return;
        const auto w = it->second;
        waiting.erase(it);
        if (w->quick) {
            const double ms = std::chrono::duration<double, std::milli>(Clock::now() - w->asked).count();
            info.latency_ms = info.latency_ms <= 0 ? ms : info.latency_ms * 0.7 + ms * 0.3;
        }
        Reply r;
        r.ok = f.size() > 1 && f[1] == "ok";
        if (r.ok) r.fields.assign(std::make_move_iterator(f.begin() + 2), std::make_move_iterator(f.end()));
        else {
            r.error = f.size() > 2 ? number<int>(f[2]) : EIO;
            r.why = f.size() > 3 ? f[3] : "it could not";
        }
        if (w->then) calls.emplace_back(std::move(w->then), std::move(r));
        else w->reply = std::move(r), w->done = true;
    }

    void lose(std::string reason) {
        std::vector<std::function<void(Reply)>> calls;
        {
            std::lock_guard lk(m);
            why = std::move(reason);
            state = State::lost;
            for (auto& [id, w] : waiting) {
                w->reply.lost = true;
                w->reply.error = EIO;
                w->reply.why = "the connection was lost";
                if (w->then) calls.push_back(std::move(w->then));
                w->done = true;
            }
            waiting.clear();
            reading.clear();
            ahead_asked.clear();
            ahead_changed.clear();
            ahead.clear();
            out.clear();
        }
        cv.notify_all();
        Reply r;
        r.lost = true;
        r.error = EIO;
        r.why = "the connection was lost";
        for (auto& c : calls) c(r);
    }

    void run() {
        std::string in, errors;
        std::size_t at = 0, wrote = 0;
        bool synced = false, python = true;
        std::string now;   // being written
        {   // the helper itself, first
            std::lock_guard lk(m);
            out.push_front(std::to_string(sizeof k_helper) + "\n" + std::string(k_helper, sizeof k_helper));
        }
        std::string buf(1 << 18, '\0');
        for (bool live = true; live;) {
            if (wrote == now.size()) {
                std::lock_guard lk(m);
                if (leaving) break;
                now.clear();
                wrote = 0;
                while (!out.empty() && now.size() < kPiece) {
                    if (now.empty()) now = std::move(out.front());
                    else now += out.front();
                    out.pop_front();
                }
            }
            pollfd p[4] = {{from, POLLIN, 0}, {said, POLLIN, 0}, {bell[0], POLLIN, 0}, {wrote < now.size() ? to : -1, POLLOUT, 0}};
            if (::poll(p, 4, -1) < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (p[2].revents) {
                char sink[256];
                while (::read(bell[0], sink, sizeof sink) > 0) {}
            }
            if (p[1].revents) {
                const ssize_t n = ::read(said, buf.data(), 4096);
                if (n > 0) errors = (errors + buf.substr(0, static_cast<std::size_t>(n))), errors.erase(0, errors.size() > 4096 ? errors.size() - 4096 : 0);
                else if (n == 0 || (errno != EAGAIN && errno != EINTR)) { ::close(said); said = -1; }
            }
            if (p[3].revents) {
                const ssize_t n = ::write(to, now.data() + wrote, now.size() - wrote);
                if (n > 0) wrote += static_cast<std::size_t>(n);
                else if (errno != EAGAIN && errno != EINTR) live = false;
            }
            if (!p[0].revents) continue;
            const ssize_t n = ::read(from, buf.data(), buf.size());
            if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) live = false;
            if (n <= 0) continue;
            in.append(buf.data(), static_cast<std::size_t>(n));
            if (!synced) {   // (what a login shell prints first is not ours)
                if (in.find(kNoPython) != std::string::npos) { python = false; break; }
                const auto h = in.find(kHello);
                if (h == std::string::npos) continue;
                in.erase(0, h + kHello.size());
                synced = true;
            }
            bool changed = false, project_changed = false;
            std::vector<std::pair<std::function<void(Reply)>, Reply>> calls;
            {
                std::lock_guard lk(m);
                const State before = state;
                while (in.size() - at >= 4) {
                    const std::size_t len = get_u32(std::string_view(in).substr(at));
                    if (in.size() - at - 4 < len) {
                        if (in.capacity() < len + 4) in.reserve(len + 4 + buf.size());
                        break;
                    }
                    const std::string_view body = std::string_view(in).substr(at + 4, len);
                    at += 4 + len;
                    std::vector<std::string> f;
                    for (std::size_t i = 0; i + 4 <= body.size();) {
                        const std::size_t k = get_u32(body.substr(i));
                        f.emplace_back(body.substr(i + 4, k));
                        i += 4 + k;
                    }
                    if (f.size() < 2) continue;
                    if (f[0] == "0") told(f, project_changed);
                    else answered(f, calls);
                }
                changed = state != before;
            }
            if (at == in.size()) in.clear(), at = 0;
            else if (at > kPiece) in.erase(0, at), at = 0;
            for (auto& [f, r] : calls) f(std::move(r));
            cv.notify_all();
            if (changed) tell_state(State::up);
            if (project_changed) {
                std::function<void()> f;
                {
                    std::lock_guard lk(g_mu);
                    f = g_on_changed;
                }
                if (f) f();
            }
        }
        ::close(std::exchange(to, -1));
        ::kill(pid, SIGTERM);
        int status = 0;
        for (int i = 0; ::waitpid(pid, &status, WNOHANG) == 0 && i < 100; ++i) {
            if (i == 50) ::kill(pid, SIGKILL);
            pollfd none{-1, 0, 0};
            ::poll(&none, 1, 10);
        }
        while (!errors.empty() && (errors.back() == '\n' || errors.back() == '\r')) errors.pop_back();
        lose(!python ? "no-python" : errors.substr(errors.rfind('\n') == std::string::npos ? 0 : errors.rfind('\n') + 1));
        if (!leaving) tell_state(State::lost);
    }

    void tell_state(State s) {
        std::function<void(const std::string&, State)> f;
        {
            std::lock_guard lk(g_mu);
            f = g_on_state;
        }
        if (f) f(host, s);
    }

    // ── asking ──
    /// (lk held) Wait until `done` or the caller gives up.
    template <class F> bool wait(std::unique_lock<std::mutex>& lk, const Stop& stop, F done) {
        while (!done()) {
            if (state == State::lost) return false;
            cv.wait_for(lk, 40ms);
            if (stop && !done()) {
                lk.unlock();
                const bool enough = stop();
                lk.lock();
                if (enough) return false;
            }
        }
        return true;
    }

    [[nodiscard]] Reply ask(const std::vector<std::string>& request, const Stop& stop) {
        const auto w = std::make_shared<Waiting>();
        std::unique_lock lk(m);
        if (state == State::lost) {
            w->reply.lost = true;
            w->reply.error = EIO;
            w->reply.why = "the connection was lost";
            return w->reply;
        }
        const auto id = queue(request, w);
        if (!wait(lk, stop, [&] { return w->done; }) && !w->done) {
            waiting.erase(id);
            w->reply.stopped = state != State::lost;
            w->reply.lost = state == State::lost;
            w->reply.why = w->reply.lost ? "the connection was lost" : "stopped";
            if (request.front() == "run") queue({"cancel", std::to_string(id)}, nullptr);
        }
        return std::move(w->reply);
    }

    /// (m held) Ask for a folder unless it is known or on its way.
    void want(const std::string& dir) {
        if (reading.contains(dir) || state == State::lost) return;
        if (const auto it = folders.find(dir); it != folders.end() && it->second.fresh()) return;
        reading.insert(dir);
        auto w = std::make_shared<Waiting>();
        w->then = [self = weak_from_this(), dir](Reply r) {
            const auto me = self.lock();
            if (!me) return;
            std::lock_guard lk(me->m);
            me->reading.erase(dir);
            if (r.lost) return;
            Folder f;
            f.read = Clock::now();
            if (!r.ok) f.none = true, f.error = r.error;
            else if (r.fields.size() == 1) f.big = true;   // (its names are asked about one at a time)
            else {
                f.watched = r.fields[0] == "1";
                f.self = parse(r.fields[1]);
                for (std::size_t i = 2; i + 1 < r.fields.size(); i += 2) f.names.emplace(std::move(r.fields[i]), parse(r.fields[i + 1]));
            }
            me->folders.insert_or_assign(dir, std::move(f));
        };
        queue({"dir", dir}, std::move(w));
    }

    /// (lk held) `dir` as known now, asked for with every folder above it (in one go) when it isn't. Null: `trouble`.
    const Folder* folder(std::unique_lock<std::mutex>& lk, const std::string& dir, const Stop& stop, Reply* trouble) {
        const auto known = [&]() -> const Folder* {
            const auto it = folders.find(dir);
            return it != folders.end() && !reading.contains(dir) && (it->second.fresh() || state == State::lost) ? &it->second : nullptr;
        };
        if (const auto* f = known()) return f;
        // a folder its own parent doesn't have needs no asking
        for (std::string d = dir; d != "/"; d = parent(d)) {
            const auto up = folders.find(parent(d));
            if (up == folders.end() || !up->second.fresh() || up->second.big || up->second.none || reading.contains(up->first)) continue;
            const auto me = up->second.names.find(base(d));
            if (me == up->second.names.end() || !me->second.dir()) {
                static thread_local Folder missing;
                missing = {};
                missing.none = true;
                missing.error = me == up->second.names.end() ? ENOENT : ENOTDIR;
                return &missing;
            }
            break;
        }
        for (std::string d = dir;; d = parent(d)) {
            want(d);
            if (d == "/") break;
        }
        const Folder* f = nullptr;
        // (not `known`: an unwatched answer that took longer than it is trusted for is still the answer)
        if (wait(lk, stop, [&] { return !reading.contains(dir); }) && folders.contains(dir)) f = &folders.at(dir);
        if (!f && trouble) {
            trouble->ok = false;
            trouble->lost = state == State::lost;
            trouble->stopped = !trouble->lost;
            trouble->error = EIO;
            trouble->why = trouble->lost ? "the connection was lost" : "stopped";
        }
        return f;
    }
};

/// Kept out of static destruction: links' threads may outlive main.
auto& links() {
    static auto& t = *new std::map<std::string, std::shared_ptr<Link>, std::less<>>();
    return t;
}

[[nodiscard]] std::shared_ptr<Link> link_to(std::string_view host) {
    std::lock_guard lk(g_mu);
    const auto it = links().find(host);
    return it == links().end() ? nullptr : it->second;
}

[[nodiscard]] Reply nobody() {
    Reply r;
    r.lost = true;
    r.error = EIO;
    r.why = "not connected";
    return r;
}

/// (m held) What the ownership bits say. Lists of rights beyond them are the server's to know.
[[nodiscard]] bool bits_allow(const Link& l, const Record& r, char what) {
    const std::uint32_t bit = what == 'r' ? 4 : what == 'w' ? 2 : 1;
    if (l.info.uid == 0) return what != 'x' || r.dir() || (r.follow & 0111);
    if (r.uid == l.info.uid) return r.follow >> 6 & bit;
    if (std::ranges::find(l.info.groups, r.gid) != l.info.groups.end()) return r.follow >> 3 & bit;
    return r.follow & bit;
}

} // namespace

// ── names ───────────────────────────────────────────────────────────────

std::optional<Place> place(std::string_view file) {
    constexpr std::string_view k = "/ssh:";
    if (!file.starts_with(k)) return std::nullopt;
    file.remove_prefix(k.size());
    std::size_t end = 0;
    for (bool in = false; end < file.size() && (in || file[end] != ':'); ++end) {   // ([::1] has colons of its own)
        if (file[end] == '[') in = true;
        if (file[end] == ']') in = false;
        if (file[end] == '|' || file[end] == '/') return std::nullopt;
    }
    if (end == 0 || end >= file.size()) return std::nullopt;
    Place p{std::string(file.substr(0, end)), std::string(file.substr(end + 1))};
    if (p.path.empty()) p.path = "/";
    return p;
}

std::string name(std::string_view host, std::string_view path) { return "/ssh:" + std::string(host) + ":" + std::string(path); }

std::string_view host_label(std::string_view host) noexcept { return host.substr(0, host.find('#')); }

std::string sh_quote(std::string_view s) {
    std::string out = "'";
    for (const char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
}

std::string shell_argument(std::string_view script) {
    std::string out = "exec /bin/sh -c 'eval \"$(printf \"";
    for (const char c : script) {
        const auto u = static_cast<unsigned char>(c);
        if ((u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || std::string_view("_./=:,@+ -").contains(c)) out += c;
        else {
            out += '\\';
            for (const int s : {6, 3, 0}) out += static_cast<char>('0' + (u >> s & 7));
        }
    }
    return out + "\")\"'";
}

// ── connections ─────────────────────────────────────────────────────────

bool attach(const std::string& host, std::vector<std::string> ssh, std::string& why) {
    detach(host);
    auto l = std::make_shared<Link>();
    l->host = host;
    l->ssh = ssh;
    int in[2], out[2], err[2];
    if (::pipe(in) != 0) { why = std::strerror(errno); return false; }
    if (::pipe(out) != 0) { why = std::strerror(errno); ::close(in[0]), ::close(in[1]); return false; }
    if (::pipe(err) != 0 || ::pipe(l->bell) != 0) { why = std::strerror(errno); for (const int fd : {in[0], in[1], out[0], out[1]}) ::close(fd); return false; }
    for (const int fd : {in[0], in[1], out[0], out[1], err[0], err[1], l->bell[0], l->bell[1]}) ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    for (const int fd : {in[1], out[0], err[0], l->bell[0], l->bell[1]}) ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    ssh.emplace_back(kStart);
    std::vector<char*> argv;
    for (auto& a : ssh) argv.push_back(a.data());
    argv.push_back(nullptr);
    l->pid = ::fork();
    if (l->pid < 0) { why = std::strerror(errno); for (const int fd : {in[0], in[1], out[0], out[1], err[0], err[1]}) ::close(fd); return false; }
    if (l->pid == 0) {
        ::setpgid(0, 0);   // (a Ctrl+C in the terminal we were started from is not for it)
        ::signal(SIGPIPE, SIG_DFL);
        sigset_t none;
        sigemptyset(&none);
        ::sigprocmask(SIG_SETMASK, &none, nullptr);
        ::dup2(in[0], 0);
        ::dup2(out[1], 1);
        ::dup2(err[1], 2);
        ::execvp(argv[0], argv.data());
        ::_exit(127);
    }
    for (const int fd : {in[0], out[1], err[1]}) ::close(fd);
    l->to = in[1];
    l->from = out[0];
    l->said = err[0];
    {
        std::lock_guard lk(g_mu);
        links()[host] = l;
    }
    static const bool quiet = ::signal(SIGPIPE, SIG_IGN) != SIG_ERR;   // a write to a link that just went is an error, not our end
    (void)quiet;
    std::thread([l] { l->run(); }).detach();
    return true;
}

void detach(std::string_view host) {
    std::shared_ptr<Link> l;
    {
        std::lock_guard lk(g_mu);
        const auto it = links().find(host);
        if (it == links().end()) return;
        l = std::move(it->second);
        links().erase(it);
    }
    {
        std::lock_guard lk(l->m);
        l->leaving = true;
        l->out.clear();
    }
    l->ring();
}

State state(std::string_view host) {
    const auto l = link_to(host);
    if (!l) return State::none;
    std::lock_guard lk(l->m);
    return l->state;
}

std::optional<Info> info(std::string_view host) {
    const auto l = link_to(host);
    if (!l) return std::nullopt;
    std::lock_guard lk(l->m);
    return l->info;
}

std::vector<std::string> environment(std::string_view host) {
    const auto l = link_to(host);
    if (!l) return {};
    std::lock_guard lk(l->m);
    return l->env;
}

std::optional<std::string> program(std::string_view host, const std::string& name) {
    const auto l = link_to(host);
    if (!l) return std::nullopt;
    std::lock_guard lk(l->m);
    if (l->env.empty()) return std::nullopt;
    const auto it = l->programs.find(name);
    return it == l->programs.end() ? std::string() : under(it->second, name);
}

std::string why_lost(std::string_view host) {
    const auto l = link_to(host);
    if (!l) return {};
    std::lock_guard lk(l->m);
    return l->why;
}

std::vector<std::string> ssh_command(std::string_view host) {
    const auto l = link_to(host);
    return l ? l->ssh : std::vector<std::string>{};
}

void on_state(std::function<void(const std::string&, State)> f) {
    std::lock_guard lk(g_mu);
    g_on_state = std::move(f);
}
void on_changed(std::function<void()> f) {
    std::lock_guard lk(g_mu);
    g_on_changed = std::move(f);
}

// ── questions ───────────────────────────────────────────────────────────

Reply ask(std::string_view host, std::vector<std::string> request, const Stop& stop) {
    const auto l = link_to(host);
    return l ? l->ask(request, stop) : nobody();
}

void post(std::string_view host, std::vector<std::string> request, std::function<void(Reply)> then) {
    const auto l = link_to(host);
    if (!l) {
        if (then) then(nobody());
        return;
    }
    auto w = std::make_shared<Waiting>();
    w->then = then ? std::move(then) : [](Reply) {};
    std::unique_lock lk(l->m);
    if (l->state == State::lost) {
        lk.unlock();
        w->then(nobody());
        return;
    }
    l->queue(request, std::move(w));
}

namespace {

Record stat_at(const std::shared_ptr<Link>& l, const std::string& p, const Stop& stop, Reply* trouble, int hops) {
    std::unique_lock lk(l->m);
    if (trouble) trouble->ok = true;
    const Folder* f = l->folder(lk, p == "/" ? p : parent(p), stop, trouble);
    if (!f) return {};
    if (p == "/") return f->self;
    if (!f->big && !(f->none && f->error == EACCES)) {
        if (f->none) return {};
        const auto it = f->names.find(base(p));
        if (it == f->names.end()) return {};
        Record r = it->second;
        if (!r.link() || hops > 20) return r;
        // A link's own folder isn't told when what it leads to changes: look there. (By its name, which is
        // wrong only where ".." crosses another link; when the two disagree the server says.)
        const auto asked = f->asked.find(base(p));
        const bool lately = asked != f->asked.end() && Clock::now() - asked->second.second < kUnwatched;
        const std::uint32_t said = lately ? asked->second.first.follow : r.follow;
        std::string to = r.target.starts_with('/') ? r.target : under(parent(p), r.target);
        lk.unlock();
        const Record end = stat_at(l, tidy(std::filesystem::path(to).lexically_normal().string()), stop, trouble, hops + 1);
        if (lately || (end.follow & 0170000) == (said & 0170000)) {
            r.follow = lately ? said : end.follow;
            return r;
        }
        lk.lock();
        if (l->state == State::lost) return r;
    }
    // too many names to know them all, or a folder that may be passed through and not read
    if (const auto a = f->asked.find(base(p)); a != f->asked.end() && Clock::now() - a->second.second < kUnwatched) return a->second.first;
    if (l->state == State::lost) return {};
    lk.unlock();
    Reply r = l->ask({"stat", p}, stop);
    const Record rec = r.ok && !r.fields.empty() ? parse(r.fields[0]) : Record{};
    if (!r.ok && trouble) *trouble = std::move(r);
    lk.lock();
    if (const auto it = l->folders.find(parent(p)); it != l->folders.end()) it->second.asked.insert_or_assign(std::string(base(p)), std::pair{rec, Clock::now()});
    return rec;
}

} // namespace

Record stat(std::string_view host, std::string_view path, const Stop& stop, Reply* trouble) {
    const auto l = link_to(host);
    if (!l) {
        if (trouble) *trouble = nobody();
        return {};
    }
    return stat_at(l, tidy(path), stop, trouble, 0);
}

std::optional<std::vector<Entry>> list(std::string_view host, std::string_view path, const Stop& stop, Reply* trouble) {
    const auto l = link_to(host);
    if (!l) {
        if (trouble) *trouble = nobody();
        return std::nullopt;
    }
    const std::string p = tidy(path);
    std::vector<Entry> out;
    {
        std::unique_lock lk(l->m);
        const Folder* f = l->folder(lk, p, stop, trouble);
        if (!f) return std::nullopt;
        if (f->none) {
            if (trouble) trouble->ok = false, trouble->error = f->error, trouble->why = std::strerror(f->error);
            return std::nullopt;
        }
        if (!f->big) {
            out.reserve(f->names.size());
            for (const auto& [n, r] : f->names) out.push_back({n, r.dir(), r});
            return out;
        }
    }
    // a folder of thousands: its names and kinds, asked for each time
    const Reply r = l->ask({"scan", p, "200000", "1"}, stop);
    if (!r.ok || r.fields.size() < 2) {
        if (trouble) *trouble = r;
        return std::nullopt;
    }
    for (std::string_view rest = r.fields[1]; !rest.empty();) {
        const auto e = rest.find('\0');
        const std::string_view one = rest.substr(0, e);
        rest = e == std::string_view::npos ? std::string_view() : rest.substr(e + 1);
        if (one.size() < 5) continue;
        const bool dir = one[2] == 'd' || one[2] == 'D';
        Record rec;
        rec.mode = rec.follow = dir ? 0040755 : 0100644;
        out.push_back({std::string(one.substr(4)), dir, std::move(rec)});
    }
    return out;
}

bool may(std::string_view host, std::string_view path, char what, const Stop& stop) {
    const Record r = stat(host, path, stop);
    if (!r.exists()) return false;
    const auto l = link_to(host);
    if (!l) return false;
    if (r.link()) {   // the rights are those of what it leads to
        const Reply a = l->ask({"access", tidy(path), std::string(1, what)}, stop);
        return a.ok && !a.fields.empty() && a.fields[0] == "1";
    }
    {
        std::lock_guard lk(l->m);
        if (bits_allow(*l, r, what)) return true;
    }
    if (what == 'x' && !r.dir()) return false;
    const Reply a = l->ask({"access", tidy(path), std::string(1, what)}, stop);   // (an access list may say more than the bits)
    return a.ok && !a.fields.empty() && a.fields[0] == "1";
}

// ── bytes ───────────────────────────────────────────────────────────────

void prefetch(std::string_view host, std::string_view path) {
    const auto l = link_to(host);
    if (!l) return;
    const std::string p = tidy(path);
    std::lock_guard lk(l->m);
    if (l->state != State::up) return;
    for (std::string d = parent(p);; d = parent(d)) {
        l->want(d);
        if (d == "/") break;
    }
    if (l->ahead_asked.contains(p)) return;
    if (const auto it = l->ahead.find(p); it != l->ahead.end() && Clock::now() - it->second.read < 10s) return;
    l->ahead_asked.insert(p);
    auto w = std::make_shared<Waiting>();
    w->then = [self = l->weak_from_this(), p](Reply r) {
        const auto me = self.lock();
        if (!me) return;
        std::lock_guard hold(me->m);
        me->ahead_asked.erase(p);
        const bool old = me->ahead_changed.erase(p) != 0;
        std::erase_if(me->ahead, [](const auto& kv) { return Clock::now() - kv.second.read > 10s; });
        if (old || !r.ok || r.fields.size() < 2) return;
        me->ahead.insert_or_assign(p, Ahead{std::move(r.fields[0]), std::make_shared<const std::string>(std::move(r.fields[1])), Clock::now()});
    };
    l->queue({"read", p, "0", std::to_string(kAhead), "small"}, std::move(w));
}

namespace {

struct File {
    int fd;
    explicit File(int f) : fd(f) {}
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File() { if (fd >= 0) ::close(fd); }
};

[[nodiscard]] bool write_all(int fd, std::string_view b) {
    while (!b.empty()) {
        const ssize_t n = ::write(fd, b.data(), b.size());
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        b.remove_prefix(static_cast<std::size_t>(n));
    }
    return true;
}

[[nodiscard]] Reply here_failed() {
    Reply r;
    r.error = errno;
    r.why = std::strerror(errno);
    return r;
}

/// The whole of `path`, a piece at a time and several on their way at once; each to `take`, in order.
[[nodiscard]] Reply fetch(const std::shared_ptr<Link>& l, const std::string& p, const Stop& stop, const std::function<bool(std::string_view)>& take) {
    {   // read before it was asked for?
        std::unique_lock lk(l->m);
        (void)l->wait(lk, stop, [&] { return !l->ahead_asked.contains(p); });
        const auto it = l->ahead.find(p);
        if (it != l->ahead.end() && Clock::now() - it->second.read < 10s) {
            const auto bytes = it->second.bytes;
            Reply r;
            r.ok = true;
            r.fields = {it->second.record};
            l->ahead.erase(it);
            lk.unlock();
            return take(*bytes) ? r : here_failed();
        }
    }
    Reply first = l->ask({"read", p, "0", std::to_string(kPiece)}, stop);
    if (!first.ok || first.fields.size() < 2) return first;
    if (!take(first.fields[1])) return here_failed();
    const auto size = static_cast<std::size_t>(std::max<std::int64_t>(0, parse(first.fields[0]).size));
    std::size_t at = first.fields[1].size();
    first.fields.resize(1);
    if (at < kPiece) return first;
    std::deque<std::shared_ptr<Waiting>> coming;
    std::size_t asked = at;
    while (true) {
        std::unique_lock lk(l->m);
        while (coming.size() < 8 && asked < std::max(size, at + 1)) {
            auto w = std::make_shared<Waiting>();
            l->queue({"read", p, std::to_string(asked), std::to_string(kPiece)}, w);
            coming.push_back(std::move(w));
            asked += kPiece;
        }
        if (coming.empty()) return first;
        const auto w = coming.front();
        coming.pop_front();
        if (!l->wait(lk, stop, [&] { return w->done; }) && !w->done) {
            Reply r;
            r.lost = l->state == State::lost;
            r.stopped = !r.lost;
            r.error = EIO;
            r.why = r.lost ? "the connection was lost" : "stopped";
            return r;
        }
        lk.unlock();
        if (!w->reply.ok || w->reply.fields.size() < 2) return std::move(w->reply);
        const std::string& b = w->reply.fields[1];
        if (!take(b)) return here_failed();
        at += b.size();
        if (b.size() < kPiece) return first;   // its end (or it shrank meanwhile)
    }
}

} // namespace

Reply get(std::string_view host, std::string_view path, const std::string& local, const Stop& stop) {
    const auto l = link_to(host);
    if (!l) return nobody();
    const File f(::open(local.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600));
    if (f.fd < 0) return here_failed();
    return fetch(l, tidy(path), stop, [&](std::string_view b) { return write_all(f.fd, b); });
}

std::optional<std::string> read(std::string_view host, std::string_view path, const Stop& stop) {
    const auto l = link_to(host);
    if (!l) return std::nullopt;
    std::string out;
    const Reply r = fetch(l, tidy(path), stop, [&](std::string_view b) { out += b; return true; });
    return r.ok ? std::optional(std::move(out)) : std::nullopt;
}

Reply put(std::string_view host, const std::string& local, std::string_view path, std::string_view how, int mode, const Stop& stop) {
    const auto l = link_to(host);
    if (!l) return nobody();
    const std::string p = tidy(path);
    const File f(::open(local.c_str(), O_RDONLY | O_CLOEXEC));
    if (f.fd < 0) return here_failed();
    struct ::stat st {};
    if (::fstat(f.fd, &st) != 0) return here_failed();
    static std::atomic<std::uint64_t> tokens{0};
    const bool parts = static_cast<std::size_t>(st.st_size) > kPiece;
    const std::string token = parts ? std::to_string(++tokens) : std::string();
    std::string piece;
    std::deque<std::shared_ptr<Waiting>> sent;
    const auto settle = [&](std::size_t most) -> std::optional<Reply> {   // no more than `most` on their way
        std::unique_lock lk(l->m);
        while (sent.size() > most) {
            const auto w = sent.front();
            sent.pop_front();
            if (!l->wait(lk, stop, [&] { return w->done; }) && !w->done) {
                Reply r;
                r.lost = l->state == State::lost;
                r.stopped = !r.lost;
                r.error = EIO;
                r.why = r.lost ? "the connection was lost" : "stopped";
                return r;
            }
            if (!w->reply.ok) return w->reply;
        }
        return std::nullopt;
    };
    while (true) {
        std::string b(kPiece, '\0');
        std::size_t n = 0;
        for (ssize_t k; n < b.size() && (k = ::read(f.fd, b.data() + n, b.size() - n)) != 0;) {
            if (k < 0) { if (errno == EINTR) continue; return here_failed(); }
            n += static_cast<std::size_t>(k);
        }
        b.resize(n);
        if (!parts) { piece = std::move(b); break; }
        if (b.empty()) break;
        {
            std::lock_guard lk(l->m);
            if (l->state == State::lost) return nobody();
            auto w = std::make_shared<Waiting>();
            l->queue({"part", token, std::move(b)}, w);
            sent.push_back(std::move(w));
        }
        if (auto bad = settle(8)) return *bad;
    }
    if (auto bad = settle(0)) return *bad;
    Reply r = l->ask({"write", p, std::string(how), mode ? std::to_string(mode) : std::string(), token, std::move(piece)}, stop);
    if (r.ok) forget(host, p);
    return r;
}

namespace {

/// A program on a host that can't run the helper: through ssh itself, its output alone.
[[nodiscard]] Reply run_plainly(const std::vector<std::string>& ssh, std::string_view dir, const std::vector<std::string>& argv) {
    std::string script = "cd " + sh_quote(dir) + " && exec", cmd;
    for (const auto& a : argv) script += " " + sh_quote(a);
    for (const auto& a : ssh) cmd += sh_quote(a) + " ";
    cmd += sh_quote(shell_argument(script)) + " 2>/dev/null </dev/null";
    Reply r;
    FILE* f = ::popen(cmd.c_str(), "r");
    if (!f) return nobody();
    std::string out(1 << 16, '\0'), all;
    for (std::size_t n; (n = std::fread(out.data(), 1, out.size(), f)) > 0;) all.append(out, 0, n);
    const int rc = ::pclose(f);
    r.ok = rc != -1 && WIFEXITED(rc) && WEXITSTATUS(rc) != 255;   // (255 is ssh's own)
    if (!r.ok) return nobody();
    r.fields = {std::to_string(WEXITSTATUS(rc)), std::move(all), {}};
    return r;
}

} // namespace

Reply run(std::string_view host, std::string_view dir, const std::vector<std::string>& argv, std::string input, const std::vector<std::string>& env,
          const Stop& stop) {
    if (input.empty() && env.empty() && why_lost(host) == "no-python" && state(host) == State::lost) return run_plainly(ssh_command(host), dir, argv);
    std::vector<std::string> q{"run", std::string(dir), std::move(input), std::to_string(env.size())};
    q.insert(q.end(), env.begin(), env.end());
    q.insert(q.end(), argv.begin(), argv.end());
    return ask(host, std::move(q), stop);
}

// ── terminals that outlive the connection ───────────────────────────────

namespace {

[[nodiscard]] int connect_to(const std::string& at) {
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    if (at.size() >= sizeof a.sun_path) return -1;
    std::ranges::copy(at, a.sun_path);
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0) return fd;
    ::close(fd);
    return -1;
}

/// Does the hub answer through this socket? (ssh takes the call either way: it is the server that may refuse.)
[[nodiscard]] bool hub_answers(const std::string& at) {
    const int fd = connect_to(at);
    if (fd < 0) return false;
    std::string ask = "l", got;
    put_u32(ask, 0);
    bool yes = ::write(fd, ask.data(), ask.size()) == static_cast<ssize_t>(ask.size());
    pollfd p{fd, POLLIN, 0};
    char c = 0;
    yes = yes && ::poll(&p, 1, 10000) == 1 && ::read(fd, &c, 1) == 1 && c == 'l';
    ::close(fd);
    return yes;
}

/// Run an ssh that only speaks to the connection there is; true when it did.
[[nodiscard]] bool run_quietly(std::vector<std::string> cmd) {
    std::vector<char*> argv;
    for (auto& a : cmd) argv.push_back(a.data());
    argv.push_back(nullptr);
    const int null = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    const pid_t pid = ::fork();
    if (pid == 0) {
        sigset_t none;
        sigemptyset(&none);
        ::sigprocmask(SIG_SETMASK, &none, nullptr);
        for (const int fd : {0, 1, 2}) ::dup2(null, fd);
        ::execvp(argv[0], argv.data());
        ::_exit(127);
    }
    if (null >= 0) ::close(null);
    if (pid < 0) return false;
    int status = 0;
    for (int i = 0; i < 1000; ++i) {
        if (const pid_t r = ::waitpid(pid, &status, WNOHANG); r != 0) return r == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        pollfd none{-1, 0, 0};
        ::poll(&none, 1, 10);
    }
    ::kill(pid, SIGKILL);
    ::waitpid(pid, &status, 0);
    return false;
}

} // namespace

int terminals(std::string_view host, bool& never) {
    never = false;
    const auto l = link_to(host);
    if (!l) return -1;
    std::lock_guard one(l->hub_m);
    if (l->no_hub) { never = true; return -1; }
    if (l->hub.empty()) {
        const Reply r = l->ask({"hub", std::string(k_hub, sizeof k_hub)}, {});
        if (r.lost) return -1;
        if (!r.ok || r.fields.empty()) { l->no_hub = never = true; return -1; }
        const std::string& there = r.fields[0];
        std::string here = there;
        const auto control = std::ranges::find(l->ssh, "-S");
        if (control != l->ssh.end() && control + 1 != l->ssh.end()) {   // (without one the "server" is this computer: a test's)
            here = control[1] + ".t";
            ::unlink(here.c_str());
            auto cmd = l->ssh;
            std::erase(cmd, "-T");
            if (const auto c = std::ranges::find(cmd, "ClearAllForwardings=yes"); c != cmd.end() && c != cmd.begin()) cmd.erase(c - 1, c + 1);
            cmd.insert(cmd.begin() + 1, {"-O", "forward", "-L", here + ":" + there});
            if (!run_quietly(std::move(cmd))) {
                l->no_hub = never = state(host) == State::up;
                return -1;
            }
        }
        if (!hub_answers(here)) {
            l->no_hub = never = state(host) == State::up;
            return -1;
        }
        l->hub = std::move(here);
    }
    const int fd = connect_to(l->hub);
    if (fd < 0) l->hub.clear();   // (looked for again the next time)
    return fd;
}

void watch(std::string_view host, const std::vector<std::string>& dirs) {
    const auto l = link_to(host);
    if (!l) return;
    std::lock_guard lk(l->m);
    if (l->state != State::up) return;
    std::vector<std::string> q{"watch"};
    std::set<std::string> now;
    for (const auto& d : dirs) {
        std::string p = tidy(d);
        if (!l->project.contains(p)) q.push_back(p);
        now.insert(std::move(p));
    }
    l->project = std::move(now);
    if (q.size() > 1) {
        auto w = std::make_shared<Waiting>();
        w->then = [](Reply) {};
        l->queue(q, std::move(w));
    }
}

void forget(std::string_view host, std::string_view path) {
    const auto l = link_to(host);
    if (!l) return;
    const std::string p = tidy(path);
    std::lock_guard lk(l->m);
    l->ahead.erase(p);
    // (a watched folder has been told of already; the others are read again)
    if (const auto it = l->folders.find(parent(p)); it != l->folders.end()) {
        if (it->second.big) it->second.asked.erase(std::string(base(p)));
        else if (!it->second.watched) l->folders.erase(it);
    }
    if (const auto it = l->folders.find(p); it != l->folders.end() && !it->second.watched) l->folders.erase(it);
}

} // namespace eemacs::core::remote
