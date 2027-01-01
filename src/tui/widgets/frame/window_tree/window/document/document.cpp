#include <eemacs/tui/widgets/frame/window_tree/window/document/document.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <utility>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/text_area/scroll_bar/scroll_bar.hpp>

namespace eemacs::tui {

namespace md = eemacs::core::markdown;

namespace {

[[nodiscard]] std::string unescaped(std::string_view s) {   // my%20picture.png, and no ?raw=true
    s = s.substr(0, s.find_first_of("?#"));
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        unsigned v = 0;
        if (s[i] == '%' && i + 2 < s.size() && std::sscanf(std::string(s.substr(i + 1, 2)).c_str(), "%2x", &v) == 1) out += static_cast<char>(v), i += 2;
        else out += s[i];
    }
    return out;
}

} // namespace

void DocState::lay() {
    pictured_ = false;
    layout_ = document::lay_out(blocks_, column_, turned_, [this](const md::Span& s, int most) {
        pictured_ = true;
        return place(s, most);
    });
}

std::optional<document::Place> DocState::place(const md::Span& s, int most) const {
    const std::string& name = around_.dark && !s.dark.empty() ? s.dark : s.link;
    if (file_.empty() || name.empty() || !Pictures::here() || name.starts_with("data:") || name.contains("://") || name.starts_with("//")) return std::nullopt;
    const std::string at = (std::filesystem::path(file_).parent_path() / unescaped(name)).lexically_normal().string();
    const auto i = pictures().info(at);
    if (!i.ok()) return std::nullopt;
    const auto cell = around_.cell;
    double w = i.w, h = i.h;
    if (s.w > 0) w = s.percent ? static_cast<double>(s.w) / 100 * most * cell.w : static_cast<double>(s.w), h = s.h > 0 ? static_cast<double>(s.h) : w * i.h / i.w;
    else if (s.h > 0) h = static_cast<double>(s.h), w = h * i.w / i.h;
    if (h <= cell.h * 1.5) {   // a badge stands in its line; in blocks there is nothing left of one but a smudge
        if (around_.how == maya::graphics::Support::blocks) return std::nullopt;
        return document::Place{at, fit_picture(w, h, most, 1, cell)};
    }
    return document::Place{at, fit_picture(w, h, most, around_.rows, cell)};
}

Pictures::Ready DocState::picture(int i) {
    const auto& p = layout_.pictures[static_cast<std::size_t>(i)];
    auto ready = pictures().get(p.file, p.box);
    const auto it = std::ranges::find_if(held_, [&](const Held& h) { return h.file == p.file && h.box == p.box; });
    if (it != held_.end()) {   // (made again for another theme: the one before stands until it is there)
        if (ready) it->ready = std::move(ready);
        std::rotate(it, it + 1, held_.end());
        return held_.back().ready;
    }
    if (!ready) return nullptr;
    held_.push_back({p.file, p.box, ready});
    std::size_t bytes = 0;   // the ones longest out of sight go
    for (auto h = held_.end(); h != held_.begin();) {
        --h;
        bytes += h->ready->pixels.rgba.size() + h->ready->blocks.size() * sizeof(maya::graphics::Block);
        if (bytes > std::size_t{96} << 20 && h + 1 != held_.end()) { held_.erase(held_.begin(), h + 1); break; }
    }
    return ready;
}

int DocState::last_top() const noexcept { return std::max(0, static_cast<int>(layout_.rows.size()) - height_); }

void DocState::scroll_to(int row) noexcept {
    want_ = -1;
    to_end_ = false;
    anchor_.clear();
    top_ = std::clamp(row, 0, last_top());
}

void DocState::show(const Text& text, int width, int height) {
    const int side = width >= 70 ? 3 : width >= 36 ? 2 : width >= 20 ? 1 : 0;
    const int column = std::clamp(width - 2 * side, 1, Document::kColumn);
    left_ = std::max(0, (width - column) / 2);
    height_ = std::max(1, height);
    bool changed = false;
    if (!of_ || !of_->same(text.doc)) {   // (same: the two share their lines, nothing is compared)
        of_ = text.doc;
        if (std::string s = text.doc.text(); s != source_ || blocks_.empty()) {
            source_ = std::move(s);
            blocks_ = md::parse(source_);
            changed = true;
        }
    }
    Around around{std::max(3, height_ * 3 / 5), pictures().changes(), page_is_dark(), maya::graphics::cell_pixels(), maya::graphics::support()};
    // (a prompt that takes a few rows for a moment is no reason to make every picture smaller)
    if (std::abs(around.rows - around_.rows) * 4 <= around_.rows) around.rows = around_.rows;
    const bool moved = std::exchange(around_, around) != around;
    if (changed || column != column_ || (moved && pictured_)) {
        // another width: what was at the top stays there
        const auto at = static_cast<std::size_t>(top_);
        if (!changed && want_ < 0 && !to_end_ && top_ > 0 && at < layout_.rows.size()) want_ = layout_.rows[at].line;
        const std::size_t acts = layout_.acts.size();
        column_ = column;
        lay();
        if (layout_.acts.size() != acts) focus_ = -1;
    }
    if (to_end_) top_ = last_top();
    else if (!anchor_.empty()) {
        if (const auto it = layout_.anchors.find(anchor_); it != layout_.anchors.end()) top_ = it->second - 1;   // (its air over it)
    } else if (want_ >= 0) top_ = layout_.row_of(want_);
    want_ = -1;
    to_end_ = false;
    anchor_.clear();
    top_ = std::clamp(top_, 0, last_top());
}

void DocState::reveal(int line) noexcept {
    const int row = layout_.row_of(line);
    if (row < top_ || row >= top_ + height_) scroll_to(row - height_ / 3);
}

void DocState::follow(int top, int rows, int lines) noexcept {
    if (followed_ == top) return;
    const bool first = std::exchange(followed_, top) < 0;
    if (first && top == 0) return;
    if (top > 0 && top + rows >= lines) go_to_end();
    else go_to_line(top);
}

bool DocState::go_to_anchor(std::string_view name) {
    const auto it = std::ranges::find_if(blocks_, [&](const md::Block& b) { return b.anchor == name || std::ranges::contains(b.names, name); });
    if (it == blocks_.end()) return false;
    const auto keys = document::fold_keys(blocks_);
    for (int f = it->fold; f >= 0; f = blocks_[static_cast<std::size_t>(f)].fold) {
        const auto i = static_cast<std::size_t>(f);
        if (blocks_[i].open == turned_.contains(keys[i])) turn_fold(keys[i]);
    }
    anchor_ = name;
    return true;
}

void DocState::step(int by) noexcept {
    const auto& acts = layout_.acts;
    if (acts.empty()) return;
    const int n = static_cast<int>(acts.size());
    const auto seen = [&](int a) { return a >= 0 && a < n && acts[static_cast<std::size_t>(a)].row >= top_ && acts[static_cast<std::size_t>(a)].row < top_ + height_; };
    int to = focus_ + by;
    if (!seen(focus_)) {   // from what is on screen, not from where Tab was long ago
        if (by > 0) for (to = 0; to < n && acts[static_cast<std::size_t>(to)].row < top_; ++to) {}
        else for (to = n - 1; to > 0 && acts[static_cast<std::size_t>(to)].row >= top_ + height_; --to) {}
    }
    focus_ = (to % n + n) % n;
    if (!seen(focus_)) scroll_to(acts[static_cast<std::size_t>(focus_)].row - height_ / 3);
}

void DocState::turn_fold(const std::string& key) {
    if (!turned_.erase(key)) turned_.insert(key);
    lay();
    top_ = std::clamp(top_, 0, last_top());
}

const document::Act* DocState::act_under(Cell c) const noexcept {
    const int a = layout_.act_at(top_ + c.y, c.x - left_);
    return a < 0 ? nullptr : &layout_.acts[static_cast<std::size_t>(a)];
}

const document::Act* DocState::focused() const noexcept {
    return focus_ < 0 || static_cast<std::size_t>(focus_) >= layout_.acts.size() ? nullptr : &layout_.acts[static_cast<std::size_t>(focus_)];
}

int DocState::line_under(Cell c) const noexcept {
    if (layout_.rows.empty()) return 0;
    return layout_.rows[static_cast<std::size_t>(std::clamp(top_ + c.y, 0, static_cast<int>(layout_.rows.size()) - 1))].line;
}

Element Document::view() const {
    return sized([self = *this](int w, int h) { return self.render(w, h); });
}

Element Document::render(int w, int h) const {
    const int tw = std::max(1, w - 1);
    state->show(*text, tw, h);
    const auto& all = state->layout().rows;
    std::vector<Element> rows;
    rows.reserve(static_cast<std::size_t>(h));
    int drawn = -1;   // the picture `ready` is, from the row above
    Pictures::Ready ready;
    for (int r = 0; r < h; ++r) {
        Runs row;
        std::vector<Element> parts;   // of a row a picture is in: what is left of it, it, ...
        int done = 0;                 // the cells they take
        const auto at = static_cast<std::size_t>(state->top() + r);
        if (at < all.size() && !all[at].segs.empty()) {
            row.pad(state->left());
            for (const auto& s : all[at].segs) {
                maya::Style st = s.style;
                if (s.act >= 0) {
                    const auto& a = state->layout().acts[static_cast<std::size_t>(s.act)];
                    // the terminal's own link too: a Ctrl+click opens it, wherever the program runs (it knows
                    // a few hundred addresses at most, so only what is on screen asks for one)
                    if (a.kind == document::Act::Kind::link && (a.to.starts_with("http://") || a.to.starts_with("https://") || a.to.starts_with("mailto:")))
                        st = st.with_link(maya::link_id(a.to));
                    if (selected && s.act == state->focus()) st = st + Face::doc_focus;
                }
                if (s.pic >= 0) {
                    if (std::exchange(drawn, s.pic) != s.pic) ready = state->picture(s.pic);
                    if (ready) {
                        const int cells = static_cast<int>(s.text.size());
                        done += row.width() + cells;
                        parts.push_back(std::exchange(row, Runs{}).element());
                        auto p = maya::picture(ready, st, s.slice);
                        p.width(maya::Dimension::fixed(cells)).height(maya::Dimension::fixed(1)).shrink(0.f);
                        parts.push_back(std::move(p).build());
                        continue;
                    }
                }
                row.add(s.text, st);
            }
        }
        row.pad_to(tw - done);
        if (parts.empty()) { rows.push_back(std::move(row).element()); continue; }
        parts.push_back(std::move(row).element());
        rows.push_back(maya::dsl::h(std::move(parts)).build());
    }
    using namespace maya::dsl;
    Element page = (v(std::move(rows)) | width(tw) | region(target::TextArea{window})).build();
    return maya::dsl::h(std::move(page), ScrollBar{
        .window = window,
        .total = static_cast<int>(all.size()),
        .top = state->top(),
        .rows = h,
        .ix = ix,
    }).build();
}

} // namespace eemacs::tui
