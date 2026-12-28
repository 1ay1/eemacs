// eemacs::core::remote against the real helper, run by a shell on this
// computer: `sh -c COMMAND` runs a command as `ssh HOST COMMAND` does, so
// everything but the network is what a server sees.

#include <eemacs/core/git.hpp>
#include <eemacs/core/project.hpp>
#include <eemacs/core/remote.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <poll.h>
#include <unistd.h>

namespace remote = eemacs::core::remote;
namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {

int failed = 0;
#define CHECK(x)                                                                  \
    do {                                                                          \
        if (!(x)) ++failed, std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); \
    } while (0)

void put(const fs::path& p, std::string_view text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
[[nodiscard]] std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
template <class F> [[nodiscard]] bool soon(F f) {
    for (int i = 0; i < 1000; ++i) {
        if (f()) return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

void names() {
    const auto p = remote::place("/ssh:me@box#2222:/src/a.c");
    CHECK(p && p->host == "me@box#2222" && p->path == "/src/a.c");
    CHECK(remote::host_label(p->host) == "me@box");
    CHECK(remote::name(p->host, p->path) == "/ssh:me@box#2222:/src/a.c");
    CHECK(remote::place("/ssh:me@[::1]:/x")->host == "me@[::1]");
    CHECK(remote::place("/ssh:box:")->path == "/");
    CHECK(!remote::place("/home/me/ssh:x"));
    CHECK(!remote::place("/ssh:box"));             // a name being typed
    CHECK(!remote::place("/ssh:a|ssh:b:/x"));      // through a: TRAMP's
}

/// The window's end of a terminal there (remote_hub.py says what is said).
struct Terminal {
    int fd = -1;
    std::string in, out;
    std::uint64_t had = 0;
    std::vector<std::pair<char, std::vector<std::string>>> told;

    static std::string pack(std::initializer_list<std::string> fields) {
        std::string b;
        for (const auto& f : fields) {
            for (const int s : {24, 16, 8, 0}) b += static_cast<char>(f.size() >> s & 0xFF);
            b += f;
        }
        return b;
    }
    static std::size_t u32(std::string_view b) {
        std::size_t n = 0;
        for (std::size_t i = 0; i < 4; ++i) n = n << 8 | static_cast<unsigned char>(b[i]);
        return n;
    }
    explicit Terminal(const char* host) {
        bool never = false;
        fd = remote::terminals(host, never);
        CHECK(fd >= 0 && !never);
    }
    ~Terminal() { if (fd >= 0) ::close(fd); }
    void say(char kind, const std::string& body) const {
        const std::string m = kind + pack({body});
        CHECK(::write(fd, m.data(), m.size()) == static_cast<ssize_t>(m.size()));
    }
    void attach(const std::string& token, const std::string& from, const std::string& dir, bool fresh) const {
        say('A', pack({token, from, "80", "24", dir, dir, "/bin/sh", fresh ? "1" : "0"}));
    }
    [[nodiscard]] const std::vector<std::string>* heard(char kind) const {
        for (const auto& [k, f] : told) if (k == kind) return &f;
        return nullptr;
    }
    template <class F> [[nodiscard]] bool until(F done) {
        while (!done()) {
            pollfd p{fd, POLLIN, 0};
            char buf[65536];
            const ssize_t n = ::poll(&p, 1, 8000) == 1 ? ::read(fd, buf, sizeof buf) : 0;
            if (n <= 0) return false;
            in.append(buf, static_cast<std::size_t>(n));
            while (in.size() >= 5 && in.size() >= 5 + u32(std::string_view(in).substr(1))) {
                const std::string body = in.substr(5, u32(std::string_view(in).substr(1)));
                if (in[0] == 'o') out += body, had += body.size();
                else {
                    std::vector<std::string> f;
                    for (std::size_t at = 0; at + 4 <= body.size(); at += 4 + f.back().size()) f.push_back(body.substr(at + 4, u32(std::string_view(body).substr(at))));
                    told.emplace_back(in[0], std::move(f));
                }
                in.erase(0, 5 + body.size());
            }
        }
        return true;
    }
    [[nodiscard]] bool shows(std::string_view what) { return until([&] { return out.contains(what); }); }
};

/// A terminal's program goes on without its window, and without the connection.
void terminals(const std::string& dir) {
    std::string why;
    std::uint64_t had = 0;
    {
        Terminal t("box");
        t.attach("one", "", dir, true);
        t.say('i', "stty size; cat go; echo is $((40 + 2)); while [ ! -e go ]; do :; done; echo th\"\"rough\n");
        CHECK(t.shows("24 80") && t.shows("is 42"));
        had = t.had;
    }
    remote::detach("box");
    put(dir + "/go", "");
    CHECK(remote::attach("box", {"sh", "-c"}, why) && soon([] { return remote::state("box") == remote::State::up; }));
    CHECK(remote::ask("box", {"terms"}).fields.size() == 5);
    {
        Terminal t("box");   // the window that had it: what it has isn't said again
        t.attach("one", std::to_string(had), dir, false);
        CHECK(t.shows("through") && !t.out.contains("is 42") && t.heard('S')->at(0) == std::to_string(had));
        t.say('w', Terminal::pack({"90", "30"}));
        t.say('i', "stty size\n");
        CHECK(t.shows("30 90"));
        // `eemacs FILE` there opens it here, and waits to be told it is done with
        t.say('i', "eemacs --wait go:3 src; echo wa\"\"ited $?\n");
        CHECK(t.until([&] { return t.heard('e') != nullptr; }));
        if (const auto* e = t.heard('e')) {
            CHECK(e->size() == 7 && e->at(1) == "1" && e->at(3) == dir + "/go" && e->at(4) == "3" && e->at(5) == dir + "/src");
            CHECK(!t.out.contains("waited"));
            t.say('d', e->at(0));
        }
        CHECK(t.shows("waited 0"));
    }
    Terminal t("box");   // another window: all of it
    t.attach("one", "", dir, false);
    CHECK(t.shows("waited 0") && t.out.contains("is 42"));
    CHECK(remote::ask("box", {"terms"}).fields.empty());   // (it is open)
    t.say('i', "exit\n");
    CHECK(t.until([&] { return t.heard('x') != nullptr; }));
    Terminal gone("box");
    gone.attach("one", "", dir, false);
    CHECK(gone.until([&] { return gone.heard('n') != nullptr; }));
}

} // namespace

int main() {
    names();
    const fs::path root = fs::canonical(fs::temp_directory_path()) / ("eemacs-remote-" + std::to_string(::getpid()));
    fs::remove_all(root);
    put(root / "src/main.py", "print('hi')\n");
    put(root / "src/deep/a.txt", "a");
    put(root / "build/out.o", "x");
    put(root / ".gitignore", "build/\n");
    fs::create_symlink("main.py", root / "src/link.py");
    fs::create_symlink("nowhere", root / "src/broken");
    const std::string at = root.string();
    ::setenv("EEMACS_HUB", (at + "/hub").c_str(), 1);   // (not the one this computer's terminals may be in)

    CHECK(remote::state("box") == remote::State::none);
    CHECK(!remote::stat("box", "/").there());   // nobody there: says so, and doesn't wait
    std::atomic<int> ups{0}, losses{0}, changes{0};
    remote::on_state([&](const std::string&, remote::State s) { s == remote::State::up ? ++ups : ++losses; });
    remote::on_changed([&] { ++changes; });
    std::string why;
    CHECK(remote::attach("box", {"sh", "-c"}, why));
    if (!soon([] { return remote::state("box") != remote::State::connecting; }) || remote::state("box") != remote::State::up) {
        std::fprintf(stderr, "no helper: %s\n", remote::why_lost("box").c_str());
        return remote::why_lost("box") == "no-python" ? 77 : 1;
    }
    CHECK(soon([&] { return ups == 1; }));
    CHECK(!remote::info("box")->home.empty() && !remote::info("box")->user.empty());

    // ── what files are ──
    const auto py = remote::stat("box", at + "/src/main.py");
    CHECK(py.regular() && py.size == 12 && !py.link());
    CHECK(remote::stat("box", at + "/src/").dir());
    CHECK(remote::stat("box", at + "/src/link.py").link() && remote::stat("box", at + "/src/link.py").regular());
    CHECK(remote::stat("box", at + "/src/link.py").target == "main.py");
    CHECK(remote::stat("box", at + "/src/broken").there() && !remote::stat("box", at + "/src/broken").exists());
    CHECK(!remote::stat("box", at + "/src/none").there());
    CHECK(!remote::stat("box", at + "/no/such/place").there());
    CHECK(remote::stat("box", "/").dir());
    CHECK(remote::may("box", at + "/src/main.py", 'r') && remote::may("box", at + "/src/main.py", 'w') && !remote::may("box", at + "/src/main.py", 'x'));
    const auto l = remote::list("box", at + "/src");
    CHECK(l && l->size() == 4);
    remote::Reply trouble;
    CHECK(!remote::list("box", at + "/nope", {}, &trouble) && trouble.error == ENOENT);

    // what is known is not asked again, and is never stale: a change made there by anyone is told
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 20000; ++i) (void)remote::stat("box", at + "/src/main.py");
        CHECK(std::chrono::steady_clock::now() - t0 < 2s);
    }
    put(root / "src/main.py", "print('longer')\n");
    CHECK(soon([&] { return remote::stat("box", at + "/src/main.py").size == 16; }));
    put(root / "src/new.py", "1");
    CHECK(soon([&] { return remote::stat("box", at + "/src/new.py").size == 1; }));
    fs::remove(root / "src/new.py");
    CHECK(soon([&] { return !remote::stat("box", at + "/src/new.py").there(); }));
    // ... and what a program we ran changed is known when it is done, not soon after
    for (int i = 0; i < 50; ++i) {
        const std::string f = "made" + std::to_string(i);
        const auto r = remote::run("box", at + "/src", {"sh", "-c", "printf xyz > " + f});
        CHECK(r.ok && r.fields[0] == "0");
        CHECK(remote::stat("box", at + "/src/" + f).size == 3);
    }
    fs::rename(root / "src/deep", root / "src/deeper");
    CHECK(soon([&] { return !remote::stat("box", at + "/src/deep/a.txt").there() && remote::stat("box", at + "/src/deeper/a.txt").size == 1; }));

    // a link is what it leads to, now: its own folder is told nothing when that changes
    fs::create_symlink("../later/x", root / "src/ahead");
    CHECK(soon([&] { return remote::stat("box", at + "/src/ahead").there(); }) && !remote::stat("box", at + "/src/ahead").exists());
    put(root / "later/x", "x");
    CHECK(soon([&] { return remote::stat("box", at + "/src/ahead").regular(); }));
    fs::remove(root / "later/x");
    CHECK(soon([&] { return !remote::stat("box", at + "/src/ahead").exists(); }));
    fs::create_symlink("src/deeper", root / "deep");                     // ".." from a folder that is a link
    fs::create_symlink("../main.py", root / "src/deeper/up.py");
    CHECK(soon([&] { return remote::stat("box", at + "/deep/up.py").regular(); }));

    // ── bytes ──
    const std::string here = (root / "here").string();
    CHECK(remote::get("box", at + "/src/main.py", here).ok && slurp(here) == "print('longer')\n");
    std::string big;
    for (int i = 0; big.size() < 5'500'000; ++i) big += std::to_string(i) + '\0';
    put(here, big);
    CHECK(remote::put("box", here, at + "/big.bin").ok && slurp(root / "big.bin") == big);
    CHECK(remote::stat("box", at + "/big.bin").size == static_cast<std::int64_t>(big.size()));
    CHECK(remote::get("box", at + "/big.bin", here + "2").ok && slurp(here + "2") == big);
    put(here, "one");
    CHECK(remote::put("box", here, at + "/one", "new").ok);
    CHECK(remote::put("box", here, at + "/one", "new").error == EEXIST);
    CHECK(remote::put("box", here, at + "/one", "append").ok && slurp(root / "one") == "oneone");
    CHECK(remote::put("box", here, at + "/no/dir/one").error == ENOENT);
    CHECK(remote::get("box", at + "/none", here).error == ENOENT);
    remote::prefetch("box", at + "/src/main.py");
    CHECK(remote::read("box", at + "/src/main.py") == "print('longer')\n");
    remote::prefetch("box", at + "/src/main.py");
    CHECK(soon([&] { return remote::stat("box", at + "/src/main.py").there(); }));
    put(root / "src/main.py", "changed since\n");   // read ahead, then changed: what is read is the change
    CHECK(soon([&] { return remote::stat("box", at + "/src/main.py").size == 14; }));
    CHECK(remote::read("box", at + "/src/main.py") == "changed since\n");

    // ── programs ──
    CHECK(soon([] { return remote::program("box", "git").has_value(); }));
    CHECK(remote::program("box", "sh")->ends_with("/sh") && remote::program("box", "no-such-program") == "");
    CHECK(!remote::environment("box").empty());
    const auto echo = remote::run("box", at, {"cat"}, "in\n");
    CHECK(echo.ok && echo.fields.size() == 3 && echo.fields[1] == "in\n");
    const auto sad = remote::run("box", at, {"sh", "-c", "echo $WHO >&2; exit 3"}, {}, {"WHO=me"});
    CHECK(sad.ok && sad.fields[0] == "3" && sad.fields[2] == "me\n");
    CHECK(remote::run("box", at, {"no-such-program"}).error == ENOENT);
    int asked = 0;
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(remote::run("box", at, {"sleep", "30"}, {}, {}, [&] { return ++asked > 3; }).stopped);
    CHECK(std::chrono::steady_clock::now() - t0 < 5s);

    // ── the project ──
    const std::string far = remote::name("box", at);
    CHECK(eemacs::core::Project::root_of(far + "/src/main.py") == far + "/src");
    CHECK(remote::run("box", at, {"git", "init", "-q", "-b", "trunk"}).ok);
    CHECK(eemacs::core::Project::root_of(far + "/src/main.py") == far);
    const auto p = eemacs::core::Project::scan(far);
    CHECK(p.root() == far && p.branch() == "trunk");
    const auto node = p.find(far + "/src/main.py");
    CHECK(node && !p.tree()[*node].dir && p.absolute(*node) == far + "/src/main.py");
    const auto out = p.find(far + "/build/out.o");
    CHECK(out && p.tree()[*out].ignored);
    CHECK(eemacs::core::git_status(far).at("src/main.py") == '?');
    CHECK(remote::run("box", at, {"sh", "-c", "git add src && git -c user.name=T -c user.email=t@t commit -qm x && echo more >> src/main.py"}).fields.at(0) == "0");
    CHECK(eemacs::core::git_status(far).at("src/main.py") == 'M');
    CHECK(eemacs::core::git_head_lines(far, "src/main.py")->front() == "changed since");
    remote::watch("box", {at, at + "/src"});
    CHECK(remote::ask("box", {"ping"}).ok);
    changes = 0;
    put(root / "src/fresh.py", "x");
    CHECK(soon([&] { return changes > 0; }));

    // ── the connection goes ──
    std::thread waits([&] { CHECK(remote::run("box", at, {"sleep", "30"}).lost); });
    CHECK(remote::run("box", at, {"sh", "-c", "kill $PPID"}).lost);
    waits.join();
    CHECK(soon([&] { return losses == 1; }));
    CHECK(remote::state("box") == remote::State::lost);
    CHECK(remote::stat("box", at + "/src/main.py").there());   // what was known still is
    CHECK(remote::attach("box", {"sh", "-c"}, why) && soon([] { return remote::state("box") == remote::State::up; }));
    CHECK(remote::read("box", at + "/src/main.py") == "changed since\nmore\n");
    terminals(at);
    remote::detach("box");
    CHECK(remote::state("box") == remote::State::none);
    // a computer without Python: the tree and git all the same, through ssh itself
    put(root / "nopy", "#!/bin/sh\ncase \"$1\" in *eemacs-helper*) printf '\\000eemacs-no-python\\000';; *) exec sh -c \"$1\";; esac\n");
    fs::permissions(root / "nopy", fs::perms::owner_all);
    CHECK(remote::attach("bare", {(root / "nopy").string()}, why) && soon([] { return remote::state("bare") == remote::State::lost; }));
    CHECK(remote::why_lost("bare") == "no-python");
    const std::string bare = remote::name("bare", at);
    CHECK(eemacs::core::git_status(bare).at("src/main.py") == 'M');
    const auto q = eemacs::core::Project::scan(bare);
    CHECK(q.read() && q.branch() == "trunk" && q.find(bare + "/src/main.py") && !q.tree().empty() && q.tree()[0].dir);
    remote::detach("bare");
    remote::on_state({});
    remote::on_changed({});
    fs::remove_all(root);
    if (failed == 0) std::puts("remote: ok");
    return failed ? 1 : 0;
}
