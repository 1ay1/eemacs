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

#include <csignal>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <sys/socket.h>
#include <sys/un.h>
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
    "  --background                 give this shell its prompt back once the window is up\n"
    "  --foreground                 print messages here, not in ~/.cache/eemacs/eemacs.log\n"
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
int g_log   = -1;   // where the output goes once it is
int g_done  = -1;   // the editor's end of "I have quit" (close-on-exec)

#ifdef __linux__
volatile pid_t g_editor = 0;

/// A signal sent to the process the shell knows (kill, timeout) is the
/// editor's. Ctrl+C is not passed on: the terminal sent it to both.
void pass_on(int sig, siginfo_t* info, void*) {
    if (info && info->si_code == SI_KERNEL) return;
    if (g_editor > 0) ::kill(g_editor, sig);
}

/// The process the shell waits on: gone the moment the editor says it has
/// quit, with its exit code. Giving back what a window on the GPU held takes
/// the kernel a good part of a second, and a prompt has no reason to wait for
/// that. An editor that died without a word is waited for as any child.
[[noreturn]] void wait_for_editor(pid_t pid, int done) {
    g_editor = pid;
    struct sigaction sa {};
    sa.sa_sigaction = pass_on;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    for (const int sig : {SIGINT, SIGTERM, SIGHUP, SIGQUIT}) ::sigaction(sig, &sa, nullptr);
    unsigned char code = 0;
    for (;;) {
        const ssize_t n = ::read(done, &code, 1);
        if (n == 1) ::_exit(code);
        if (n < 0 && errno == EINTR) continue;
        break;
    }
    int st = 0;
    while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (WIFSIGNALED(st)) std::fprintf(stderr, "eemacs: ended by a signal (%s)\n", ::strsignal(WTERMSIG(st)));
    ::_exit(WIFEXITED(st) ? WEXITSTATUS(st) : WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 1);
}
#endif

[[nodiscard]] int open_log() {
    std::error_code ec;
    const auto log = log_path();
    std::filesystem::create_directories(log.parent_path(), ec);
    return ::open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
}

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
        if (a != "-nw" && a != "--terminal" && a != "--foreground" && a != "--background") args.emplace_back(a);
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
    if (has(argc, argv, "--batch-eval") || has(argc, argv, "--bench")) return std::nullopt;
    if (!has(argc, argv, "--background")) {
#ifdef __linux__
        // the shell waits on this process, the editor is its child (wait_for_editor)
        if (int done[2]; !set("EEMACS_NO_WAITER") && ::pipe2(done, O_CLOEXEC) == 0) {
            const pid_t pid = ::fork();
            if (pid > 0) {
                ::close(done[1]);
                wait_for_editor(pid, done[0]);
            }
            ::close(done[0]);
            if (pid == 0) {
                g_done = done[1];
                ::prctl(PR_SET_PDEATHSIG, SIGTERM);   // the waiter killed outright: the editor quits too
            } else {
                ::close(done[1]);
            }
        }
#endif
        // The shell waits, as for any command. The programs Lisp starts must
        // not: without a controlling terminal, git asking for a password fails
        // at once instead of reading this shell's keyboard. Ctrl+C still comes.
        if (const int tty = ::open("/dev/tty", O_RDWR | O_CLOEXEC); tty >= 0) {
            (void)::ioctl(tty, TIOCNOTTY);
            ::close(tty);
        }
        if (!has(argc, argv, "--foreground") && ::isatty(STDERR_FILENO)) g_log = open_log();
        return std::nullopt;
    }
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
        g_log = open_log();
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
    if (g_log >= 0) ::dup2(g_log, STDERR_FILENO);   // from now on the log, not the shell
    if (g_ready < 0) return;
    ::close(g_ready);
    g_ready = -1;
}

void leaving(int code) noexcept {
    // the window goes now: left to the kernel, its socket is closed after
    // everything the GPU held, and it stays on screen until then
    if (DIR* d = ::opendir("/proc/self/fd")) {
        while (const dirent* e = ::readdir(d)) {
            const int fd = std::atoi(e->d_name);
            sockaddr_un peer{};
            socklen_t len = sizeof peer;
            if (fd > STDERR_FILENO && fd != ::dirfd(d) && ::getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &len) == 0 &&
                peer.sun_family == AF_UNIX && std::string_view(peer.sun_path, ::strnlen(peer.sun_path, sizeof peer.sun_path)).find("wayland") != std::string_view::npos)
                ::shutdown(fd, SHUT_RDWR);
        }
        ::closedir(d);
    }
    if (g_done >= 0) {   // and the shell has its prompt
        const auto c = static_cast<unsigned char>(code);
        (void)!::write(g_done, &c, 1);
    }
}

} // namespace eemacs::app::launch
