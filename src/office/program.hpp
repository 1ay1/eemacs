#pragma once
// eemacs::office — another program, run without a shell, and what it writes. It
// is given nothing to read, and what it complains of is dropped.

#include <cerrno>
#include <string>
#include <vector>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace eemacs::office {

class Program {
  public:
    /// The first of `args` is found as a shell finds it.
    explicit Program(std::vector<std::string> args) {
        args.insert(args.begin(), {"env", "LC_ALL=C.UTF-8"});   // (names come out as they are, whatever language the system speaks)
        std::vector<char*> v;
        for (auto& a : args) v.push_back(a.data());
        v.push_back(nullptr);
        int ends[2];
        if (::pipe(ends) != 0) return;
        ::fcntl(ends[0], F_SETFD, FD_CLOEXEC), ::fcntl(ends[1], F_SETFD, FD_CLOEXEC);
        posix_spawn_file_actions_t acts;
        ::posix_spawn_file_actions_init(&acts);
        ::posix_spawn_file_actions_addopen(&acts, 0, "/dev/null", O_RDONLY, 0);
        ::posix_spawn_file_actions_adddup2(&acts, ends[1], 1);
        ::posix_spawn_file_actions_addopen(&acts, 2, "/dev/null", O_WRONLY, 0);
        if (::posix_spawnp(&pid_, "env", &acts, nullptr, v.data(), environ) != 0) pid_ = -1;
        ::posix_spawn_file_actions_destroy(&acts);
        ::close(ends[1]);
        from_ = ends[0];
    }
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    ~Program() { (void)ended_well(); }

    /// Up to `most` bytes more; 0 at the end.
    [[nodiscard]] std::size_t read(char* to, std::size_t most) const {
        for (;;) {
            const ssize_t n = from_ < 0 ? 0 : ::read(from_, to, most);
            if (n >= 0) return static_cast<std::size_t>(n);
            if (errno != EINTR) return 0;
        }
    }
    /// Stops listening, waits for its end; false when it failed or isn't there.
    bool ended_well() {
        if (from_ >= 0) ::close(from_), from_ = -1;
        if (pid_ > 0) {
            int how = 0;
            while (::waitpid(pid_, &how, 0) < 0 && errno == EINTR) {}
            well_ = WIFEXITED(how) && WEXITSTATUS(how) == 0;
            missing_ = WIFEXITED(how) && WEXITSTATUS(how) == 127;   // (env's word for it)
            pid_ = -1;
        }
        return well_;
    }
    /// It isn't on this system: known once it has ended.
    [[nodiscard]] bool missing() const { return missing_; }

  private:
    pid_t pid_ = -1;
    int   from_ = -1;
    bool  well_ = false, missing_ = true;
};

} // namespace eemacs::office
