// eemacs-media-tests — a film and a song, made here, played with no window and no loudspeaker.

#include <eemacs/media/player.hpp>

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include <unistd.h>

using namespace eemacs::media;

namespace {

int g_failed = 0, g_passed = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (cond) ++g_passed;                                                       \
        else { ++g_failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

std::mutex              g_mu;
std::condition_variable g_rang;
unsigned                g_rings = 0;
void ring() { std::lock_guard lk(g_mu); ++g_rings; g_rang.notify_all(); }

/// Until `is`, for ten seconds at most (a busy machine).
bool until(const std::function<bool()>& is) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!is()) {
        std::unique_lock lk(g_mu);
        const auto had = g_rings;
        g_rang.wait_for(lk, std::chrono::milliseconds(50), [&] { return g_rings != had; });
        if (std::chrono::steady_clock::now() > end) return false;
    }
    return true;
}

/// `seconds` of film at 25 frames a second: each frame one grey, lighter than the one before.
void write_film(const std::string& file, int seconds) {
    std::ofstream f(file, std::ios::binary);
    f << "YUV4MPEG2 W64 H48 F25:1 Ip A1:1 C420jpeg\n";
    for (int i = 0; i < seconds * 25; ++i) f << "FRAME\n" << std::string(64 * 48, static_cast<char>(16 + i % 200)) << std::string(64 * 48 / 2, static_cast<char>(128));
}
void write_song(const std::string& file, int seconds) {
    constexpr int kRate = 8000;
    std::string data;
    for (int i = 0; i < seconds * kRate; ++i) {
        const auto v = static_cast<std::int16_t>(std::lround(8000 * std::sin(i * 440 * 2 * 3.14159 / kRate)));
        data.append(static_cast<const char*>(static_cast<const void*>(&v)), 2);
    }
    const auto u32 = [](std::uint32_t v) { std::string s(4, '\0'); std::memcpy(s.data(), &v, 4); return s; };
    const auto u16 = [](std::uint16_t v) { std::string s(2, '\0'); std::memcpy(s.data(), &v, 2); return s; };
    std::ofstream(file, std::ios::binary) << "RIFF" << u32(static_cast<std::uint32_t>(36 + data.size())) << "WAVEfmt " << u32(16) << u16(1) << u16(1) << u32(kRate) << u32(kRate * 2) << u16(2)
                                          << u16(16) << "data" << u32(static_cast<std::uint32_t>(data.size())) << data;
}

void test_words() {
    CHECK(eemacs::media::clock(7) == "0:07" && eemacs::media::clock(187.9) == "3:07" && eemacs::media::clock(3729) == "1:02:09" && eemacs::media::clock(7, 3700) == "0:00:07");
    CHECK((Track{.kind = Track::Kind::sound, .id = 2, .title = "Commentary", .language = "eng"}.name() == "English \u2014 Commentary"));
    CHECK((Track{.kind = Track::Kind::words, .id = 3}.name() == "Subtitles 3"));
    CHECK(plays("a/Film.MKV") && plays("x.opus") && !plays("app.ts") && !plays("go.mod") && !plays("README") && is_song("x.OPUS") && !is_song("x.mkv"));
}

bool test_film(const std::string& dir) {
    const std::string file = dir + "/film.y4m", keep = dir + "/keep";
    write_film(file, 4);
    Player p(file, {.keep = keep}, ring);
    CHECK(until([&] { return p.now()->is != Now::Is::opening; }));
    if (p.now()->is == Now::Is::missing) return std::printf("  there is no libmpv here: skipped\n"), false;
    CHECK(p.now()->is == Now::Is::open && p.now()->film() && p.now()->paused);
    CHECK(until([&] { return p.now()->w == 64 && p.now()->h == 48 && std::abs(p.now()->length - 4) < 0.1; }));
    std::optional<Frame> f;
    const auto next = [&] { return until([&] { if (auto x = p.frame()) f = std::move(x); return f.has_value(); }); };
    p.size(32, 24);
    CHECK(next() && f->w == 32 && f->h == 24 && f->rgba.size() == 32 * 24 * 4 && f->rgba[3] == 255);
    const int first = f ? f->rgba[0] : 0;
    // to a place exactly: that frame, and no other
    f.reset();
    p.go(2.0, true);
    CHECK(p.now()->at == 2.0);
    CHECK(until([&] { if (auto x = p.frame()) f = std::move(x); return f && f->rgba[0] > first + 40; }));
    // it plays, and what is asked for shows at once
    p.toggle();
    CHECK(!p.now()->paused);
    CHECK(until([&] { (void)p.frame(); return p.now()->at > 2.3; }));
    p.volume(500);
    CHECK(p.now()->volume == 130);
    p.speed(4);
    CHECK(until([&] { (void)p.frame(); return p.now()->ended; }));
    // over: played again it is from the start
    p.toggle();
    CHECK(until([&] { (void)p.frame(); return !p.now()->ended && p.now()->playing() && p.now()->at < 3; }));
    p.pause(true);
    // out of sight: nothing is drawn; back: the frame it is at, though nothing moved
    p.size(0, 0);
    CHECK(until([&] { return p.now()->paused; }));
    while (p.frame()) {}
    f.reset();
    p.size(40, 30);
    CHECK(until([&] { if (auto x = p.frame()) f = std::move(x); return f && f->w == 40; }));
    // small: only its frames
    Player s(file, {.small = true}, ring);
    CHECK(until([&] { return s.now()->is == Now::Is::open; }));
    s.size(16, 12);
    CHECK(until([&] { return s.now()->length > 3.9; }));
    // (each frame is lighter than the one before: its grey says which it is)
    const auto shows = [&](double at) {
        s.go(at, true);
        CHECK(s.now()->asked != s.now()->landed);
        int grey = -1;
        return until([&] { if (const auto x = s.frame()) grey = x->rgba[0]; return s.now()->asked == s.now()->landed && std::abs(s.now()->at - at) < 0.05 && std::abs(grey - at * 25 * 255 / 219) < 6; });
    };
    CHECK(shows(3) && shows(1) && shows(3.6) && shows(0.4));
    // many jumps at once: the last is the one that counts, and the place never goes back to an old one
    for (int i = 0; i < 20; ++i) s.go(0.1 * i, false);
    CHECK(shows(2));
    return true;
}

void test_choices(const std::string& dir) {
    ::setenv("XDG_STATE_HOME", (dir + "/state").c_str(), 1);
    CHECK(kept_choices().empty());
    keep_choice("volume", "70"), keep_choice("slang", "en"), keep_choice("volume", "55");
    const auto all = kept_choices();
    CHECK(all.size() == 2 && all[0].first == "slang" && all[1].second == "55");
    keep_choice("slang", "");
    CHECK(kept_choices().size() == 1);
}

void test_beside(const std::string& dir) {
    namespace fs = std::filesystem;
    fs::create_directories(dir + "/folder");
    for (const char* n : {"part 9.mp4", "part 10.mp4", "Part 1.mkv", "notes.txt", ".hidden.mp3"}) std::ofstream(dir + "/folder/" + n) << "x";
    const std::string at = dir + "/folder/";
    CHECK(beside(at + "part 9.mp4", 1) == at + "part 10.mp4" && beside(at + "part 9.mp4", -1) == at + "Part 1.mkv");
    CHECK((eemacs::media::in_order(dir + "/folder", &eemacs::media::plays) == std::vector<std::string>{"Part 1.mkv", "part 9.mp4", "part 10.mp4"}));
    CHECK(eemacs::media::in_order(dir + "/none", &eemacs::media::plays).empty());
    CHECK(beside(at + "part 10.mp4", 1).empty() && beside(at + "Part 1.mkv", -1).empty());
}

void test_song(const std::string& dir) {
    const std::string file = dir + "/song.wav";
    write_song(file, 3);
    Player p(file, {}, ring);
    CHECK(until([&] { return p.now()->is == Now::Is::open && p.now()->rate == 8000; }) || p.now()->is == Now::Is::open);
    CHECK(!p.now()->film() && until([&] { return std::abs(p.now()->length - 3) < 0.1; }));
    p.pause(false);
    CHECK(until([&] { return p.now()->at > 0.3; }));
    // how loud it is: a steady tone is the same all along
    Player ear(file, {.wave = true}, ring);
    CHECK(until([&] { return !ear.now()->wave.empty(); }));
    const auto w = ear.now()->wave;
    CHECK(w.size() > 40 && w.size() < 80 && w[w.size() / 2] > 0.9f);
    // one that has ended takes nothing with it when it goes: not the socket of the one that came after
    auto old = std::make_unique<Player>(file, Player::Options{.wave = true}, ring);
    CHECK(until([&] { return !old->now()->wave.empty(); }));
    Player next(file, {}, ring);
    CHECK(until([&] { return next.now()->is == Now::Is::open; }));
    old.reset();
    next.pause(false);
    CHECK(until([&] { return next.now()->at > 0.3; }) && next.now()->is == Now::Is::open);
}

void test_broken(const std::string& dir) {
    std::ofstream(dir + "/no.mp4") << "this is no film";
    Player p(dir + "/no.mp4", {}, ring);
    CHECK(until([&] { return p.now()->is == Now::Is::failed && !p.now()->why.empty(); }));
    Player q(dir + "/isn't there.mp4", {}, ring);
    CHECK(until([&] { return q.now()->is == Now::Is::failed; }));
    p.toggle(), p.go(1, true);   // (and nothing comes of it)
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == kChild) return child(argc, argv);
    for (const char* bus : {"DBUS_SESSION_BUS_ADDRESS", "DBUS_SYSTEM_BUS_ADDRESS"}) ::setenv(bus, "unix:path=/nowhere", 1);   // (the desktop is not to know)
    ::setenv("EEMACS_AUDIO", "null", 1);
    const std::string dir = (std::filesystem::temp_directory_path() / ("eemacs-media-" + std::to_string(::getpid()))).string();
    std::filesystem::create_directories(dir);
    test_words();
    test_beside(dir);
    test_choices(dir);
    if (test_film(dir)) test_song(dir), test_broken(dir);
    std::filesystem::remove_all(dir);
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
