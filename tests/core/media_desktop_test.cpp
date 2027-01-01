// eemacs-media-desktop-tests — what the desktop sees of a playing file, asked through playerctl and
// busctl on a bus of the test's own. Without those only the parts that need no bus are looked at.

#include <eemacs/media/player.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

#if defined(__linux__)
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#endif

#include "desktop.hpp"
#include "wire.hpp"

using namespace eemacs::media;

namespace {

int g_failed = 0, g_passed = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (cond) ++g_passed;                                                       \
        else { ++g_failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

using Words = std::vector<std::vector<std::string>>;

void test_words(const std::string& dir) {
    State s;
    hear(s, "time-pos", "12.5"), hear(s, "duration", "60"), hear(s, "pause", "no"), hear(s, "volume", "50"), hear(s, "loop-file", "inf"), hear(s, "media-title", "A");
    CHECK(s.position == 12.5 && s.length == 60 && !s.paused && s.volume == 0.5 && s.loop && s.title == "A");
    const auto track = [](const char* kind, const char* cover) {
        std::string out;
        for (const char* p : {kind, "1", "", "", "", "yes", cover, "no"}) out += std::string(p) + kPart;
        return out;
    };
    hear(s, "tracks", track("audio", "no") + kItem + track("video", "yes"));
    CHECK(!s.film);
    hear(s, "tracks", track("video", "no") + kItem + track("audio", "no"));
    CHECK(s.film);
    CHECK((commands("toggle", 0, s) == Words{{"set", "pause", "yes"}}) && (commands("seek", -5, s) == Words{{"seek", "-5.0000", "relative+exact"}}));
    CHECK((commands("volume", 9, s) == Words{{"set", "volume", "130.0000"}}) && commands("next", 0, s).empty());
    s.ended = true;
    CHECK((commands("toggle", 0, s) == Words{{"seek", "0", "absolute+exact"}, {"set", "pause", "no"}}));
    CHECK(url_of("/a b/\u00e9%.mp3") == "file:///a%20b/%C3%A9%25.mp3" && url_of("https://x/y") == "https://x/y");
    CHECK(cover_of(dir + "/song.mp3").empty());
    std::ofstream(dir + "/cover.jpg") << "x";
    CHECK(cover_of(dir + "/song.mp3") == url_of(dir + "/cover.jpg"));
}

/// Where there is no bus: nothing happens, and nothing waits.
void test_nowhere() {
    Desktop d([](std::string_view, double) {});
    d.now({.paused = false, .film = true});
    d.process();
    CHECK(d.timeout_ms() == -1);
    d.now({});
}

#if defined(__linux__)

void ignore() {}

/// login1 and the screen saver, as far as they are asked here, on the test's own bus.
struct Keepers {
    using Handler = int (*)(void*, void*, void*);
    int (*open_user)(void**) = nullptr;
    int (*add_object)(void*, void**, const char*, Handler, void*) = nullptr;
    int (*request_name)(void*, const char*, std::uint64_t) = nullptr;
    int (*process)(void*, void*) = nullptr;
    int (*fd)(void*) = nullptr;
    int (*read)(void*, const char*, ...) = nullptr;
    int (*reply)(void*, const char*, ...) = nullptr;
    const char* (*member)(void*) = nullptr;
    void* (*close)(void*) = nullptr;
    void*       bus = nullptr;
    int         held = -1;         // hears when login1's lock is let go
    std::string what, mode;        // of the last Inhibit
    int         saver = 0;         // how many keep the screen on

    Keepers() {
        void* lib = ::dlopen("libsystemd.so.0", RTLD_NOW | RTLD_LOCAL);
        const auto get = [&](auto& f, const char* name) { void* p = ::dlsym(lib, name); std::memcpy(&f, &p, sizeof f); };
        get(open_user, "sd_bus_open_user"), get(add_object, "sd_bus_add_object"), get(request_name, "sd_bus_request_name"), get(process, "sd_bus_process");
        get(fd, "sd_bus_get_fd"), get(read, "sd_bus_message_read"), get(reply, "sd_bus_reply_method_return"), get(member, "sd_bus_message_get_member"), get(close, "sd_bus_close_unref");
        CHECK(open_user(&bus) >= 0);
        CHECK(add_object(bus, nullptr, "/org/freedesktop/login1", &on_login, this) >= 0 && add_object(bus, nullptr, "/org/freedesktop/ScreenSaver", &on_saver, this) >= 0);
        CHECK(request_name(bus, "org.freedesktop.login1", 0) >= 0 && request_name(bus, "org.freedesktop.ScreenSaver", 0) >= 0);
    }
    ~Keepers() {
        close(bus);
        if (held >= 0) ::close(held);
    }
    Keepers(const Keepers&) = delete;
    Keepers& operator=(const Keepers&) = delete;

    static int on_login(void* m, void* self, void*) {
        auto& k = *static_cast<Keepers*>(self);
        const char *w = "", *who = "", *why = "", *how = "";
        if (std::strcmp(k.member(m), "Inhibit") != 0 || k.read(m, "ssss", &w, &who, &why, &how) < 0) return 0;
        k.what = w, k.mode = how;
        int p[2] = {-1, -1};
        if (::pipe2(p, O_CLOEXEC | O_NONBLOCK) != 0) return 0;
        if (k.held >= 0) ::close(k.held);
        k.held = p[0];
        k.reply(m, "h", p[1]);
        ::close(p[1]);
        return 1;
    }
    static int on_saver(void* m, void* self, void*) {
        auto& k = *static_cast<Keepers*>(self);
        if (std::strcmp(k.member(m), "Inhibit") == 0) return ++k.saver, k.reply(m, "u", 77u);
        std::uint32_t cookie = 0;
        k.read(m, "u", &cookie);
        if (cookie == 77) --k.saver;
        return k.reply(m, "");
    }
    [[nodiscard]] bool locked() const {
        char c = 0;
        return held >= 0 && ::read(held, &c, 1) != 0;   // (0: its other end is closed everywhere)
    }
};

/// The player's loop, and programs that are run while it goes on.
struct Desk {
    std::vector<std::pair<std::string, double>> asked;
    State    s;
    Desktop  d{[this](std::string_view what, double v) { asked.emplace_back(what, v); }};
    Keepers* keepers = nullptr;
    int      turns = 0;

    void turn(int also, int ms) {
        pollfd fds[] = {{d.fd(), d.events(), 0}, {keepers != nullptr ? keepers->fd(keepers->bus) : -1, POLLIN, 0}, {also, POLLIN, 0}};
        const int due = d.timeout_ms();
        ::poll(fds, 3, due < 0 ? ms : std::min(due, ms));
        ++turns;
        d.process();
        if (keepers != nullptr) while (keepers->process(keepers->bus, nullptr) > 0) {}
    }
    bool until(const std::function<bool()>& is, int ms = 10'000) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (!is()) {
            if (std::chrono::steady_clock::now() > end) return false;
            turn(-1, 20);
        }
        return true;
    }
    void wait(int ms) { (void)until([] { return false; }, ms); }
    /// What a command says, without its last line's end.
    std::string run(const std::string& command) {
        FILE* p = ::popen(("timeout 10 " + command + " 2>&1").c_str(), "r");
        std::string out;
        char b[4096];
        for (;;) {
            pollfd f{::fileno(p), POLLIN, 0};
            if (::poll(&f, 1, 0) == 0) { turn(f.fd, 1000); continue; }
            const ssize_t n = ::read(f.fd, b, sizeof b);
            if (n <= 0) break;
            out.append(b, static_cast<std::size_t>(n));
        }
        ::pclose(p);
        while (out.ends_with('\n')) out.pop_back();
        return out;
    }
    std::string ctl(const std::string& what) { return run("playerctl -p eemacs " + what); }
    /// Did just this one thing come of the command?
    bool asks(const std::string& command, std::string_view what, double value = 0) {
        asked.clear();
        (void)run(command);
        (void)until([&] { return !asked.empty(); }, 2000);
        return asked.size() == 1 && asked[0].first == what && std::abs(asked[0].second - value) < 0.02;
    }
};

const std::string kName = "org.mpris.MediaPlayer2.eemacs.instance" + std::to_string(::getpid());
std::string bus(const std::string& verb, const std::string& rest) { return "busctl --user " + verb + " " + kName + " /org/mpris/MediaPlayer2 " + rest; }
const std::string kFace = "org.mpris.MediaPlayer2.Player";

void test_player() {
    Desk k;
    CHECK(k.d.fd() >= 0);
    k.s = {.title = "A \xff song", .artist = "Somebody", .album = "Something", .url = "file:///a%20b.mp3", .length = 100, .position = 20, .volume = 0.5, .can_next = true};
    k.d.now(k.s);
    CHECK(k.until([&] { return k.run("playerctl -l").contains("eemacs.instance"); }));
    CHECK(k.ctl("status") == "Paused");
    CHECK(k.ctl("metadata xesam:title") == "A \uFFFD song" && k.ctl("metadata artist") == "Somebody" && k.ctl("metadata album") == "Something");
    CHECK(k.ctl("metadata mpris:length") == "100000000" && k.ctl("metadata xesam:url") == "file:///a%20b.mp3");
    CHECK(k.ctl("position").starts_with("20.0") && k.ctl("volume").starts_with("0.50") && k.ctl("loop") == "None");
    CHECK(k.run(bus("get-property", "org.mpris.MediaPlayer2 Identity")) == "s \"eemacs\"");
    CHECK(k.run(bus("get-property", kFace + " CanGoNext CanGoPrevious MaximumRate")) == "b true\nb false\nd 8");
    CHECK(k.run(bus("get-property", kFace + " Nothing")).contains("no such property"));
    CHECK(k.run(bus("introspect", "")).contains("SetPosition"));

    const std::string ctl = "playerctl -p eemacs ";
    CHECK(k.asks(ctl + "play-pause", "toggle") && k.asks(ctl + "play", "play") && k.asks(ctl + "stop", "stop"));
    CHECK(k.asks(ctl + "next", "next"));
    CHECK(k.asks(ctl + "position 5+", "seek", 5) || k.asks(ctl + "position 5+", "go", 25));   // (which of them is playerctl's affair)
    CHECK(k.asks(ctl + "position 42", "go", 42));
    CHECK(k.asks(ctl + "volume 0.3", "volume", 0.3) && k.asks(ctl + "loop Track", "loop", 1) && k.asks(ctl + "loop None", "loop", 0));
    CHECK(k.asks(bus("call", kFace + " Seek x -- -3000000"), "seek", -3) && k.asks(bus("call", kFace + " Seek x 90000000"), "next"));
    CHECK(k.asks(bus("set-property", kFace + " Rate d 1.5"), "speed", 1.5) && k.asks(bus("set-property", kFace + " Rate d 0"), "pause"));
    k.asked.clear();
    (void)k.run(bus("call", kFace + " SetPosition ox /somebody/else 1000000")), (void)k.run(bus("call", kFace + " Previous"));
    CHECK(k.asked.empty());
    CHECK(k.run(bus("call", kFace + " OpenUri s file:///x")).contains("opened in the editor") && k.run(bus("set-property", kFace + " LoopStatus s Playlist")).contains("repeated"));
    CHECK(k.run(bus("set-property", kFace + " Position x 1")).contains("can't be set") && k.asked.empty());
    k.s.can_previous = true;
    k.d.now(k.s);
    CHECK(k.asks(ctl + "previous", "previous"));
    k.s.paused = false;
    k.d.now(k.s);
    CHECK(k.ctl("status") == "Playing" && k.asks(ctl + "pause", "pause"));
    k.s.ended = true;
    k.d.now(k.s);
    CHECK(k.ctl("status") == "Stopped");
}

/// What is said unasked: a change once, a place only when it jumped, and nothing at all while it just plays.
void test_signals(const std::string& dir) {
    Desk k;
    k.s = {.title = "One", .url = "file:///one", .length = 100};
    k.d.now(k.s);
    CHECK(k.until([&] { return k.run("playerctl -l").contains("eemacs"); }));
    const std::string file = dir + "/heard";
    std::system(("timeout 30 busctl --user monitor --json=short --match=\"type='signal',path='/org/mpris/MediaPlayer2'\" >" + file + " 2>/dev/null &").c_str());
    const auto heard = [&](const std::string& what) {
        std::ifstream f(file);
        int n = 0;
        for (std::string l; std::getline(f, l);) if (l.contains(what)) ++n;
        return n;
    };
    // (it listens once it has heard something)
    CHECK(k.until([&] { k.s.volume = k.s.volume == 1 ? 0.5 : 1; k.d.now(k.s); k.wait(100); return heard("\"Volume\"") > 0; }));
    k.s.paused = false;
    const auto start = std::chrono::steady_clock::now();
    const auto cpu = std::clock();
    k.turns = 0;
    for (int i = 0; i < 20; ++i) {
        k.s.position = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        k.d.now(k.s);
        k.wait(100);
    }
    CHECK(k.until([&] { return heard("Playing") == 1; }) && heard("Seeked") == 0 && heard("\"Position\"") == 0);
    CHECK(k.turns < 300 && std::clock() - cpu < CLOCKS_PER_SEC / 2);
    k.s.position = 50;
    k.d.now(k.s);
    CHECK(k.until([&] { return heard("Seeked") == 1; }));
    k.s.title = "Two", k.s.url = "file:///two", k.s.position = 0;
    k.d.now(k.s), k.d.now(k.s);
    CHECK(k.until([&] { return heard("Two") == 1 && heard("Seeked") == 2; }));
    CHECK(k.ctl("metadata mpris:trackid") == "'/org/eemacs/media/2'" || k.ctl("metadata mpris:trackid") == "/org/eemacs/media/2");
}

void test_awake() {
    ::setenv("DBUS_SYSTEM_BUS_ADDRESS", std::getenv("DBUS_SESSION_BUS_ADDRESS"), 1);   // (the test's own is both)
    Keepers keepers;
    {
        Desk k;
        k.keepers = &keepers;
        // a song lets the screen go dark
        k.s = {.title = "Song", .url = "file:///song", .length = 100, .paused = false};
        k.d.now(k.s);
        k.wait(300);
        CHECK(!keepers.locked() && keepers.saver == 0 && keepers.what.empty());
        k.s.film = true;
        const auto held = [&] { return keepers.locked() && keepers.saver == 1; };
        const auto free = [&] { return !keepers.locked() && keepers.saver == 0; };
        k.d.now(k.s);
        CHECK(k.until(held) && keepers.what == "idle" && keepers.mode == "block");
        k.s.paused = true, k.d.now(k.s);
        CHECK(k.until(free, 1000));
        k.s.paused = false, k.d.now(k.s);
        CHECK(k.until(held));
        k.s.ended = true, k.d.now(k.s);
        CHECK(k.until(free, 1000));
        // let go before anybody had answered
        k.s.ended = false, k.d.now(k.s), k.s.paused = true, k.d.now(k.s);
        k.wait(300);
        CHECK(free());
        k.s.paused = false, k.d.now(k.s);
        CHECK(k.until(held));
        k.wait(200);   // (the saver's answer is read: one still on its way when we go can't be given back, only the saver can see we left)
    }
    // closed (what login1 had only just given may be on its way still: the bus lets go of that)
    for (int i = 0; i < 100 && (keepers.locked() || keepers.saver != 0); ++i) {
        while (keepers.process(keepers.bus, nullptr) > 0) {}
        ::usleep(10'000);
    }
    CHECK(!keepers.locked() && keepers.saver == 0);
    ::setenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nowhere", 1);
}

void write_song(const std::string& file, int seconds) {
    const auto u32 = [](std::uint32_t v) { std::string s(4, '\0'); std::memcpy(s.data(), &v, 4); return s; };
    const std::string data(static_cast<std::size_t>(seconds) * 8000, '\x80');
    std::ofstream(file, std::ios::binary) << "RIFF" << u32(static_cast<std::uint32_t>(36 + data.size())) << "WAVEfmt " << u32(16) << std::string("\1\0\1\0", 4) << u32(8000) << u32(8000)
                                          << std::string("\1\0\10\0", 4) << "data" << u32(static_cast<std::uint32_t>(data.size())) << data;
}

/// The whole of it: a player's process, as the editor starts it.
void test_whole(const std::string& dir) {
    const std::string file = dir + "/a song.wav";
    write_song(file, 60);
    Desk k;   // (says nothing itself)
    Player p(file, {}, ignore);
    CHECK(k.until([&] { return p.now()->is != Now::Is::opening; }));
    if (p.now()->is == Now::Is::missing) return (void)std::printf("  there is no libmpv here: skipped\n");
    CHECK(k.until([&] { return k.ctl("status") == "Paused" && k.ctl("metadata title") == "a song.wav"; }));
    CHECK(k.ctl("metadata xesam:url") == url_of(file) && k.ctl("metadata mpris:length") == "60000000");
    (void)k.ctl("play-pause");
    CHECK(k.until([&] { return p.now()->playing() && p.now()->at > 0.2; }) && k.ctl("status") == "Playing");
    (void)k.ctl("position 30");
    CHECK(k.until([&] { return p.now()->at >= 30 && p.now()->at < 40; }));
    (void)k.ctl("volume 0.4"), (void)k.ctl("loop Track");
    CHECK(k.until([&] { return std::abs(p.now()->volume - 40) < 0.1 && p.now()->again; }));
    p.pause(true);
    CHECK(k.until([&] { return k.ctl("status") == "Paused"; }));
}
/// A film, by the same way: the screen is kept on by the player's process itself.
void test_whole_film(const std::string& dir) {
    const std::string file = dir + "/film.y4m";
    {
        std::ofstream f(file, std::ios::binary);
        f << "YUV4MPEG2 W64 H48 F25:1 Ip A1:1 C420jpeg\n";
        for (int i = 0; i < 20 * 25; ++i) f << "FRAME\n" << std::string(64 * 48 * 3 / 2, '\x80');
    }
    ::setenv("DBUS_SYSTEM_BUS_ADDRESS", std::getenv("DBUS_SESSION_BUS_ADDRESS"), 1);
    Keepers keepers;
    Desk k;
    k.keepers = &keepers;
    const auto held = [&] { return keepers.locked() && keepers.saver == 1; };
    const auto free = [&] { return !keepers.locked() && keepers.saver == 0; };
    {
        Player p(file, {}, ignore);
        CHECK(k.until([&] { return p.now()->is != Now::Is::opening; }));
        if (p.now()->is != Now::Is::missing) {
            k.wait(200);
            CHECK(free());
            p.pause(false);
            CHECK(k.until(held));
            p.pause(true);
            CHECK(k.until(free, 1000));
            p.pause(false);
            CHECK(k.until(held));
            k.wait(200);
        }
    }
    CHECK(k.until(free, 1000));   // (the player goes in order, though nobody reads what it says any more)
    ::setenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nowhere", 1);
}

/// Its bus goes away under it (the last of the tests: nothing can be asked after).
void test_gone() {
    Desk k;
    k.s = {.title = "Film", .url = "file:///film", .length = 100, .paused = false, .film = true};
    k.d.now(k.s);
    CHECK(k.until([&] { return k.run("playerctl -l").contains("eemacs"); }));
    ::kill(static_cast<pid_t>(std::atoi(std::getenv("EEMACS_TEST_BUS"))), SIGKILL);
    k.wait(300);
    k.turns = 0;
    k.wait(500);
    CHECK(k.turns < 60 && k.d.timeout_ms() == -1);
    k.s.paused = true, k.s.title = "Another";
    k.d.now(k.s), k.d.process();
}

/// A bus with nothing on it and nothing it could start, and this program again beside it.
int on_own_bus(const std::string& self, const std::string& dir) {
    std::ofstream(dir + "/bus.conf") << "<busconfig><type>session</type><listen>unix:dir=" << dir << "</listen><auth>EXTERNAL</auth>"
                                        "<policy context=\"default\"><allow send_destination=\"*\" eavesdrop=\"true\"/><allow eavesdrop=\"true\"/><allow own=\"*\"/></policy></busconfig>";
    const int r = std::system(("dbus-daemon --config-file='" + dir + "/bus.conf' --print-address --print-pid --fork >'" + dir + "/bus'").c_str());
    std::string address, pid;
    std::ifstream f(dir + "/bus");
    if (r != 0 || !std::getline(f, address) || !std::getline(f, pid)) return std::printf("  no bus could be started: skipped\n"), 0;
    ::setenv("DBUS_SESSION_BUS_ADDRESS", address.c_str(), 1), ::setenv("EEMACS_TEST_BUS", pid.c_str(), 1);
    const int status = std::system(("'" + self + "' inside '" + dir + "'").c_str());
    ::kill(static_cast<pid_t>(std::atoi(pid.c_str())), SIGTERM);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

#endif

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == kChild) return child(argc, argv);
#if defined(__linux__)
    if (argc > 2 && std::string_view(argv[1]) == "inside") {
        test_player();
        test_signals(argv[2]);
        test_awake();
        test_whole(argv[2]);
        test_whole_film(argv[2]);
        test_gone();
        std::printf("on a bus: %d passed, %d failed\n", g_passed, g_failed);
        return g_failed == 0 ? 0 : 1;
    }
#endif
    // (never the bus of whoever runs this)
    ::setenv("EEMACS_AUDIO", "null", 1);
    for (const char* bus : {"DBUS_SESSION_BUS_ADDRESS", "DBUS_SYSTEM_BUS_ADDRESS"}) ::setenv(bus, "unix:path=/nowhere", 1);
    const std::string dir = (std::filesystem::temp_directory_path() / ("eemacs-desk-" + std::to_string(::getpid()))).string();
    std::filesystem::create_directories(dir);
    test_words(dir);
    test_nowhere();
#if defined(__linux__)
    if (std::system("command -v dbus-daemon playerctl busctl >/dev/null && [ $(command -v dbus-daemon playerctl busctl | wc -l) = 3 ]") != 0) std::printf("  no dbus-daemon, playerctl or busctl: skipped\n");
    else if (on_own_bus(std::filesystem::read_symlink("/proc/self/exe").string(), dir) != 0) ++g_failed;
#endif
    std::filesystem::remove_all(dir);
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
