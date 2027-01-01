// eemacs::app::pdf — the editor's side of a PDF's process (pdf.hpp).

#include "editor/pdf.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include <fcntl.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

extern char** environ;

namespace eemacs::app::pdf {

namespace {

[[nodiscard]] std::string own_program() {
#if defined(__APPLE__)
    char b[4096];
    std::uint32_t n = sizeof b;
    return ::_NSGetExecutablePath(b, &n) == 0 ? std::string(b) : std::string();
#else
    std::error_code ec;
    const auto p = std::filesystem::read_symlink("/proc/self/exe", ec);
    return !ec && std::filesystem::exists(p, ec) ? p.string() : "/proc/self/exe";   // (a new version took its place: this one still runs)
#endif
}

/// Numbers out of what the process said; one that says less than it promised gives zeros.
class From {
  public:
    explicit From(std::string_view s) : s_(s) {}
    [[nodiscard]] std::uint32_t u32() { return take<std::uint32_t>(); }
    [[nodiscard]] float f32() { return take<float>(); }
    [[nodiscard]] std::string text() {
        const std::size_t n = std::min<std::size_t>(u32(), s_.size());
        std::string out(s_.substr(0, n));
        s_.remove_prefix(n);
        return out;
    }
    [[nodiscard]] std::size_t left() const { return s_.size(); }
    [[nodiscard]] mayag::Rect rect() {
        const float x = f32(), y = f32(), x2 = f32(), y2 = f32();
        return {{std::min(x, x2), std::min(y, y2)}, {std::abs(x2 - x), std::abs(y2 - y)}};
    }

  private:
    template <class T> T take() {
        T v{};
        if (s_.size() < sizeof v) { s_ = {}; return v; }
        std::memcpy(&v, s_.data(), sizeof v);
        s_.remove_prefix(sizeof v);
        return v;
    }
    std::string_view s_;
};

[[nodiscard]] std::shared_ptr<const Words> words_of(std::string_view bytes) {
    From f(bytes);
    auto w = std::make_shared<Words>();
    w->text = f.text();
    const std::size_t n = std::min<std::size_t>(f.u32(), f.left() / 16);
    for (std::size_t i = 0; i < n; ++i) w->boxes.push_back(f.rect());
    for (std::size_t i = 0; i < w->text.size() && w->starts.size() < n; ++i)
        if ((static_cast<unsigned char>(w->text[i]) & 0xC0) != 0x80) w->starts.push_back(i);
    w->boxes.resize(w->starts.size());
    const std::size_t links = std::min<std::size_t>(f.u32(), f.left() / 28);
    for (std::size_t i = 0; i < links; ++i) {
        Link l{.at = f.rect()};
        l.page = static_cast<int>(f.u32()) - 1;
        l.y = f.f32();
        l.to = f.text();
        w->links.push_back(std::move(l));
    }
    return w;
}

[[nodiscard]] std::vector<eemacs::gui::PageMark> marks_of(From& f) {
    std::vector<eemacs::gui::PageMark> out;
    const std::size_t n = std::min<std::size_t>(f.u32(), f.left() / 36);
    for (std::size_t i = 0; i < n; ++i) {
        eemacs::gui::PageMark k;
        k.index = static_cast<int>(f.u32()), k.kind = static_cast<int>(f.u32());
        k.at = f.rect(), k.ink = f.u32();
        k.note = f.text(), k.by = f.text();
        out.push_back(std::move(k));
    }
    return out;
}
/// The page's form: it comes after its marks.
[[nodiscard]] std::vector<eemacs::gui::PageField> fields_of(From& f) {
    std::vector<eemacs::gui::PageField> out;
    const std::size_t n = std::min<std::size_t>(f.u32(), f.left() / 36);
    for (std::size_t i = 0; i < n; ++i) {
        eemacs::gui::PageField k;
        k.id = static_cast<int>(f.u32()), k.kind = static_cast<int>(f.u32());
        k.at = f.rect();
        const std::size_t is = f.u32();
        k.on = (is & 1u) != 0, k.fixed = (is & 2u) != 0, k.lines = (is & 4u) != 0, k.secret = (is & 8u) != 0;
        k.says = f.text();
        for (std::size_t c = std::min<std::size_t>(f.u32(), f.left() / 4); c > 0; --c) k.choices.push_back(f.text());
        out.push_back(std::move(k));
    }
    return out;
}

} // namespace

std::string hex(std::string_view s) {
    std::string out;
    for (const char c : s) for (const int by : {4, 0}) out += "0123456789abcdef"[static_cast<unsigned char>(c) >> by & 15];
    return out;
}

struct Reader::Session {
    int                   fd = -1;
    pid_t                 pid = 0;
    std::mutex            mu;
    std::vector<Said>     said;
    std::function<void()> wake;
    std::atomic<bool>     over{false};
    std::string           asked;   // what the process has yet to take (the UI thread's)

    Session() = default;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    /// Only here, when neither the thread nor the Reader has it any more: closed sooner,
    /// its number could be another file's by the time the Reader hangs up.
    ~Session() { if (fd >= 0) ::close(fd); }

    /// As much as it takes now; the rest when it has answered some (many pages marked at once).
    void send() {
        while (fd >= 0 && !asked.empty()) {
            const ssize_t n = ::send(fd, asked.data(), asked.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
            if (n <= 0) return;
            asked.erase(0, static_cast<std::size_t>(n));
        }
    }
    void put(Said s) {
        {
            std::lock_guard lk(mu);
            said.push_back(std::move(s));
        }
        if (!over && wake) wake();
    }
    void listen() {
        std::string in;
        std::vector<char> buf(1 << 18);
        bool sized = false;
        const auto more = [&] {
            const ssize_t n = ::read(fd, buf.data(), buf.size());
            if (n < 0 && errno == EINTR) return true;
            if (n <= 0) return false;
            in.append(buf.data(), static_cast<std::size_t>(n));
            return true;
        };
        while (!over) {
            const std::size_t e = in.find('\n');
            if (e == std::string::npos) {
                if (in.size() > 200 || !more()) break;
                continue;
            }
            char what[16] = {};
            int a = 0, w = 0, h = 0;
            std::size_t n = 0;
            if (std::sscanf(in.c_str(), "%15s %d %d %d %zu", what, &a, &w, &h, &n) != 5 || n > 300'000'000) break;
            in.erase(0, e + 1);
            in.reserve(n + 256);
            bool whole = true;
            while (in.size() < n && (whole = more())) {}
            if (!whole) break;
            const std::string_view bytes = std::string_view(in).substr(0, n), kind = what;
            Said s{.page = a, .w = w, .h = h};
            if (kind == "sizes") {
                s.what = Said::What::sizes;
                sized = true;
                From f(bytes);
                if (a > 0) for (int i = 0; i < a && f.left() >= 8; ++i) { const float x = f.f32(); s.sizes.push_back({std::max(1.0f, x), std::max(1.0f, f.f32())}); }
                else s.why = std::string(bytes);
            } else if (kind == "drawn" || kind == "thumb" || kind == "part") {
                s.what = kind == "drawn" ? Said::What::drawn : kind == "thumb" ? Said::What::thumb : Said::What::part;
                s.page = a / 8, s.look = a % 8;
                s.rgba.assign(bytes.begin(), bytes.end());
            } else if (kind == "clip") s.what = Said::What::clip, s.why = std::string(bytes);
            else if (kind == "words") {
                s.what = Said::What::words;
                s.words = words_of(bytes);
            } else if (kind == "labels") {
                s.what = Said::What::labels;
                for (From f(bytes); f.left() >= 4;) s.labels.push_back(f.text());
            } else if (kind == "outline") {
                s.what = Said::What::outline;
                From f(bytes);
                for (std::size_t i = std::min<std::size_t>(f.u32(), f.left() / 20); i > 0; --i) {
                    eemacs::gui::PageHeading t;
                    t.depth = static_cast<int>(f.u32()), t.page = static_cast<int>(f.u32()) - 1;
                    t.y = f.f32(), t.open = f.u32() != 0, t.title = f.text();
                    s.outline.push_back(std::move(t));
                }
            } else if (kind == "marks") {
                s.what = Said::What::marks;
                From f(bytes);
                for (int i = 0; i < w && f.left() >= 8; ++i) s.marks.push_back(marks_of(f)), s.fields.push_back(fields_of(f));
            } else if (kind == "changed" || kind == "about" || kind == "extracted") {
                s.what = kind == "changed" ? Said::What::changed : kind == "about" ? Said::What::about : Said::What::extracted;
                s.why = std::string(bytes);
            } else if (kind == "locked") s.what = Said::What::locked;
            else {   // (not known on this side: the next may be)
                in.erase(0, n);
                continue;
            }
            in.erase(0, n);
            put(std::move(s));
        }
        ::kill(pid, SIGKILL);   // (it ended, or said what makes no sense)
        int status = 0;
        ::waitpid(pid, &status, 0);
        if (!over) put({.what = Said::What::ended, .why = sized ? "Reading it stopped halfway" : "It can't be read"});
    }
};

Reader::Reader(const std::string& file, std::function<void()> wake) : s_(std::make_shared<Session>()) {
    s_->wake = std::move(wake);
    std::string prog = own_program(), flag = "--pdf-pages", name = file;
    int pair[2] = {-1, -1};
    if (prog.empty() || ::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) {
        s_->put({.what = Said::What::ended, .why = "It can't be read"});
        return;
    }
    for (const int f : pair) ::fcntl(f, F_SETFD, FD_CLOEXEC);
    const int room = 4 << 20;   // (a page is a few megabytes: fewer turns between the two)
    ::setsockopt(pair[1], SOL_SOCKET, SO_SNDBUF, &room, sizeof room);
    posix_spawn_file_actions_t fa;
    ::posix_spawn_file_actions_init(&fa);
    ::posix_spawn_file_actions_adddup2(&fa, pair[1], 0);
    ::posix_spawn_file_actions_adddup2(&fa, pair[1], 1);
    ::posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    posix_spawnattr_t at;
    ::posix_spawnattr_init(&at);
    sigset_t none, all;
    sigemptyset(&none);
    sigfillset(&all);
    ::posix_spawnattr_setsigmask(&at, &none);
    ::posix_spawnattr_setsigdefault(&at, &all);
    ::posix_spawnattr_setpgroup(&at, 0);
    ::posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
    char* argv[] = {prog.data(), flag.data(), name.data(), nullptr};
    const int rc = ::posix_spawn(&s_->pid, prog.c_str(), &fa, &at, argv, environ);
    ::posix_spawn_file_actions_destroy(&fa);
    ::posix_spawnattr_destroy(&at);
    ::close(pair[1]);
    if (rc != 0) {
        ::close(pair[0]);
        s_->put({.what = Said::What::ended, .why = "It can't be read"});
        return;
    }
    s_->fd = pair[0];
    std::thread([s = s_] { s->listen(); }).detach();
}

Reader::~Reader() {
    s_->over = true;
    if (s_->fd >= 0) ::shutdown(s_->fd, SHUT_RDWR);   // the thread wakes, sees it is over and buries the process
}

void Reader::ask(const std::string& line) {
    if (s_->fd < 0) return;
    s_->asked += line + "\n";
    s_->send();
}

std::vector<Said> Reader::settle() {
    s_->send();
    std::lock_guard lk(s_->mu);
    return std::exchange(s_->said, {});
}

} // namespace eemacs::app::pdf
