#include "editor/viewers.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <eemacs/core/mouse.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/picture/picture.hpp>
#include <eemacs/media/player.hpp>
#include <eemacs/pictures/pictures.hpp>

#include "editor/backend.hpp"
#include "editor/commands.hpp"
#include "editor/films.hpp"
#include "editor/images.hpp"

namespace eemacs::app {

using Then = std::function<Cmd(Model&)>;
struct PictureThen {
    std::function<Then()> work;   // on a worker
    Then run;                     // and what it found out, back on the UI thread
};

namespace {

namespace fs = std::filesystem;
using eemacs::core::mouse::lisp_str;
using Key3 = std::tuple<std::uint64_t, int, int>;
using File = std::vector<std::uint8_t>;
using Names = std::shared_ptr<const std::vector<std::string>>;
using Pixels = std::shared_ptr<const mayag::ImageData>;

std::vector<Key3> g_kept;                       // the viewers' textures, the last looked at at the end
struct Going { WindowId pane{}; std::string file; double since = 0; const void* from = nullptr; std::string told; };   // (since that snapshot; what Lisp was told to open)
std::vector<Going> g_going;                     // a pane on its way to a file: the next step is from there
bool g_info = false;                            // the panel is open, whatever picture comes
std::uint8_t g_ground = 0;                      // what is under them
struct Folder { Names names; bool reading = false; };
std::map<std::string, Folder> g_folders;
struct Header { std::optional<PictureHeader> is; bool reading = false, due = false; double at = -100; };
std::map<std::string, Header> g_headers;        // of those looked at and beside them
struct Show { WindowId pane{}; int seconds = 5; bool goes = true; std::string due; };
std::optional<Show> g_show;                     // the slideshow
int g_small = 0;                                // workers making small pictures
struct Seen { std::uint64_t key = 0; Pixels all; bool coming = false; };
Seen g_seen;                                    // the pixels of the one looked at closely
Key3 g_sharp{};                                 // the texture of its enlarged part
std::string g_sharp_of;                         // and which part that is
std::map<std::string, int> g_written_here;      // how often each was saved: its small picture is another then
constexpr int kSmall = 256;
constexpr double kLarge = 50e6;                 // pixels: the one looked at and those read ahead in full, together

[[nodiscard]] std::string id_of(WindowId w) { return std::to_string(std::to_underlying(w)); }

[[nodiscard]] std::int64_t written_of(const std::string& file) {
    std::error_code ec;
    return static_cast<std::int64_t>(fs::last_write_time(file, ec).time_since_epoch().count());
}

[[nodiscard]] File read(const std::string& file, std::size_t most) {
    std::ifstream in(file, std::ios::binary);
    std::error_code ec;
    const auto n = fs::file_size(file, ec);
    if (ec || !in) return {};
    File b(static_cast<std::size_t>(std::min<std::uintmax_t>(n, most)));
    in.read(static_cast<char*>(static_cast<void*>(b.data())), static_cast<std::streamsize>(b.size()));
    b.resize(static_cast<std::size_t>(std::max<std::streamsize>(0, in.gcount())));
    return b;
}

[[nodiscard]] Window* shown_in(Model& m, WindowId pane) {
    Window* w = nullptr;
    for_each_window(m.tree, [&](Window& x) { if (x.id == pane && x.picture) w = &x; });
    return w;
}

/// `work` away from the UI thread; what it returns is run on it, and the viewers settle.
[[nodiscard]] Cmd errand(std::function<Then()> work) {
    return Cmd::task(
        [](mayag::Sink<Msg> out, PictureNews n) {
            Then then = n.then->work();
            out.send(PictureNews{std::make_shared<const PictureThen>(PictureThen{.work = {}, .run = std::move(then)})});
        },
        PictureNews{std::make_shared<const PictureThen>(PictureThen{.work = std::move(work), .run = {}})});
}
[[nodiscard]] Cmd later(const char* name, int ms, Then then = {}) {
    return Cmd::after(mayag::TaskKey{name}, std::chrono::milliseconds(ms), Msg{PictureNews{std::make_shared<const PictureThen>(PictureThen{.work = {}, .run = std::move(then)})}});
}

[[nodiscard]] Cmd say(DocState& d, std::string words) {
    d.said = std::move(words);
    d.said_at = Picture::clock();
    return later("picture-said", static_cast<int>(Picture::kSaid * 1000) + 40);
}
[[nodiscard]] Cmd say_in(Model& m, WindowId pane, std::string words) {
    Window* w = shown_in(m, pane);
    return w ? say(*w->vp.doc, std::move(words)) : Cmd{};
}

[[nodiscard]] std::string folder_of(const std::string& file) { return fs::path(file).parent_path().string(); }

[[nodiscard]] Cmd read_folder(const std::string& folder) {
    if (std::exchange(g_folders[folder].reading, true)) return {};
    return errand([folder] {
        auto names = std::make_shared<const std::vector<std::string>>(eemacs::media::in_order(folder, &pictures::is_picture));
        return Then([folder, names](Model&) {
            if (g_folders.size() > 16) std::erase_if(g_folders, [&](const auto& f) { return f.first != folder && !f.second.reading; });
            auto& f = g_folders[folder];
            f.reading = false;
            if (!f.names || *f.names != *names) f.names = names;
            return Cmd{};
        });
    });
}

/// `names` and where `file` is among them; -1: it isn't.
[[nodiscard]] std::pair<Names, int> among(const std::string& file) {
    const auto it = g_folders.find(folder_of(file));
    if (it == g_folders.end() || !it->second.names) return {};
    const auto at = std::ranges::find(*it->second.names, fs::path(file).filename().string());
    return {it->second.names, at == it->second.names->end() ? -1 : static_cast<int>(at - it->second.names->begin())};
}

/// Lisp hears of the file `g` is on its way to.
void tell(Going& g) {
    if (g.told == g.file) return;
    g.told = g.file;
    g_engine->post("(eemacs-picture-open " + id_of(g.pane) + " " + lisp_str(g.file) + ")");
}
/// What comes next is about the pictures on the screen: Lisp must have them open.
void tell_all() {
    for (Going& g : g_going) tell(g);
}

/// Shown at once; Lisp opens it meanwhile, one at a time: of those gone past while it did, only the last.
[[nodiscard]] Cmd open(Model& m, WindowId pane, const std::string& file) {
    auto it = std::ranges::find(g_going, pane, &Going::pane);
    const bool busy = it != g_going.end() && !it->told.empty();
    if (it == g_going.end()) it = g_going.insert(g_going.end(), Going{.pane = pane, .file = {}, .since = 0, .from = nullptr, .told = {}});
    it->file = file;
    it->since = Picture::clock();
    it->from = m.snapshot.get();
    if (!busy) tell(*it);
    if (m.snapshot) apply_snapshot(m, m.snapshot);
    return busy ? later("picture-tell", 700, [](Model&) { return tell_all(), Cmd{}; }) : Cmd{};   // (the one before may never come)
}

/// The headers that are due, read on a worker.
void read_headers(std::vector<Cmd>& cmds) {
    for (auto& [name, h] : g_headers) {
        if (!h.due || h.reading) continue;
        h.due = false;
        h.reading = true;
        cmds.push_back(errand([file = name] {
            std::error_code ec;
            PictureHeader now{.written = written_of(file), .bytes = fs::file_size(file, ec)};
            if (ec) now.bytes = 0;
            const auto spec = picture_spec(file, now.written, 1);
            now.size = measure_image(spec);
            now.format = picture_format(spec);
            return Then([file, now](Model& m) {
                Header& at = g_headers[file];
                const bool changed = at.is != now;
                at = {.is = now, .reading = false, .due = at.due, .at = Picture::clock()};
                bool shown = false;
                for_each_window(m.tree, [&](Window& w) { shown |= w.picture && w.vp.doc->file == file; });
                if (changed && shown && m.snapshot) apply_snapshot(m, m.snapshot);
                return Cmd{};
            });
        }));
    }
}

[[nodiscard]] Cmd go(Model& m, Window& w, int by, bool end = false, bool round = false) {
    DocState& d = *w.vp.doc;
    if (d.away) return {};
    const auto it = std::ranges::find(g_going, w.id, &Going::pane);
    const auto [names, at] = among(it == g_going.end() ? d.file : it->file);
    if (!names || names->empty()) return say(d, "Still reading its folder");
    const int n = static_cast<int>(names->size());
    int to = end ? (by < 0 ? 0 : n - 1) : at + by;
    if (round) to = (to + n) % n;
    if (to < 0 || to >= n || to == at) return say(d, by < 0 ? "This is the first in its folder" : "This is the last in its folder");
    return open(m, w.id, (fs::path(folder_of(d.file)) / (*names)[static_cast<std::size_t>(to)]).string());
}

[[nodiscard]] Cmd turn(Model& m, Window& w, int by, std::string words) {
    DocState& d = *w.vp.doc;
    d.follow(d);
    d.pictures.clear();
    d.sharp.reset();
    d.zoom = 0;
    d.way = pictures::turned_on(d.way, by);
    Cmd said = say(d, std::move(words));
    if (m.snapshot) apply_snapshot(m, m.snapshot);   // (it asks for the turned one)
    return said;
}

[[nodiscard]] std::string megabytes(std::uint64_t n) {
    const double kb = static_cast<double>(n) / 1024;   // (as the bottom bar says it, view.cpp)
    return kb < 1 ? std::format("{} bytes", n) : kb < 1024 ? std::format("{:.0f} KB", kb) : std::format("{:.1f} MB", kb / 1024);
}

[[nodiscard]] Cmd describe(const DocState& d) {
    return errand([file = d.file, key = d.key, size = d.natural, format = d.format, bytes = d.bytes] {
        auto out = std::make_shared<std::vector<std::pair<std::string, std::string>>>();
        out->emplace_back("Name", fs::path(file).filename().string());
        out->emplace_back("Size", std::to_string(std::lround(size.x)) + " × " + std::to_string(std::lround(size.y)) + ", " + megabytes(bytes));
        if (!format.empty()) out->emplace_back("Format", format);
        // (a HEIC's or an AVIF's notes are at its end)
        File b = read(file, 1 << 20);
        if (b.size() == 1 << 20 && (format == "HEIC" || format == "AVIF" || pictures::says_later(b))) b = read(file, 16 << 20);
        for (auto& [what, is] : pictures::details(b)) out->emplace_back(std::string(what), std::move(is));
        return Then([key, out](Model& m) {
            for_each_window(m.tree, [&](Window& w) { if (w.picture && w.vp.doc->key == key) w.vp.doc->about = out; });
            return Cmd{};
        });
    });
}

/// `b` in the place of `file`, all of it or nothing.
[[nodiscard]] bool put(const std::string& file, const File& b) {
    std::error_code ec;
    const std::string to = fs::canonical(file, ec).string();   // (a link stays one)
    struct stat was{};
    if (ec || ::stat(to.c_str(), &was) != 0) return false;
    std::string part = to + ".XXXXXX";
    const int fd = ::mkstemp(part.data());
    if (fd < 0) return false;
    std::size_t at = 0;
    while (at < b.size()) {
        const auto n = ::write(fd, b.data() + at, b.size() - at);
        if (n <= 0) break;
        at += static_cast<std::size_t>(n);
    }
    bool ok = at == b.size() && ::fchmod(fd, was.st_mode & 07777) == 0 && ::fsync(fd) == 0;
    ok = ::close(fd) == 0 && ok;
    ok = ok && ::rename(part.c_str(), to.c_str()) == 0;
    if (!ok) ::unlink(part.c_str());
    return ok;
}

/// `file` as it is shown: decoded whole and turned.
[[nodiscard]] pictures::Picture whole_of(const std::string& file, int way) { return pictures::turned(pictures::decode(read(file, std::size_t{1} << 30)), way); }

/// The turned picture kept: only what a JPEG says of its way up changes, never its pixels.
[[nodiscard]] Cmd save(DocState& d, WindowId pane) {
    if (d.way == 1) return say(d, "It isn't turned");
    if (d.away) return say(d, "It can only be saved on its own machine");
    return errand([file = d.file, way = d.way, pane] {
        const File b = read(file, std::size_t{1} << 30);
        const File out = pictures::jpeg_turned(b, pictures::turned_on(pictures::way_up(b), way));
        const char* words = out.empty() ? (pictures::format(b) == pictures::Format::jpeg ? "It has no room to say so: save it as a PNG" : "Only a JPEG can be saved in place") : put(file, out) ? "Saved" : "It couldn't be saved";
        return Then([file, pane, words](Model& m) {
            if (std::string_view(words) == "Saved") {
                ++g_written_here[file];
                g_headers[file].due = true;
                g_engine->post("(eemacs-picture-saved " + lisp_str(file) + ")");
            }
            return say_in(m, pane, words);
        });
    });
}

/// It, as it is turned, as a PNG at `to`: a new file, or one Lisp asked about.
[[nodiscard]] Cmd save_as(DocState& d, WindowId pane, const std::string& to) {
    Cmd said = say(d, "Saving…");
    return Cmd::batch(std::move(said), errand([file = d.file, way = d.way, pane, to] {
        const pictures::Picture p = whole_of(file, way);
        const File out = p.ok() ? pictures::png_of(p) : File{};
        bool ok = !out.empty();
        if (ok) {
            const std::string part = to + ".part";
            std::ofstream f(part, std::ios::binary);
            f.write(static_cast<const char*>(static_cast<const void*>(out.data())), static_cast<std::streamsize>(out.size()));
            f.close();
            std::error_code ec;
            if (ok = f.good(); ok) fs::rename(part, to, ec), ok = !ec;
            if (!ok) fs::remove(part, ec);
        }
        return Then([pane, ok, to](Model& m) {
            if (ok) g_folders.erase(folder_of(to)), g_engine->post("(cl-incf eemacs--files-changed)");
            for_each_window(m.tree, [&](Window& w) { if (w.picture) w.vp.doc->looked = false; });
            return say_in(m, pane, ok ? "Saved as " + fs::path(to).filename().string() : "It couldn't be saved");
        });
    }));
}

[[nodiscard]] Cmd copy(DocState& d, WindowId pane) {
    Cmd said = say(d, "Copying…");
    return Cmd::batch(std::move(said), errand([file = d.file, way = d.way, pane] {
        const pictures::Picture p = whole_of(file, way);
        auto png = std::make_shared<const File>(p.ok() ? pictures::png_of(p) : File{});
        return Then([pane, png](Model& m) {
            if (png->empty()) return say_in(m, pane, "It couldn't be copied");
            Cmd said = say_in(m, pane, "Copied");
            return Cmd::batch(std::move(said), Cmd(mayag::WriteClipboardData{{{"image/png", std::string(png->begin(), png->end())}}}));
        });
    }));
}

// ── the whole screen, one after another ──

[[nodiscard]] Cmd whole_screen(Model& m, WindowId pane, bool on) {
    const bool was = m.picture_whole.has_value();
    m.picture_whole.reset();
    for_each_window(m.tree, [&](Window& w) {
        if (!w.picture) return;
        w.vp.doc->whole = on && w.id == pane;
        if (w.id == pane && on) m.picture_whole = pane, m.picture_whole_size = m.size, w.vp.doc->moved = Picture::clock(), w.vp.doc->zoom = 0;
    });
    if (!m.picture_whole) g_show.reset();
    if (was == m.picture_whole.has_value()) return {};
    return Cmd::batch(Cmd(mayag::SetFullscreen{m.picture_whole.has_value()}), later("picture-still", static_cast<int>(Picture::kStill * 1000) + 40));
}

[[nodiscard]] Cmd slides(Model& m, Window& w, int seconds) {
    if (g_show) {
        g_show.reset();
        return say(*w.vp.doc, "The slideshow is over");
    }
    g_show = Show{.pane = w.id, .seconds = std::clamp(seconds, 1, 3600), .goes = true, .due = {}};
    Cmd said = say(*w.vp.doc, "A new one every " + std::to_string(g_show->seconds) + " s: Space pauses");
    return Cmd::batch(std::move(said), m.picture_whole == w.id ? Cmd{} : whole_screen(m, w.id, true));
}

/// Its time begins once it is on the screen.
[[nodiscard]] Cmd slide_settle(Window& w, bool here) {
    DocState& d = *w.vp.doc;
    d.slides = g_show && g_show->pane == w.id ? std::optional(g_show->goes) : std::nullopt;
    if (!d.slides || !*d.slides || !here || g_show->due == d.file) return {};
    g_show->due = d.file;
    return later("picture-slide", g_show->seconds * 1000, [pane = w.id, file = d.file](Model& m) {
        Window* x = shown_in(m, pane);
        if (!x || !g_show || !g_show->goes || g_show->pane != pane || x->vp.doc->file != file) return Cmd{};
        g_show->due.clear();
        return go(m, *x, 1, false, true);
    });
}

// ── its folder at a glance ──

/// Small pictures made before: ~/.cache/eemacs/small, the oldest go when there are many.
[[nodiscard]] fs::path small_folder() {
    const char *cache = std::getenv("XDG_CACHE_HOME"), *home = std::getenv("HOME");
    return (cache && *cache ? fs::path(cache) : fs::path(home ? home : ".") / ".cache") / "eemacs" / "small";
}
void tidy_small() {
    static std::once_flag once;
    std::call_once(once, [] {
        std::error_code ec;
        std::vector<std::pair<fs::file_time_type, fs::path>> all;
        for (fs::directory_iterator it(small_folder(), ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e;
            all.emplace_back(it->last_write_time(e), it->path());
        }
        if (all.size() < 6000) return;
        std::ranges::sort(all);
        for (std::size_t i = 0; i < all.size() / 2; ++i) fs::remove(all[i].second, ec);
    });
}

[[nodiscard]] std::optional<mayag::ImageData> small_of(const std::string& file) {
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    const fs::path at = small_folder() / (std::to_string(std::hash<std::string>{}(file + "\n" + std::to_string(written_of(file)) + "\n" + std::to_string(size))) + ".png");
    pictures::Picture p;
    if (const File kept = read(at.string(), 1 << 22); !kept.empty()) p = pictures::decode(kept);
    if (!p.ok()) {
        const File b = read(file, std::size_t{1} << 30);
        const auto s = pictures::size(b);
        if (!s) return std::nullopt;
        const float k = std::min(1.0f, static_cast<float>(kSmall) / static_cast<float>(std::max(s->first, s->second)));
        const int w = std::max(1, static_cast<int>(std::lround(static_cast<float>(s->first) * k))), h = std::max(1, static_cast<int>(std::lround(static_cast<float>(s->second) * k)));
        p = pictures::decode(b, w, h);
        if (!p.ok()) return std::nullopt;
        if (p.w != w || p.h != h) p = pictures::scaled(p, w, h);
        fs::create_directories(at.parent_path(), ec);
        const File out = pictures::png_of(p);
        const std::string part = at.string() + "." + std::to_string(::getpid());
        std::ofstream f(part, std::ios::binary);
        f.write(static_cast<const char*>(static_cast<const void*>(out.data())), static_cast<std::streamsize>(out.size()));
        f.close();
        if (f.good()) fs::rename(part, at, ec);
        else fs::remove(part, ec);
        tidy_small();
    }
    if (!p.ok() || p.w > kSmall || p.h > kSmall) return std::nullopt;
    // in the middle of a square: the frame needn't know its shape
    mayag::ImageData d;
    d.width = d.height = kSmall;
    d.rgba.resize(std::size_t{kSmall} * kSmall * 4);
    const auto row = static_cast<std::size_t>(p.w) * 4;
    for (int y = 0; y < p.h; ++y)
        std::memcpy(&d.rgba[(static_cast<std::size_t>((kSmall - p.h) / 2 + y) * kSmall + static_cast<std::size_t>((kSmall - p.w) / 2)) * 4], &p.rgba[static_cast<std::size_t>(y) * row], row);
    return d;
}

[[nodiscard]] Key3 small_key(const std::string& file) { return {std::hash<std::string>{}(file + "\nsmall " + std::to_string(g_written_here.contains(file) ? g_written_here[file] : 0)) | 1u, kSmall, kSmall}; }

[[nodiscard]] Cmd grid_settle(Model& m, const DocState& d, std::set<Key3>& wanted) {
    PictureGrid& g = *d.grid;
    if (const auto it = g_folders.find(g.folder); it != g_folders.end() && it->second.names && it->second.names != g.names) {
        const std::string on = g.names && g.at < static_cast<int>(g.names->size()) ? (*g.names)[static_cast<std::size_t>(g.at)] : fs::path(d.file).filename().string();
        g.names = it->second.names;
        const auto at = std::ranges::find(*g.names, on);
        g.at = at == g.names->end() ? 0 : static_cast<int>(at - g.names->begin());
        g.thumbs.clear();
    }
    if (!g.names) return {};
    std::vector<Cmd> cmds;
    const auto [from, to] = Picture::in_sight(g, g.scroll->viewport);
    std::erase_if(g.thumbs, [&](const auto& t) { return t.first < from || t.first >= to; });
    for (int i = from; i < to; ++i) {
        const std::string file = (fs::path(g.folder) / (*g.names)[static_cast<std::size_t>(i)]).string();
        const Key3 key = small_key(file);
        wanted.insert(key);
        if (const auto it = m.pictures.find(key); it != m.pictures.end()) {
            if (it->second.handle != 0 || it->second.failed) g.thumbs[i] = it->second.handle;
            continue;
        }
        if (g_small >= 4) continue;
        ++g_small;
        m.pictures.try_emplace(key);
        picture_kept(key);
        cmds.push_back(errand([file, key] {
            auto made = small_of(file);
            std::optional<mayag::Shared<mayag::ImageData>> px;
            if (made) px = mayag::Shared<mayag::ImageData>::make(std::move(*made));
            return Then([key, px](Model& x) {
                --g_small;
                auto& p = x.pictures[key];
                if (!px) return p.failed = true, Cmd{};
                p.handle = x.next_picture++;
                return Cmd(mayag::upload(p.handle, *px));
            });
        }));
    }
    return Cmd::batch(std::move(cmds));
}

[[nodiscard]] Cmd grid(Window& w, bool on) {
    DocState& d = *w.vp.doc;
    d.grid.reset();
    if (!on || d.away) return {};
    d.grid = std::make_shared<PictureGrid>();
    d.grid->folder = folder_of(d.file);
    const auto [names, at] = among(d.file);
    d.grid->names = names;
    d.grid->at = std::max(0, at);
    d.grid->scroll->viewport = w.vp.scroll->viewport;
    d.grid->scroll->offset = {0, std::max(0.0f, Picture::cell_at(*d.grid, w.vp.scroll->viewport, d.grid->at).y - w.vp.scroll->viewport.y / 2)};
    return later("picture-grid", 60);
}

[[nodiscard]] Cmd grid_open(Model& m, Window& w, int i) {
    DocState& d = *w.vp.doc;
    const std::string file = i >= 0 && i < static_cast<int>(d.grid->names->size()) ? (fs::path(d.grid->folder) / (*d.grid->names)[static_cast<std::size_t>(i)]).string() : d.file;
    d.grid.reset();
    return file != d.file ? open(m, w.id, file) : Cmd{};
}

[[nodiscard]] Cmd grid_key(Model& m, Window& w, mayag::Key k) {
    PictureGrid& g = *w.vp.doc->grid;
    using K = mayag::Key;
    const mayag::Vec2 pane = g.scroll->viewport;
    const int across = Picture::across(pane), n = g.names ? static_cast<int>(g.names->size()) : 0, page = std::max(1, static_cast<int>(pane.y / Picture::kCellH)) * across;
    if (k == K::enter) return g.names ? grid_open(m, w, g.at) : Cmd{};
    if (k == K::escape) return grid(w, false);
    const int by = k == K::left ? -1 : k == K::right ? 1 : k == K::up ? -across : k == K::down ? across : k == K::page_up ? -page : k == K::page_down ? page : 0;
    if (n == 0) return {};
    const int to = k == K::home ? 0 : k == K::end ? n - 1 : g.at + by;
    if (to >= 0 && to < n) g.at = to;
    else if (k == K::page_up || k == K::page_down) g.at = std::clamp(to, 0, n - 1);
    const float y = Picture::cell_at(g, pane, g.at).y, top = g.scroll->offset.y;
    if (y < top + 8) g.scroll->offset.y = std::max(0.0f, y - 12);
    else if (y + Picture::kCellH > top + pane.y - 8) g.scroll->offset.y = y + Picture::kCellH + 12 - pane.y;
    return {};
}

// ── each pixel a square ──

[[nodiscard]] Cmd look_closely(Window& w) {
    DocState& d = *w.vp.doc;
    const mayag::Vec2 pane = w.vp.scroll->viewport;
    const float k = Picture::scale(d, pane);
    const bool near = k >= 2 && !d.playing;
    if (!near) d.sharp.reset();
    if (d.drawing || d.natural.x <= 0 || pane.x <= 0 || (!near && !g_info)) return {};
    if (g_seen.key != d.key) g_seen = {.key = d.key, .all = nullptr, .coming = false};
    if (!g_seen.all) {
        if (std::exchange(g_seen.coming, true)) return {};
        return errand([spec = picture_spec(d.file, d.written, d.way), size = d.natural] {
            const int pw = static_cast<int>(size.x), ph = static_cast<int>(size.y);
            auto all = std::make_shared<const mayag::ImageData>(decode_image(spec, pw, ph));
            const bool right = all->width == pw && all->height == ph;   // (a larger one than a texture may be stays soft)
            return Then([key = spec.key, all, right](Model&) {
                if (g_seen.key == key && right) g_seen.all = all;
                return Cmd{};
            });
        });
    }
    if (!near) return {};
    // the part in sight and a little around it, each pixel as many as it is wide
    const mayag::Vec2 o = Picture::origin(d, pane), at = w.vp.scroll->offset;
    const auto cut = [&](float v, float most) { return static_cast<int>(std::clamp(v, 0.0f, most)); };
    const int x0 = cut(std::floor((at.x - o.x) / k) - 2, d.natural.x), y0 = cut(std::floor((at.y - o.y) / k) - 2, d.natural.y);
    const int x1 = cut(std::ceil((at.x - o.x + pane.x) / k) + 2, d.natural.x), y1 = cut(std::ceil((at.y - o.y + pane.y) / k) + 2, d.natural.y);
    const int n = std::max(1, static_cast<int>(std::ceil(k))), wide = x1 - x0, tall = y1 - y0;
    if (wide <= 0 || tall <= 0 || wide * n > 8192 || tall * n > 8192) return d.sharp.reset(), Cmd{};
    const std::string of = std::to_string(d.key) + " " + std::to_string(x0) + " " + std::to_string(y0) + " " + std::to_string(x1) + " " + std::to_string(y1) + " " + std::to_string(n);
    if (g_sharp_of == of) return {};
    g_sharp_of = of;
    return errand([all = g_seen.all, of, x0, y0, wide, tall, n, pane_id = w.id, file = d.file] {
        mayag::ImageData big;
        big.width = wide * n;
        big.height = tall * n;
        const auto line = static_cast<std::size_t>(big.width) * 4;
        big.rgba.resize(line * static_cast<std::size_t>(big.height));
        for (int y = 0; y < tall; ++y) {
            std::uint8_t* out = &big.rgba[static_cast<std::size_t>(y * n) * line];
            const std::uint8_t* in = &all->rgba[(static_cast<std::size_t>(y0 + y) * static_cast<std::size_t>(all->width) + static_cast<std::size_t>(x0)) * 4];
            for (int x = 0; x < wide; ++x, in += 4)
                for (int i = 0; i < n; ++i) std::memcpy(out + static_cast<std::size_t>(x * n + i) * 4, in, 4);
            for (int i = 1; i < n; ++i) std::memcpy(out + static_cast<std::size_t>(i) * line, out, line);
        }
        auto px = mayag::Shared<mayag::ImageData>::make(std::move(big));
        return Then([px, of, x0, y0, wide, tall, pane_id, file](Model& x) {
            Window* v = shown_in(x, pane_id);
            if (!v || v->vp.doc->file != file || g_sharp_of != of) return Cmd{};
            const std::uint32_t handle = x.next_picture++;
            if (const auto old = std::get<0>(std::exchange(g_sharp, Key3{handle, 0, 0})); old != 0) x.pictures_done.push_back(static_cast<std::uint32_t>(old));
            v->vp.doc->sharp = DocState::Sharp{handle, mayag::Rect{static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(wide), static_cast<float>(tall)}};
            return Cmd(mayag::upload(handle, px));
        });
    });
}

/// The bar's and the keys' own places in a pane.
[[nodiscard]] bool asked_something(const Model& m) { return (m.snapshot && (m.snapshot->minibuffer || m.snapshot->lisp_menu || m.snapshot->find)) || m.open_menu; }

} // namespace

eemacs::core::ImageSpec picture_spec(const std::string& file, std::int64_t written, int way) {
    return {.key = std::hash<std::string>{}(file + "\nviewer " + std::to_string(way) + "\n" + std::to_string(written)) | 1u,
            .type = way > 1 ? "way " + std::to_string(way) : std::string(), .file = file};
}

void picture_kept(const Key3& key) {
    std::erase(g_kept, key);
    g_kept.push_back(key);
}

std::optional<std::pair<int, int>> picture_quick(pictures::Format format, mayag::Vec2 natural) {
    const float longest = std::max(natural.x, natural.y), k = 640 / longest;   // (read twice as large, images.cpp)
    if (format != pictures::Format::jpeg || longest < 2000) return std::nullopt;
    return std::pair{std::max(1, static_cast<int>(natural.x * k)), std::max(1, static_cast<int>(natural.y * k))};
}

const PictureHeader* picture_header(const std::string& file) {
    Header& h = g_headers[file];
    if (!h.is) h.due = true;
    return h.is ? &*h.is : nullptr;
}

std::string picture_ahead(const Model& m, WindowId pane, const std::string& file) {
    const auto it = std::ranges::find(g_going, pane, &Going::pane);
    if (it == g_going.end()) return file;
    if (it->told == file && it->file != file) tell(*it);   // (this one is open: now where the keys went meanwhile)
    const bool there = it->file == file && it->from != m.snapshot.get();
    if (!there && Picture::clock() - it->since < 10) return it->file;
    g_going.erase(it);   // (or it never came)
    return file;
}

Cmd picture_settle(Model& m, bool look) {
    std::set<Key3> wanted;
    std::vector<Key3> shown, ahead, larger;   // (to be read in this order)
    std::vector<Cmd> cmds;
    for_each_window(m.tree, [&](Window& w) {
        if (!w.picture || w.vp.doc->file.empty()) return;
        DocState& d = *w.vp.doc;
        if (Header& h = g_headers[d.file]; look && Picture::clock() - h.at > 0.3) h.due = true;
        else if (look) cmds.push_back(later("picture-look", 320, [](Model& x) {
            for_each_window(x.tree, [](Window& v) { if (v.picture) g_headers[v.vp.doc->file].due = true; });
            return Cmd{};
        }));
        d.info = g_info;
        d.ground = g_ground;
        d.whole = m.picture_whole == w.id;
        if (d.whole && d.moved < 0) d.moved = Picture::clock() - Picture::kStill;   // (the next one: the pointer lies still)
        if (g_info && d.written != 0 && std::exchange(d.described, d.key) != d.key) cmds.push_back(describe(d));
        if (d.before) wanted.insert({d.before->key, d.before->w, d.before->h});
        for (const auto& [name, p] : d.pictures) shown.emplace_back(d.key, static_cast<int>(p.w), static_cast<int>(p.h));
        if (d.away) return;
        if (!std::exchange(d.looked, true)) cmds.push_back(read_folder(folder_of(d.file)));
        const auto [names, at] = among(d.file);
        if (names) d.among = std::max(1, static_cast<int>(names->size())), d.place = at + 1;
        if (d.grid) cmds.push_back(grid_settle(m, d, wanted));
        // the one looked at first, then those a key away
        const auto came = [](const auto& p) { return p.second.handle != 0 || p.second.failed; };
        const auto own = d.pictures.find("1");
        const bool here = std::ranges::any_of(d.pictures, came), all_here = own != d.pictures.end() && came(*own);
        if (d.natural.x > 0 && !d.full && !std::exchange(d.resting, true))
            cmds.push_back(later("picture-rest", 130, [](Model& x) {
                bool more = false;
                for_each_window(x.tree, [&](Window& v) { if (v.picture && v.vp.doc->resting) more |= !std::exchange(v.vp.doc->full, true); });
                if (more && x.snapshot) apply_snapshot(x, x.snapshot);
                return Cmd{};
            }));
        cmds.push_back(slide_settle(w, here));
        if (here) d.before.reset();
        if (!names) return;
        if (all_here) cmds.push_back(look_closely(w));
        const int n = static_cast<int>(names->size());
        double large = static_cast<double>(d.natural.x) * d.natural.y;
        for (const int by : {1, -1, 2, -2, 3}) {
            const int i = g_show ? (at + by + n) % n : at + by;
            if (i < 0 || i >= n || i == at) continue;
            const std::string file = (fs::path(folder_of(d.file)) / (*names)[static_cast<std::size_t>(i)]).string();
            const PictureHeader* h = picture_header(file);
            if (!h || !h->size || h->format == pictures::Format::svg) continue;
            const auto spec = picture_spec(file, h->written, 1);
            const auto [sw, sh] = *h->size;
            const auto ask = [&](int wide, int tall, bool now, std::vector<Key3>& in) {
                const Key3 key{spec.key, wide, tall};
                in.push_back(key);   // (one that is there already stays, whether or not it would be asked for now)
                if (!now || !m.pictures.try_emplace(key).second) return;
                m.picture_turns.ask({spec, wide, tall});
                picture_kept(key);
            };
            if (const auto q = picture_quick(h->format, {sw, sh})) ask(q->first, q->second, here, ahead);
            const float k = std::min(1.0f, 8192.0f / std::max(sw, sh)), wide = std::max(1.0f, std::floor(sw * k)), tall = std::max(1.0f, std::floor(sh * k));
            if (std::abs(by) > 1 || large + static_cast<double>(wide) * tall > kLarge) continue;   // (all the pixels of the two beside it)
            large += static_cast<double>(wide) * tall;
            ask(static_cast<int>(wide), static_cast<int>(tall), all_here, larger);
        }
    });
    if (g_headers.size() > 64) std::erase_if(g_headers, [](const auto& h) { return !h.second.reading && Picture::clock() - h.second.at > 60; });
    read_headers(cmds);
    if (m.picture_whole && shown_in(m, *m.picture_whole) == nullptr) cmds.push_back(whole_screen(m, WindowId{}, false));
    ahead.insert(ahead.end(), larger.begin(), larger.end());
    wanted.insert(shown.begin(), shown.end());
    wanted.insert(ahead.begin(), ahead.end());
    for (const Key3& key : m.picture_turns.look(std::move(shown), std::move(ahead))) m.pictures.erase(key);   // (gone past)
    // a few of those looked at before stay, as far as there is room
    constexpr double kRoom = 40e6;   // pixels
    double all = 0;
    for (std::size_t i = g_kept.size(); i-- > 0;) {
        const auto [key, w, h] = g_kept[i];
        all += static_cast<double>(w) * h;
        const auto it = m.pictures.find(g_kept[i]);
        if (it != m.pictures.end() && (all <= kRoom || wanted.contains(g_kept[i]) || (it->second.handle == 0 && !it->second.failed))) continue;   // (one that is coming is waited for)
        if (it != m.pictures.end()) {
            if (it->second.handle != 0) m.pictures_done.push_back(it->second.handle);
            m.pictures.erase(it);
        }
        g_kept.erase(g_kept.begin() + static_cast<std::ptrdiff_t>(i));
    }
    return Cmd::batch(std::move(cmds));
}

Cmd picture_news(Model& m, const PictureNews& n) { return n.then && n.then->run ? n.then->run(m) : Cmd{}; }

Cmd picture_resized(Model& m) {
    if (!m.picture_whole) return {};
    // smaller again, and not by us: the desktop's own key ended it
    if (m.size.x < m.picture_whole_size.x || m.size.y < m.picture_whole_size.y) return whole_screen(m, WindowId{}, false);
    m.picture_whole_size = m.size;
    return {};
}

Cmd picture_moved(Model& m, mayag::Vec2 at) {
    Cmd out;
    for_each_window(m.tree, [&](Window& w) {
        if (!w.picture || (m.picture_whole && *m.picture_whole != w.id)) return;
        DocState& d = *w.vp.doc;
        if (d.whole && Picture::clock() - std::exchange(d.moved, Picture::clock()) > 0.1) out = later("picture-still", static_cast<int>(Picture::kStill * 1000) + 140);
        d.pixel.clear();
        const auto it = m.text_rects.find(std::to_underlying(w.id));
        if (!g_info || d.grid || !g_seen.all || g_seen.key != d.key || it == m.text_rects.end() || !it->second.ready()) return;
        const mayag::Vec2 pane = w.vp.scroll->viewport, o = it->second.position.target(), from = Picture::origin(d, pane);
        const float k = Picture::scale(d, pane);
        const int x = static_cast<int>(std::floor((at.x - o.x + w.vp.scroll->offset.x - from.x) / k)), y = static_cast<int>(std::floor((at.y - o.y + w.vp.scroll->offset.y - from.y) / k));
        if (x < 0 || y < 0 || x >= g_seen.all->width || y >= g_seen.all->height) return;
        const std::uint8_t* p = &g_seen.all->rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(g_seen.all->width) + static_cast<std::size_t>(x)) * 4];
        char s[64];
        std::snprintf(s, sizeof s, p[3] == 255 ? "#%02x%02x%02x at %d, %d" : "#%02x%02x%02x at %d, %d, see-through", p[0], p[1], p[2], x, y);
        d.pixel = s;
    });
    return out;
}

std::optional<Cmd> picture_act(Model& m, WindowId pane, Do what) {
    Window* w = shown_in(m, pane);
    if (w == nullptr || !g_engine) return std::nullopt;
    DocState& d = *w->vp.doc;
    switch (what) {
        case Do::pic_before: return go(m, *w, -1);
        case Do::pic_after:  return go(m, *w, 1);
        case Do::pic_left:   return turn(m, *w, 8, "Turned left");
        case Do::pic_right:  return turn(m, *w, 6, "Turned right");
        case Do::pic_info:
            g_info = !g_info;
            return picture_settle(m);
        case Do::pic_whole:  return whole_screen(m, pane, m.picture_whole != pane);
        case Do::pic_grid: {
            Cmd open = grid(*w, !d.grid), seen = picture_settle(m);
            return Cmd::batch(std::move(open), std::move(seen));
        }
        case Do::pic_slides:
            if (!g_show) {
                g_engine->post("(eemacs-picture-slides " + id_of(pane) + ")");   // (it knows how long each is shown)
                return Cmd{};
            }
            g_show->goes = !g_show->goes;
            g_show->due.clear();
            return Cmd::batch(say(d, g_show->goes ? "It goes on" : "Paused"), picture_settle(m));
        case Do::pic_save:
            g_engine->post("(eemacs-picture-save " + id_of(pane) + ")");   // (it asks first)
            return Cmd{};
        case Do::pic_more:
            m.lisp_menu_title.reset();
            g_engine->post("(eemacs-picture-menu " + id_of(pane) + (d.way != 1 ? " t)" : " nil)"));
            return Cmd{};
        default: return std::nullopt;
    }
}

std::optional<Cmd> picture_click(Model& m, const Target& t, mayag::MouseButton button) {
    if (const auto* p = std::get_if<target::PaneAct>(&t); !p || (p->what != Do::pic_before && p->what != Do::pic_after)) tell_all();
    if (button != mayag::MouseButton::left) return std::nullopt;
    if (const auto* p = std::get_if<target::PaneAct>(&t)) {
        auto done = picture_act(m, p->window, p->what);
        if (!done && p->what >= Do::pic_out && p->what <= Do::pic_fit && zoom_picture(m, p->window, p->what == Do::pic_out ? PictureZoom::out : p->what == Do::pic_in ? PictureZoom::in : p->what == Do::pic_full ? PictureZoom::own : PictureZoom::whole))
            return later("picture-near", 60);
        return done;
    }
    if (const auto* p = std::get_if<target::PictureAt>(&t))
        if (Window* w = shown_in(m, p->window); w && w->vp.doc->grid && w->vp.doc->grid->names && g_engine) return grid_open(m, *w, static_cast<int>(p->index));
    if (const auto* a = std::get_if<target::TextArea>(&t))
        if (Window* w = shown_in(m, a->window); w && w->vp.doc->grid) return Cmd{};   // (beside them)
    return std::nullopt;
}

std::optional<Cmd> picture_wheel(Model& m, const Target& t, mayag::Vec2 delta) {
    const auto* a = std::get_if<target::TextArea>(&t);
    const auto* p = std::get_if<target::PictureAt>(&t);
    Window* w = a || p ? shown_in(m, a ? a->window : p->window) : nullptr;
    if (!w) return std::nullopt;
    if (!w->vp.doc->grid) return engine_wheel(m, encode(t), delta) ? std::optional(later("picture-near", 90)) : std::nullopt;
    w->vp.doc->grid->scroll->scroll_by(delta);
    Cmd seen = picture_settle(m);
    return Cmd::batch(std::move(seen), later("picture-grid", 180));
}

std::optional<Cmd> picture_key(Model& m, const mayag::KeyEvent& k) {
    Window* w = shown_in(m, m.selected);
    if (w == nullptr || !g_engine || asked_something(m)) return std::nullopt;
    using K = mayag::Key;
    // (a key held down goes past many: Lisp needn't open them)
    if (const K going[] = {K::left, K::right, K::page_up, K::page_down, K::home, K::end, K::n, K::p}; k.mods.ctrl || !std::ranges::contains(going, k.key)) tell_all();
    DocState& d = *w->vp.doc;
    if (k.mods.ctrl && !k.mods.alt && !k.mods.super && !k.mods.shift && beginner(m)) {
        if (k.key == K::c) return copy(d, w->id);
        if (k.key == K::z) return g_engine->post("(eemacs-picture-put-back)"), Cmd{};
    }
    if (k.mods.alt || k.mods.super || k.mods.ctrl || k.mods.shift) return std::nullopt;
    if (d.grid) {
        switch (k.key) {
            case K::left: case K::right: case K::up: case K::down: case K::home: case K::end: case K::page_up: case K::page_down: case K::enter: case K::escape: {
                Cmd done = grid_key(m, *w, k.key), seen = picture_settle(m);
                return Cmd::batch(std::move(done), std::move(seen));
            }
            default: return std::nullopt;
        }
    }
    auto& s = *w->vp.scroll;
    const auto move = [&](float x, float y) {
        s.scroll_by({x, y});
        return std::optional<Cmd>(later("picture-near", 90));
    };
    // zoomed past the pane the arrows move about in it
    const bool wide = s.max_offset.x > 1, tall = s.max_offset.y > 1;
    switch (k.key) {
        case K::escape:    return m.picture_whole ? std::optional(whole_screen(m, WindowId{}, false)) : std::nullopt;
        case K::left:      return wide ? move(80, 0) : go(m, *w, -1);
        case K::right:     return wide ? move(-80, 0) : go(m, *w, 1);
        case K::up:        return tall ? move(0, 80) : std::optional(Cmd{});
        case K::down:      return tall ? move(0, -80) : std::optional(Cmd{});
        case K::page_up:   return go(m, *w, -1);
        case K::page_down: return go(m, *w, 1);
        case K::home:      return go(m, *w, -1, true);
        case K::end:       return go(m, *w, 1, true);
        case K::del:       g_engine->post("(eemacs-picture-trash " + id_of(w->id) + ")"); return Cmd{};
        default: return std::nullopt;
    }
}

std::optional<Cmd> picture_text(Model& m, std::string_view text) {
    Window* w = shown_in(m, m.selected);
    if (w == nullptr || !g_engine || text.size() != 1 || asked_something(m)) return std::nullopt;
    if (w->vp.doc->grid && text[0] != 'g' && text[0] != 'G' && text[0] != '?') return Cmd{};
    const auto zoom = [&](PictureZoom how) { return zoom_picture(m, w->id, how), later("picture-near", 60); };
    switch (text[0]) {
        case ' ': if (g_show) return picture_act(m, w->id, Do::pic_slides); return go(m, *w, 1);
        case 'n': case 'N': return go(m, *w, 1);
        case 'p': case 'P': return go(m, *w, -1);
        case 'r': return picture_act(m, w->id, Do::pic_right);
        case 'R': return picture_act(m, w->id, Do::pic_left);
        case 'h': case 'H': return turn(m, *w, 2, "Mirrored");
        case 'v': case 'V': return turn(m, *w, 4, "Upside down");
        case 'i': case 'I': return picture_act(m, w->id, Do::pic_info);
        case 'f': case 'F': return picture_act(m, w->id, Do::pic_whole);
        case 'g': case 'G': return picture_act(m, w->id, Do::pic_grid);
        case 's': case 'S': if (g_show) return slides(m, *w, 0); return picture_act(m, w->id, Do::pic_slides);
        case 'b': case 'B': return picture_asked(m, id_of(w->id), "ground");
        case '+': case '=': return zoom(PictureZoom::in);
        case '-': return zoom(PictureZoom::out);
        case '0': return zoom(PictureZoom::whole);
        case '1': return zoom(PictureZoom::own);
        case '2': return zoom(PictureZoom::fill);
        case '?': g_engine->post("(eemacs-picture-keys)"); return Cmd{};
        default: return std::nullopt;
    }
}

Cmd picture_asked(Model& m, const std::string& pane, std::string_view what) {
    const WindowId id{static_cast<std::underlying_type_t<WindowId>>(std::strtoul(pane.c_str(), nullptr, 10))};
    Window* w = shown_in(m, id);
    if (w == nullptr) return {};
    DocState& d = *w->vp.doc;
    const auto tab = what.find('\t');
    const std::string with(tab == std::string_view::npos ? std::string_view{} : what.substr(tab + 1));
    what = what.substr(0, tab);
    if (what == "save") return save(d, id);
    if (what == "save-as") return save_as(d, id, with);
    if (what == "copy") return copy(d, id);
    if (what == "said") return say(d, with);
    if (what == "slides") return slides(m, *w, std::atoi(with.c_str()));
    if (what == "again") return d.looked = false, picture_settle(m);
    if (what == "ground") {
        g_ground = static_cast<std::uint8_t>((g_ground + 1) % 3);
        for_each_window(m.tree, [](Window& x) { if (x.picture) x.vp.doc->ground = g_ground; });
        return say(d, g_ground == 0 ? "On a board" : g_ground == 1 ? "On black" : "On white");
    }
    if (what == "mirror") return turn(m, *w, 2, "Mirrored");
    if (what == "flip") return turn(m, *w, 4, "Upside down");
    if (what == "fill") return zoom_picture(m, id, PictureZoom::fill), later("picture-near", 60);
    if (what == "own") return zoom_picture(m, id, PictureZoom::own), later("picture-near", 60);
    const Do act = what == "left" ? Do::pic_left : what == "right" ? Do::pic_right : what == "info" ? Do::pic_info : what == "whole" ? Do::pic_whole : what == "grid" ? Do::pic_grid : Do::pic_out;
    return picture_act(m, id, act).value_or(Cmd{});
}

} // namespace eemacs::app
