// eemacs::media — a playing file on the Linux desktop (desktop.hpp).

#include "desktop.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <utility>

#if defined(__linux__)
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/epoll.h>
#include <unistd.h>
#endif

#include "wire.hpp"

namespace eemacs::media {

#if defined(__linux__)

namespace {

// The few functions used, as libsystemd.so.0 has them (its sd-bus.h).
struct Conn;
struct Message;
struct Error;
struct Slot;
using Handler = int (*)(Message*, void*, Error*);

struct Sd {
    int (*open_user)(Conn**);
    int (*open_system)(Conn**);
    Conn* (*close)(Conn*);
    int (*fd)(Conn*);
    int (*events)(Conn*);
    int (*timeout)(Conn*, std::uint64_t*);
    int (*process)(Conn*, Message**);
    int (*add_object)(Conn*, Slot**, const char*, Handler, void*);
    int (*request_name)(Conn*, Slot**, const char*, std::uint64_t, Handler, void*);
    int (*send)(Conn*, Message*, std::uint64_t*);
    int (*call)(Conn*, Slot**, Message*, Handler, void*, std::uint64_t);
    int (*new_signal)(Conn*, Message**, const char*, const char*, const char*);
    int (*new_call)(Conn*, Message**, const char*, const char*, const char*, const char*);
    int (*new_return)(Message*, Message**);
    Message* (*unref)(Message*);
    int (*append)(Message*, const char*, ...);
    int (*read)(Message*, const char*, ...);
    int (*open)(Message*, char, const char*);
    int (*shut)(Message*);
    int (*auto_start)(Message*, int);
    const char* (*interface)(Message*);
    const char* (*member)(Message*);
    int (*is_error)(Message*, const char*);
    int (*error)(Error*, const char*, const char*);

    [[nodiscard]] bool load() {
        void* lib = ::dlopen("libsystemd.so.0", RTLD_NOW | RTLD_LOCAL);
        if (lib == nullptr) return false;
        const auto get = [&](auto& f, const char* name) {
            void* p = ::dlsym(lib, name);
            std::memcpy(&f, &p, sizeof f);
            return p != nullptr;
        };
        return get(open_user, "sd_bus_open_user") && get(open_system, "sd_bus_open_system") && get(close, "sd_bus_close_unref") && get(fd, "sd_bus_get_fd") &&
               get(events, "sd_bus_get_events") && get(timeout, "sd_bus_get_timeout") && get(process, "sd_bus_process") && get(add_object, "sd_bus_add_object") &&
               get(request_name, "sd_bus_request_name_async") && get(send, "sd_bus_send") && get(call, "sd_bus_call_async") &&
               get(new_signal, "sd_bus_message_new_signal") && get(new_call, "sd_bus_message_new_method_call") && get(new_return, "sd_bus_message_new_method_return") &&
               get(unref, "sd_bus_message_unref") && get(append, "sd_bus_message_append") && get(read, "sd_bus_message_read") &&
               get(open, "sd_bus_message_open_container") && get(shut, "sd_bus_message_close_container") && get(auto_start, "sd_bus_message_set_auto_start") &&
               get(interface, "sd_bus_message_get_interface") && get(member, "sd_bus_message_get_member") && get(is_error, "sd_bus_message_is_method_error") &&
               get(error, "sd_bus_error_set");
    }
};

using Clock = std::chrono::steady_clock;

constexpr const char* kPath = "/org/mpris/MediaPlayer2";
constexpr const char* kApp = "org.mpris.MediaPlayer2";
constexpr const char* kPlayer = "org.mpris.MediaPlayer2.Player";
constexpr const char* kProperties = "org.freedesktop.DBus.Properties";
constexpr const char* kSaver = "org.freedesktop.ScreenSaver";
constexpr double      kSlowest = 0.1, kFastest = 8;

constexpr const char* kOfApp[] = {"CanQuit", "CanRaise", "HasTrackList", "Identity", "DesktopEntry", "SupportedUriSchemes", "SupportedMimeTypes"};
constexpr const char* kOfPlayer[] = {"PlaybackStatus", "LoopStatus", "Rate", "Metadata", "Volume", "Position", "MinimumRate", "MaximumRate",
                                     "CanGoNext", "CanGoPrevious", "CanPlay", "CanPause", "CanSeek", "CanControl"};

constexpr const char* kIntrospected = R"(<!DOCTYPE node PUBLIC "-//freedesktop//DTD D-BUS Object Introspection 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd">
<node>
 <interface name="org.freedesktop.DBus.Introspectable"><method name="Introspect"><arg type="s" direction="out"/></method></interface>
 <interface name="org.freedesktop.DBus.Properties">
  <method name="Get"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="out"/></method>
  <method name="GetAll"><arg type="s" direction="in"/><arg type="a{sv}" direction="out"/></method>
  <method name="Set"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="in"/></method>
  <signal name="PropertiesChanged"><arg type="s"/><arg type="a{sv}"/><arg type="as"/></signal>
 </interface>
 <interface name="org.mpris.MediaPlayer2">
  <method name="Raise"/><method name="Quit"/>
  <property name="CanQuit" type="b" access="read"/><property name="CanRaise" type="b" access="read"/><property name="HasTrackList" type="b" access="read"/>
  <property name="Identity" type="s" access="read"/><property name="DesktopEntry" type="s" access="read"/>
  <property name="SupportedUriSchemes" type="as" access="read"/><property name="SupportedMimeTypes" type="as" access="read"/>
 </interface>
 <interface name="org.mpris.MediaPlayer2.Player">
  <method name="Next"/><method name="Previous"/><method name="Pause"/><method name="PlayPause"/><method name="Stop"/><method name="Play"/>
  <method name="Seek"><arg name="Offset" type="x" direction="in"/></method>
  <method name="SetPosition"><arg name="TrackId" type="o" direction="in"/><arg name="Position" type="x" direction="in"/></method>
  <method name="OpenUri"><arg name="Uri" type="s" direction="in"/></method>
  <signal name="Seeked"><arg name="Position" type="x"/></signal>
  <property name="PlaybackStatus" type="s" access="read"/><property name="LoopStatus" type="s" access="readwrite"/>
  <property name="Rate" type="d" access="readwrite"/><property name="Metadata" type="a{sv}" access="read"/><property name="Volume" type="d" access="readwrite"/>
  <property name="Position" type="x" access="read"><annotation name="org.freedesktop.DBus.Property.EmitsChangedSignal" value="false"/></property>
  <property name="MinimumRate" type="d" access="read"/><property name="MaximumRate" type="d" access="read"/>
  <property name="CanGoNext" type="b" access="read"/><property name="CanGoPrevious" type="b" access="read"/><property name="CanPlay" type="b" access="read"/>
  <property name="CanPause" type="b" access="read"/><property name="CanSeek" type="b" access="read"/>
  <property name="CanControl" type="b" access="read"><annotation name="org.freedesktop.DBus.Property.EmitsChangedSignal" value="false"/></property>
 </interface>
</node>
)";

/// A tag as the bus takes it: one byte in it that is no UTF-8, and the bus would hang up.
[[nodiscard]] std::string clean(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size() && out.size() < 4000;) {
        const auto at = [&](std::size_t k) { return static_cast<unsigned char>(s[k]); };
        const unsigned c = at(i);
        const std::size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        bool good = c != 0 && n != 0 && i + n <= s.size();
        unsigned u = n < 2 ? c : c & (0x7Fu >> n);
        for (std::size_t k = 1; good && k < n; ++k) good = (at(i + k) & 0xC0) == 0x80, u = u << 6 | (at(i + k) & 0x3F);
        if (good && ((n == 3 && u < 0x800) || (n == 4 && (u < 0x10000 || u > 0x10FFFF)) || (u >= 0xD800 && u < 0xE000))) good = false;
        if (good) out += s.substr(i, n);
        else out += "\uFFFD";
        i += good ? n : 1;
    }
    return out;
}

/// Seconds as the bus has them.
[[nodiscard]] std::int64_t micro(double seconds) { return std::isfinite(seconds) ? std::llround(std::clamp(seconds, -1e9, 1e9) * 1e6) : 0; }
[[nodiscard]] bool runs(const State& s) { return !s.paused && !s.ended; }
[[nodiscard]] const char* status(const State& s) { return s.ended ? "Stopped" : s.paused ? "Paused" : "Playing"; }
[[nodiscard]] double loud(const State& s) { return s.muted ? 0 : s.volume; }

} // namespace

struct Desktop::Bus {
    struct Line { Conn* bus = nullptr; int events = -1; };   // events: what is waited for on it; -1: nothing yet

    Sd                sd;
    Asked             asked;
    int               all = -1;                // both lines, as the one descriptor poll() gets
    Line              session, system;         // (system: only while login1 is asked)
    State             is;
    Clock::time_point since;                   // when `is` was so
    double            told = 0;                // the place the desktop counts on from,
    Clock::time_point told_at;                 // and since when
    int               track = 0;               // which file; 0: not known to anybody yet
    bool              awake = false;           // the screen is to stay on
    int               lock = -1;               // login1's: held for as long as it is open
    std::uint32_t     cookie = 0;              // the screen saver's
    bool              has_cookie = false, asking = false, answered = false;

    ~Bus() {
        keep_awake(false);
        drop(session), drop(system);
        if (all >= 0) ::close(all);
    }

    template <int (Bus::*F)(Message*, Error*)>
    static int on(Message* m, void* self, Error* e) { return (static_cast<Bus*>(self)->*F)(m, e); }

    void drop(Line& l) {
        if (l.bus == nullptr) return;
        if (const int f = sd.fd(l.bus); f >= 0) ::epoll_ctl(all, EPOLL_CTL_DEL, f, nullptr);
        sd.close(l.bus);
        l = {};
    }
    /// Waits for what the line waits for now: room to write while there is something left to say.
    void watch(Line& l) {
        if (l.bus == nullptr) return;
        const int f = sd.fd(l.bus), events = sd.events(l.bus);
        if (f < 0 || events < 0) return drop(l);
        if (events == l.events) return;
        epoll_event e{};
        e.events = static_cast<std::uint32_t>(events);   // (poll's numbers are epoll's)
        if (::epoll_ctl(all, l.events < 0 ? EPOLL_CTL_ADD : EPOLL_CTL_MOD, f, &e) != 0) return drop(l);
        l.events = events;
    }
    void listen(Line& l) {
        int r = 1;
        for (int i = 0; l.bus != nullptr && r > 0 && i < 64; ++i) r = sd.process(l.bus, nullptr);
        if (r < 0) drop(l);   // (it is gone, and doesn't come back)
    }
    void send(Message* m) {
        sd.send(session.bus, m, nullptr);
        sd.unref(m);
    }

    [[nodiscard]] double position() const {
        const double at = is.position + (runs(is) ? std::chrono::duration<double>(Clock::now() - since).count() * is.speed : 0);
        return std::max(0.0, is.length > 0 ? std::min(at, is.length) : at);
    }
    [[nodiscard]] std::string track_path() const { return "/org/eemacs/media/" + std::to_string(track); }

    void put_metadata(Message* m) {
        const auto text = [&](const char* name, const std::string& v) { if (!v.empty()) sd.append(m, "{sv}", name, "s", clean(v).c_str()); };
        sd.open(m, 'v', "a{sv}");
        sd.open(m, 'a', "{sv}");
        sd.append(m, "{sv}", "mpris:trackid", "o", track_path().c_str());
        if (is.length > 0) sd.append(m, "{sv}", "mpris:length", "x", micro(is.length));
        text("xesam:title", is.title), text("xesam:album", is.album), text("xesam:url", is.url), text("mpris:artUrl", is.art);
        if (!is.artist.empty()) sd.append(m, "{sv}", "xesam:artist", "as", 1, clean(is.artist).c_str());
        sd.shut(m), sd.shut(m);
    }
    /// The value of one of them; no: there is none of that name.
    [[nodiscard]] bool put(Message* m, std::string_view name) {
        const auto yes = [&](bool v) { return sd.append(m, "v", "b", v ? 1 : 0) >= 0; };
        const auto text = [&](const char* v) { return sd.append(m, "v", "s", v) >= 0; };
        const auto number = [&](double v) { return sd.append(m, "v", "d", v) >= 0; };
        if (name == "CanQuit" || name == "CanRaise" || name == "HasTrackList") return yes(false);
        if (name == "Identity" || name == "DesktopEntry") return text("eemacs");
        if (name == "SupportedUriSchemes") return sd.append(m, "v", "as", 1, "file") >= 0;
        if (name == "SupportedMimeTypes")
            return sd.append(m, "v", "as", 10, "video/mp4", "video/x-matroska", "video/webm", "video/quicktime", "video/x-msvideo", "audio/mpeg", "audio/mp4", "audio/flac", "audio/ogg",
                             "audio/x-wav") >= 0;
        if (name == "PlaybackStatus") return text(status(is));
        if (name == "LoopStatus") return text(is.loop ? "Track" : "None");
        if (name == "Rate") return number(is.speed);
        if (name == "Metadata") return put_metadata(m), true;
        if (name == "Volume") return number(loud(is));
        if (name == "Position") return sd.append(m, "v", "x", micro(position())) >= 0;
        if (name == "MinimumRate") return number(kSlowest);
        if (name == "MaximumRate") return number(kFastest);
        if (name == "CanGoNext") return yes(is.can_next);
        if (name == "CanGoPrevious") return yes(is.can_previous);
        if (name == "CanSeek") return yes(is.length > 0);
        if (name == "CanPlay" || name == "CanPause" || name == "CanControl") return yes(true);
        return false;
    }
    template <class Names>
    void put_all(Message* m, const Names& names) {
        sd.open(m, 'a', "{sv}");
        for (const char* n : names) {
            sd.open(m, 'e', "sv");
            sd.append(m, "s", n);
            (void)put(m, n);
            sd.shut(m);
        }
        sd.shut(m);
    }

    /// Answers a call: with what `fill` puts in, if anything.
    template <class Fill>
    int answer(Message* call, Fill fill) {
        Message* m = nullptr;
        if (const int r = sd.new_return(call, &m); r < 0) return r;
        fill(m);
        send(m);
        return 1;
    }
    int answer(Message* call) { return answer(call, [](Message*) {}); }
    int ask(Message* call, std::string_view what, double value = 0) {
        asked(what, value);
        return answer(call);
    }
    int refuse(Error* e, const char* name, const char* why) { return sd.error(e, name, why); }

    int called(Message* m, Error* e) {
        const char* const face = sd.interface(m);
        const char* const member = sd.member(m);
        if (face == nullptr || member == nullptr) return 0;
        const std::string_view f = face, what = member;
        if (f == "org.freedesktop.DBus.Introspectable" && what == "Introspect") return answer(m, [&](Message* r) { sd.append(r, "s", kIntrospected); });
        if (f == kProperties) return property(m, what, e);
        if (f == kApp && (what == "Raise" || what == "Quit")) return answer(m);   // (it can't, and says so)
        return f == kPlayer ? play(m, what, e) : 0;   // (0: nobody's, and the library says that)
    }
    int property(Message* m, std::string_view what, Error* e) {
        const char* face = nullptr;
        const char* name = nullptr;
        if (what == "GetAll") {
            if (const int r = sd.read(m, "s", &face); r < 0) return r;
            return answer(m, [&](Message* r) {
                if (std::string_view(face) == kApp) put_all(r, kOfApp);
                else if (std::string_view(face) == kPlayer) put_all(r, kOfPlayer);
                else put_all(r, std::vector<const char*>{});
            });
        }
        if (what != "Get" && what != "Set") return 0;
        if (const int r = sd.read(m, "ss", &face, &name); r < 0) return r;
        const auto is_name = [&](const char* n) { return std::string_view(n) == name; };
        const bool known = std::string_view(face) == kPlayer ? std::ranges::any_of(kOfPlayer, is_name) : std::string_view(face) == kApp && std::ranges::any_of(kOfApp, is_name);
        if (!known) return refuse(e, "org.freedesktop.DBus.Error.UnknownProperty", "There is no such property");
        if (what == "Get") return answer(m, [&](Message* r) { (void)put(r, name); });
        return set(m, name, e);
    }
    int set(Message* m, std::string_view name, Error* e) {
        if (name == "LoopStatus") {
            const char* v = nullptr;
            if (const int r = sd.read(m, "v", "s", &v); r < 0) return r;
            const std::string_view how = v;
            if (how != "None" && how != "Track") return refuse(e, "org.freedesktop.DBus.Error.NotSupported", "One file plays: it is repeated, or not");
            return ask(m, "loop", how == "Track" ? 1 : 0);
        }
        if (name != "Rate" && name != "Volume") return refuse(e, "org.freedesktop.DBus.Error.PropertyReadOnly", "That can't be set");
        double v = 0;
        if (const int r = sd.read(m, "v", "d", &v); r < 0) return r;
        if (!std::isfinite(v)) return refuse(e, "org.freedesktop.DBus.Error.InvalidArgs", "That is no number");
        if (name == "Volume") return ask(m, "volume", std::max(0.0, v));
        return v <= 0 ? ask(m, "pause") : ask(m, "speed", std::clamp(v, kSlowest, kFastest));   // (MPRIS: a rate of 0 is a pause)
    }
    int play(Message* m, std::string_view what, Error* e) {
        if (what == "PlayPause") return ask(m, "toggle");
        if (what == "Play") return ask(m, "play");
        if (what == "Pause") return ask(m, "pause");
        if (what == "Stop") return ask(m, "stop");
        if (what == "Next") return is.can_next ? ask(m, "next") : answer(m);
        if (what == "Previous") return is.can_previous ? ask(m, "previous") : answer(m);
        if (what == "OpenUri") return refuse(e, "org.freedesktop.DBus.Error.NotSupported", "Files are opened in the editor");
        std::int64_t at = 0;
        if (what == "Seek") {
            if (const int r = sd.read(m, "x", &at); r < 0) return r;
            const double by = static_cast<double>(at) / 1e6;
            if (is.length <= 0) return answer(m);
            return position() + by > is.length && is.can_next ? ask(m, "next") : ask(m, "seek", by);   // (MPRIS: past its end is the next one)
        }
        if (what == "SetPosition") {
            const char* of = nullptr;
            if (const int r = sd.read(m, "ox", &of, &at); r < 0) return r;
            // (one that was meant for another file, or is outside of this one, is let go: MPRIS again)
            return track_path() == of && at >= 0 && at <= micro(is.length) ? ask(m, "go", static_cast<double>(at) / 1e6) : answer(m);
        }
        return 0;
    }

    void now(const State& s) {
        const State was = std::exchange(is, s);
        const bool first = track == 0;
        if (first || was.url != is.url) ++track;
        const auto t = Clock::now();
        since = t;
        // The desktop counts the seconds itself, and is told only when it would be wrong.
        const double counted = told + (runs(was) ? std::chrono::duration<double>(t - told_at).count() * was.speed : 0);
        const bool jumped = std::abs(is.position - counted) > (runs(was) || runs(is) ? 1 : 0.05);
        if (first || jumped || runs(was) != runs(is) || was.speed != is.speed) told = is.position, told_at = t;
        if (first) make_known();
        else tell(was, jumped);
        keep_awake(is.film && runs(is));
        watch(session), watch(system);
    }
    void make_known() {
        if (session.bus == nullptr) return;
        const std::string name = std::string(kApp) + ".eemacs.instance" + std::to_string(::getpid());
        if (sd.add_object(session.bus, nullptr, kPath, &on<&Bus::called>, this) < 0 || sd.request_name(session.bus, nullptr, name.c_str(), 0, nullptr, nullptr) < 0) drop(session);
    }
    void tell(const State& was, bool jumped) {
        if (session.bus == nullptr) return;
        std::vector<const char*> names;
        const auto differs = [&](const char* name, bool yes) { if (yes) names.push_back(name); };
        differs("PlaybackStatus", std::strcmp(status(was), status(is)) != 0);
        differs("LoopStatus", was.loop != is.loop);
        differs("Rate", was.speed != is.speed);
        differs("Volume", loud(was) != loud(is));
        differs("Metadata", was.title != is.title || was.artist != is.artist || was.album != is.album || was.url != is.url || was.art != is.art || micro(was.length) != micro(is.length));
        differs("CanGoNext", was.can_next != is.can_next);
        differs("CanGoPrevious", was.can_previous != is.can_previous);
        differs("CanSeek", (was.length > 0) != (is.length > 0));
        Message* m = nullptr;
        if (!names.empty() && sd.new_signal(session.bus, &m, kPath, kProperties, "PropertiesChanged") >= 0) {
            sd.append(m, "s", kPlayer);
            put_all(m, names);
            sd.append(m, "as", 0);
            send(m);
        }
        if (jumped && sd.new_signal(session.bus, &m, kPath, kPlayer, "Seeked") >= 0) {
            sd.append(m, "x", micro(is.position));
            send(m);
        }
    }

    void keep_awake(bool on) {
        if (on == awake) return;
        awake = on;
        if (!on) {
            if (lock >= 0) ::close(std::exchange(lock, -1));
            drop(system);   // (login1 may not have answered yet: what it gives to nobody is given back)
            return give_back();
        }
        Message* m = nullptr;
        answered = false;
        if (sd.open_system(&system.bus) < 0) system.bus = nullptr;
        else if (sd.new_call(system.bus, &m, "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "Inhibit") >= 0) {
            sd.append(m, "ssss", "idle", "eemacs", "Playing a film", "block");
            sd.call(system.bus, nullptr, m, &on_lock, this, 0);
            sd.unref(m);
        }
        if (session.bus == nullptr || asking || sd.new_call(session.bus, &m, kSaver, "/org/freedesktop/ScreenSaver", kSaver, "Inhibit") < 0) return;
        sd.append(m, "ss", "eemacs", "Playing a film");
        sd.auto_start(m, 0);   // (a desktop without one isn't given one)
        asking = sd.call(session.bus, nullptr, m, &on_cookie, this, 0) >= 0;
        sd.unref(m);
    }
    static int on_lock(Message* m, void* self, Error* e) { return on<&Bus::locked>(m, self, e); }
    static int on_cookie(Message* m, void* self, Error* e) { return on<&Bus::saver_answered>(m, self, e); }
    int locked(Message* m, Error*) {
        answered = true;
        int f = -1;   // (the message's own: it closes that)
        if (sd.is_error(m, nullptr) == 0 && sd.read(m, "h", &f) > 0) lock = ::fcntl(f, F_DUPFD_CLOEXEC, 3);
        return 1;
    }
    int saver_answered(Message* m, Error*) {
        asking = false;
        if (sd.is_error(m, nullptr) == 0) has_cookie = sd.read(m, "u", &cookie) > 0;
        if (!awake) give_back();   // (it was paused in the meantime)
        return 1;
    }
    void give_back() {
        Message* m = nullptr;
        if (!std::exchange(has_cookie, false) || session.bus == nullptr || sd.new_call(session.bus, &m, kSaver, "/org/freedesktop/ScreenSaver", kSaver, "UnInhibit") < 0) return;
        sd.append(m, "u", cookie);
        sd.auto_start(m, 0);
        send(m);
    }

    void process() {
        listen(session), listen(system);
        if (answered) drop(system);   // (the lock is held without it)
        watch(session), watch(system);
    }
    [[nodiscard]] int timeout_ms() const {
        std::uint64_t at = UINT64_MAX;
        for (const Line* l : {&session, &system})
            if (std::uint64_t t = 0; l->bus != nullptr && sd.timeout(l->bus, &t) >= 0) at = std::min(at, t);
        if (at == UINT64_MAX) return -1;
        const auto t = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count());
        return at <= t ? 0 : static_cast<int>(std::min<std::uint64_t>((at - t + 999) / 1000, 3'600'000));
    }
};

Desktop::Desktop(Asked asked) {
    auto b = std::make_unique<Bus>();
    if (!b->sd.load()) return;
    if (b->all = ::epoll_create1(EPOLL_CLOEXEC); b->all < 0) return;
    b->asked = std::move(asked);
    if (b->sd.open_user(&b->session.bus) < 0) b->session.bus = nullptr;
    b->watch(b->session);
    bus_ = std::move(b);
}
Desktop::~Desktop() = default;
int Desktop::fd() const noexcept { return bus_ ? bus_->all : -1; }
short Desktop::events() const noexcept { return POLLIN; }
int Desktop::timeout_ms() const { return bus_ ? bus_->timeout_ms() : -1; }
void Desktop::process() { if (bus_) bus_->process(); }
void Desktop::now(const State& s) { if (bus_) bus_->now(s); }

#else

struct Desktop::Bus {};
Desktop::Desktop(Asked) {}
Desktop::~Desktop() = default;
int Desktop::fd() const noexcept { return -1; }
short Desktop::events() const noexcept { return 0; }
int Desktop::timeout_ms() const { return -1; }
void Desktop::process() {}
void Desktop::now(const State&) {}

#endif

void hear(State& s, std::string_view name, std::string_view value) {
    const bool yes = value == "yes";
    const auto number = [&](double otherwise) {
        const std::string z(value);
        char* end = nullptr;
        const double v = std::strtod(z.c_str(), &end);
        return end == z.c_str() || !std::isfinite(v) ? otherwise : v;
    };
    if (name == "time-pos") s.position = number(0);
    else if (name == "duration") s.length = number(0);
    else if (name == "pause") s.paused = yes;
    else if (name == "eof-reached") s.ended = yes;
    else if (name == "mute") s.muted = yes;
    else if (name == "volume") s.volume = number(100) / 100;
    else if (name == "speed") s.speed = number(1);
    else if (name == "loop-file") s.loop = yes || value == "inf";
    else if (name == "media-title") s.title = value;   // (its tag, or else the file's name)
    else if (name == "tag-artist") s.artist = value;
    else if (name == "tag-album") s.album = value;
    else if (name == "tracks")
        s.film = std::ranges::any_of(split(value, kItem), [](std::string_view item) {
            const auto p = split(item, kPart);
            return p.size() > 6 && p[0] == "video" && p[6] != "yes";   // (a song's cover is no film)
        });
}

std::vector<std::vector<std::string>> commands(std::string_view what, double value, const State& s) {
    const auto n = [](double v) { return std::format("{:.4f}", v); };
    const std::vector<std::string> start{"seek", "0", "absolute+exact"}, play{"set", "pause", "no"}, pause{"set", "pause", "yes"};
    if (what == "play" || (what == "toggle" && (s.paused || s.ended))) {
        if (s.ended) return {start, play};
        return {play};
    }
    if (what == "pause" || what == "toggle") return {pause};
    if (what == "stop") return {pause, start};
    if (what == "seek") return {{"seek", n(value), "relative+exact"}};
    if (what == "go") return {{"seek", n(value), "absolute+exact"}};
    if (what == "speed") return {{"set", "speed", n(value)}};
    if (what == "loop") return {{"set", "loop-file", value != 0 ? "inf" : "no"}};
    if (what == "volume") {
        std::vector<std::vector<std::string>> out{{"set", "volume", n(std::clamp(value * 100, 0.0, 130.0))}};
        if (s.muted && value > 0) out.push_back({"set", "mute", "no"});
        return out;
    }
    return {};
}

std::string url_of(const std::string& file) {
    if (file.contains("://")) return file;
    std::error_code ec;
    std::string out = "file://";
    for (const char c : std::filesystem::absolute(file, ec).string()) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || std::string_view("/-._~").contains(c);
        if (plain) out += c;
        else out += std::format("%{:02X}", static_cast<unsigned>(static_cast<unsigned char>(c)));
    }
    return out;
}
std::string cover_of(const std::string& file) {
    std::error_code ec;
    for (const char* n : {"cover.jpg", "Cover.jpg", "cover.png", "folder.jpg", "Folder.jpg", "folder.png", "front.jpg"})
        if (const auto p = std::filesystem::path(file).parent_path() / n; std::filesystem::is_regular_file(p, ec)) return url_of(p.string());
    return "";
}

} // namespace eemacs::media
