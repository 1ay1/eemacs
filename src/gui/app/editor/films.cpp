#include "editor/films.hpp"
#include "editor/images.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

namespace eemacs::app {

namespace {

using std::chrono::steady_clock;

constexpr int kMostSide = 8192;   // of a texture

[[nodiscard]] mayag::TaskKey timer_of(std::uint64_t key) { return {"film " + std::to_string(key)}; }

/// The next frame, on a worker: it has the film until it answers.
[[nodiscard]] Cmd read_next(std::uint64_t key, const std::string& file, int way, Reel reel) {
    return Cmd::task(
        [](mayag::Sink<Msg> out, std::uint64_t k, std::string at, int lies, Reel r) {
            std::error_code ec;
            if (!r.film && std::filesystem::file_size(at, ec) <= kLargestPicture && !ec) {
                std::ifstream in(at, std::ios::binary);
                r.film = pictures::film(std::make_shared<const std::vector<std::uint8_t>>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
            }
            FilmRead said{.key = k, .reel = r, .pixels = std::nullopt};
            if (auto f = r.film ? r.film->next() : std::nullopt; f && f->picture && f->picture->ok()) {
                pictures::Picture upright;
                if (lies != 1) upright = pictures::turned(*f->picture, lies);   // (turned in the viewer)
                const pictures::Picture& p = lies != 1 ? upright : *f->picture;
                mayag::ImageData d;
                if (const int longest = std::max(p.w, p.h); longest > kMostSide) {
                    auto small = pictures::scaled(p, std::max(1, p.w * kMostSide / longest), std::max(1, p.h * kMostSide / longest));
                    d = {std::move(small.rgba), small.w, small.h};
                } else d = {p.rgba, p.w, p.h};
                said.pixels = mayag::Shared<mayag::ImageData>::make(std::move(d));
                said.ms = f->ms;
            }
            out.send(std::move(said));
        },
        key, file, way, std::move(reel));
}

/// The texture the film's picture is drawn from; 0 while there is none.
[[nodiscard]] std::uint32_t texture_of(const DocState& d) {
    const auto it = d.pictures.find("1");
    return it == d.pictures.end() ? 0 : it->second.handle;
}

} // namespace

Cmd films_settle(Model& m) {
    std::vector<Cmd> cmds;
    std::set<std::uint64_t> shown;
    for_each_window(m.tree, [&](Window& w) {
        if (!w.picture || w.vp.doc->film == 0) return;
        DocState& d = *w.vp.doc;
        Model::Moving& f = m.films[d.film];
        d.playing = f.moves ? std::optional(!f.paused && !f.ended) : std::nullopt;
        const std::uint32_t texture = texture_of(d);
        if (!shown.insert(d.film).second || f.still || f.paused || f.ended || !m.in_sight || texture == 0) return;
        if (f.next) {
            const auto now = steady_clock::now();
            if (f.until > now) {
                if (std::exchange(f.waiting, true)) return;
                // (never longer than the frame's own time, whatever the clock did)
                const auto left = std::min(std::chrono::ceil<std::chrono::milliseconds>(f.until - now), std::chrono::milliseconds(f.ms));
                cmds.push_back(Cmd::after(timer_of(d.film), left, Msg{FilmDue{d.film}}));
                return;
            }
            // late by a moment: the next one makes up for it. After a pause it starts afresh
            const std::chrono::milliseconds time(f.next_ms);
            f.until = now - f.until > time ? now + time : f.until + time;
            f.ms = f.next_ms;
            cmds.push_back(mayag::upload(texture, std::move(*f.next)));
            f.next.reset();
        }
        if (!std::exchange(f.reading, true)) cmds.push_back(read_next(d.film, d.file, d.way, std::exchange(f.reel, {})));
    });
    for (auto& [key, f] : m.films) {
        const bool here = shown.contains(key);
        if (f.waiting && (!here || f.paused || !m.in_sight)) {
            f.waiting = false;
            cmds.push_back(Cmd::cancel(timer_of(key)));
        }
        if (!here) f.reel = {}, f.next.reset();   // it starts again when it is back
    }
    return Cmd::batch(std::move(cmds));
}

Cmd film_read(Model& m, FilmRead r) {
    Model::Moving& f = m.films[r.key];
    f.reading = false;
    f.still = !r.reel.film;
    f.moves = !f.still;
    f.ended = f.moves && !r.pixels;
    if (!f.ended) f.reel = std::move(r.reel);   // (played again, it is read from its start)
    f.next = std::move(r.pixels);
    f.next_ms = r.ms;
    return films_settle(m);
}

Cmd film_due(Model& m, const FilmDue& d) {
    if (const auto it = m.films.find(d.key); it != m.films.end() && std::exchange(it->second.waiting, false))
        it->second.until = std::min(it->second.until, steady_clock::now());
    return films_settle(m);
}

bool film_toggle(Model& m, WindowId pane) {
    const Window* w = find_window(m.tree, pane);
    if (!w || !w->picture || !w->vp.doc->playing) return false;
    Model::Moving& f = m.films[w->vp.doc->film];
    f.paused = !f.ended && !f.paused;
    f.ended = false;
    return true;
}

bool film_text(Model& m, std::string_view text) {
    if (text != " " || (m.snapshot && (m.snapshot->minibuffer || m.snapshot->find || m.snapshot->lisp_menu))) return false;
    return film_toggle(m, m.selected);
}

} // namespace eemacs::app
