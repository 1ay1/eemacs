#include "launch.hpp"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

namespace eemacs::app::launch {

namespace {

constexpr const char* usage =
    "eemacs: a fast, friendly editor with Emacs underneath\n"
    "\n"
    "  eemacs [FOLDER | FILE...]    open a project or files in a window\n"
    "  eemacs -nw [FOLDER | FILE...]\n"
    "                               open them in this terminal (also --terminal;\n"
    "                               automatic without a display, as over SSH)\n"
    "\n"
    "  --foreground                 keep the window attached to this shell\n"
    "  --beginner, --emacs          start with the beginner (Zed-style keys) or the\n"
    "                               Emacs setup this time\n"
    "  --no-config                  read and write no settings\n"
    "  -h, --help                   this help\n"
    "\n"
    "Settings live in ~/.config/eemacs (custom.el; your own Lisp in init.el).\n";

[[nodiscard]] bool has(int argc, char** argv, std::string_view flag) {
    for (int i = 1; i < argc; ++i)
        if (argv[i] == flag) return true;
    return false;
}

[[nodiscard]] bool set(const char* var) {
    const char* v = std::getenv(var);
    return v && *v;
}

[[nodiscard]] std::filesystem::path log_path() {
    std::filesystem::path base;
    if (const char* x = std::getenv("XDG_CACHE_HOME"); x && *x) base = x;
    else if (const char* h = std::getenv("HOME"); h && *h) base = std::filesystem::path(h) / ".cache";
    else base = "/tmp";
    return base / "eemacs" / "eemacs.log";
}

int g_ready = -1;   // the child's end of "the window is up" (close-on-exec)
int g_log   = -1;   // where stderr goes once it is

} // namespace

std::optional<int> dispatch(int argc, char** argv) {
    if (has(argc, argv, "--batch-eval")) return std::nullopt;   // a headless Lisp child
    if (has(argc, argv, "--help") || has(argc, argv, "-h")) {
        std::fputs(usage, stdout);
        return 0;
    }
    const bool terminal = has(argc, argv, "-nw") || has(argc, argv, "--terminal") ||
                          (!set("WAYLAND_DISPLAY") && !set("DISPLAY"));
    if (!terminal || has(argc, argv, "--bench")) return std::nullopt;
    std::vector<std::string> args{"eemacs-tui"};
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a != "-nw" && a != "--terminal" && a != "--foreground") args.emplace_back(a);
    }
    std::vector<char*> av;
    for (auto& a : args) av.push_back(a.data());
    av.push_back(nullptr);
    std::error_code ec;
    if (const auto self = std::filesystem::read_symlink("/proc/self/exe", ec); !ec) {
        const auto tui = self.parent_path() / "eemacs-tui";
        ::execv(tui.c_str(), av.data());
    }
    ::execvp("eemacs-tui", av.data());
    std::fprintf(stderr, "eemacs: can't start the terminal editor (eemacs-tui): %s\n", std::strerror(errno));
    return 1;
}

std::optional<int> detach(int argc, char** argv) {
    if (has(argc, argv, "--batch-eval") || has(argc, argv, "--foreground") || has(argc, argv, "--bench"))
        return std::nullopt;
    if (!::isatty(STDIN_FILENO) && !::isatty(STDOUT_FILENO)) return std::nullopt;   // a launcher, a script
    int err[2], ready[2];
    if (::pipe2(err, O_CLOEXEC) != 0) return std::nullopt;
    if (::pipe2(ready, O_CLOEXEC) != 0) {
        ::close(err[0]), ::close(err[1]);
        return std::nullopt;
    }
    const pid_t pid = ::fork();
    if (pid < 0) {
        for (const int fd : {err[0], err[1], ready[0], ready[1]}) ::close(fd);
        return std::nullopt;
    }
    if (pid == 0) {   // the editor: its own session, off the shell's terminal
        ::close(err[0]), ::close(ready[0]);
        ::setsid();
        const int null = ::open("/dev/null", O_RDWR | O_CLOEXEC);
        std::error_code ec;
        const auto log = log_path();
        std::filesystem::create_directories(log.parent_path(), ec);
        g_log = ::open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        if (g_log < 0) g_log = null;
        ::dup2(null, STDIN_FILENO);
        ::dup2(g_log, STDOUT_FILENO);
        ::dup2(err[1], STDERR_FILENO);   // startup's errors reach the shell
        ::close(err[1]);
        g_ready = ready[1];
        return std::nullopt;
    }
    // the shell's side: relay stderr until the window is up or the editor
    // exits (ready closes either way: it's close-on-exec, so no subprocess
    // holds it); bounded, so a slow start never holds the prompt
    ::close(err[1]), ::close(ready[1]);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    char buf[4096];
    for (bool up = false; !up;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (left.count() <= 0) break;
        pollfd p[2] = {{err[0], POLLIN, 0}, {ready[0], POLLIN, 0}};
        const int r = ::poll(p, 2, static_cast<int>(left.count()));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        if (p[0].revents & POLLIN) {
            const ssize_t n = ::read(err[0], buf, sizeof buf);
            if (n > 0) (void)!::write(STDERR_FILENO, buf, static_cast<std::size_t>(n));
        }
        if (p[1].revents & (POLLIN | POLLHUP)) up = true;
    }
    // what's left of the startup output (the editor's last words if it failed)
    ::fcntl(err[0], F_SETFL, O_NONBLOCK);
    for (ssize_t n; (n = ::read(err[0], buf, sizeof buf)) > 0;)
        (void)!::write(STDERR_FILENO, buf, static_cast<std::size_t>(n));
    ::close(err[0]), ::close(ready[0]);
    int st = 0;
    if (::waitpid(pid, &st, WNOHANG) == pid) return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
    return 0;
}

void started() noexcept {
    if (g_ready < 0) return;
    ::dup2(g_log, STDERR_FILENO);   // from now on the log, not the shell
    ::close(g_ready);
    g_ready = -1;
}

} // namespace eemacs::app::launch
