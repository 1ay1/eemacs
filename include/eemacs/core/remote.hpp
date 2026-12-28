#pragma once
// eemacs::core::remote — files and programs on another computer, over ssh.
//
// A remote file has the name Emacs gives it, "/ssh:HOST:/path". One ssh
// connection a host carries everything: a small helper sent over it (nothing
// is installed there) answers questions, and says what changed in the folders
// it was asked about. So what is known here stays true without asking again:
// a file's attributes are looked up as fast as a local file's, however far
// away it is, and opening a file costs one round trip, not one a question.
//
// Any thread may call; a call that waits for the server says so ("waits").
// Logging in (passwords, a new host's key) is not here: `attach` is given an
// ssh command that is already let in (eemacs-remote.el makes the connection).

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core::remote {

struct Place { std::string host, path; };

/// "/ssh:me@box#2222:/src/a.c" → {"me@box#2222", "/src/a.c"}; nullopt for a local name (and for
/// one through several hosts, which is TRAMP's).
[[nodiscard]] std::optional<Place> place(std::string_view file);
[[nodiscard]] std::string name(std::string_view host, std::string_view path);
/// The host as people say it: "me@box".
[[nodiscard]] std::string_view host_label(std::string_view host) noexcept;

/// What a file is. `mode` 0: there is none.
struct Record {
    std::uint32_t mode = 0;      ///< its own (a link's says link)
    std::uint32_t follow = 0;    ///< ... and of what a link leads to; 0: nowhere
    std::int64_t  links = 0, uid = 0, gid = 0, size = 0;
    std::int64_t  modified = 0, changed = 0, accessed = 0;   ///< nanoseconds
    std::uint64_t inode = 0, device = 0;
    std::string   user, group, target;

    [[nodiscard]] bool exists() const noexcept { return follow != 0; }
    [[nodiscard]] bool there() const noexcept { return mode != 0; }   ///< (a broken link is there, and leads nowhere)
    [[nodiscard]] bool dir() const noexcept { return (follow & 0170000) == 0040000; }
    [[nodiscard]] bool regular() const noexcept { return (follow & 0170000) == 0100000; }
    [[nodiscard]] bool link() const noexcept { return (mode & 0170000) == 0120000; }
    friend bool operator==(const Record&, const Record&) = default;
};

enum class State : std::uint8_t { none, connecting, up, lost };

struct Info {
    std::string home, user, node, system, machine, shell;
    std::int64_t uid = -1;
    std::vector<std::int64_t> groups;
    double latency_ms = 0;   ///< there and back, lately
};

struct Reply {
    bool ok = false;
    bool lost = false;                 ///< the connection, not the request, failed
    bool stopped = false;              ///< the caller gave up waiting
    int  error = 0;                    ///< errno
    std::string why;                   ///< the system's words for it
    std::vector<std::string> fields;
};

/// Asked while waiting, several times a second: true gives up.
using Stop = std::function<bool()>;

/// Start the helper through `ssh` (a command that runs its last argument on
/// the host). `state` is `connecting` until it says hello.
bool attach(const std::string& host, std::vector<std::string> ssh, std::string& why);
void detach(std::string_view host);
[[nodiscard]] State state(std::string_view host);
[[nodiscard]] std::optional<Info> info(std::string_view host);
/// What a login shell there gives its programs ("NAME=VALUE"), told soon after hello; empty until then.
[[nodiscard]] std::vector<std::string> environment(std::string_view host);
/// Where the program `name` is there, as told with the environment ("": there was none); nullopt before that.
[[nodiscard]] std::optional<std::string> program(std::string_view host, const std::string& name);
/// Why the last connection ended ("no-python": the host has none to run the helper).
[[nodiscard]] std::string why_lost(std::string_view host);
/// How to start a program there in a terminal of ours: the ssh command `attach` was given.
[[nodiscard]] std::vector<std::string> ssh_command(std::string_view host);

/// `script` (for /bin/sh) as the one argument ssh is given: every login shell passes it on as it is.
[[nodiscard]] std::string shell_argument(std::string_view script);
[[nodiscard]] std::string sh_quote(std::string_view s);

/// Told from any thread when a host's state changes, and when something in a watched project did.
void on_state(std::function<void(const std::string& host, State)> f);
void on_changed(std::function<void()> f);

/// Ask and wait for the answer; `stop` may end the wait (a running program is then ended too).
[[nodiscard]] Reply ask(std::string_view host, std::vector<std::string> request, const Stop& stop = {});
/// Ask without waiting: `then` runs on the link's thread.
void post(std::string_view host, std::vector<std::string> request, std::function<void(Reply)> then = {});

/// What a file is: known already, or waits. `known`, when given, says whether it could be told.
[[nodiscard]] Record stat(std::string_view host, std::string_view path, const Stop& stop = {}, Reply* trouble = nullptr);
/// A folder's names and what each is; nullopt with `trouble` told. Waits when it isn't known.
struct Entry { std::string name; bool dir = false; Record record; };
[[nodiscard]] std::optional<std::vector<Entry>> list(std::string_view host, std::string_view path, const Stop& stop = {}, Reply* trouble = nullptr);
/// May this user (of the host) read 'r', write 'w', run 'x' it?
[[nodiscard]] bool may(std::string_view host, std::string_view path, char what, const Stop& stop = {});

/// Everything opening `path` will ask, asked at once and not waited for.
void prefetch(std::string_view host, std::string_view path);
/// Copy a file here / there, whole or not at all. `how`: "", "append", "new", "at N".
[[nodiscard]] Reply get(std::string_view host, std::string_view path, const std::string& local, const Stop& stop = {});
[[nodiscard]] Reply put(std::string_view host, const std::string& local, std::string_view path, std::string_view how = {},
                        int mode = 0, const Stop& stop = {});
/// The whole of a small file.
[[nodiscard]] std::optional<std::string> read(std::string_view host, std::string_view path, const Stop& stop = {});
/// Run a program there: fields are its exit code, output and errors.
[[nodiscard]] Reply run(std::string_view host, std::string_view dir, const std::vector<std::string>& argv, std::string input = {},
                        const std::vector<std::string>& env = {}, const Stop& stop = {});

/// A connection to the user's terminals there (remote_hub.py): they outlive this link, and the
/// editor. -1: not now, or `never` with this link (the server won't have it). Waits; the caller closes it.
[[nodiscard]] int terminals(std::string_view host, bool& never);

/// The folders of a project: `on_changed` is told of what happens in them.
void watch(std::string_view host, const std::vector<std::string>& dirs);
/// Something was changed by a program we did not wait for: look again.
void forget(std::string_view host, std::string_view path);

} // namespace eemacs::core::remote
