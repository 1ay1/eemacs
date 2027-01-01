#include <eemacs/tui/core/pictures.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <maya/style/theme.hpp>

#include <eemacs/core/remote.hpp>
#include <eemacs/pictures/pictures.hpp>

namespace eemacs::tui {

namespace fs = std::filesystem;
namespace gfx = maya::graphics;
using File = std::vector<std::uint8_t>;

PictureBox fit_picture(double w, double h, int cols, int rows, gfx::CellPixels cell) {
    if (w <= 0 || h <= 0 || cols <= 0 || rows <= 0) return {};
    const double k = std::min({1.0, std::min(cols, gfx::kMostCells) * cell.w / w, std::min(rows, gfx::kMostCells) * cell.h / h});
    PictureBox b{.w = std::max(1, static_cast<int>(std::lround(w * k))), .h = std::max(1, static_cast<int>(std::lround(h * k)))};
    b.cols = (b.w + cell.w - 1) / cell.w;
    b.rows = (b.h + cell.h - 1) / cell.h;
    return b;
}

std::uint32_t page_ground() {
    const auto c = maya::theme::measured(maya::Color::slot(maya::ThemeSlot::Background));
    if (c.kind() != maya::ColorKind::Rgb) return 0;
    return static_cast<std::uint32_t>(c.r()) << 16 | static_cast<std::uint32_t>(c.g()) << 8 | static_cast<std::uint32_t>(c.b());
}
bool page_is_dark() {
    const auto g = page_ground();
    return (g >> 16 & 255) * 299 + (g >> 8 & 255) * 587 + (g & 255) * 114 < 128'000;
}

namespace {

constexpr std::uintmax_t kHeader = 1u << 20, kLargest = std::uintmax_t{256} << 20;

[[nodiscard]] File read(const std::string& path, std::uintmax_t most) {
    std::error_code ec;
    const auto n = fs::is_regular_file(path, ec) ? fs::file_size(path, ec) : 0;
    if (ec || n == 0) return {};
    File out(static_cast<std::size_t>(std::min(n, most)));
    std::ifstream in(path, std::ios::binary);
    in.read(static_cast<char*>(static_cast<void*>(out.data())), static_cast<std::streamsize>(out.size()));
    out.resize(static_cast<std::size_t>(std::max<std::streamsize>(0, in.gcount())));
    return out;
}

void look(Pictures::Info& i, const File& start) {
    i.w = i.h = 0;
    i.format.clear();
    if (const auto f = eemacs::pictures::format(start); f != eemacs::pictures::Format::unknown) i.format = eemacs::pictures::name(f);
    if (const auto s = eemacs::pictures::size(start)) i.w = s->first, i.h = s->second;
}

/// `p` in `box`.
[[nodiscard]] Pictures::Ready ready(eemacs::pictures::Picture p, const PictureBox& box, std::uint32_t ground, gfx::Support how, gfx::CellPixels cell) {
    const bool blocks = how == gfx::Support::blocks;
    if (!p.ok()) return nullptr;
    if (!blocks && (p.w != box.w || p.h != box.h)) p = eemacs::pictures::scaled(p, box.w, box.h);
    gfx::Pixmap px{p.w, p.h, std::move(p.rgba)};
    if (!blocks) return gfx::make(std::move(px), box.cols, box.rows, cell, ground, how);
    auto out = std::make_shared<gfx::Picture>();
    out->cols = box.cols;
    out->rows = box.rows;
    out->blocks = gfx::to_blocks(px, box.cols, box.rows, ground);
    return out;
}

} // namespace

struct Pictures::Shared {
    struct Known {
        Info                        info;
        fs::file_time_type          written{};
        std::shared_ptr<const File> copy;   // of a file on another machine
    };
    struct Key {
        std::string   file;
        PictureBox    box;
        std::uint32_t ground = 0;
        gfx::Support  how{};
        std::int64_t  written = 0;
        bool operator==(const Key&) const = default;
    };
    struct Entry { Key key; std::weak_ptr<const gfx::Picture> seen; Ready fresh; bool asked = true; };

    mutable std::mutex           mu;
    std::condition_variable      more;
    std::map<std::string, Known> files;
    std::vector<Entry>           made;
    std::vector<Key>             asked;     // the last asked for is on screen: it goes first
    std::vector<std::string>     to_copy;   // files on other machines
    std::function<void()>        wake;
    std::atomic<unsigned>        changes{0};
    bool                         working = false;
};

std::shared_ptr<Pictures::Shared> Pictures::make() { return std::make_shared<Shared>(); }

Pictures& pictures() {
    static auto& p = *new Pictures();   // (its worker may outlive main)
    return p;
}

unsigned Pictures::changes() const { return shared_->changes; }

void Pictures::on_ready(std::function<void()> wake) {
    std::lock_guard lk(shared_->mu);
    shared_->wake = std::move(wake);
}

Pictures::Info Pictures::info(const std::string& file) {
    auto& s = *shared_;
    std::lock_guard lk(s.mu);
    const auto it = s.files.find(file);
    if (eemacs::core::remote::place(file)) {
        if (it != s.files.end()) return it->second.info;
        s.to_copy.push_back(file);
        if (!std::exchange(s.working, true)) std::thread(work, shared_).detach();
        s.more.notify_one();
        return (s.files[file] = {.info = {.coming = true}}).info;
    }
    std::error_code ec;
    const auto written = fs::last_write_time(file, ec);
    const auto bytes = ec ? 0 : fs::file_size(file, ec);
    if (ec) return {};
    if (it != s.files.end() && it->second.written == written && it->second.info.bytes == bytes) return it->second.info;
    auto& k = s.files[file];
    k = {.info = {.bytes = bytes, .written = written.time_since_epoch().count()}, .written = written};
    if (bytes <= kLargest) {
        File start = read(file, kHeader);
        if (bytes > kHeader && eemacs::pictures::says_later(start)) start = read(file, kLargest);
        look(k.info, start);
    }
    return k.info;
}

Pictures::Ready Pictures::get(const std::string& file, const PictureBox& box) {
    auto& s = *shared_;
    std::lock_guard lk(s.mu);
    const auto f = s.files.find(file);
    if (f == s.files.end() || !f->second.info.ok() || box.cols <= 0) return nullptr;
    const auto how = gfx::support();
    const Shared::Key key{file, box, how == gfx::Support::blocks ? page_ground() : 0, how, f->second.written.time_since_epoch().count()};
    std::erase_if(s.made, [&](const auto& e) { return !e.asked && !e.fresh && e.seen.expired(); });
    if (const auto it = std::ranges::find(s.made, key, &Shared::Entry::key); it != s.made.end()) {
        if (it->fresh) it->seen = it->fresh;
        if (auto p = it->fresh ? std::exchange(it->fresh, nullptr) : it->seen.lock(); p || it->asked) return p;
    }
    // (of a file in many sizes, while a window is dragged, only the last is wanted)
    for (const auto& old : s.asked)
        if (old.file == file) std::erase_if(s.made, [&](const auto& e) { return e.key == old; });
    std::erase_if(s.asked, [&](const auto& k) { return k.file == file; });
    // made, and nobody came for it: it was scrolled past
    if (s.made.size() > 64) std::erase_if(s.made, [](const auto& e) { return e.fresh != nullptr; });
    s.asked.push_back(key);
    s.made.push_back({.key = key});
    if (!std::exchange(s.working, true)) std::thread(work, shared_).detach();
    s.more.notify_one();
    return nullptr;
}

void Pictures::work(std::shared_ptr<Shared> s) {
    namespace remote = eemacs::core::remote;
    std::unique_lock lk(s->mu);
    for (;;) {
        s->more.wait(lk, [&] { return !s->asked.empty() || !s->to_copy.empty(); });
        if (!s->asked.empty()) {
            const auto key = std::move(s->asked.back());
            s->asked.pop_back();
            const auto copy = s->files[key.file].copy;
            const auto cell = gfx::cell_pixels();
            lk.unlock();
            auto p = ready(eemacs::pictures::decode(copy ? *copy : read(key.file, kLargest), key.box.w, key.box.h), key.box, key.ground, key.how, cell);
            lk.lock();
            const auto it = std::ranges::find(s->made, key, &Shared::Entry::key);
            if (!p) {   // its header promised more than there is
                s->files[key.file].info.w = 0;
                ++s->changes;
                if (it != s->made.end()) s->made.erase(it);
            } else if (it != s->made.end()) it->asked = false, it->fresh = std::move(p);
        } else {
            const std::string file = std::move(s->to_copy.back());
            s->to_copy.pop_back();
            lk.unlock();
            std::error_code ec;
            const char* run = std::getenv("XDG_RUNTIME_DIR");
            const auto to = (run && *run ? fs::path(run) : fs::temp_directory_path(ec)) /
                            ("eemacs-picture-" + std::to_string(std::hash<std::string>{}(file)));
            const auto at = remote::place(file);
            auto got = std::make_shared<const File>(at && remote::get(at->host, at->path, to.string()).ok ? read(to.string(), kLargest) : File{});
            fs::remove(to, ec);
            Info i{.bytes = got->size()};
            look(i, *got);
            lk.lock();
            s->files[file] = {.info = std::move(i), .copy = std::move(got)};
            ++s->changes;
        }
        if (const auto wake = s->wake) {
            lk.unlock();
            wake();
            lk.lock();
        }
    }
}

// ── those that move ───────────────────────────────────────────────────────

struct Pictures::Player::State {
    struct Want {
        PictureBox      box;
        std::uint32_t   ground = 0;
        gfx::Support    how{};
        gfx::CellPixels cell{};
        bool operator==(const Want&) const = default;
    };
    std::mutex                  mu;
    std::condition_variable     more;
    std::shared_ptr<Shared>     pictures;   // whose wake() it calls
    std::string                 file;
    std::shared_ptr<const File> copy;       // of a file on another machine
    Want                        want;
    Ready                       fresh;      // made, and not yet taken
    bool                        moves = false, paused = false, ended = false, stop = false;

    static void run(std::shared_ptr<State> s);
};

void Pictures::Player::State::run(std::shared_ptr<State> s) {
    namespace pic = eemacs::pictures;
    using std::chrono::steady_clock;
    const auto bytes = s->copy ? s->copy : std::make_shared<const File>(read(s->file, kLargest));
    auto film = pic::film(bytes);
    if (!film) return;
    const auto in = [](const pic::Picture& p, const Want& w) {
        return ready(p.w > w.box.w || p.h > w.box.h ? pic::scaled(p, w.box.w, w.box.h) : p, w.box, w.ground, w.how, w.cell);
    };
    std::shared_ptr<const pic::Picture> shown;   // the frame on screen, made for `shown_in`
    std::optional<pic::Film::Frame>     next;    // the one after it, made for `made_in`
    Ready                               made;
    Want                                shown_in, made_in;
    auto                                until = steady_clock::now();
    std::unique_lock lk(s->mu);
    s->moves = true;
    const auto wake = [&] {
        lk.unlock();
        std::function<void()> f;
        { std::lock_guard g(s->pictures->mu); f = s->pictures->wake; }
        if (f) f();
        lk.lock();
    };
    while (!s->stop) {
        const Want want = s->want;
        if (s->fresh || want.box.cols <= 0) s->more.wait(lk);
        else if (shown && want != shown_in) {   // the window's size changed: the same frame again
            lk.unlock();
            auto p = in(*shown, want);
            lk.lock();
            s->fresh = std::move(p);
            shown_in = want;
            wake();
        } else if (s->paused || s->ended) s->more.wait(lk);
        else if (!next) {
            lk.unlock();
            if (!film) film = pic::film(bytes);   // played again
            next = film ? film->next() : std::nullopt;
            made = nullptr;
            lk.lock();
            if (next && next->picture && next->picture->ok()) continue;
            next.reset();
            film.reset();
            s->ended = true;
            wake();
        } else if (!made || made_in != want) {
            lk.unlock();
            made = in(*next->picture, want);
            made_in = want;
            lk.lock();
            if (!made) s->ended = true;
        } else if (steady_clock::now() < until) s->more.wait_until(lk, until);
        else {
            // late by a moment: the next one makes up for it. After a pause it starts afresh
            const auto now = steady_clock::now();
            const std::chrono::milliseconds time(next->ms);
            until = now - until > time ? now + time : until + time;
            shown = std::move(next->picture);
            shown_in = want;
            s->fresh = std::move(made);
            next.reset();
            wake();
        }
    }
}

Pictures::Player::~Player() {
    std::lock_guard lk(s_->mu);
    s_->stop = true;
    s_->more.notify_one();
}

Pictures::Ready Pictures::Player::frame(const PictureBox& box) {
    const auto how = gfx::support();
    const State::Want want{box, how == gfx::Support::blocks ? page_ground() : 0, how, gfx::cell_pixels()};
    std::lock_guard lk(s_->mu);
    if (!s_->fresh && s_->want == want) return nullptr;
    s_->want = want;
    s_->more.notify_one();
    return std::exchange(s_->fresh, nullptr);
}

std::optional<bool> Pictures::Player::playing() const {
    std::lock_guard lk(s_->mu);
    return s_->moves ? std::optional(!s_->paused && !s_->ended) : std::nullopt;
}

void Pictures::Player::toggle() {
    std::lock_guard lk(s_->mu);
    s_->paused = !s_->ended && !s_->paused;
    s_->ended = false;
    s_->more.notify_one();
}

std::unique_ptr<Pictures::Player> Pictures::play(const std::string& file) {
    if (gfx::support() == gfx::Support::kitty && !gfx::reads_files()) return nullptr;
    auto s = std::make_shared<Player::State>();
    {
        std::lock_guard lk(shared_->mu);
        const auto it = shared_->files.find(file);
        if (it == shared_->files.end()) return nullptr;
        if (const auto& f = it->second.info.format; f != "GIF" && f != "PNG" && f != "WebP") return nullptr;
        s->copy = it->second.copy;
    }
    s->pictures = shared_;
    s->file = file;
    std::thread(Player::State::run, s).detach();
    return std::make_unique<Player>(std::move(s));
}

} // namespace eemacs::tui
