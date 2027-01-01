// eemacs::app::web — the browser's tabs (web_tab.hpp).

#include "web_tab.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace eemacs::app::web {

namespace {

using eemacs::gui::WebOp;
using eemacs::gui::WebScene;

// ── reading Lisp ────────────────────────────────────────────────────────

/// What a tab prints: numbers, strings, symbols, and lists or vectors of them.
struct Value {
    enum class Kind : std::uint8_t { number, string, symbol, list } kind = Kind::list;
    double             n = 0;
    std::string        s;
    std::vector<Value> items;

    [[nodiscard]] const Value& operator[](std::size_t i) const {
        static const Value nothing;
        return i < items.size() ? items[i] : nothing;
    }
    [[nodiscard]] bool yes() const { return kind != Kind::symbol ? kind != Kind::list || !items.empty() : s != "nil"; }
    [[nodiscard]] double num() const { return kind == Kind::number ? n : kind == Kind::symbol && s == "t" ? 1.0 : 0.0; }
    [[nodiscard]] mayag::Vec2 vec(std::size_t i) const {
        return {static_cast<float>((*this)[i].num()), static_cast<float>((*this)[i + 1].num())};
    }
};

class Reader {
  public:
    explicit Reader(std::string_view s) : s_(s) {}
    [[nodiscard]] Value read(int depth = 0) {
        while (p_ < s_.size() && s_[p_] == ' ') ++p_;
        Value v;
        if (p_ >= s_.size() || depth > 32) { p_ = s_.size(); return v; }
        const char c = s_[p_];
        if (c == '(' || c == '[') {
            ++p_;
            while (p_ < s_.size()) {
                while (p_ < s_.size() && s_[p_] == ' ') ++p_;
                if (p_ >= s_.size()) break;
                if (s_[p_] == ')' || s_[p_] == ']') { ++p_; break; }
                v.items.push_back(read(depth + 1));
            }
            return v;
        }
        if (c == '"') {
            v.kind = Value::Kind::string;
            for (++p_; p_ < s_.size() && s_[p_] != '"'; ++p_) {
                if (s_[p_] != '\\' || p_ + 1 >= s_.size()) { v.s += s_[p_]; continue; }
                const char e = s_[++p_];
                v.s += e == 'n' ? '\n' : e == 'f' ? '\f' : e;
            }
            ++p_;
            return v;
        }
        const std::size_t from = p_;
        while (p_ < s_.size() && std::string_view(" ()[]\"").find(s_[p_]) == std::string_view::npos) ++p_;
        if (p_ == from) { ++p_; return v; }
        const std::string_view w = s_.substr(from, p_ - from);
        const auto [end, ec] = std::from_chars(w.data(), w.data() + w.size(), v.n);
        if (ec == std::errc{} && end != w.data()) {
            v.kind = Value::Kind::number;
            if (w.ends_with("INF")) v.n = w.front() == '-' ? -1e9 : 1e9;
            else if (w.ends_with("NaN")) v.n = 0;
        } else {
            v.kind = Value::Kind::symbol;
            v.s = w;
        }
        return v;
    }

  private:
    std::string_view s_;
    std::size_t      p_ = 0;
};

[[nodiscard]] std::shared_ptr<const WebScene> scene_of(const Value& v) {
    auto s = std::make_shared<WebScene>();
    s->width = static_cast<float>(v[1].num());
    s->height = static_cast<float>(v[2].num());
    s->ops.reserve(v.items.size());
    // the last boxes of one whole colour, for what pictures over them are mixed with
    struct Ground { double x, y, w, h; float grey; };
    std::vector<Ground> grounds;
    float canvas = 1;
    const auto grey = [](double argb) {
        const auto c = static_cast<std::uint32_t>(argb);
        return (0.2126f * static_cast<float>(c >> 16 & 255) + 0.7152f * static_cast<float>(c >> 8 & 255) + 0.0722f * static_cast<float>(c & 255)) / 255;
    };
    for (std::size_t i = 3; i < v.items.size(); ++i) {
        const Value& o = v.items[i];
        const int kind = static_cast<int>(o[0].num());
        if (o.items.empty() || kind < 0 || kind > static_cast<int>(WebOp::Kind::mask)) continue;
        WebOp op;
        op.kind = static_cast<WebOp::Kind>(kind);
        for (std::size_t k = 1; k < o.items.size(); ++k) {
            const Value& x = o.items[k];
            if (x.kind == Value::Kind::string) (op.text.empty() && op.family.empty() && k != 9 ? op.text : op.family) = x.s;
            else if (op.kind == WebOp::Kind::gradient && k > 10)
                op.stops.emplace_back(static_cast<std::uint32_t>(x[0].num()), static_cast<float>(x[1].num()));
            else if (k < op.n.size()) op.n[k] = x.num();
        }
        if (op.kind == WebOp::Kind::image || op.kind == WebOp::Kind::mask) op.picture = static_cast<std::uint64_t>(op.n[5]);
        else if (op.kind == WebOp::Kind::svg) op.picture = std::hash<std::string>{}(op.text) | 1ull << 63;
        if (op.kind == WebOp::Kind::canvas) canvas = grey(op.n[1]);
        else if (op.kind == WebOp::Kind::rect && op.n[5] >= 4278190080.0 && op.n[3] * op.n[4] > 200) {
            if (grounds.size() >= 200) grounds.erase(grounds.begin(), grounds.begin() + 100);
            grounds.push_back({op.n[1], op.n[2], op.n[3], op.n[4], grey(op.n[5])});
        } else if (op.kind == WebOp::Kind::image || op.kind == WebOp::Kind::svg || op.kind == WebOp::Kind::mask) {
            op.under = canvas;
            for (std::size_t k = grounds.size(); k-- > 0;) {
                const Ground& g = grounds[k];
                if (g.x > op.n[1] + 1 || g.y > op.n[2] + 1 || g.x + g.w < op.n[1] + op.n[3] - 1 || g.y + g.h < op.n[2] + op.n[4] - 1) continue;
                op.under = g.grey;
                break;
            }
            op.under = std::round(op.under * 16) / 16;   // (a picture is kept for each)
        }
        s->ops.push_back(std::move(op));
    }
    return s;
}

[[nodiscard]] mayag::CursorShape shape_of(std::string_view s) {
    using C = mayag::CursorShape;
    if (s == "pointer") return C::pointer;
    if (s == "text" || s == "vertical-text") return C::text;
    return C::arrow;
}

// ── a tab and its thread ────────────────────────────────────────────────

/// Something a tab said, read but not yet taken in.
struct Said {
    Value                           form;
    std::shared_ptr<const WebScene> scene;
};

struct Session {
    std::string        name;
    Tab                tab;
    pid_t              pid = -1;
    std::atomic<bool>  stop{false}, over{false};
    int                wake[2] = {-1, -1};
    int                listener = -1;
    std::string        path;
    std::mutex         m;
    std::string        out;      // what the tab is still to be told
    std::vector<Said>  said;

    Session() = default;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    ~Session() {
        for (const int fd : {wake[0], wake[1], listener})
            if (fd >= 0) ::close(fd);
    }
    void poke() const { const char c = 1; (void)!::write(wake[1], &c, 1); }
};

std::map<std::string, std::shared_ptr<Session>, std::less<>> g_tabs;
std::mutex            g_wake_mu;
std::function<void()> g_wake;

void wake_ui() {
    std::lock_guard lk(g_wake_mu);
    if (g_wake) g_wake();
}

void run(const std::shared_ptr<Session>& s) {
    int fd = -1;
    const auto drained = [&] {
        char b[64];
        while (::read(s->wake[0], b, sizeof b) > 0) {}
    };
    // the tab calls once its Lisp is up
    while (!s->stop && fd < 0) {
        pollfd p[2] = {{s->listener, POLLIN, 0}, {s->wake[0], POLLIN, 0}};
        const int n = ::poll(p, 2, 20000);
        if (n == 0 || (n < 0 && errno != EINTR)) break;
        if (p[1].revents != 0) drained();
        if ((p[0].revents & POLLIN) != 0) fd = ::accept4(s->listener, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
        if (int st = 0; fd < 0 && ::waitpid(s->pid, &st, WNOHANG) == s->pid) { s->pid = -1; break; }
    }
    ::unlink(s->path.c_str());
    std::string in, out;
    std::vector<char> buf(1 << 18);
    std::size_t looked = 0;
    while (fd >= 0 && !s->stop) {
        if (out.empty()) {
            std::lock_guard lk(s->m);
            out.swap(s->out);
        }
        pollfd p[2] = {{fd, static_cast<short>(POLLIN | (out.empty() ? 0 : POLLOUT)), 0}, {s->wake[0], POLLIN, 0}};
        if (::poll(p, 2, -1) < 0 && errno != EINTR) break;
        if (p[1].revents != 0) drained();
        if ((p[0].revents & POLLOUT) != 0) {
            const auto n = ::send(fd, out.data(), out.size(), MSG_NOSIGNAL);
            if (n > 0) out.erase(0, static_cast<std::size_t>(n));
            else if (n < 0 && errno != EAGAIN && errno != EINTR) break;
        }
        if ((p[0].revents & (POLLIN | POLLHUP | POLLERR)) == 0) continue;
        const auto n = ::recv(fd, buf.data(), buf.size(), 0);
        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) break;
        if (n < 0) continue;
        in.append(buf.data(), static_cast<std::size_t>(n));
        std::vector<Said> got;
        std::size_t from = 0;
        for (std::size_t nl; (nl = in.find('\n', std::max(from, looked))) != std::string::npos; from = nl + 1) {
            Said x;
            x.form = Reader(std::string_view(in).substr(from, nl - from)).read();
            if (x.form[0].s == "scene") {
                x.scene = scene_of(x.form);
                x.form.items.resize(1);
            }
            got.push_back(std::move(x));
        }
        in.erase(0, from);
        looked = in.size();
        if (got.empty()) continue;
        {
            std::lock_guard lk(s->m);
            std::ranges::move(got, std::back_inserter(s->said));
        }
        wake_ui();
    }
    if (fd >= 0) ::close(fd);
    if (s->pid > 0) {   // it ends with its socket; one that is stuck is ended
        int st = 0;
        for (int i = 0; i < 40 && ::waitpid(s->pid, &st, WNOHANG) == 0; ++i) {
            if (i == 39) { ::kill(s->pid, SIGKILL); ::waitpid(s->pid, &st, 0); break; }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    s->over = true;
    if (!s->stop) wake_ui();
}

[[nodiscard]] Session* session(std::string_view name) noexcept {
    const auto it = g_tabs.find(name);
    return it == g_tabs.end() ? nullptr : it->second.get();
}

/// The scrolls a new scene brings: a box seen first, or one its page moved.
void take_scrolls(Tab& t) {
    std::map<int, int> seq;
    eemacs::gui::WebScrolls now;
    if (const auto it = t.scrolls.find(0); it != t.scrolls.end()) now[0] = it->second;
    for (const WebOp& o : t.scene->ops) {
        if (o.kind != WebOp::Kind::scroll) continue;
        const int id = static_cast<int>(o.n[1]), n = static_cast<int>(o.n[10]);
        const auto had = t.scrolls.find(id);
        const auto was = t.scroll_seq.find(id);
        seq[id] = n;
        mayag::Vec2 at = had != t.scrolls.end() && was != t.scroll_seq.end() && was->second == n
                             ? had->second
                             : mayag::Vec2{static_cast<float>(o.n[8]), static_cast<float>(o.n[9])};
        at.x = std::clamp(at.x, 0.0f, std::max(0.0f, static_cast<float>(o.n[6] - o.n[4])));
        at.y = std::clamp(at.y, 0.0f, std::max(0.0f, static_cast<float>(o.n[7] - o.n[5])));
        now[id] = at;
    }
    t.scrolls = std::move(now);
    t.scroll_seq = std::move(seq);
}

} // namespace

bool start(const std::string& name) {
    web::end(name);   // (not std's)
    std::error_code ec;
    auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (ec) return false;
    if (!std::filesystem::exists(self, ec)) self = "/proc/self/exe";   // (a new version took its place: this one still runs)
    auto s = std::make_shared<Session>();
    s->name = name;
    static int count = 0;
    const char* run_dir = std::getenv("XDG_RUNTIME_DIR");
    s->path = std::string(run_dir != nullptr && *run_dir != 0 ? run_dir : "/tmp") + "/eemacs-tab-" + std::to_string(::getpid()) + "-" +
              std::to_string(++count);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    if (s->path.size() >= sizeof a.sun_path) return false;
    std::memcpy(a.sun_path, s->path.c_str(), s->path.size() + 1);
    ::unlink(s->path.c_str());
    s->listener = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (s->listener < 0 || ::pipe2(s->wake, O_CLOEXEC | O_NONBLOCK) != 0) return false;
    const mode_t was = ::umask(0077);   // the socket is this user's alone
    const bool bound = ::bind(s->listener, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0 && ::listen(s->listener, 1) == 0;
    ::umask(was);
    if (!bound) return false;

    std::string prog = self.string(), flag = "--batch-eval", form = "(eemacs--web-child \"" + s->path + "\")";
    char* argv[] = {prog.data(), flag.data(), form.data(), nullptr};
    posix_spawn_file_actions_t fa;
    ::posix_spawn_file_actions_init(&fa);
    ::posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    const char* log = std::getenv("EEMACS_WEB_LOG");   // where a tab's own complaints go
    ::posix_spawn_file_actions_addopen(&fa, 1, log != nullptr ? log : "/dev/null", O_WRONLY | O_CREAT | O_APPEND, 0600);
    ::posix_spawn_file_actions_adddup2(&fa, 1, 2);
    posix_spawnattr_t at;
    ::posix_spawnattr_init(&at);
    sigset_t none, all;
    sigemptyset(&none);
    sigfillset(&all);
    ::posix_spawnattr_setsigmask(&at, &none);
    ::posix_spawnattr_setsigdefault(&at, &all);
    ::posix_spawnattr_setpgroup(&at, 0);   // Ctrl+C in the shell eemacs came from is not the page's
    ::posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
    const int rc = ::posix_spawn(&s->pid, prog.c_str(), &fa, &at, argv, environ);
    ::posix_spawn_file_actions_destroy(&fa);
    ::posix_spawnattr_destroy(&at);
    if (rc != 0) { ::unlink(s->path.c_str()); return false; }
    s->tab.loading = true;
    g_tabs.emplace(name, s);
    std::thread([s] { run(s); }).detach();
    return true;
}

void end(std::string_view name) {
    const auto it = g_tabs.find(name);
    if (it == g_tabs.end()) return;
    it->second->stop = true;
    it->second->poke();
    g_tabs.erase(it);
}

void end_all() {
    for (auto& [name, s] : g_tabs) {
        s->stop = true;
        s->poke();
    }
    g_tabs.clear();
}

Tab* find(std::string_view name) noexcept {
    Session* s = session(name);
    return s != nullptr ? &s->tab : nullptr;
}

void tell(std::string_view name, const std::string& form) {
    Session* s = session(name);
    if (s == nullptr) return;
    {
        std::lock_guard lk(s->m);
        for (const char c : form) c == '\n' ? s->out += "\\n" : s->out += c;   // (a form is a line)
        s->out += '\n';
    }
    s->poke();
}

std::vector<Asked> settle() {
    std::vector<Asked> out;
    std::vector<std::string> over;
    for (auto& [name, s] : g_tabs) {
        std::vector<Said> said;
        {
            std::lock_guard lk(s->m);
            said.swap(s->said);
        }
        Tab& t = s->tab;
        for (Said& x : said) {
            const Value& f = x.form;
            const std::string& what = f[0].s;
            Asked a;
            a.tab = name;
            if (x.scene) {
                t.scene = std::move(x.scene);
                take_scrolls(t);
                continue;
            }
            if (what == "scroll") { t.scrolls[static_cast<int>(f[1].num())] = f.vec(2); continue; }
            if (what == "cursor") { t.shape = shape_of(f[1].s); continue; }
            if (what == "over") { t.over = f[1].kind == Value::Kind::string ? f[1].s : std::string(); continue; }
            if (what == "picture") { t.pictures[static_cast<std::uint64_t>(f[1].num())] = {f[2].s, f[3].s}; continue; }
            if (what == "canvas") {
                Picture& p = t.pictures[static_cast<std::uint64_t>(f[1].num())];
                p = {f[2].s, "rgba", p.version + 1};
                continue;
            }
            if (what == "state") {
                t.url = f[1].s;
                t.title = f[2].s;
                t.back = f[3].yes();
                t.forward = f[4].yes();
                t.loading = f[5].yes();
                a.what = Asked::What::state;
            } else if (what == "menu") {
                a.what = Asked::What::menu;
                a.at = f.vec(1);
                a.at.y += static_cast<float>(f[4].num());
                for (std::size_t i = 5; i < f.items.size(); ++i) a.rows.push_back({f[i][0].s, f[i][1].yes(), f[i][2].yes()});
            } else if (what == "context") {
                a.what = Asked::What::context;
                a.at = f.vec(1);
                a.text = f[3].kind == Value::Kind::string ? f[3].s : std::string();
                a.more = f[4].kind == Value::Kind::string ? f[4].s : std::string();
                a.field = f[5].yes();
            } else if (what == "copy" || what == "say" || what == "new") {
                a.what = what == "copy" ? Asked::What::copy : what == "say" ? Asked::What::say : Asked::What::open;
                a.text = f[1].s;
            } else if (what == "found") {
                a.what = Asked::What::found;
                a.text = std::to_string(static_cast<int>(f[1].num())) + " " + std::to_string(static_cast<int>(f[2].num()));
            } else if (what == "key") {
                a.what = Asked::What::key;
                a.text = f[1].s;
            } else continue;
            out.push_back(std::move(a));
        }
        if (s->over) over.push_back(name);
    }
    for (std::string& n : over) {
        g_tabs.erase(n);
        Asked a;
        a.what = Asked::What::ended;
        a.tab = std::move(n);
        out.push_back(std::move(a));
    }
    return out;
}

void wake() { wake_ui(); }

void on_wake(std::function<void()> f) {
    std::lock_guard lk(g_wake_mu);
    g_wake = std::move(f);
}

} // namespace eemacs::app::web
