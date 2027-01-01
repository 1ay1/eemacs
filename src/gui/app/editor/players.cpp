#include "editor/players.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include <eemacs/core/mouse.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/media/media.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/media/media_panel/media_panel.hpp>
#include <eemacs/media/player.hpp>

#include "editor/backend.hpp"
#include "editor/player_panel.hpp"
#include "editor/web_tab.hpp"

namespace eemacs::app {

namespace {

namespace fs = std::filesystem;
using eemacs::core::mouse::lisp_str;
using eemacs::gui::Media;
using eemacs::gui::MediaPanel;
using eemacs::gui::MediaState;
using eemacs::media::Now;
using eemacs::media::Player;
using eemacs::media::Track;
using mayag::Vec2;

struct Session {
    std::uint64_t               buffer = 0;
    std::shared_ptr<MediaState> state = std::make_shared<MediaState>();
    std::unique_ptr<Player>     player, peek, ear;   // peek: quick frames for the pointer on the time line; ear: how loud a song is
    fs::file_time_type          written{};
    Vec2                        room{};            // the largest pane that shows it, this frame
    bool                        in_view = false;
    double                      peeked = -1;       // the moment peek was last sent to
    bool                        peeked_well = false;   // ... to that very frame, not one near it that is quick to show
    double                      sent = -1;         // the moment the held time line was last sent to
    double                      words_at = -1;     // how high the subtitles are, as the player was last told
    double                      loud = -1;         // how loud it was when that was last kept
    int                         stops_in = 0;      // minutes (PanelOf)
    double                      stops_at = -1;     // when that is, by Media::clock
    std::map<std::string, std::string> chosen;     // properties set from the panel
    bool                        told_end = false;
    unsigned                    wanted = 0;        // the last Now::wanted that was done
};
std::vector<std::unique_ptr<Session>> g_sessions;
constexpr double                      kSecondClick = 0.25;
std::string                           g_play_next;   // the file that was asked for from another's bar: it plays at once

[[nodiscard]] std::string id_of(WindowId w) { return std::to_string(std::to_underlying(w)); }
[[nodiscard]] Session* session(const std::shared_ptr<MediaState>& s) {
    for (auto& x : g_sessions) if (x->state == s) return x.get();
    return nullptr;
}
[[nodiscard]] Session* session(Model& m, WindowId pane) {
    const Window* w = find_window(m.tree, pane);
    return w && w->media ? session(w->media) : nullptr;
}
[[nodiscard]] Vec2 pane_of(const Model& m, const Window& w) {
    return w.media && w.media->whole ? m.size : w.vp.scroll ? w.vp.scroll->viewport : Vec2{};
}

void begin(Session& x, bool play) {
    x.player = std::make_unique<Player>(x.state->file, Player::Options{.small = false, .chosen = eemacs::media::kept_choices(), .keep = eemacs::media::keep_folder()}, [] { web::wake(); });
    x.chosen.clear();
    for (auto& [name, value] : eemacs::media::kept_choices()) x.chosen[name] = value;
    x.words_at = -1, x.loud = -1, x.wanted = 0;
    x.state->peek_ready = false;
    x.peek.reset(), x.ear.reset();
    x.state->wave.clear();
    x.peeked = -1, x.peeked_well = false, x.told_end = false;
    if (play) x.player->pause(false);
    x.state->now = x.player->now();
}

/// `words` over the picture for a moment; the command is what takes them away.
[[nodiscard]] Cmd say(MediaState& s, std::string words) {
    s.said = std::move(words);
    s.said_at = Media::clock();
    return Cmd::after(mayag::TaskKey{"media-said"}, std::chrono::milliseconds(static_cast<int>(Media::kSaid * 1000) + 40), Msg{WebOut{}});
}
[[nodiscard]] std::string signed_seconds(double v) {
    char b[24];
    std::snprintf(b, sizeof b, "%+.1f s", v);
    return b;
}
[[nodiscard]] Cmd skip(Session& x, double by) {
    x.player->skip(by);
    x.state->now = x.player->now();
    return say(*x.state, eemacs::media::clock(x.state->now->at, x.state->now->length));
}
[[nodiscard]] Cmd louder(Session& x, double by) {
    x.player->volume(std::round((x.player->now()->volume + by) / 5) * 5);
    x.state->now = x.player->now();
    return say(*x.state, "Volume " + std::to_string(static_cast<int>(std::lround(x.state->now->volume))) + "%");
}
[[nodiscard]] Cmd faster(Session& x, int by) {
    static constexpr double kSpeeds[] = {0.25, 0.5, 0.75, 0.9, 1, 1.1, 1.25, 1.5, 1.75, 2, 2.5, 3, 4};
    const double was = x.player->now()->speed;
    double to = 1;
    if (by > 0) { to = 4; for (const double v : kSpeeds) if (v > was + 0.01) { to = v; break; } }
    if (by < 0) { to = 0.25; for (const double v : kSpeeds) if (v < was - 0.01) to = v; }
    x.player->speed(to);
    x.state->now = x.player->now();
    char b[24];
    std::snprintf(b, sizeof b, "Speed %g\u00d7", to);
    return say(*x.state, b);
}
/// The next of its kind, after the last none (of subtitles).
[[nodiscard]] Cmd next_track(Session& x, Track::Kind k) {
    std::vector<const Track*> all;
    const auto n = x.player->now();
    for (const auto& t : n->tracks) if (t.kind == k) all.push_back(&t);
    if (all.empty()) return say(*x.state, k == Track::Kind::words ? "There are no subtitles" : "There is no other sound");
    const auto it = std::ranges::find_if(all, &Track::chosen);
    const Track* to = it == all.end() ? all.front() : it + 1 != all.end() ? *(it + 1) : k == Track::Kind::words ? nullptr : all.front();
    x.player->choose(k, to != nullptr ? to->id : 0);
    return say(*x.state, to != nullptr ? to->name() : "No subtitles");
}
[[nodiscard]] Cmd whole_screen(Model& m, WindowId pane, bool on) {
    for (auto& x : g_sessions) x->state->whole = false;
    m.whole.reset();
    if (Session* x = session(m, pane); on && x != nullptr) m.whole = pane, m.whole_size = m.size, x->state->whole = true, x->state->moved = Media::clock();
    return Cmd(mayag::SetFullscreen{m.whole.has_value()});
}
void open_file(WindowId pane, const std::string& file, bool play) {
    if (file.empty()) return;
    if (play) g_play_next = file;
    g_engine->post("(eemacs-media-open " + id_of(pane) + " " + lisp_str(file) + ")");
}
/// A menu of Lisp's, told what there is to choose from.
void menu(Model& m, WindowId pane, const Session& x, std::string_view which) {
    const Now& n = *x.state->now;
    std::string tracks = "(list", chapters = "(list";
    for (const auto& t : n.tracks)
        tracks += std::string(" (list '") + (t.kind == Track::Kind::film ? "film " : t.kind == Track::Kind::sound ? "sound " : "words ") + std::to_string(t.id) + " " + lisp_str(t.name()) + (t.chosen ? " t)" : " nil)");
    for (const auto& c : n.chapters) chapters += " (list " + std::to_string(c.at) + " " + lisp_str(eemacs::media::clock(c.at, n.length) + "  " + c.title) + ")";
    m.lisp_menu_title.reset();   // at the pointer
    char b[200];
    std::snprintf(b, sizeof b, " :speed %.4f :words-late %.3f :sound-late %.3f :turned %d :again %s :part %s :film %s)", n.speed, n.words_late, n.sound_late, n.turned, n.again ? "t" : "nil", n.from >= 0 ? n.to >= 0 ? "2" : "1" : "0",
                  n.film() ? "t" : "nil");
    g_engine->post("(eemacs-media-menu " + id_of(pane) + " '" + std::string(which) + " (list :tracks " + tracks + ") :chapters " + chapters + ")" + b + ")");
}
/// "MP4 · H.264 1920 × 1080, 24 fps …": what it is made of, for the properties.
[[nodiscard]] std::string about(const Session& x) {
    const Now& n = *x.state->now;
    std::string out;
    const auto row = [&](std::string_view name, const std::string& v) { if (!v.empty()) out += std::string(name) + "\t" + v + "\n"; };
    std::error_code ec;
    const auto bytes = fs::file_size(x.state->file, ec);
    char b[80];
    const auto bits = [&](double v) { return v <= 0 ? std::string() : (std::snprintf(b, sizeof b, v >= 1e6 ? "%.1f Mbit/s" : "%.0f kbit/s", v >= 1e6 ? v / 1e6 : v / 1e3), std::string(b)); };
    row("Title", n.title), row("Artist", n.artist), row("Album", n.album), row("Date", n.date), row("Genre", n.genre);
    row("Length", eemacs::media::clock(n.length));
    if (!ec) std::snprintf(b, sizeof b, bytes >= 1'000'000'000 ? "%.2f GB" : "%.1f MB", static_cast<double>(bytes) / (bytes >= 1'000'000'000 ? 1e9 : 1e6)), row("Size", b);
    if (n.film()) {
        std::snprintf(b, sizeof b, "%d \u00d7 %d", n.w, n.h), row("Picture", b);
        row("Picture codec", n.film_codec);
        if (n.fps > 0) std::snprintf(b, sizeof b, "%.5g", n.fps), row("Frames a second", b);
        row("Picture data", bits(n.film_bits));
        row("Decoded by", n.decoder.empty() ? "the processor" : "the graphics card (" + n.decoder + ")");
    }
    row("Sound codec", n.sound_codec);
    if (n.rate > 0) row("Sound", std::to_string(n.rate) + " Hz, " + (n.channels == 1 ? "mono" : n.channels == 2 ? "stereo" : std::to_string(n.channels) + " channels"));
    row("Sound data", bits(n.sound_bits));
    row("Comment", n.comment);
    row("File", x.state->file);
    return out;
}

[[nodiscard]] PanelOf panel_of(WindowId pane, Session& x) {
    return {.player = *x.player, .state = *x.state, .chosen = x.chosen, .stops_in = x.stops_in, .id = id_of(pane), .say = [&s = *x.state](std::string w) { return say(s, std::move(w)); },
            .stop_timer = [&x] {
                x.stops_at = x.stops_in > 0 ? Media::clock() + x.stops_in * 60 : -1;
                return x.stops_in > 0 ? Cmd::after(mayag::TaskKey{"media-stop"}, std::chrono::seconds(x.stops_in * 60 + 1), Msg{WebOut{}}) : Cmd::cancel(mayag::TaskKey{"media-stop"});
            }};
}
void show_panel(Session& x, MediaState::Panel p) {
    auto& s = *x.state;
    s.panel = s.panel == p ? MediaState::Panel::none : p;
    s.panel_top = 0;
}
/// The time line is held: the film is at that very moment as soon as it can be, one jump after the other.
void follow(Session& x) {
    auto& s = *x.state;
    const auto n = x.player->now();
    if (s.hold != MediaState::Hold::line || n->asked != n->landed || std::abs(s.held - x.sent) < 0.02) return;
    x.player->go(x.sent = s.held, true);
}

/// Everything the bar, the keys and Lisp ask for goes through here.
[[nodiscard]] Cmd act(Model& m, WindowId pane, Session& x, Do what) {
    auto& s = *x.state;
    Cmd out;
    switch (what) {
        case Do::media_play: x.player->toggle(); break;
        case Do::media_before: if (s.before.empty()) out = say(s, "This is the first in its folder"); else open_file(pane, s.before, s.now->playing()); break;
        case Do::media_after: if (s.after.empty()) out = say(s, "This is the last in its folder"); else open_file(pane, s.after, s.now->playing()); break;
        case Do::media_mute: x.player->mute(!s.now->muted), out = say(s, s.now->muted ? "Sound on" : "Sound off"); break;
        case Do::media_left: s.left = !s.left; break;
        case Do::media_chapters: {
            show_panel(x, MediaState::Panel::play);
            const auto rows = panel_rows(panel_of(pane, x));   // (the chapter it is in, in sight)
            const auto it = std::ranges::find_if(rows, [](const PanelRow& r) { return r.shown.kind == MediaState::Row::Kind::choice && r.shown.on; });
            if (it != rows.end()) s.panel_top = std::max(0, static_cast<int>(it - rows.begin()) - 3);
            break;
        }
        case Do::media_words: show_panel(x, MediaState::Panel::words); break;
        case Do::media_speed: show_panel(x, MediaState::Panel::play); break;
        case Do::media_more: menu(m, pane, x, "more"); break;
        case Do::media_whole: return whole_screen(m, pane, !s.whole);
        case Do::media_outside: g_engine->post("(eemacs-media-outside " + id_of(pane) + ")"); break;
        default: break;
    }
    s.now = x.player->now();
    return out;
}

} // namespace

void media_open(Model& m, Window& w, const eemacs::core::BufferView& b) {
    auto it = std::ranges::find_if(g_sessions, [&](const auto& x) { return x->buffer == b.id; });
    if (it == g_sessions.end()) {
        it = g_sessions.insert(it, std::make_unique<Session>());
        (*it)->buffer = b.id;
    }
    Session& x = **it;
    w.media = x.state;
    x.state->whole = m.whole == w.id;   // (the next film has the screen the last one had)
    std::error_code ec;
    const auto written = fs::last_write_time(b.file, ec);
    if (x.player && x.state->file == b.file && (ec || written == x.written)) return;
    x.written = written;
    x.state->file = b.file, x.state->name = b.name;
    x.state->before = eemacs::media::beside(b.file, -1), x.state->after = eemacs::media::beside(b.file, 1);
    begin(x, std::exchange(g_play_next, "") == b.file);
}

void media_decorate(const Model& m, Window& w) {
    if (!w.media) return;
    Session* x = session(w.media);
    if (x == nullptr || !x->player) return;
    auto& s = *x->state;
    const Vec2 pane = pane_of(m, w);
    x->in_view = m.in_sight;
    x->room = {std::max(x->room.x, pane.x), std::max(x->room.y, pane.y)};
    const float dpi = mayag::ctx().dpi_scale;
    const Vec2 fits = Media::fit(*s.now, pane, s.fill);
    const bool words = s.now->film() && s.now->chosen(Track::Kind::words) != nullptr;
    if (fits.x > 0 && m.in_sight) {
        // never more than the film has: the graphics card makes it larger for nothing. (Unless there are
        // subtitles: their letters are drawn with it, and are to be as sharp as the screen)
        const float k = std::min({dpi, words ? dpi : static_cast<float>(s.now->w) / fits.x, 3840 / fits.x, 2400 / fits.y});
        x->player->size(std::max(1, static_cast<int>(std::lround(fits.x * k))), std::max(1, static_cast<int>(std::lround(fits.y * k))));
    }
    const bool shown = Media::bar_shown(s, pane, Media::clock());
    if (words) {   // above the bar while it is there
        const auto it = x->chosen.find("sub-pos");
        const float over = (pane.y + fits.y) / 2 - Media::bar(pane, s.whole).origin.y + 4;
        const double at = std::max(0.0, (it == x->chosen.end() ? 100.0 : std::strtod(it->second.c_str(), nullptr)) - (shown && over > 0 ? std::min(60.0f, over / fits.y * 100) : 0.0f));
        if (std::abs(at - x->words_at) > 0.3) x->player->set("sub-pos", std::to_string(x->words_at = at));
    }
    if (s.panel != MediaState::Panel::none) {
        s.rows.clear();
        for (auto& r : panel_rows(panel_of(w.id, *x))) s.rows.push_back(std::move(r.shown));
        s.panel_top = std::clamp(s.panel_top, 0, std::max(0, static_cast<int>(s.rows.size()) - MediaPanel::fits(s, pane)));
    }
    // the frame under the pointer: at once one near it that is quick to show, and then the very one
    if (!s.now->film() || !s.now->seekable || !shown || w.id != m.selected) return;
    if (s.over && !x->peek) x->peek = std::make_unique<Player>(s.file, Player::Options{.small = true, .keep = ""}, [] { web::wake(); });   // (ready before the pointer is on the line)
    const float large = Media::larger(s.whole, pane), k = std::min(240.0f * large / static_cast<float>(s.now->w), 150.0f * large / static_cast<float>(s.now->h));
    s.peek_size = {std::round(static_cast<float>(s.now->w) * k), std::round(static_cast<float>(s.now->h) * k)};
    const auto under = Media::moment(s, pane);
    if (!under || !x->peek) return;
    const auto n = x->peek->now();
    if (n->is != Now::Is::open || n->length <= 0) return;
    x->peek->size(std::max(1, static_cast<int>(std::lround(s.peek_size.x * dpi))), std::max(1, static_cast<int>(std::lround(s.peek_size.y * dpi))));
    if (n->asked != n->landed) return;
    if (std::abs(*under - x->peeked) > 1e-6) x->peek->go(x->peeked = *under, false), x->peeked_well = false;
    else if (!std::exchange(x->peeked_well, true)) x->peek->go(*under, true);
}

Cmd media_settle(Model& m) {
    if (g_sessions.empty()) return {};
    std::vector<Cmd> cmds;
    const auto texture = [&](std::uint32_t& handle, eemacs::media::Frame f) {
        if (handle == 0) handle = m.next_picture++;
        cmds.push_back(mayag::upload(handle, mayag::ImageData{.rgba = std::move(f.rgba), .width = f.w, .height = f.h}));
    };
    for (auto& x : g_sessions) {
        auto& s = *x->state;
        const bool alive = !m.snapshot || std::ranges::any_of(m.snapshot->all_buffers, [&](const auto& b) { return b.file == x->state->file; });
        if (!alive) {   // its buffer was closed
            for (const auto h : {s.picture, s.peek}) if (h != 0) m.pictures_done.push_back(h);
            x->player.reset(), x->peek.reset();
            continue;
        }
        if (!x->player) continue;
        s.now = x->player->now();
        bool shown = false;
        std::optional<WindowId> pane;
        for_each_window(m.tree, [&](const Window& w) { if (w.media == x->state) shown = true, pane = w.id; });
        shown = shown && m.in_sight;
        // out of sight it plays on, and draws nothing
        if (!shown && std::exchange(x->in_view, false)) x->player->size(0, 0);
        if (s.click_due >= 0 && Media::clock() >= s.click_due) s.click_due = -1, x->player->toggle(), s.now = x->player->now();   // (it was one click)
        if (auto f = x->player->frame()) texture(s.picture, std::move(*f));
        if (x->peek)
            if (auto f = x->peek->frame(); f && x->peek->now()->landed > 0) texture(s.peek, std::move(*f)), s.peek_ready = true;
        if (std::exchange(x->wanted, s.now->wanted) != s.now->wanted && pane) open_file(*pane, s.now->wants > 0 ? s.after : s.before, s.now->playing());   // (the keyboard's own Next)
        follow(*x);
        if (x->stops_at >= 0 && Media::clock() >= x->stops_at) x->stops_at = -1, x->stops_in = 0, x->player->pause(true), cmds.push_back(say(s, "Stopped, as you asked"));
        // how loud it was is how loud the next one starts
        if (s.hold == MediaState::Hold::none && s.now->is == Now::Is::open && s.now->volume != x->loud) {
            if (std::exchange(x->loud, s.now->volume) >= 0) eemacs::media::keep_choice("volume", s.now->volume == 100 ? "" : std::to_string(s.now->volume));
        }
        // a song's time line is its loudness (an hour's book has none: too long to hear through)
        if (shown && !x->ear && s.now->is == Now::Is::open && !s.now->film() && s.now->length > 1 && s.now->length < 3600)
            x->ear = std::make_unique<Player>(s.file, Player::Options{.wave = true, .keep = ""}, [] { web::wake(); });
        if (x->ear && s.wave.empty()) s.wave = x->ear->now()->wave;
        // a song is over: the next one in its folder (unless it was to stop here)
        if (!s.now->ended) x->told_end = false;
        else if (!std::exchange(x->told_end, true) && !s.now->film() && !s.now->again && std::exchange(x->stops_in, std::max(0, x->stops_in)) >= 0 && eemacs::media::is_song(s.after) && pane) open_file(*pane, s.after, true);
    }
    std::erase_if(g_sessions, [](const auto& x) { return !x->player; });
    if (m.whole && session(m, *m.whole) == nullptr) cmds.push_back(whole_screen(m, WindowId{}, false));
    return Cmd::batch(std::move(cmds));
}

bool media_press(Model& m, const Target& t, Vec2 local, mayag::MouseButton button) {
    const auto* part = std::get_if<target::MediaPart>(&t);
    const auto* ta = std::get_if<target::TextArea>(&t);
    if (const auto* set = std::get_if<target::MediaSet>(&t)) return session(m, set->window) != nullptr;   // (a click)
    const WindowId pane = part ? part->window : ta ? ta->window : WindowId{};
    Session* x = part || ta ? session(m, pane) : nullptr;
    if (x == nullptr) return false;
    if (pane != m.selected) g_engine->post("(eemacs-focus-pane " + id_of(pane) + ")");
    if (part == nullptr) {
        if (button == mayag::MouseButton::right) menu(m, pane, *x, "more");
        x->state->pressed = x->state->over;
        return true;
    }
    if (button != mayag::MouseButton::left) return true;
    auto& s = *x->state;
    const Window* w = find_window(m.tree, pane);
    if (part->part == 0 || part->part == 2) {
        const auto rect = Media::line(pane_of(m, *w), s.whole);
        if (part->part == 0) s.over = Vec2{rect.origin.x + local.x, rect.origin.y + local.y};   // (exactly where the button went down)
        const auto at = Media::moment(s, pane_of(m, *w));
        if (!at) return true;
        s.hold = MediaState::Hold::line;
        s.held = s.was = *at;
        x->sent = -1;
        follow(*x);
        if (x->sent < 0) x->player->go(x->sent = s.held, true);
    } else if (part->part == 1) {
        s.hold = MediaState::Hold::loud;
        s.was = std::clamp(local.x / (Media::kLoudW * Media::larger(s.whole, m.size)), 0.0f, 1.0f) * 100;
        x->player->volume(s.was);
    }
    s.now = x->player->now();
    return true;
}

bool media_drag(Model& m, const mayag::Dragged& g) {
    for (auto& x : g_sessions) {
        auto& s = *x->state;
        if (s.hold == MediaState::Hold::none || !x->player) continue;
        if (s.hold == MediaState::Hold::loud) x->player->volume(std::clamp(s.was + g.travel.x() / (Media::kLoudW * Media::larger(s.whole, m.size)) * 100, 0.0, 100.0));
        else {
            const double to = std::clamp(s.was + g.travel.x() / Media::line(s.whole ? m.size : x->room, s.whole).size.x * s.now->length, 0.0, s.now->length);
            s.held = to;
            follow(*x);
        }
        s.now = x->player->now();
        return true;
    }
    return false;
}
bool media_release(Model&) {
    for (auto& x : g_sessions) {
        auto& s = *x->state;
        const auto held = std::exchange(s.hold, MediaState::Hold::none);
        if (held == MediaState::Hold::none || !x->player) continue;
        if (held == MediaState::Hold::line && std::abs(s.held - x->sent) > 0.001) x->player->go(s.held, true);
        s.now = x->player->now();
        return true;
    }
    return false;
}

std::optional<Cmd> media_click(Model& m, const Target& t, int count, mayag::MouseButton button) {
    if (const auto* pa = std::get_if<target::PaneAct>(&t); pa && pa->what >= Do::media_play && pa->what <= Do::media_outside) {
        Session* x = session(m, pa->window);
        return x != nullptr && x->player ? act(m, pa->window, *x, pa->what) : Cmd{};
    }
    if (const auto* set = std::get_if<target::MediaSet>(&t)) {
        Session* x = session(m, set->window);
        if (x == nullptr || !x->player) return Cmd{};
        if (set->row >= MediaPanel::kTabs) return x->state->panel = static_cast<MediaState::Panel>(set->row - MediaPanel::kTabs + 1), x->state->panel_top = 0, Cmd{};
        auto rows = panel_rows(panel_of(set->window, *x));
        if (set->row >= rows.size() || !rows[set->row].shown.can) return Cmd{};
        Cmd done = rows[set->row].does(set->op);
        x->state->now = x->player->now();
        return done;
    }
    if (const auto* part = std::get_if<target::MediaPart>(&t)) return session(m, part->window) ? std::optional(Cmd{}) : std::nullopt;
    const auto* ta = std::get_if<target::TextArea>(&t);
    Session* x = ta ? session(m, ta->window) : nullptr;
    if (x == nullptr || !x->player) return std::nullopt;
    if (button == mayag::MouseButton::left && std::exchange(x->state->panel, MediaState::Panel::none) != MediaState::Panel::none) return Cmd{};   // (a click beside the panel puts it away)
    if (button != mayag::MouseButton::left || !x->state->now->film()) return Cmd{};
    // (a drag is no click)
    if (const auto from = std::exchange(x->state->pressed, std::nullopt), to = x->state->over; from && to && std::hypot(from->x - to->x, from->y - to->y) > 8) return Cmd{};
    // one click pauses, once it is sure there comes no second: two are the whole screen, and the film goes on
    auto& due = x->state->click_due;
    if (count == 2) {
        if (std::exchange(due, -1) < 0) x->player->toggle();   // (a slow second one: the first is undone)
        x->state->now = x->player->now();
        return whole_screen(m, ta->window, !x->state->whole);
    }
    due = Media::clock() + kSecondClick;
    return Cmd::after(mayag::TaskKey{"media-click"}, std::chrono::milliseconds(static_cast<int>(kSecondClick * 1000) + 5), Msg{WebOut{}});
}

std::optional<Cmd> media_wheel(Model& m, WindowId pane, Vec2 delta) {
    Session* x = session(m, pane);
    if (x == nullptr || !x->player) return std::nullopt;
    x->state->moved = Media::clock();
    if (const Window* w = find_window(m.tree, pane); w && x->state->panel != MediaState::Panel::none && x->state->over && MediaPanel::place(*x->state, pane_of(m, *w)).contains(*x->state->over)) {
        m.list_wheel += -delta.y / 30.0f;
        const int by = static_cast<int>(m.list_wheel);
        m.list_wheel -= static_cast<float>(by);
        x->state->panel_top = std::max(0, x->state->panel_top + by);
        return Cmd{};
    }
    if (std::exchange(m.side_wheel, false) || std::abs(delta.x) > std::abs(delta.y)) return skip(*x, (delta.x + delta.y > 0 ? 1 : -1) * 5);
    return louder(*x, delta.y > 0 ? -5 : 5);
}

std::optional<Cmd> media_key(Model& m, const mayag::KeyEvent& k) {
    Session* x = session(m, m.selected);
    if (x == nullptr || !x->player || (m.snapshot && (m.snapshot->minibuffer || m.snapshot->lisp_menu || m.snapshot->find)) || m.open_menu) return std::nullopt;
    if (k.mods.alt || k.mods.super) return std::nullopt;
    using K = mayag::Key;
    auto& s = *x->state;
    const auto done = [&](Cmd c) { s.now = x->player->now(); return std::optional<Cmd>(std::move(c)); };
    const double by = k.mods.ctrl ? 60 : k.mods.shift ? 1 : 5;
    switch (k.key) {
        case K::left:  return done(skip(*x, -by));
        case K::right: return done(skip(*x, by));
        default: break;
    }
    if (k.mods.ctrl) return std::nullopt;
    switch (k.key) {
        case K::up:   return done(louder(*x, 5));
        case K::down: return done(louder(*x, -5));
        case K::home: return x->player->go(0, true), done(say(s, "0:00"));
        case K::end:  return x->player->go(s.now->length, true), done({});
        case K::page_up: case K::page_down:
            if (s.now->chapters.empty()) return done(skip(*x, k.key == K::page_up ? -600 : 600));
            x->player->chapter(k.key == K::page_up ? -1 : 1);
            return done({});
        case K::escape:
            if (std::exchange(s.panel, MediaState::Panel::none) != MediaState::Panel::none) return done({});
            if (!s.whole) return std::nullopt;
            return whole_screen(m, m.selected, false);
        case K::enter: return act(m, m.selected, *x, Do::media_play);
        default: return std::nullopt;
    }
}

std::optional<Cmd> media_text(Model& m, std::string_view text) {
    Session* x = session(m, m.selected);
    if (x == nullptr || !x->player || text.size() != 1 || (m.snapshot && (m.snapshot->minibuffer || m.snapshot->find || m.snapshot->lisp_menu))) return std::nullopt;
    auto& s = *x->state;
    const auto n = x->player->now();
    const auto done = [&](Cmd c) { s.now = x->player->now(); return std::optional<Cmd>(std::move(c)); };
    const char c = text[0];
    if (c >= '0' && c <= '9') return x->player->go(n->length * (c - '0') / 10, true), done(say(s, eemacs::media::clock(n->length * (c - '0') / 10, n->length)));
    switch (c) {
        case ' ': case 'k': case 'K': return act(m, m.selected, *x, Do::media_play);
        case 'j': case 'J': return done(skip(*x, -10));
        case 'l': case 'L': return done(skip(*x, 10));
        case ',': case '.': return x->player->step(c == '.' ? 1 : -1), done({});
        case '[': case '<': return done(faster(*x, -1));
        case ']': case '>': return done(faster(*x, 1));
        case '=': case '+': return done(louder(*x, 5));
        case '-': return done(louder(*x, -5));
        case 'm': case 'M': return act(m, m.selected, *x, Do::media_mute);
        case 'f': case 'F': return act(m, m.selected, *x, Do::media_whole);
        case 'p': case 'P': return act(m, m.selected, *x, Do::media_before);
        case 'n': case 'N': return act(m, m.selected, *x, Do::media_after);
        case 't': case 'T': return act(m, m.selected, *x, Do::media_left);
        case 'c': case 'C': return done(next_track(*x, Track::Kind::words));
        case 'a': case 'A': return done(next_track(*x, Track::Kind::sound));
        case 'v': case 'V': return act(m, m.selected, *x, n->film() ? Do::media_words : Do::media_speed);
        case 'w': case 'W': s.fill = !s.fill; return done(say(s, s.fill ? "Fills the pane" : "All of the picture"));
        case 'h': case 'H':   // what did they say?
            if (n->chosen(Track::Kind::words) != nullptr) x->player->tell({"sub-seek", "0"});
            else return done(skip(*x, -3));
            return done({});
        case 'z': case 'x': x->player->set("sub-delay", std::to_string(n->words_late + (c == 'x' ? 0.1 : -0.1))); return done(say(s, "Subtitles " + signed_seconds(n->words_late + (c == 'x' ? 0.1 : -0.1))));
        case 'r': case 'R': x->player->again(!n->again); return done(say(s, n->again ? "Plays once" : "Plays over and over"));
        case 'b': case 'B': return done(media_asked(m, id_of(m.selected), "part", ""));
        case 's': case 'S': return done(media_asked(m, id_of(m.selected), "picture", ""));
        case 'i': case 'I': return done(media_asked(m, id_of(m.selected), "about", ""));
        case 'g': case 'G': g_engine->post("(eemacs-media-go " + id_of(m.selected) + ")"); return done({});
        case '?': g_engine->post("(eemacs-media-keys)"); return done({});
        default: return std::nullopt;
    }
}

std::optional<Cmd> media_drop(Model& m, WindowId pane, const std::vector<std::string>& files) {
    Session* x = session(m, pane);
    if (x == nullptr || !x->player || !x->state->now->film()) return std::nullopt;
    std::string last;
    for (const auto& f : files)
        if (eemacs::media::is_words(f)) x->player->add_words(last = f);
    if (last.empty()) return std::nullopt;
    return say(*x->state, "Subtitles from " + fs::path(last).filename().string());
}

Cmd media_resized(Model& m) {
    if (!m.whole) return {};
    // smaller again, and not by us: the desktop's own key ended it
    if (m.size.x < m.whole_size.x || m.size.y < m.whole_size.y) return whole_screen(m, WindowId{}, false);
    m.whole_size = m.size;
    return {};
}

void media_moved(Model& m, Vec2 at) {
    for_each_window(m.tree, [&](Window& w) {
        if (!w.media) return;
        const auto it = m.text_rects.find(std::to_underlying(w.id));
        if (m.whole && *m.whole != w.id) return;
        mayag::Rect r{{}, m.size};
        if (!m.whole) {
            if (it == m.text_rects.end() || !it->second.ready()) return;
            r = {it->second.position.target(), it->second.extent.target()};
        }
        auto& s = *w.media;
        if (!r.contains(at)) { s.over.reset(); return; }
        const Vec2 local{at.x - r.origin.x, at.y - r.origin.y};
        if (!s.over || s.over->x != local.x || s.over->y != local.y) s.moved = Media::clock();
        s.over = local;
    });
}

Cmd media_asked(Model& m, const std::string& pane, std::string_view what, const std::string& with) {
    const WindowId id{static_cast<std::underlying_type_t<WindowId>>(std::strtoul(pane.c_str(), nullptr, 10))};
    Session* x = session(m, id);
    if (x == nullptr || !x->player) return {};
    auto& s = *x->state;
    const auto n = x->player->now();
    const double v = std::strtod(with.c_str(), nullptr);
    Cmd out;
    if (what == "toggle") out = act(m, id, *x, Do::media_play);
    else if (what == "whole") return act(m, id, *x, Do::media_whole);
    else if (what == "speed") x->player->speed(v), out = say(s, "Speed " + with + "\u00d7");
    else if (what == "film" || what == "sound" || what == "words") x->player->choose(what == "film" ? Track::Kind::film : what == "sound" ? Track::Kind::sound : Track::Kind::words, static_cast<int>(v));
    else if (what == "go") x->player->go(v, true);
    else if (what == "words-late") x->player->set("sub-delay", with), out = say(s, "Subtitles " + signed_seconds(v));
    else if (what == "sound-late") x->player->set("audio-delay", with), out = say(s, "Sound " + signed_seconds(v));
    else if (what == "add-words") x->player->add_words(with), eemacs::media::keep_choice("sid", ""), out = say(s, "Subtitles from " + fs::path(with).filename().string());
    else if (what == "panel") show_panel(*x, with == "words" ? MediaState::Panel::words : with == "sound" ? MediaState::Panel::sound : with == "film" ? MediaState::Panel::film : MediaState::Panel::play);
    else if (what == "turn") x->player->turn(static_cast<int>(v));
    else if (what == "set") {   // NAME=VALUE, a property of the player's own
        if (const auto e = with.find('='); e != std::string::npos) x->player->set(with.substr(0, e), with.substr(e + 1));
    } else if (what == "again") x->player->again(!n->again), out = say(s, n->again ? "Plays once" : "Plays over and over");
    else if (what == "part") {   // from here, to here, and no more
        if (n->from < 0) x->player->set("ab-loop-a", std::to_string(n->at)), out = say(s, "Over and over from " + eemacs::media::clock(n->at, n->length));
        else if (n->to < 0) x->player->set("ab-loop-b", std::to_string(n->at)), out = say(s, "Over and over to " + eemacs::media::clock(n->at, n->length));
        else x->player->set("ab-loop-a", "no"), x->player->set("ab-loop-b", "no"), out = say(s, "The whole of it");
    } else if (what == "picture") {
        if (!n->film()) return say(s, "There is no picture to save");
        const fs::path file(s.file);
        std::string at = eemacs::media::clock(n->at, n->length);
        std::ranges::replace(at, ':', '.');
        fs::path to = file.parent_path() / (file.stem().string() + " " + at + ".png");
        std::error_code ec;
        for (int i = 2; fs::exists(to, ec) && i < 1000; ++i) to = file.parent_path() / (file.stem().string() + " " + at + " (" + std::to_string(i) + ").png");
        x->player->picture(to.string());
        out = say(s, "Saved " + to.filename().string());
    } else if (what == "about") g_engine->post("(eemacs-media-about " + lisp_str(s.name) + " " + lisp_str(about(*x)) + ")");
    s.now = x->player->now();
    return out;
}

} // namespace eemacs::app
