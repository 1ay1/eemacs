// eemacs::media — the process that plays one file (player.hpp).

#include <eemacs/media/player.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <clocale>
#include <csignal>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>

#include "desktop.hpp"
#include "wire.hpp"

namespace eemacs::media {

namespace {

// The few functions used and the structs they fill, as libmpv.so.2 has them
// (its client.h and render.h; that major version keeps them as they are).
struct Handle;
struct Render;
struct Event { int id; int error; std::uint64_t reply; void* data; };
struct Property { const char* name; int format; void* data; };
struct Ended { int reason; int error; };
struct Param { int type; void* data; };
enum : int { kNoEvent = 0, kShutdown = 1, kEndFile = 7, kFileLoaded = 8, kRestart = 21, kPropertyChange = 22 };
enum : int { kString = 1 };
enum : int { kEndedByError = 4 };
enum : int { kApiType = 1, kBlock = 12, kSkip = 13, kSwSize = 17, kSwFormat = 18, kSwStride = 19, kSwPointer = 20 };

struct Mpv {
    Handle* (*create)();
    int (*initialize)(Handle*);
    void (*terminate)(Handle*);
    int (*set_option)(Handle*, const char*, const char*);
    int (*set_property)(Handle*, const char*, const char*);
    char* (*get_property)(Handle*, const char*);
    void (*free)(void*);
    int (*command)(Handle*, const char**);
    int (*command_async)(Handle*, std::uint64_t, const char**);
    int (*observe)(Handle*, std::uint64_t, const char*, int);
    Event* (*wait)(Handle*, double);
    void (*on_wake)(Handle*, void (*)(void*), void*);
    const char* (*error)(int);
    int (*render_create)(Render**, Handle*, Param*);
    void (*render_on_update)(Render*, void (*)(void*), void*);
    std::uint64_t (*render_update)(Render*);
    int (*render)(Render*, Param*);
    void (*render_free)(Render*);

    [[nodiscard]] bool load() {
        void* lib = nullptr;
        for (const char* n : {"libmpv.so.2", "libmpv.2.dylib", "/opt/homebrew/lib/libmpv.2.dylib", "/usr/local/lib/libmpv.2.dylib", "libmpv.so"})
            if (lib = ::dlopen(n, RTLD_NOW | RTLD_LOCAL); lib != nullptr) break;
        if (lib == nullptr) return false;
        const auto get = [&](auto& f, const char* name) {
            void* p = ::dlsym(lib, name);
            std::memcpy(&f, &p, sizeof f);
            return p != nullptr;
        };
        return get(create, "mpv_create") && get(initialize, "mpv_initialize") && get(terminate, "mpv_terminate_destroy") &&
               get(set_option, "mpv_set_option_string") && get(set_property, "mpv_set_property_string") && get(get_property, "mpv_get_property_string") &&
               get(free, "mpv_free") && get(command, "mpv_command") && get(command_async, "mpv_command_async") && get(observe, "mpv_observe_property") &&
               get(wait, "mpv_wait_event") && get(on_wake, "mpv_set_wakeup_callback") && get(error, "mpv_error_string") &&
               get(render_create, "mpv_render_context_create") && get(render_on_update, "mpv_render_context_set_update_callback") &&
               get(render_update, "mpv_render_context_update") && get(render, "mpv_render_context_render") && get(render_free, "mpv_render_context_free");
    }
};

/// A thread that waits is told by a byte; what is read twice was asked for once.
struct Bell {
    int read = -1, write = -1;
    Bell() {
        int p[2] = {-1, -1};
        if (::pipe(p) != 0) return;
        for (const int f : p) ::fcntl(f, F_SETFL, O_NONBLOCK);
        read = p[0], write = p[1];
    }
    static void ring(void* b) { (void)!::write(static_cast<Bell*>(b)->write, "!", 1); }
    void heard() const { char b[64]; while (::read(read, b, sizeof b) > 0) {} }
};

class Out {
  public:
    void line(std::string_view s) {
        std::string l(s);
        l += '\n';
        std::lock_guard lk(mu_);
        for (std::size_t at = 0; at < l.size();) {
            const ssize_t n = ::write(1, l.data() + at, l.size() - at);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return;   // (nobody listens any more: the loop will see that, and end in order)
            at += static_cast<std::size_t>(n);
        }
    }
  private:
    std::mutex mu_;
};

/// The frames, drawn on a thread of their own: mpv holds it until a frame's time has come.
class Painter {
  public:
    Painter(const Mpv& mpv, Render* r, std::uint8_t* memory, Out& out) : mpv_(mpv), r_(r), memory_(memory), out_(out) {
        mpv_.render_on_update(r_, [](void* p) { static_cast<Painter*>(p)->poke(&Painter::news_); }, this);
        thread_ = std::thread([this] { run(); });
    }
    ~Painter() {
        poke(&Painter::stop_);
        thread_.join();
        mpv_.render_on_update(r_, nullptr, nullptr);
    }
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    void size(int w, int h) {
        std::lock_guard lk(mu_);
        w_ = std::min(w, kMostWide), h_ = std::min(h, kMostHigh);
        anew_ = true;
        more_.notify_one();
    }
    void free(int slot) {
        std::lock_guard lk(mu_);
        if (slot >= 0 && slot < kSlots) busy_[static_cast<std::size_t>(slot)] = false;
        more_.notify_one();
    }

  private:
    void poke(bool Painter::* what) {
        std::lock_guard lk(mu_);
        this->*what = true;
        more_.notify_one();
    }
    void run() {
        int block = 1, skip = 1;
        std::unique_lock lk(mu_);
        while (!stop_) {
            if (!news_ && !(anew_ && w_ > 0)) { more_.wait(lk); continue; }
            const bool news = std::exchange(news_, false), anew = std::exchange(anew_, false);
            const int w = w_, h = h_;
            int slot = -1;
            for (int i = 0; i < kSlots; ++i) if (!busy_[static_cast<std::size_t>(i)]) { slot = i; break; }
            lk.unlock();
            const bool due = news && (mpv_.render_update(r_) & 1) != 0;
            if (!due && !anew) { lk.lock(); continue; }
            if (w <= 0 || h <= 0 || slot < 0) {   // out of sight, or whoever shows them is behind: this one is let go
                Param ps[] = {{kSkip, &skip}, {kBlock, &block}, {0, nullptr}};
                mpv_.render(r_, ps);
                lk.lock();
                // (drawn after all once there is room: it may be the one a pause rests on)
                if (w > 0 && h > 0) anew_ = true, more_.wait(lk);
                continue;
            }
            int size[2] = {w, h};
            char format[] = "rgb0";
            std::size_t stride = static_cast<std::size_t>(w) * 4;
            std::uint8_t* to = memory_ + static_cast<std::size_t>(slot) * kSlotBytes;
            Param ps[] = {{kSwSize, size}, {kSwFormat, format}, {kSwStride, &stride}, {kSwPointer, to}, {kBlock, &block}, {0, nullptr}};
            const bool drawn = mpv_.render(r_, ps) >= 0;
            lk.lock();
            if (!drawn || stop_) continue;
            busy_[static_cast<std::size_t>(slot)] = true;
            lk.unlock();
            out_.line("f\t" + std::to_string(slot) + "\t" + std::to_string(w) + "\t" + std::to_string(h));
            lk.lock();
        }
    }

    const Mpv&               mpv_;
    Render*                  r_;
    std::uint8_t*            memory_;
    Out&                     out_;
    std::mutex               mu_;
    std::condition_variable  more_;
    std::array<bool, kSlots> busy_{};
    int                      w_ = 0, h_ = 0;
    bool                     news_ = false, anew_ = false, stop_ = false;
    std::thread              thread_;
};

/// What is told as it changes. (time-pos would come with every frame: it is asked for now and then.)
constexpr const char* kWatched[] = {
    "duration", "pause", "eof-reached", "seekable", "paused-for-cache", "mute", "volume", "speed", "loop-file", "dwidth", "dheight", "video-codec-name",
    "audio-codec-name", "hwdec-current", "audio-params/samplerate", "audio-params/channel-count", "container-fps", "video-bitrate", "audio-bitrate",
    "ab-loop-a", "ab-loop-b", "secondary-sid", "secondary-sub-text", "sub-delay", "audio-delay", "video-rotate", "sub-text", "media-title",
};
constexpr const char* kTags[] = {"title", "artist", "album", "date", "genre", "comment"};

class Playing {
  public:
    Playing(const Mpv& mpv, Handle* h, Out& out) : mpv_(mpv), h_(h), out_(out) {}

    [[nodiscard]] std::string get(const std::string& name) const {
        char* s = mpv_.get_property(h_, name.c_str());
        std::string out = s != nullptr ? s : "";
        if (s != nullptr) mpv_.free(s);
        return out;
    }
    State state;   // what the desktop is told of it

    void tell(std::string_view name, std::string_view value) {
        hear(state, name, value);
        out_.line("p\t" + std::string(name) + "\t" + packed(value));
    }
    void lists() {
        std::string all;
        const int n = std::atoi(get("track-list/count").c_str());
        for (int i = 0; i < std::min(n, 200); ++i) {
            const std::string at = "track-list/" + std::to_string(i) + "/";
            if (i > 0) all += kItem;
            for (const char* part : {"type", "id", "title", "lang", "codec", "selected", "albumart", "external", "ff-index", "external-filename"}) all += get(at + part) + kPart;
        }
        tell("tracks", all);
        all.clear();
        const int m = std::atoi(get("chapter-list/count").c_str());
        for (int i = 0; i < std::min(m, 2000); ++i) {
            const std::string at = "chapter-list/" + std::to_string(i) + "/";
            if (i > 0) all += kItem;
            all += get(at + "time") + kPart + get(at + "title");
        }
        tell("chapters", all);
    }
    void outs() {
        // (each sound system lists what there is again, down to its plugins: the first that has any is enough)
        std::vector<std::pair<std::string, std::string>> there;
        const int n = std::atoi(get("audio-device-list/count").c_str());
        for (int i = 0; i < std::min(n, 200); ++i) {
            const std::string at = "audio-device-list/" + std::to_string(i) + "/";
            there.emplace_back(get(at + "name"), get(at + "description"));
        }
        std::string all = std::string("auto") + kPart + "auto";
        for (const std::string_view of : {"pipewire/", "pulse/", "coreaudio/", "wasapi/", "alsa/sysdefault:"}) {
            bool any = false;
            for (const auto& [name, says] : there)
                if (name.starts_with(of)) all += kItem + name + kPart + says, any = true;
            if (any) break;
        }
        tell("outs", all);
    }
    void tags() {
        for (const char* t : kTags) tell(std::string("tag-") + t, get(std::string("metadata/by-key/") + t));
    }
    /// Jump `n`, asked for while the ones before may still be on their way.
    void go(const std::string& n, const std::string& at, bool exact) {
        jump_ = n, moving_ = true, since_ = std::chrono::steady_clock::now();
        const char* seek[] = {"seek", at.c_str(), exact ? "absolute+exact" : "absolute+keyframes", nullptr};
        if (mpv_.command(h_, seek) < 0) land();
    }
    /// The frame of the last jump is there. (The end of one that another overtook is no landing.)
    /// Said again at each: the start of the file, heard only after a jump was asked for, looks like
    /// that jump's landing, and the place would stay the old one.
    void restarted() { if (jump_ != "0" && get("seeking") != "yes") land(); }
    [[nodiscard]] bool moving() const noexcept { return moving_; }
    /// Where it is: not while it jumps, when that would still be the old place.
    void time() {
        if (moving_ && std::chrono::steady_clock::now() - since_ > std::chrono::seconds(3)) land();   // (a file that can't jump never says so)
        if (moving_) return;
        if (const std::string at = get("time-pos"); at != at_) hear(state, "time-pos", at), out_.line("t\t" + jump_ + "\t" + (at_ = at) + "\t0");
    }
    /// Where it was: kept when somebody may want to go on from there.
    void keep() {
        const double length = std::strtod(get("duration").c_str(), nullptr), at = std::strtod(get("time-pos").c_str(), nullptr);
        const char* save[] = {"write-watch-later-config", nullptr};
        const char* drop[] = {"delete-watch-later-config", nullptr};
        mpv_.command(h_, length > 60 && at > 5 && at < length - std::max(5.0, length * 0.02) ? save : drop);
    }

  private:
    void land() {
        moving_ = false;
        hear(state, "time-pos", at_ = get("time-pos"));
        out_.line("t\t" + jump_ + "\t" + at_ + "\t1");
    }

    const Mpv&  mpv_;
    Handle*     h_;
    Out&        out_;
    std::string at_, jump_ = "0";
    bool        moving_ = false;
    std::chrono::steady_clock::time_point since_{};
};

/// How loud a song is, in kWave steps along it: its sound comes down a pipe, as 4000 numbers a second.
class Listener {
  public:
    static constexpr int kWave = 1200, kRate = 4000;
    Listener() {
        int p[2] = {-1, -1};
        if (::pipe(p) != 0) return;
        read_ = p[0], write_ = p[1];
        thread_ = std::thread([this] { run(); });
    }
    ~Listener() { (void)heard(); }
    Listener(const Listener&) = delete;
    Listener& operator=(const Listener&) = delete;
    [[nodiscard]] std::string path() const { return "/dev/fd/" + std::to_string(write_); }
    /// Once all of it was played: a letter for each step.
    [[nodiscard]] std::string heard() {
        if (!thread_.joinable()) return "";
        ::close(write_);
        thread_.join();
        ::close(read_);
        std::string out;
        const std::size_t n = loud_.size();
        const float most = n == 0 ? 0 : *std::ranges::max_element(loud_);
        for (std::size_t i = 0; i < std::min<std::size_t>(n, kWave) && most > 0; ++i) {
            const std::size_t from = i * n / std::min<std::size_t>(n, kWave), to = std::max(from + 1, (i + 1) * n / std::min<std::size_t>(n, kWave));
            float v = 0;
            for (auto k = from; k < to; ++k) v = std::max(v, loud_[k]);
            out += static_cast<char>('0' + std::lround(v / most * 63));
        }
        return out;
    }
  private:
    void run() {
        std::array<std::int16_t, 4096> b{};
        std::size_t have = 0;   // bytes
        float loud = 0;
        int count = 0;
        for (;;) {
            const ssize_t n = ::read(read_, static_cast<char*>(static_cast<void*>(b.data())) + have, sizeof b - have);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            have += static_cast<std::size_t>(n);
            const std::size_t whole = have / 2;
            for (std::size_t i = 0; i < whole; ++i) {
                loud = std::max(loud, std::abs(static_cast<float>(b[i])));
                if (++count == kRate / 20) loud_.push_back(loud), loud = 0, count = 0;
            }
            if (have % 2 != 0) std::memcpy(b.data(), static_cast<const char*>(static_cast<const void*>(b.data())) + have - 1, 1);
            have %= 2;
        }
    }
    int                read_ = -1, write_ = -1;
    std::vector<float> loud_;
    std::thread        thread_;
};

void options(const Mpv& mpv, Handle* h, const std::string& keep, bool small) {
    const auto set = [&](const char* name, const char* value) { mpv.set_option(h, name, value); };   // (one it doesn't know is no matter)
    set("config", "no"), set("load-scripts", "no"), set("ytdl", "no"), set("osc", "no"), set("osd-level", "0"), set("terminal", "no");
    set("input-default-bindings", "no"), set("input-vo-keyboard", "no"), set("vo", "libmpv"), set("audio-client-name", "eemacs");
    // a file says what is in it, not what else to open
    set("access-references", "no"), set("load-unsafe-playlists", "no"), set("autocreate-playlist", "no"), set("directory-mode", "ignore");
    set("keep-open", "yes"), set("pause", "yes"), set("sub-auto", "fuzzy"), set("volume-max", "130");
    set("sub-file-paths", "subs:Subs:SUBS:subtitles:Subtitles:sub");
    set("sub-auto-exts", "ass,idx,lrc,mks,pgs,rt,sbv,scc,smi,srt,ssa,sub,sup,utf,utf-8,utf8,vtt");
    if (const char* ao = std::getenv("EEMACS_AUDIO"); ao != nullptr) set("ao", ao);
    if (small) {
        for (const char* n : {"aid", "sid", "hr-seek", "audio-display"}) set(n, "no");
        set("hwdec", "auto-copy-safe");   // (the very frame in a quarter of the time the processor takes to get to it)
        set("vd-lavc-skiploopfilter", "all"), set("vd-lavc-fast", "yes"), set("vd-lavc-threads", "2"), set("sws-fast", "yes"), set("sws-scaler", "fast-bilinear");
        set("demuxer-readahead-secs", "0"), set("demuxer-max-bytes", "128KiB"), set("demuxer-max-back-bytes", "0"), set("media-controls", "no");
        return;
    }
    set("hwdec", "auto-copy-safe");
    if (!keep.empty()) {
        set("watch-later-dir", keep.c_str()), set("watch-later-options", "start,speed,aid,sid,sub-delay,audio-delay,video-rotate");
        set("resume-playback", "yes");
    } else set("resume-playback", "no");
}

} // namespace

int child(int argc, char** argv) {
    const std::string file = argc > 2 ? argv[2] : "", keep = argc > 3 ? argv[3] : "";
    const bool small = argc > 4 && std::strcmp(argv[4], "small") == 0;
    std::setlocale(LC_NUMERIC, "C");   // (mpv says it must be)
    std::signal(SIGPIPE, SIG_IGN);     // (the editor hangs up: the place is still written down, the screen let go)
    Out out;
    Mpv mpv{};
    Handle* h = mpv.load() ? mpv.create() : nullptr;
    if (h == nullptr) return out.line("missing"), 0;
    void* memory = ::mmap(nullptr, kSlotBytes * kSlots, PROT_READ | PROT_WRITE, MAP_SHARED, 3, 0);
    ::close(3);
    options(mpv, h, keep, small);
    for (int i = 5; i < argc; ++i)   // what was chosen before: NAME=VALUE
        if (const std::string one = argv[i]; one.contains('=')) mpv.set_option(h, one.substr(0, one.find('=')).c_str(), one.substr(one.find('=') + 1).c_str());
    const bool wave = argc > 4 && std::strcmp(argv[4], "wave") == 0;
    std::optional<Listener> listener;
    if (wave) {
        listener.emplace();
        for (const auto& [name, value] : std::initializer_list<std::pair<const char*, std::string>>{
                 {"ao", "pcm"}, {"ao-pcm-file", listener->path()}, {"ao-pcm-waveheader", "no"}, {"audio-samplerate", "4000"}, {"audio-channels", "mono"}, {"audio-format", "s16"},
                 {"vid", "no"}, {"sid", "no"}, {"pause", "no"}, {"keep-open", "no"}, {"resume-playback", "no"}, {"media-controls", "no"}, {"volume", "100"}, {"replaygain", "no"}})
            mpv.set_option(h, name, value.c_str());
    }
    Render* r = nullptr;
    char sw[] = "sw";
    Param ps[] = {{kApiType, sw}, {0, nullptr}};
    if (memory == MAP_FAILED || mpv.initialize(h) < 0 || mpv.render_create(&r, h, ps) < 0) return out.line("failed\tThe player couldn't start"), 0;

    Bell bell;
    mpv.on_wake(h, &Bell::ring, &bell);
    Playing now(mpv, h, out);
    if (!small) for (const char* p : kWatched) mpv.observe(h, 1, p, kString);
    else for (const char* p : {"dwidth", "dheight", "duration", "seekable"}) mpv.observe(h, 1, p, kString);
    mpv.observe(h, 2, "track-list", kString);
    mpv.observe(h, 2, "chapter-list", kString);
    mpv.observe(h, 3, "metadata", kString);
    const char* load[] = {"loadfile", file.c_str(), nullptr};
    mpv.command(h, load);

    {
        Painter painter(mpv, r, static_cast<std::uint8_t*>(memory), out);
        std::string in;
        std::array<char, 4096> buf{};
        std::optional<Desktop> desk;   // the keys on the keyboard for it, the panel's player, and a screen that stays on
        if (!small && !wave) {
            now.state.url = url_of(file), now.state.art = cover_of(file);
            now.state.can_next = !beside(file, 1).empty(), now.state.can_previous = !beside(file, -1).empty();
            desk.emplace([&](std::string_view what, double value) {
                if (what == "next" || what == "previous") return out.line("ask\t" + std::string(what));
                for (const auto& words : commands(what, value, now.state)) {
                    std::vector<const char*> args;
                    for (const auto& w : words) args.push_back(w.c_str());
                    args.push_back(nullptr);
                    mpv.command_async(h, 0, args.data());
                }
            });
        }
        for (bool on = true, open = false; on;) {
            pollfd fds[] = {{0, POLLIN, 0}, {bell.read, POLLIN, 0}, {desk ? desk->fd() : -1, POLLIN, 0}};
            const bool playing = now.get("core-idle") == "no";
            const int tick = now.moving() ? 250 : playing && !small ? 100 : -1, due = desk ? desk->timeout_ms() : -1;
            ::poll(fds, 3, tick < 0 || due < 0 ? std::max(tick, due) : std::min(tick, due));
            bell.heard();
            for (Event* e = mpv.wait(h, 0); e->id != kNoEvent && on; e = mpv.wait(h, 0)) {
                if (e->id == kShutdown) on = false;
                else if (e->id == kFileLoaded) {
                    now.lists(), now.tags(), out.line("open"), open = true;
                    if (!small && !wave) now.outs();
                }
                else if (e->id == kRestart) now.restarted();
                else if (e->id == kEndFile) {
                    const auto* x = static_cast<const Ended*>(e->data);
                    if (wave) on = false;
                    if (x->reason == kEndedByError) out.line(std::string("failed\t") + packed(mpv.error(x->error)));
                } else if (e->id == kPropertyChange) {
                    if (e->reply == 2) now.lists();
                    else if (e->reply == 3) now.tags();
                    else {
                        const auto* p = static_cast<const Property*>(e->data);
                        const char* v = p->format == kString && p->data != nullptr ? *static_cast<char**>(p->data) : nullptr;
                        now.tell(p->name, v != nullptr ? v : "");
                    }
                }
            }
            if (!small || now.moving()) now.time();
            if (desk && open) desk->now(now.state);
            if (desk) desk->process();
            if ((fds[0].revents & (POLLIN | POLLHUP | POLLERR)) == 0) continue;
            const ssize_t n = ::read(0, buf.data(), buf.size());
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            in.append(buf.data(), static_cast<std::size_t>(n));
            for (std::size_t e; (e = in.find('\n')) != std::string::npos; in.erase(0, e + 1)) {
                const std::string line = in.substr(0, e);
                const auto f = split(line, '\t');
                if (f[0] == "s" && f.size() == 3) mpv.set_property(h, unpacked(f[1]).c_str(), unpacked(f[2]).c_str());
                else if (f[0] == "go" && f.size() == 4) now.go(std::string(f[1]), std::string(f[2]), f[3] == "exact");
                else if (f[0] == "c" && f.size() > 1) {
                    std::vector<std::string> words;
                    for (std::size_t i = 1; i < f.size(); ++i) words.push_back(unpacked(f[i]));
                    std::vector<const char*> args;
                    for (const auto& w : words) args.push_back(w.c_str());
                    args.push_back(nullptr);
                    mpv.command_async(h, 0, args.data());
                } else if (f[0] == "size" && f.size() == 3) painter.size(std::atoi(std::string(f[1]).c_str()), std::atoi(std::string(f[2]).c_str()));
                else if (f[0] == "free" && f.size() == 2) painter.free(std::atoi(std::string(f[1]).c_str()));
            }
        }
        if (!keep.empty() && !small && !wave) now.keep();
    }
    mpv.render_free(r);
    mpv.terminate(h);   // (which lets go of the pipe: what is in it is all there is)
    if (listener) out.line("p\twave\t" + packed(listener->heard()));
    return 0;
}

} // namespace eemacs::media
