// live — films and songs in the terminal: their players, their keys, what Lisp asks of them.

#include "live/live.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/mouse.hpp>
#include <eemacs/media/player.hpp>

namespace live {

namespace {

namespace fs = std::filesystem;
using eemacs::core::mouse::lisp_str;
using eemacs::media::Player;
using eemacs::media::Track;

struct Kept { std::uint64_t buffer = 0; std::shared_ptr<MediaState> state; unsigned wanted = 0; };   // wanted: the last Now::wanted that was done
std::vector<Kept>     g_players;
std::function<void()> g_ring;
std::string           g_play_next;
int                   g_asked = 0;   // the last of Lisp's requests that was answered

void act(const Window& w, char32_t c) {
    auto& s = *w.media;
    Player& p = *s.player;
    const auto n = p.now();
    const auto go = [&](double by) { p.skip(by); };
    const auto louder = [&](double by) { p.volume(std::round((n->volume + by) / 5) * 5); };
    s.said.clear();
    const auto track = [&](Track::Kind k) {
        std::vector<const Track*> all;
        for (const auto& t : n->tracks) if (t.kind == k) all.push_back(&t);
        if (all.empty()) { s.said = k == Track::Kind::words ? "There are no subtitles" : "There is no other sound"; return; }
        const auto it = std::ranges::find_if(all, &Track::chosen);
        const Track* to = it == all.end() ? all.front() : it + 1 != all.end() ? *(it + 1) : k == Track::Kind::words ? nullptr : all.front();
        p.choose(k, to != nullptr ? to->id : 0);
        s.said = to != nullptr ? to->name() : "No subtitles";
    };
    const std::string id = std::to_string(std::to_underlying(w.id));
    if (c >= U'0' && c <= U'9') { p.go(n->length * static_cast<double>(c - U'0') / 10, true); return; }
    switch (c) {
        case U' ': case U'k': p.toggle(); break;
        case U'j': go(-10); break;
        case U'l': go(10); break;
        case U',': p.step(-1); break;
        case U'.': p.step(1); break;
        case U'[': p.speed(std::max(0.25, n->speed - 0.25)); break;
        case U']': p.speed(std::min(4.0, n->speed + 0.25)); break;
        case U'=': case U'+': louder(5); break;
        case U'-': louder(-5); break;
        case U'm': p.mute(!n->muted); break;
        case U'c': track(Track::Kind::words); break;
        case U'a': track(Track::Kind::sound); break;
        case U'r': p.again(!n->again), s.said = n->again ? "Plays once" : "Plays over and over"; break;
        case U'g': g_engine->post("(eemacs-media-go " + id + ")"); break;
        case U'?': g_engine->post("(eemacs-media-keys)"); break;
        case U'n': case U'p': {
            const std::string to = eemacs::media::beside(s.file, c == U'n' ? 1 : -1);
            if (to.empty()) { s.said = c == U'n' ? "This is the last in its folder" : "This is the first in its folder"; break; }
            if (n->playing()) g_play_next = to;
            g_engine->post("(eemacs-media-open " + id + " " + lisp_str(to) + ")");
            break;
        }
        default: break;
    }
}

} // namespace

void media_on_ready(std::function<void()> ring) { g_ring = std::move(ring); }

void media_open(Window& w, const eemacs::core::BufferView& b) {
    w.media.reset();
    if (!b.media || b.file.empty()) return;
    auto it = std::ranges::find(g_players, b.id, &Kept::buffer);
    if (it == g_players.end()) it = g_players.insert(it, Kept{.buffer = b.id, .state = std::make_shared<MediaState>()});
    auto& s = *it->state;
    if (!s.player || s.file != b.file) {
        s.file = b.file, s.name = b.name;
        s.shown = nullptr, s.box = {};
        s.player = std::make_unique<Player>(b.file, Player::Options{.chosen = eemacs::media::kept_choices(), .keep = eemacs::media::keep_folder()}, [] { if (g_ring) g_ring(); });
        if (std::exchange(g_play_next, "") == b.file) s.player->pause(false);
    }
    w.media = it->state;
}

void media_settle(Model& m) {
    if (!m.snapshot) return;
    // Lisp's requests, oldest first: "media" PANE WHAT WITH
    const auto& asked = m.snapshot->shell_requests;
    for (auto a = asked.rbegin(); a != asked.rend(); ++a) {
        if (a->first <= g_asked) continue;
        g_asked = a->first;
        std::vector<std::string> f(1);
        for (const char c : a->second) if (c == '\t') f.emplace_back(); else f.back() += c;
        if (f.size() < 4 || f[0] != "media") continue;
        const Window* w = find_window(m.tree, WindowId{static_cast<std::underlying_type_t<WindowId>>(std::strtoul(f[1].c_str(), nullptr, 10))});
        if (!w || !w->media) continue;
        Player& p = *w->media->player;
        const double v = std::strtod(f[3].c_str(), nullptr);
        if (f[2] == "toggle") p.toggle();
        else if (f[2] == "go") p.go(v, true);
        else if (f[2] == "speed") p.speed(v);
        else if (f[2] == "again") p.again(!p.now()->again);
        else if (f[2] == "add-words") p.add_words(f[3]);
        else if (f[2] == "words") p.choose(Track::Kind::words, static_cast<int>(v));
        else if (f[2] == "sound") p.choose(Track::Kind::sound, static_cast<int>(v));
    }
    for (auto& k : g_players) {
        bool shown = false;
        for_each_window(m.tree, [&](const Window& w) {
            if (w.media != k.state) return;
            shown = true;
            const auto n = k.state->player->now();
            if (std::exchange(k.wanted, n->wanted) != n->wanted) act(w, n->wants > 0 ? U'n' : U'p');   // (the keyboard's own Next)
        });
        if (!shown) k.state->player->size(0, 0);   // (it plays on, and draws nothing)
    }
    std::erase_if(g_players, [&](const Kept& k) {
        return std::ranges::none_of(m.snapshot->all_buffers, [&](const auto& b) { return b.file == k.state->file; });
    });
}

void media_end() { g_players.clear(); }

bool media_key(const Window& w, const maya::KeyEvent& k) {
    if (!w.media || k.mods.alt || k.mods.super_) return false;
    Player& p = *w.media->player;
    const auto n = p.now();
    if (const auto* ch = std::get_if<maya::CharKey>(&k.key)) {
        const char32_t c = ch->codepoint >= U'A' && ch->codepoint <= U'Z' ? ch->codepoint + 32 : ch->codepoint;
        if (k.mods.ctrl || !std::u32string_view(U" kjl,.[]=+-mcargn?p0123456789").contains(c)) return false;
        act(w, c);
        return true;
    }
    const auto* sk = std::get_if<maya::SpecialKey>(&k.key);
    if (!sk) return false;
    using S = maya::SpecialKey;
    const double by = k.mods.ctrl ? 60 : k.mods.shift ? 1 : 5;
    switch (*sk) {
        case S::Left:     p.skip(-by); return true;
        case S::Right:    p.skip(by); return true;
        case S::Up:       act(w, U'='); return true;
        case S::Down:     act(w, U'-'); return true;
        case S::Home:     p.go(0, true); return true;
        case S::End:      p.go(n->length, true); return true;
        case S::PageUp: case S::PageDown:
            if (n->chapters.empty()) p.skip(*sk == S::PageUp ? -600 : 600);
            else p.chapter(*sk == S::PageUp ? -1 : 1);
            return true;
        case S::Enter:    p.toggle(); return true;
        default: return false;
    }
}

void media_press(const Window& w, Cell local, bool right) {
    g_engine->post("(eemacs-focus-pane " + std::to_string(std::to_underlying(w.id)) + ")");
    if (right) return;
    auto& s = *w.media;
    const auto n = s.player->now();
    if (local.y == s.height - 2 && s.width > 0) s.player->go(n->length * (local.x + 0.5) / s.width, true);
    else if (n->film() || local.y >= s.height - 2) s.player->toggle();
}

} // namespace live
