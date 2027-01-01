#include <eemacs/tui/widgets/frame/window_tree/window/media/media.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>
#include <vector>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace gfx = maya::graphics;

namespace {

/// What frames are drawn with: their own pixels only where the terminal is on this machine.
[[nodiscard]] gfx::Support way() { return gfx::support() == gfx::Support::kitty && !gfx::reads_files() ? gfx::Support::blocks : gfx::support(); }

} // namespace

Element MediaView::view() const {
    return sized([self = *this](int w, int h) { return self.render(w, h); });
}

Element MediaView::render(int w, int h) const {
    using namespace maya::dsl;
    using Is = eemacs::media::Now::Is;
    auto& s = *state;
    s.width = w, s.height = h, s.drawn = true;
    const auto n = s.player->now();
    const auto cell = gfx::cell_pixels();
    const bool film = n->film();

    std::vector<std::pair<std::string, Face>> words;
    if (n->is == Is::missing) words = {{"This needs mpv, which isn\u2019t installed.", Face::default_}};
    else if (n->is == Is::failed) words = {{"This can\u2019t be played.", Face::default_}, {n->why, Face::shadow}};
    else if (n->is == Is::open && !film) {
        words.emplace_back(n->title.empty() ? s.name : n->title, Face::default_);
        std::string whose = n->artist;
        for (const auto* part : {&n->album, &n->date}) if (!part->empty()) whose += (whose.empty() ? "" : " \u2014 ") + *part;
        if (!whose.empty()) words.emplace_back(whose, Face::shadow);
        if (!n->words.empty()) words.emplace_back(n->words, Face::link);
    }
    // what is said in a film: as text where its picture is of blocks, too coarse to read in
    if (n->is == Is::open && film && way() != gfx::Support::kitty) {
        if (!std::exchange(s.reads, true)) s.player->set("sub-visibility", "no");
        if (n->chosen(eemacs::media::Track::Kind::words) != nullptr) {
            std::size_t from = 0;
            for (int i = 0; i < 2; ++i) {   // (two lines are kept for it: the picture must not jump as they come and go)
                const auto e = n->words.find('\n', from);
                words.emplace_back(from <= n->words.size() ? n->words.substr(from, e == std::string::npos ? e : e - from) : "", Face::default_);
                from = e == std::string::npos ? n->words.size() + 1 : e + 1;
            }
        }
    }
    const int room = std::max(0, h - 2 - (words.empty() ? 0 : static_cast<int>(words.size()) + 1));

    // ── the picture: as large as the pane lets it be, a cover no larger than it is ──
    PictureBox box;
    if (n->w > 0 && n->h > 0 && w > 4 && room > 2 && way() != gfx::Support::none) {
        const double k = film ? 64 : 1;
        box = fit_picture(n->w * k, n->h * k, w, film ? room : std::min(room, 24), cell);
        const bool blocks = way() == gfx::Support::blocks;
        // (a block is two or four colours a cell: more than that would be thrown away)
        const double most = blocks ? std::min(1.0, std::max(box.cols * 4.0 / box.w, box.rows * 4.0 / box.h)) : std::min(1.0, 1280.0 / box.w);
        s.player->size(std::max(1, static_cast<int>(std::lround(box.w * most))), std::max(1, static_cast<int>(std::lround(box.h * most))));
        if (auto f = s.player->frame()) {
            gfx::Pixmap px{f->w, f->h, std::move(f->rgba)};
            if (blocks) {
                auto p = std::make_shared<gfx::Picture>();
                p->cols = box.cols, p->rows = box.rows;
                p->blocks = gfx::to_blocks(px, box.cols, box.rows, 0);
                s.shown = std::move(p);
            } else s.shown = gfx::make(std::move(px), box.cols, box.rows, cell, 0, gfx::Support::kitty);
            s.box = box;
        }
        if (s.shown) box = s.box;
    }
    if (box.cols > w || box.rows > room) s.shown = nullptr, box = {};   // (the pane was made smaller: the next frame fits)

    std::vector<Element> rows;
    const auto blank = [&] { rows.push_back(Runs{}.pad(w).element()); };
    const int high = box.rows + (words.empty() ? 0 : static_cast<int>(words.size()) + (box.rows > 0 ? 1 : 0));
    int used = std::max(0, (h - 2 - high) / 2);
    for (int i = 0; i < used; ++i) blank();
    if (box.rows > 0) {
        auto p = maya::picture(s.shown);
        p.width(maya::Dimension::fixed(box.cols)).height(maya::Dimension::fixed(box.rows)).shrink(0.f);
        rows.push_back(maya::dsl::h(Runs{}.pad((w - box.cols) / 2).element(), std::move(p).build()).build());
        used += box.rows;
        if (!words.empty()) blank(), ++used;
    }
    for (const auto& [text, face] : words) {
        const std::string t = ellipsize(text, w);
        rows.push_back(std::move(Runs{}.pad((w - width_of(t)) / 2).add(t, face).pad_to(w)).element());
        ++used;
    }
    for (; used < h - 2; ++used) blank();

    // ── the time line, and what there is to press ──
    if (n->is != Is::open) { blank(), blank(); return (v(std::move(rows)) | width(w) | height(h) | region(target::TextArea{window})).build(); }
    const int at = n->length > 0 ? static_cast<int>(std::lround(n->at / n->length * w)) : 0;
    std::string gone, left;
    for (int x = 0; x < w; ++x) {
        const bool mark = std::ranges::any_of(n->chapters, [&](const auto& c) { return c.at > 0.5 && static_cast<int>(c.at / std::max(0.001, n->length) * w) == x; });
        (x < at ? gone : left) += mark ? "\u253f" : "\u2501";
    }
    rows.push_back(std::move(Runs{}.add(gone, Face::tab_line_accent).add(left, Face::shadow)).element());
    Runs r;
    r.add(std::string(" ") + (n->playing() ? "\u25b6 " : n->ended ? "\u25a0 " : "\u2016 "), Face::tab_line_accent)
        .add(eemacs::media::clock(n->at, n->length) + " / " + eemacs::media::clock(n->length), Face::default_);
    if (n->speed != 1) r.add(std::format("  {:g}\u00d7", n->speed), Face::default_);
    if (n->muted) r.add("  no sound", Face::shadow);
    else if (n->volume != 100) r.add(std::format("  volume {:.0f}%", n->volume), Face::shadow);
    if (!s.said.empty()) r.add("  " + s.said, Face::default_);
    const std::string keys = "Space plays  \u2190 \u2192 5 s  \u2191 \u2193 volume  [ ] speed  C subtitles  N next ";
    if (r.width() + width_of(keys) + 2 <= w) r.pad_to(w - width_of(keys)).add(keys, Face::shadow);
    r.pad_to(w);
    rows.push_back(std::move(r).element());
    return (v(std::move(rows)) | width(w) | height(h) | region(target::TextArea{window})).build();
}

} // namespace eemacs::tui
