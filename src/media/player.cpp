// eemacs::media — the editor's side of a player's process (player.hpp).

#include <eemacs/media/player.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>
#include <utility>

#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include "wire.hpp"

extern char** environ;

namespace eemacs::media {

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

/// Memory for the frames, in no folder; pages nobody writes to cost nothing.
[[nodiscard]] int shared_memory(std::size_t bytes) {
#if defined(__linux__)
    const int fd = ::memfd_create("eemacs-frames", MFD_CLOEXEC);
#else
    const std::string name = "/eemacs-" + std::to_string(::getpid()) + "-" + std::to_string(std::rand());
    const int fd = ::shm_open(name.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) ::shm_unlink(name.c_str()), ::fcntl(fd, F_SETFD, FD_CLOEXEC);
#endif
    if (fd >= 0 && ::ftruncate(fd, static_cast<off_t>(bytes)) != 0) return ::close(fd), -1;
    return fd;
}

[[nodiscard]] double number(std::string_view s, double otherwise = 0) {
    const std::string z(s);
    char* end = nullptr;
    const double v = std::strtod(z.c_str(), &end);
    return end == z.c_str() || !std::isfinite(v) ? otherwise : v;
}

void take(Now& n, std::string_view name, const std::string& v) {
    const bool yes = v == "yes";
    if (name == "duration") n.length = number(v);
    else if (name == "pause") n.paused = yes;
    else if (name == "eof-reached") n.ended = yes;
    else if (name == "seekable") n.seekable = yes;
    else if (name == "paused-for-cache") n.waiting = yes;
    else if (name == "mute") n.muted = yes;
    else if (name == "volume") n.volume = number(v, 100);
    else if (name == "speed") n.speed = number(v, 1);
    else if (name == "loop-file") n.again = v == "inf" || yes;
    else if (name == "dwidth") n.w = static_cast<int>(number(v));
    else if (name == "dheight") n.h = static_cast<int>(number(v));
    else if (name == "video-codec-name") n.film_codec = v;
    else if (name == "audio-codec-name") n.sound_codec = v;
    else if (name == "hwdec-current") n.decoder = v == "no" ? "" : v;
    else if (name == "audio-params/samplerate") n.rate = static_cast<int>(number(v));
    else if (name == "audio-params/channel-count") n.channels = static_cast<int>(number(v));
    else if (name == "container-fps") n.fps = number(v);
    else if (name == "video-bitrate") n.film_bits = number(v);
    else if (name == "audio-bitrate") n.sound_bits = number(v);
    else if (name == "ab-loop-a") n.from = number(v, -1);
    else if (name == "ab-loop-b") n.to = number(v, -1);
    else if (name == "secondary-sid") n.second = static_cast<int>(number(v));
    else if (name == "secondary-sub-text") n.second_words = v;
    else if (name == "sub-delay") n.words_late = number(v);
    else if (name == "audio-delay") n.sound_late = number(v);
    else if (name == "video-rotate") n.turned = static_cast<int>(number(v));
    else if (name == "sub-text") n.words = v;
    else if (name == "media-title") { if (n.title.empty()) n.title = v; }
    else if (name == "tag-title") { if (!v.empty()) n.title = v; }
    else if (name == "tag-artist") n.artist = v;
    else if (name == "tag-album") n.album = v;
    else if (name == "tag-date") n.date = v;
    else if (name == "tag-genre") n.genre = v;
    else if (name == "tag-comment") n.comment = v;
    else if (name == "wave") {
        n.wave.clear();
        for (const char c : v) n.wave.push_back(static_cast<float>(std::clamp(c - '0', 0, 63)) / 63);
    } else if (name == "tracks") {
        n.tracks.clear();
        for (const auto item : split(v, kItem)) {
            const auto p = split(item, kPart);
            if (p.size() < 10 || p[0].empty()) continue;
            n.tracks.push_back({.kind = p[0] == "video" ? Track::Kind::film : p[0] == "audio" ? Track::Kind::sound : Track::Kind::words, .id = static_cast<int>(number(p[1])),
                                .title = std::string(p[2]), .language = std::string(p[3]), .codec = std::string(p[4]), .chosen = p[5] == "yes", .cover = p[6] == "yes", .beside = p[7] == "yes", .stream = static_cast<int>(number(p[8], -1)), .file = std::string(p[9])});
        }
    } else if (name == "outs") {
        n.outs.clear();
        for (const auto item : split(v, kItem))
            if (const auto p = split(item, kPart); p.size() == 2) n.outs.emplace_back(std::string(p[0]), std::string(p[1]));
    } else if (name == "chapters") {
        n.chapters.clear();
        for (const auto item : split(v, kItem))
            if (const auto p = split(item, kPart); p.size() == 2) n.chapters.push_back({number(p[0]), std::string(p[1])});
    }
}

[[nodiscard]] std::string of_number(double v) {
    std::array<char, 40> b{};
    std::snprintf(b.data(), b.size(), "%.4f", v);
    return b.data();
}

} // namespace

std::string clock(double seconds, double length) {
    const long s = std::max(0L, static_cast<long>(seconds + 1e-6)), longest = std::max(s, static_cast<long>(length));
    std::array<char, 40> b{};
    if (longest >= 3600) std::snprintf(b.data(), b.size(), "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
    else std::snprintf(b.data(), b.size(), "%ld:%02ld", s / 60, s % 60);
    return b.data();
}

std::string Track::name() const {
    static constexpr std::pair<std::string_view, std::string_view> kTongues[] = {
        {"en", "English"}, {"eng", "English"}, {"de", "German"}, {"ger", "German"}, {"deu", "German"}, {"fr", "French"}, {"fre", "French"}, {"fra", "French"},
        {"es", "Spanish"}, {"spa", "Spanish"}, {"it", "Italian"}, {"ita", "Italian"}, {"pt", "Portuguese"}, {"por", "Portuguese"}, {"ja", "Japanese"}, {"jpn", "Japanese"},
        {"ko", "Korean"}, {"kor", "Korean"}, {"zh", "Chinese"}, {"chi", "Chinese"}, {"zho", "Chinese"}, {"ru", "Russian"}, {"rus", "Russian"}, {"hi", "Hindi"}, {"hin", "Hindi"},
        {"ar", "Arabic"}, {"ara", "Arabic"}, {"nl", "Dutch"}, {"dut", "Dutch"}, {"nld", "Dutch"}, {"sv", "Swedish"}, {"swe", "Swedish"}, {"pl", "Polish"}, {"pol", "Polish"},
        {"tr", "Turkish"}, {"tur", "Turkish"}, {"cs", "Czech"}, {"cze", "Czech"}, {"ces", "Czech"}, {"da", "Danish"}, {"dan", "Danish"}, {"fi", "Finnish"}, {"fin", "Finnish"},
        {"no", "Norwegian"}, {"nor", "Norwegian"}, {"el", "Greek"}, {"gre", "Greek"}, {"ell", "Greek"}, {"he", "Hebrew"}, {"heb", "Hebrew"}, {"hu", "Hungarian"}, {"hun", "Hungarian"},
        {"uk", "Ukrainian"}, {"ukr", "Ukrainian"}, {"vi", "Vietnamese"}, {"vie", "Vietnamese"}, {"th", "Thai"}, {"tha", "Thai"}, {"id", "Indonesian"}, {"ind", "Indonesian"}};
    std::string tongue(language.substr(0, language.find('-')));
    for (const auto& [code, word] : kTongues) if (tongue == code) { tongue = word; break; }
    if (tongue == "und") tongue.clear();
    std::string out = tongue;
    if (!title.empty() && title != tongue) out += (out.empty() ? "" : " \u2014 ") + title;
    if (out.empty()) out = (kind == Kind::film ? "Picture " : kind == Kind::sound ? "Sound " : "Subtitles ") + std::to_string(id);
    return out;
}

bool Now::film() const noexcept {
    return std::ranges::any_of(tracks, [](const Track& t) { return t.kind == Track::Kind::film && !t.cover; });
}
const Track* Now::chosen(Track::Kind k) const noexcept {
    const auto it = std::ranges::find_if(tracks, [&](const Track& t) { return t.kind == k && t.chosen; });
    return it == tracks.end() ? nullptr : &*it;
}

struct Player::Session {
    int                        fd = -1;
    pid_t                      pid = 0;
    const std::uint8_t*        memory = nullptr;
    mutable std::mutex         mu;
    std::shared_ptr<const Now> now = std::make_shared<const Now>();
    std::atomic<std::uint64_t> serial{1};
    int                        slot = -1, w = 0, h = 0;   // the newest frame, and not yet taken
    std::function<void()>      wake;
    std::atomic<bool>          over{false};

    ~Session() {
        if (memory != nullptr) ::munmap(const_cast<std::uint8_t*>(memory), kSlotBytes * kSlots);
        if (fd >= 0) ::close(fd);   // (not when the process ends: another player would get its number, and ~Player would hang up on that one)
    }

    void send(const std::string& line) const {
        if (fd >= 0) (void)::send(fd, line.data(), line.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
    }
    void change(const std::function<void(Now&)>& f) {
        {
            std::lock_guard lk(mu);
            auto n = std::make_shared<Now>(*now);
            f(*n);
            now = std::move(n);
        }
        ++serial;
    }
    /// The lines that came at once, as one change.
    void read(std::string_view lines) {
        std::vector<std::pair<std::string_view, std::string>> said;
        bool changed = false;
        Now::Is is{};
        std::string why;
        std::optional<std::pair<unsigned, double>> at;
        bool landed = false;
        int wants = 0;
        while (!lines.empty()) {
            const auto e = lines.find('\n');
            const auto f = split(lines.substr(0, e), '\t');
            lines.remove_prefix(e + 1);
            if (f[0] == "p" && f.size() == 3) said.emplace_back(f[1], unpacked(f[2]));
            else if (f[0] == "t" && f.size() == 4) {
                // (where it is a moment after it landed, read at once with the landing: it has landed all the same)
                const auto jump = static_cast<unsigned>(number(f[1]));
                landed = f[3] == "1" || (landed && at && at->first == jump);
                at = {jump, number(f[2])};
            }
            else if (f[0] == "ask" && f.size() == 2) wants = f[1] == "next" ? 1 : -1;
            else if (f[0] == "open") is = Now::Is::open, changed = true;
            else if (f[0] == "missing") is = Now::Is::missing, changed = true;
            else if (f[0] == "failed") is = Now::Is::failed, changed = true, why = f.size() > 1 ? unpacked(f[1]) : "";
            else if (f[0] == "f" && f.size() == 4) {
                const int n = static_cast<int>(number(f[1])), fw = static_cast<int>(number(f[2])), fh = static_cast<int>(number(f[3]));
                if (n < 0 || n >= kSlots || fw < 1 || fh < 1 || fw > kMostWide || fh > kMostHigh) continue;
                int old = -1;
                {
                    std::lock_guard lk(mu);
                    old = std::exchange(slot, n);
                    w = fw, h = fh;
                }
                if (old >= 0) send("free\t" + std::to_string(old) + "\n");   // (nobody came for it)
            }
        }
        if (changed || at || wants != 0 || !said.empty())
            change([&](Now& n) {
                if (wants != 0) n.wants = wants, ++n.wanted;
                // (a place from before the last jump is the old place: the knob must not go back to it)
                if (at && at->first == n.asked) { n.at = at->second; if (landed) n.landed = at->first; }
                for (const auto& [name, v] : said) take(n, name, v);
                if (changed) n.is = is, n.why = why;
            });
    }
    void listen() {
        std::string in;
        std::array<char, 16384> buf{};
        while (!over) {
            const ssize_t n = ::read(fd, buf.data(), buf.size());
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            in.append(buf.data(), static_cast<std::size_t>(n));
            const auto e = in.rfind('\n');
            if (e == std::string::npos) {
                if (in.size() > 4'000'000) break;
                continue;
            }
            read(std::string_view(in).substr(0, e + 1));
            in.erase(0, e + 1);
            if (!over && wake) wake();
        }
        // it writes down where it was, and goes; one that doesn't is ended
        int status = 0;
        for (int i = 0; i < 200 && ::waitpid(pid, &status, WNOHANG) == 0; ++i) {
            if (i == 199) ::kill(pid, SIGKILL), ::waitpid(pid, &status, 0);
            else ::usleep(10'000);
        }
        if (over) return;
        const std::string how = WIFSIGNALED(status) ? "The player stopped (signal " + std::to_string(WTERMSIG(status)) + ")" : "The player stopped";
        change([&](Now& n) { if (n.is != Now::Is::missing && n.is != Now::Is::failed && n.wave.empty()) n.is = Now::Is::failed, n.why = how; });
        if (wake) wake();
    }
};

Player::Player(const std::string& file, Options how, std::function<void()> wake) : s_(std::make_shared<Session>()) {
    s_->wake = std::move(wake);
    const auto failed = [&] { s_->change([](Now& n) { n.is = Now::Is::failed, n.why = "The player couldn't start"; }); };
    std::string prog = own_program(), flag(kChild), name = file, small = how.wave ? "wave" : how.small ? "small" : "whole";
    const int frames = shared_memory(kSlotBytes * kSlots);
    int pair[2] = {-1, -1};
    if (prog.empty() || frames < 0 || ::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) {
        if (frames >= 0) ::close(frames);
        failed();
        return;
    }
    for (const int f : pair) ::fcntl(f, F_SETFD, FD_CLOEXEC);
    void* memory = ::mmap(nullptr, kSlotBytes * kSlots, PROT_READ, MAP_SHARED, frames, 0);
    if (memory != MAP_FAILED) s_->memory = static_cast<const std::uint8_t*>(memory);
    // (3 may be one of ours: they are put out of its way first)
    const int theirs = ::fcntl(pair[1], F_DUPFD_CLOEXEC, 10), pixels = ::fcntl(frames, F_DUPFD_CLOEXEC, 10);
    ::close(pair[1]), ::close(frames);
    posix_spawn_file_actions_t fa;
    ::posix_spawn_file_actions_init(&fa);
    ::posix_spawn_file_actions_adddup2(&fa, theirs, 0);
    ::posix_spawn_file_actions_adddup2(&fa, theirs, 1);
    ::posix_spawn_file_actions_adddup2(&fa, pixels, 3);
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
    std::vector<std::string> chosen;
    for (const auto& [n, v] : how.chosen) chosen.push_back(n + "=" + v);
    std::vector<char*> argv{prog.data(), flag.data(), name.data(), how.keep.data(), small.data()};
    for (auto& c : chosen) argv.push_back(c.data());
    argv.push_back(nullptr);
    const int rc = s_->memory != nullptr ? ::posix_spawn(&s_->pid, prog.c_str(), &fa, &at, argv.data(), environ) : -1;
    ::posix_spawn_file_actions_destroy(&fa);
    ::posix_spawnattr_destroy(&at);
    ::close(theirs), ::close(pixels);
    if (rc != 0) {
        ::close(pair[0]);
        failed();
        return;
    }
    s_->fd = pair[0];
    std::thread([s = s_] { s->listen(); }).detach();
}

Player::~Player() {
    s_->over = true;
    if (s_->fd >= 0) ::shutdown(s_->fd, SHUT_RDWR);   // the thread wakes, sees it is over and waits for the process
}

std::shared_ptr<const Now> Player::now() const {
    std::lock_guard lk(s_->mu);
    return s_->now;
}
std::uint64_t Player::serial() const noexcept { return s_->serial; }

std::optional<Frame> Player::frame() {
    int slot = -1;
    Frame f;
    {
        std::lock_guard lk(s_->mu);
        slot = std::exchange(s_->slot, -1);
        f.w = s_->w, f.h = s_->h;
    }
    if (slot < 0) return std::nullopt;
    const std::size_t n = static_cast<std::size_t>(f.w) * static_cast<std::size_t>(f.h);
    f.rgba.resize(n * 4);
    // (the fourth byte is whatever it was: here it is opaque)
    const std::uint8_t* from = s_->memory + static_cast<std::size_t>(slot) * kSlotBytes;
    std::uint8_t* to = f.rgba.data();
    std::uint8_t opaque[4] = {0, 0, 0, 255};
    std::uint32_t mask;
    std::memcpy(&mask, opaque, 4);
    for (std::size_t i = 0; i < n; ++i) {
        std::uint32_t p;
        std::memcpy(&p, from + i * 4, 4);
        p |= mask;
        std::memcpy(to + i * 4, &p, 4);
    }
    s_->send("free\t" + std::to_string(slot) + "\n");
    return f;
}

void Player::size(int w, int h) {
    if (w == w_ && h == h_) return;
    w_ = w, h_ = h;
    s_->send("size\t" + std::to_string(w) + "\t" + std::to_string(h) + "\n");
}
void Player::set(std::string_view name, std::string_view value) { s_->send("s\t" + packed(name) + "\t" + packed(value) + "\n"); }
void Player::tell(std::initializer_list<std::string_view> command) {
    std::string line = "c";
    for (const auto w : command) line += "\t" + packed(w);
    s_->send(line + "\n");
}
// What was asked for shows at once: the button must not wait for the player to say so.
void Player::pause(bool on) {
    set("pause", on ? "yes" : "no");
    s_->change([&](Now& n) { n.paused = on; });
}
void Player::toggle() {
    const auto n = now();
    if (n->ended) go(0, true), pause(false);
    else pause(!n->paused);
}
void Player::go(double seconds, bool exact) {
    const auto n = now();
    const double at = std::max(0.0, n->length > 0 ? std::min(seconds, n->length) : seconds);
    s_->change([&](Now& x) { x.at = at, x.ended = false, ++x.asked; });
    s_->send("go\t" + std::to_string(n->asked + 1) + "\t" + of_number(at) + (exact ? "\texact\n" : "\tquick\n"));
}
void Player::skip(double seconds) {
    const auto n = now();
    if (n->ended && seconds > 0) return;
    go(n->at + seconds, true);
}
void Player::step(int frames) { tell({frames > 0 ? "frame-step" : "frame-back-step"}); }
void Player::volume(double percent) {
    const double v = std::clamp(percent, 0.0, 130.0);
    set("volume", of_number(v));
    if (now()->muted && v > 0) mute(false);
    s_->change([&](Now& n) { n.volume = v; });
}
void Player::mute(bool on) {
    set("mute", on ? "yes" : "no");
    s_->change([&](Now& n) { n.muted = on; });
}
void Player::speed(double times) {
    const double v = std::clamp(times, 0.1, 8.0);
    set("speed", of_number(v));
    s_->change([&](Now& n) { n.speed = v; });
}
void Player::choose(Track::Kind k, int id) { set(k == Track::Kind::film ? "vid" : k == Track::Kind::sound ? "aid" : "sid", id > 0 ? std::to_string(id) : std::string("no")); }
void Player::chapter(int by) { tell({"add", "chapter", std::to_string(by)}); }
void Player::again(bool on) { set("loop-file", on ? "inf" : "no"); }
void Player::turn(int degrees) { set("video-rotate", std::to_string((degrees % 360 + 360) % 360)); }
void Player::picture(const std::string& to) { tell({"screenshot-to-file", to, "subtitles"}); }
void Player::add_words(const std::string& file) { tell({"sub-add", file, "select"}); }

} // namespace eemacs::media
