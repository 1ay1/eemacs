#include "editor/previews.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <eemacs/core/mouse.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/pages/pages.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/pages_panel/pages_panel.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/picture/picture.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/table/table.hpp>

#include "editor/backend.hpp"
#include "editor/pdf.hpp"
#include "editor/web_tab.hpp"

namespace eemacs::app {

namespace {

using eemacs::core::mouse::lisp_str;
using eemacs::gui::Pages;
using eemacs::gui::PagesPanel;
using eemacs::gui::PagesState;
using eemacs::gui::Table;
using eemacs::gui::TableState;
using mayag::Vec2;

[[nodiscard]] std::string id_of(WindowId w) { return std::to_string(std::to_underlying(w)); }
[[nodiscard]] std::string small_letters(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}
[[nodiscard]] Vec2 pane_of(const Window& w) { return w.vp.scroll ? w.vp.scroll->viewport : Vec2{}; }

/// What a pane showed is kept a while: another tab and back, and it is where it was.
template <class State>
struct Kept {
    WindowId                            window{};
    std::uint64_t                       buffer = 0;
    std::shared_ptr<State>              state;
    std::shared_ptr<mayag::ScrollState> scroll;
};
template <class State>
[[nodiscard]] Kept<State>& kept(std::vector<Kept<State>>& all, WindowId w, std::uint64_t buffer, std::size_t most) {
    const auto it = std::ranges::find_if(all, [&](const auto& k) { return k.window == w && k.buffer == buffer; });
    if (it != all.end()) std::rotate(it, it + 1, all.end());   // the last used is the last to go
    else {
        if (all.size() >= most) all.erase(all.begin());
        all.push_back({w, buffer, std::make_shared<State>(), std::make_shared<mayag::ScrollState>()});
    }
    return all.back();
}
std::vector<Kept<TableState>> g_tables;
std::vector<Kept<PagesState>> g_pages;

/// The process behind some pages, and what it was asked for.
struct Pdf {
    std::weak_ptr<PagesState>        of;
    std::string                      file;
    std::filesystem::file_time_type  written{};
    std::unique_ptr<pdf::Reader>     reader;
    std::set<int>                    drawing, wording, thumbing;   // on their way
    std::set<int>                    marked;             // the pages whose marks and fields are here
    int                              marks_to = 0;       // all before this are
    bool                             marking = false;
    int                              changing = 0;       // changes on their way into the file
    struct Marking { std::uint8_t what = 0; std::string says; PagesState::Spot from{}, to{}; };
    std::optional<Marking>           to_mark;            // once the words of all it is over are here
    bool                             seek = false;       // to `found`, once its page's words are here
    bool                             placed = false;     // it opened where it was left
    bool                             outlined = false, decided = false;   // its outline came; whether that shows by itself is settled
    bool                             told = false;       // what is known of the document was asked for
    std::vector<std::uint32_t>       handles;            // the textures it has
    std::string                      found_for;          // what `found` was worked out for
    std::string                      listed_for;         // and the panel's list of finds
    Vec2                             pane{};             // as it was, and what it showed
    PagesState::Place                at{};
    std::uint32_t                    part = 0;           // the texture of the last link looked into
};
std::vector<std::unique_ptr<Pdf>> g_pdfs;

[[nodiscard]] Pdf* pdf_of(const std::shared_ptr<PagesState>& s) {
    for (auto& p : g_pdfs) if (p->of.lock() == s) return p.get();
    return nullptr;
}

// ── where each file was left: a line each in a file of the state folder ──
struct Left { std::string file, how; };
constexpr std::size_t kMostLeft = 300;
constexpr const char* kPanel = "*panel";   // (no file's name: whether the reader last opened the panel or closed it, in any file)
std::mutex g_left_mu;            // (leaving writes them from the engine's thread)
std::vector<Left> g_left;        // this run's, the last used at the end
bool g_left_new = false;
std::chrono::steady_clock::time_point g_left_at{};

[[nodiscard]] std::filesystem::path left_file() {
    const char* state = std::getenv("XDG_STATE_HOME");
    const char* home = std::getenv("HOME");
    if (state != nullptr && *state == '/') return std::filesystem::path(state) / "eemacs" / "pages";
    return home != nullptr && *home != 0 ? std::filesystem::path(home) / ".local/state/eemacs/pages" : std::filesystem::path();
}
[[nodiscard]] std::vector<Left> read_left() {
    std::vector<Left> out;
    std::ifstream in(left_file());
    for (std::string line; std::getline(in, line) && out.size() < 4 * kMostLeft;)
        if (const auto tab = line.find('\t'); tab != std::string::npos) out.push_back({line.substr(tab + 1), line.substr(0, tab)});
    return out;
}
void write_left() {   // (g_left_mu held) with what another eemacs wrote since
    const auto to = left_file();
    if (!std::exchange(g_left_new, false) || to.empty()) return;
    auto all = read_left();
    std::erase_if(all, [](const Left& l) { return std::ranges::any_of(g_left, [&](const Left& n) { return n.file == l.file; }); });
    all.insert(all.end(), g_left.begin(), g_left.end());
    std::ranges::stable_partition(all, [](const Left& l) { return l.file != kPanel; });   // (never the one to go)
    if (all.size() > kMostLeft) all.erase(all.begin(), all.end() - static_cast<std::ptrdiff_t>(kMostLeft));
    std::error_code ec;
    std::filesystem::create_directories(to.parent_path(), ec);
    const std::filesystem::path fresh = to.string() + ".new";
    std::ofstream out(fresh, std::ios::trunc);
    for (const auto& l : all) out << l.how << '\t' << l.file << '\n';
    out.close();
    if (out) std::filesystem::rename(fresh, to, ec);
    g_left_at = std::chrono::steady_clock::now();
}
void leave(const PagesState& s, const mayag::ScrollState& scroll) {
    if (s.file.find_first_of("\t\n") != std::string::npos) return;
    const auto at = Pages::here(s, scroll);
    char how[160];
    std::snprintf(how, sizeof how, "%d %.1f %.4f %d %d %d %d %d %d %.0f %d", at.page, static_cast<double>(at.y), static_cast<double>(s.zoom), s.whole, static_cast<int>(s.side), s.single, s.turns, s.dark,
                  static_cast<int>(s.panel), static_cast<double>(s.panel_w), !s.chosen ? 0 : *s.chosen ? 1 : 2);
    std::lock_guard lk(g_left_mu);
    const auto it = std::ranges::find(g_left, s.file, &Left::file);
    if (it != g_left.end() && it->how == how) return;
    if (it != g_left.end()) g_left.erase(it);
    g_left.push_back({s.file, how});
    g_left_new = true;
    if (std::chrono::steady_clock::now() - g_left_at > std::chrono::seconds(3)) write_left();
}
[[nodiscard]] bool take_up(PagesState& s) {
    std::string how;
    {
        std::lock_guard lk(g_left_mu);
        for (const auto& l : read_left()) if (l.file == s.file) how = l.how;
        for (const auto& l : g_left) if (l.file == s.file) how = l.how;
    }
    int page = 0, whole = 0, side = 0, single = 0, turns = 0, dark = 0, panel = 0, chosen = 0;
    float y = 0, zoom = 0, wide = 0;
    if (std::sscanf(how.c_str(), "%d %f %f %d %d %d %d %d %d %f %d", &page, &y, &zoom, &whole, &side, &single, &turns, &dark, &panel, &wide, &chosen) < 10) return false;
    if (chosen != 0) s.chosen = chosen == 1;
    else panel = 0;   // (it had opened by itself: whether it does again is decided again)
    s.zoom = zoom > 0 ? std::clamp(zoom, Pages::kLeast, Pages::kMost) : 0.0f;
    s.whole = whole != 0, s.single = single != 0, s.dark = dark != 0, s.turns = turns & 3;
    s.side = static_cast<PagesState::Side>(std::clamp(side, 0, 2)), s.panel = static_cast<PagesState::Panel>(std::clamp(panel, 0, 5));
    s.panel_w = std::clamp(wide, PagesPanel::kLeast, PagesPanel::kMost);
    s.at = std::max(0, page);
    s.go = PagesState::Place{s.at, y, true};
    return true;
}

/// The reader opened the side panel, or closed it: so it is for this file, and for those never opened.
void choose_panel(PagesState& s) {
    s.chosen = s.panel != PagesState::Panel::none;
    std::lock_guard lk(g_left_mu);
    std::erase_if(g_left, [](const Left& l) { return l.file == kPanel; });
    g_left.push_back({kPanel, *s.chosen ? "open" : "closed"});
    g_left_new = true;
}
[[nodiscard]] bool panel_unwanted() {
    std::string how;
    std::lock_guard lk(g_left_mu);
    for (const auto& l : read_left()) if (l.file == kPanel) how = l.how;
    for (const auto& l : g_left) if (l.file == kPanel) how = l.how;
    return how == "closed";
}

/// Every place `find` is in the text, with the words around it.
[[nodiscard]] std::vector<eemacs::gui::PageFind> all_finds(const eemacs::core::Document& doc, const std::string& find) {
    std::vector<eemacs::gui::PageFind> out;
    int page = 0, nth = 0;
    for (int l = 0; l < doc.line_count() && !find.empty(); ++l) {
        const std::string line(doc.line(l)), low = small_letters(line);
        std::size_t seen = 0;
        const auto turn_pages = [&](std::size_t to) { for (; seen < to; ++seen) if (line[seen] == '\f') ++page, nth = 0; };
        for (std::size_t i = 0; (i = low.find(find, i)) != std::string::npos; i += find.size()) {
            turn_pages(i);
            std::size_t from = i > 24 ? i - 24 : 0;
            while (from > 0 && (static_cast<unsigned char>(line[from]) & 0xC0) == 0x80) --from;
            std::string says;
            for (const char c : std::string_view(line).substr(from, 120)) if (const bool blank = c == ' ' || c == '\f' || c == '\t'; !blank || (!says.empty() && says.back() != ' ')) says += blank ? ' ' : c;
            while (!says.empty() && (static_cast<unsigned char>(says.back()) & 0x80) != 0) says.pop_back();   // (perhaps half a letter)
            out.push_back({page, nth++, std::move(says)});
            if (out.size() >= 2000) return out;
        }
        turn_pages(line.size());
    }
    return out;
}

constexpr float kOwn = 4.0f / 3;   // a point is 4/3 of a pixel

/// To the row of pages before, or after.
void turn(PagesState& s, mayag::ScrollState& scroll, int by) {
    const int last = s.row(static_cast<int>(s.sizes.size()) - 1), row = s.row(s.single ? s.at : Pages::seen(s, scroll.viewport, scroll.offset.y + 2 * Pages::kGap).first);
    s.go = PagesState::Place{s.first(std::clamp(row + by, 0, last))};
}
/// Down by `dy`; a page at a time, past its end is the next one.
void move_by(PagesState& s, mayag::ScrollState& scroll, float dy) {
    const float end = std::max(0.0f, Pages::tall(s, scroll.viewport) - scroll.viewport.y), y = scroll.offset.y;
    if (s.single && (dy > 0 ? y >= end - 1 : y <= 1)) {
        const int row = s.row(s.at), to = std::clamp(row + (dy > 0 ? 1 : -1), 0, s.row(static_cast<int>(s.sizes.size()) - 1));
        if (to == row) return;
        s.at = s.first(to);
        Pages::put(s, scroll, {scroll.offset.x, dy > 0 ? 0.0f : 1e9f});
    } else Pages::put(s, scroll, {scroll.offset.x, y + dy});
}

void show_panel(PagesState& s, PagesState::Panel p) {
    if (s.panel != PagesState::Panel::none) s.last = s.panel;
    s.panel = p, s.panel_at = -1;
    s.panel_scroll->offset = {};
}

/// What a key, the bar or a menu says to do; false: nothing of the kind.
bool pages_do(Window& w, std::string_view what) {
    auto& s = *w.pages;
    auto& scroll = *w.vp.scroll;
    using Panel = PagesState::Panel;
    using Side = PagesState::Side;
    if (s.sizes.empty()) return false;
    const auto change = [&](auto f) { Pages::rescale(s, scroll, {scroll.viewport.x / 2, scroll.viewport.y / 3}, f); return true; };
    if (what == "width") return change([&] { s.zoom = 0, s.whole = false; });
    if (what == "whole") return change([&] { s.zoom = 0, s.whole = true; });
    if (what == "actual") return change([&] { s.zoom = kOwn, s.whole = false; });
    if (what == "single") return change([&] { s.single = !s.single; });
    if (what == "one" || what == "two" || what == "cover") return change([&] { s.side = what == "one" ? Side::one : what == "two" ? Side::two : Side::cover, s.relay(); });
    if (what == "right" || what == "left") {   // (what was at a place in the page is elsewhere now: its page, then)
        const int page = PagesPanel::page(s, scroll);
        s.turns = (s.turns + (what == "right" ? 1 : 3)) % 4;
        s.relay();
        s.go = PagesState::Place{page};
        return true;
    }
    if (what == "dark") { s.dark = !s.dark; return true; }
    if (what == "back" || what == "forward") { Pages::travel(s, scroll, what == "back"); return true; }
    if (what == "panel") {
        show_panel(s, s.panel != Panel::none ? Panel::none : s.last != Panel::none ? s.last : s.outline.empty() ? Panel::thumbs : Panel::outline);
        choose_panel(s);
        return true;
    }
    if (what == "next-chapter" || what == "previous-chapter") {
        if (const int i = PagesPanel::chapter_by(s, Pages::line(s, scroll), what == "next-chapter" ? 1 : -1); i >= 0) {
            const auto& h = s.outline[static_cast<std::size_t>(i)];
            Pages::jump(s, scroll, {h.page, h.y});
        } else g_engine->post(s.outline.empty() ? "(message \"This document has no contents list.\")" : what == "next-chapter" ? "(message \"This is the last chapter.\")" : "(message \"This is the first chapter.\")");
        return true;
    }
    return false;
}
/// The chapters, to pick one from: each heading with its depth and its page.
void ask_chapter(const Window& w) {
    const auto& s = *w.pages;
    std::string all;
    for (std::size_t i = 0; i < s.outline.size() && i < 5000; ++i)
        if (const auto& h = s.outline[i]; h.page >= 0) all += "(" + std::to_string(i) + " " + std::to_string(h.depth) + " " + lisp_str(h.title) + " " + lisp_str(s.label(h.page)) + ")";
    const int now = PagesPanel::chapter(s, Pages::line(s, *w.vp.scroll));
    g_engine->post("(eemacs-pages-chapters " + id_of(w.id) + " '(" + all + ") " + std::to_string(now) + ")");
}
void view_menu(Model& m, const Window& w) {
    const auto& s = *w.pages;
    std::string on = s.zoom == kOwn ? "actual" : s.zoom > 0 ? "" : s.whole ? "whole" : "width";
    on += s.side == PagesState::Side::one ? " one" : s.side == PagesState::Side::two ? " two" : " cover";
    if (s.single) on += " single";
    if (s.dark) on += " dark";
    if (s.panel != PagesState::Panel::none) on += " panel";
    if (!s.outline.empty()) on += " chapters";
    m.lisp_menu_title.reset();
    g_engine->post("(eemacs-pages-view-menu " + id_of(w.id) + " '(" + on + "))");
}
/// A row of the side panel clicked.
void panel_row(Window& w, std::uint32_t index) {
    auto& s = *w.pages;
    const auto i = static_cast<std::size_t>(index);
    using Panel = PagesState::Panel;
    if (s.panel == Panel::outline && i < s.outline.size()) {
        auto& h = s.outline[i];
        if (h.page < 0) h.open = !h.open;
        else Pages::jump(s, *w.vp.scroll, {h.page, h.y});
    } else if (s.panel == Panel::thumbs && i < s.sizes.size()) Pages::jump(s, *w.vp.scroll, {static_cast<int>(i)});
    else if (s.panel == Panel::marks) {
        const auto it = s.marks.find(static_cast<int>(index >> 12));
        if (const std::size_t k = index & 0xFFFu; it != s.marks.end() && k < it->second.size()) Pages::jump(s, *w.vp.scroll, {it->first, std::max(1.0f, it->second[k].at.origin.y)});
    } else if (s.panel == Panel::finds && i < s.finds.size()) {
        Pages::jump(s, *w.vp.scroll, {s.finds[i].page, 1.0f});
        s.found = PagesState::Spot{s.finds[i].page, s.finds[i].nth};
        if (Pdf* p = pdf_of(w.pages)) p->seek = true;
    } else if (s.panel == Panel::about && i < s.about.size()) {
        const auto& [name, value] = s.about[i];
        const auto nth = std::ranges::count_if(s.about.begin(), s.about.begin() + static_cast<std::ptrdiff_t>(i), [](const auto& a) { return a.first.empty(); });
        if (name.empty()) g_engine->post("(eemacs-pages-save-attached " + id_of(w.id) + " " + std::to_string(nth) + " " + lisp_str(value) + ")");
        else g_engine->post("(progn (kill-new " + lisp_str(value) + ") (message \"Copied\"))");
    }
}

/// The process, begun (again).
void start(Pdf& p) {
    p.drawing.clear(), p.wording.clear(), p.thumbing.clear(), p.marked.clear();
    p.marks_to = 0, p.changing = 0, p.marking = false, p.told = false, p.to_mark.reset();
    p.reader = std::make_unique<pdf::Reader>(p.file, [] { web::wake(); });
}
/// Something of the document changed, and the file with it.
void change(Window& w, const std::string& what) {
    if (Pdf* p = pdf_of(w.pages); p != nullptr && p->reader) ++p->changing, p->reader->ask(what);
}
/// What is selected, marked: a PagesInk's `what`, and the note with it.
void mark(Window& w, std::uint8_t what, std::string_view says = {}) {
    auto& s = *w.pages;
    if (!s.from || !s.to || *s.from == *s.to) return;
    const auto a = std::min(*s.from, *s.to), b = std::max(*s.from, *s.to);
    Pdf* p = pdf_of(w.pages);
    if (p == nullptr || !p->reader) return;
    bool all = true;   // (all is selected, and not all of it was looked at)
    for (int page = a.first; page <= b.first; ++page)
        if (!s.words.contains(page) && (all = false, p->wording.insert(page).second)) p->reader->ask("words " + std::to_string(page));
    if (!all) { p->to_mark = Pdf::Marking{what, std::string(says), *s.from, *s.to}; return; }
    const int kind = what == Pages::underline ? 10 : what == Pages::strike ? 12 : 9;
    const std::uint32_t ink = what < Pages::kInks.size() ? Pages::kInks[what] : kind == 9 ? Pages::kInks[0] : 0xE5383Bu;
    for (int page = a.first; page <= b.first; ++page) {
        const auto it = s.words.find(page);
        if (it == s.words.end() || !it->second) continue;
        std::string boxes;
        for (const auto& r : Pages::lines(*it->second, page == a.first ? a.second : 0, page == b.first ? b.second : static_cast<int>(it->second->boxes.size()))) {
            char one[120];
            std::snprintf(one, sizeof one, "%.2f,%.2f,%.2f,%.2f;", static_cast<double>(r.origin.x), static_cast<double>(r.origin.y), static_cast<double>(r.origin.x + r.size.x), static_cast<double>(r.origin.y + r.size.y));
            boxes += one;
        }
        if (!boxes.empty()) change(w, (a.first == b.first ? "mark " : "mark+ ") + std::to_string(page) + " " + std::to_string(kind) + " " + std::to_string(ink) + " x" + pdf::hex(page == a.first ? says : std::string_view{}) + " " + boxes);
    }
    if (a.first != b.first) change(w, "save " + std::to_string(a.first));   // (the file is written once)
    s.from.reset(), s.to.reset();
}
[[nodiscard]] const eemacs::gui::PageMark* mark_of(const PagesState& s, std::uint32_t link) {
    const auto it = s.marks.find(static_cast<int>(link >> 12));
    const std::size_t i = link & 0xFFFu;
    return it != s.marks.end() && i < it->second.size() ? &it->second[i] : nullptr;
}
/// Its note, to write or to change.
void ask_note(const Window& w, std::uint32_t link) {
    if (const auto* k = mark_of(*w.pages, link))
        g_engine->post("(eemacs-pages-note " + id_of(w.id) + " \"note\" " + lisp_str(k->note) + " " + lisp_str(std::to_string(link >> 12) + " " + std::to_string(k->index)) + ")");
}
void unmark(Window& w, std::uint32_t link) {
    if (const auto* k = mark_of(*w.pages, link)) change(w, "unmark " + std::to_string(link >> 12) + " " + std::to_string(k->index));
}

// ── forms ──
[[nodiscard]] eemacs::gui::PageField* field_of(PagesState& s, int page, int index) {
    const auto it = s.fields.find(page);
    return it != s.fields.end() && index >= 0 && static_cast<std::size_t>(index) < it->second.size() ? &it->second[static_cast<std::size_t>(index)] : nullptr;
}
void fill(Window& w, int page, const eemacs::gui::PageField& f, std::string_view to) { change(w, "fill " + std::to_string(page) + " " + std::to_string(f.id) + " " + pdf::hex(to)); }
/// The keys leave the field; what was typed there goes into the file.
void filled(Window& w) {
    auto& s = *w.pages;
    const auto t = std::exchange(s.filling, std::nullopt);
    if (auto* f = t ? field_of(s, t->page, t->index) : nullptr; f != nullptr && f->kind == 3 && t->text.text != t->was) {   // (not what the field says now: the same one on another page may have changed it)
        f->says = t->text.text, f->fresh = true;
        fill(w, t->page, *f, f->says);
    }
}
/// The keys go to a field.
void fill_in(Window& w, int page, int index) {
    auto& s = *w.pages;
    if (s.filling && s.filling->page == page && s.filling->index == index) return;
    filled(w);
    const auto* f = field_of(s, page, index);
    if (f == nullptr || f->fixed) return;
    s.from.reset(), s.to.reset();
    s.filling.emplace(PagesState::Filling{.page = page, .index = index});
    if (f->kind != 3) return;
    s.filling->text.multiline = f->lines;
    s.filling->text.set(s.filling->was = f->says);
    s.filling->text.select_all();
}
/// To the next field, or the one before: page by page, line by line. From none, to the first in sight.
void next_field(Window& w, int by) {
    auto& s = *w.pages;
    std::vector<std::pair<int, int>> all;
    for (const auto& [page, fields] : s.fields) {
        const auto from = static_cast<std::ptrdiff_t>(all.size());
        for (std::size_t i = 0; i < fields.size(); ++i) if (!fields[i].fixed) all.emplace_back(page, static_cast<int>(i));
        std::ranges::stable_sort(all.begin() + from, all.end(), {}, [&](const auto& k) { const auto& r = fields[static_cast<std::size_t>(k.second)].at; return std::pair{std::lround((r.origin.y + r.size.y / 2) / 8), r.origin.x}; });
    }
    if (all.empty()) return;
    const auto n = static_cast<int>(all.size());
    int to = 0;
    if (s.filling) to = (static_cast<int>(std::ranges::find(all, std::pair{s.filling->page, s.filling->index}) - all.begin()) + by + n) % n;
    else {
        const int page = Pages::here(s, *w.vp.scroll).page;
        while (to < n - 1 && all[static_cast<std::size_t>(to)].first < page) ++to;
    }
    const auto [page, index] = all[static_cast<std::size_t>(to)];
    fill_in(w, page, index);
    const Vec2 pane = pane_of(w);
    const auto* f = field_of(s, page, index);
    const mayag::Rect r = Pages::turned(f->at, s.sizes[static_cast<std::size_t>(page)], s.turns);
    const float y = Pages::place(s, pane, page).origin.y + r.origin.y * Pages::scale(s, pane) - w.vp.scroll->offset.y;
    if (y < 0 || y + r.size.y * Pages::scale(s, pane) > pane.y - 60 || (s.single && s.row(page) != s.row(s.at))) s.go = PagesState::Place{page, std::max(1.0f, f->at.origin.y)};
}
/// A box ticked, one of several chosen, a choice asked for (from a menu, at the pointer).
void press_field(Model& m, Window& w, int page, const eemacs::gui::PageField& f, bool menu) {
    if (f.kind == 1) fill(w, page, f, f.on ? "" : "1");
    else if (f.kind == 2 && !f.on) fill(w, page, f, "1");
    else if (f.kind == 4) {
        std::string all;
        for (const auto& c : f.choices) all += (all.empty() ? "" : " ") + lisp_str(c);
        if (menu) m.lisp_menu_title.reset();
        g_engine->post("(eemacs-pages-choose " + id_of(w.id) + " " + lisp_str(std::to_string(page) + " " + std::to_string(f.id)) + " '(" + all + ") " + lisp_str(f.says) + (menu ? " t)" : " nil)"));
    }
}
constexpr std::string_view kField = "\x02field";   // a paste into one
/// A key while a field has them; nullopt: it isn't for the field.
[[nodiscard]] std::optional<Cmd> field_key(Model& m, Window& w, const mayag::KeyEvent& k, bool command) {
    using K = mayag::Key;
    auto& s = *w.pages;
    const int page = s.filling->page;
    const auto* f = field_of(s, page, s.filling->index);
    if (f == nullptr) { s.filling.reset(); return std::nullopt; }
    const bool plain = !k.mods.ctrl && !k.mods.alt && !k.mods.super;
    if (plain && k.key == K::tab) return next_field(w, k.mods.shift ? -1 : 1), Cmd{};
    if (plain && k.key == K::escape) return s.filling.reset(), Cmd{};
    if (f->kind != 3) {
        if (!plain || (k.key != K::space && k.key != K::enter && (k.key != K::down || f->kind != 4))) return std::nullopt;
        return press_field(m, w, page, *f, false), Cmd{};
    }
    auto& t = s.filling->text;
    if (command && !k.mods.shift && !k.mods.alt) {
        if (k.key == K::v) return Cmd{mayag::ReadClipboard<Msg>{[](std::string text) -> Msg { return ShellPaste{std::string(kField), std::move(text), {}}; }}};
        if ((k.key == K::c || (k.key == K::x && t.has_selection())) && !f->secret) {
            if (t.has_selection()) g_engine->post("(kill-new " + lisp_str(std::string(t.selected())) + ")");
            if (k.key == K::x) t.delete_selection();
            return Cmd{};
        }
    }
    if ((plain && k.key == K::enter && !f->lines) || (command && (k.key == K::enter || k.key == K::s))) return filled(w), Cmd{};
    if (plain && k.key == K::space) return Cmd{};   // (its letter comes by itself)
    auto mods = k.mods;
    if (command && (k.key == K::left || k.key == K::right || k.key == K::backspace || k.key == K::del) && !mods.super) mods.ctrl = false, mods.alt = true;   // by words
    if (t.handle_key(k.key, mods)) return Cmd{};
    if (!plain && emacs_key(k)) filled(w);   // (another tab, quitting: what was typed is kept)
    return std::nullopt;
}

bool g_chord = false;   // a key that others follow (Ctrl+X) went to Lisp: the next is its

/// The buffer holds the document's text, a form feed before each page but the first.
[[nodiscard]] int page_of_line(const eemacs::core::Document& doc, int line) {
    int page = 0;
    for (int l = 0; l <= std::min(line, doc.line_count() - 1); ++l) page += static_cast<int>(std::ranges::count(doc.line(l), '\f'));
    return page;
}
/// Where the search is: which page, and which of the finds there. It left the
/// cursor on the one it is at, so only that page is looked through.
[[nodiscard]] std::optional<PagesState::Spot> found_at(const eemacs::core::Document& doc, const std::string& find, Pos point) {
    if (point.line < 0 || point.line >= doc.line_count()) return std::nullopt;
    int from = point.line;
    while (from > 0 && doc.line(from).find('\f') == std::string_view::npos) --from;
    int here = 0;
    for (int l = from; l <= point.line; ++l) {
        const std::string line = small_letters(std::string(doc.line(l)));
        std::size_t i = line.rfind('\f'), end = line.size();
        i = l == from && i != std::string::npos ? i + 1 : 0;
        if (l == point.line) {   // up to the cursor: it is in the match, or at its end
            int col = 0;
            for (end = 0; end < line.size() && col < point.col; ++end) col += (static_cast<unsigned char>(line[end]) & 0xC0) != 0x80;
            end = std::max(end, std::min<std::size_t>(end + 1, line.size()));
        }
        for (; (i = line.find(find, i)) != std::string::npos && i < end; i += find.size()) ++here;
    }
    if (here == 0) return std::nullopt;
    return PagesState::Spot{page_of_line(doc, point.line), here - 1};
}

void table_pick_found(const Model& m, Window& w) {
    auto& t = *w.table;
    const bool finding = m.snapshot && m.snapshot->find && w.id == m.selected;
    std::string find = finding ? small_letters(m.snapshot->find->query) : std::string();
    const int line = w.vp.point.line;
    if (t.view.sheet() && (line != t.find_line || find != t.find)) {
        if (t.find_line >= 0 ? line != t.find_line || !find.empty() : line > 0) t.view.pick_line(line, find);
        t.find_line = line;
    }
    t.find = std::move(find);
}

void edit_cell(const Window& w, const Table::Hit* at = nullptr) {
    const auto& v = w.table->view;
    if (!v.sheet() || v.sheet()->rows() <= 0) return;
    const int row = v.record(at ? at->row : v.row()), col = at ? at->col : v.col();
    const auto p = v.sheet()->place(row, col);
    std::vector<std::string_view> cells;
    v.sheet()->cells(row, cells);
    const int missing = p.there ? 0 : col - static_cast<int>(cells.size()) + 1;
    g_engine->post("(eemacs-table-edit " + id_of(w.id) + " " + std::to_string(p.line) + " " + std::to_string(p.col) + " " + std::to_string(p.length) + " " +
                   std::to_string(missing) + " " + lisp_str(std::string(1, v.sheet()->separator())) + " " + lisp_str(v.sheet()->cell(row, col)) + ")");
}
void table_menu(Model& m, const Window& w) {
    const auto& v = w.table->view;
    const int row = v.record(v.row()), col = v.col();
    const auto p = v.sheet()->place(row, col);
    std::vector<std::string_view> cells;
    v.sheet()->cells(row, cells);
    const int missing = p.there ? 0 : col - static_cast<int>(cells.size()) + 1;
    m.lisp_menu_title.reset();   // at the pointer
    g_engine->post("(eemacs-table-menu " + id_of(w.id) + " " + std::to_string(v.sheet()->line(row)) + " " + std::to_string(v.sheet()->lines(row)) + " " + std::to_string(p.col) + " " +
                   std::to_string(p.length) + " " + std::to_string(missing) + " " + lisp_str(std::string(1, v.sheet()->separator())) + " " + lisp_str(v.sheet()->cell(row, col)) + " " +
                   lisp_str(std::string(static_cast<std::size_t>(std::max(0, v.sheet()->columns() - 1)), v.sheet()->separator())) + " " + lisp_str(v.copied()) + ")");
}

/// The words of the pages have `at` (from the pane's corner) on them.
[[nodiscard]] Vec2 on_pages(const Window& w, Vec2 at) { return {at.x + w.vp.scroll->offset.x, at.y + w.vp.scroll->offset.y}; }

/// The page at `in` (from the pane's corner), and where on it, in its points.
[[nodiscard]] std::pair<int, Vec2> spot_at(const Window& w, Vec2 in) {
    const auto& s = *w.pages;
    const Vec2 pane = pane_of(w), at = on_pages(w, in);
    const int page = Pages::page_at(s, pane, at);
    const mayag::Rect r = Pages::place(s, pane, page);
    const float k = Pages::scale(s, pane);
    return {page, Pages::unturned({(at.x - r.origin.x) / k, (at.y - r.origin.y) / k}, s.sizes[static_cast<std::size_t>(page)], s.turns)};
}
[[nodiscard]] std::optional<std::pair<int, Vec2>> spot_under(const Model& m, const Window& w) {
    const auto it = m.text_rects.find(std::to_underlying(w.id));
    const auto& s = *w.pages;
    if (!m.pointer || s.sizes.empty() || it == m.text_rects.end() || !it->second.ready()) return std::nullopt;
    const Vec2 o = it->second.position.target(), pane = pane_of(w), in{m.pointer->x - o.x, m.pointer->y - o.y};
    if (in.x < 0 || in.y < 0 || in.x >= pane.x || in.y >= pane.y) return std::nullopt;
    return spot_at(w, in);
}
/// The words selected; of a page not looked at yet (all was selected), as the buffer has them.
[[nodiscard]] std::string chosen(const Window& w) {
    const auto& s = *w.pages;
    if (!s.from || !s.to || *s.from == *s.to) return {};
    const int a = std::min(*s.from, *s.to).first, b = std::max(*s.from, *s.to).first;
    int missing = 0;
    for (int page = a; page <= b; ++page) missing += !s.words.contains(page);
    if (missing == 0) return Pages::selected(s);
    std::string out;
    int page = 0;
    const auto& doc = w.vp.text->doc;
    for (int l = 0; l < doc.line_count() && page <= b; ++l) {
        for (const char c : doc.line(l)) if (c == '\f') ++page; else if (page >= a && page <= b) out += c;
        if (page >= a && page <= b) out += '\n';
    }
    return out;
}
void copy_chosen(const Window& w) {
    if (const std::string text = chosen(w); !text.empty()) g_engine->post("(progn (kill-new " + lisp_str(text) + ") (message \"Copied\"))");
}
void choose_all(PagesState& s) {
    if (!s.sizes.empty()) s.from = {0, 0}, s.to = {static_cast<int>(s.sizes.size()) - 1, 1 << 30};
}
/// A part of a page to the clipboard, sharp enough to print.
void copy_picture(Window& w, int page, const mayag::Rect& r) {
    const auto& s = *w.pages;
    Pdf* p = pdf_of(w.pages);
    if (p == nullptr || !p->reader || page < 0 || page >= static_cast<int>(s.sizes.size())) return;
    const int dpi = std::clamp(static_cast<int>(7900 * 72 / std::max({r.size.x, r.size.y, 1.0f})), 20, 200);
    p->reader->ask("clip " + std::to_string(page * 8 + s.turns * 2) + " " + std::to_string(dpi) + " " + std::to_string(r.origin.x) + " " + std::to_string(r.origin.y) + " " + std::to_string(r.origin.x + r.size.x) + " " + std::to_string(r.origin.y + r.size.y));
}
void copy_part(PagesState& s) {
    s.boxing = true, s.box.reset(), s.from.reset(), s.to.reset();
    g_engine->post("(message \"Drag over what to copy. Escape calls it off.\")");
}
[[nodiscard]] std::optional<std::uint32_t> mark_under(const Model& m, const Window& w) {
    const auto on = spot_under(m, w);
    const auto it = on ? w.pages->marks.find(on->first) : w.pages->marks.end();
    if (it == w.pages->marks.end()) return std::nullopt;
    for (std::size_t i = std::min<std::size_t>(it->second.size(), 1000); i-- > 0;)   // (the last is on top)
        if (it->second[i].at.contains(on->second)) return Pages::link(on->first, static_cast<int>(i));
    return std::nullopt;
}
/// The link under the pointer that leads into the document, if it rests on one.
[[nodiscard]] std::optional<std::uint32_t> link_under(const Model& m, const Window& w) {
    if (m.open_menu || m.preview_drag || (m.snapshot && (m.snapshot->minibuffer || m.snapshot->lisp_menu))) return std::nullopt;
    const auto& s = *w.pages;
    const auto on = spot_under(m, w);
    const auto words = on ? s.words.find(on->first) : s.words.end();
    if (words == s.words.end() || !words->second) return std::nullopt;
    const auto& links = words->second->links;
    for (std::size_t i = 0; i < std::min<std::size_t>(links.size(), 1000); ++i)
        if (links[i].page >= 0 && links[i].page < static_cast<int>(s.sizes.size()) && links[i].at.contains(on->second)) return Pages::link(on->first, static_cast<int>(i));
    return std::nullopt;
}
/// Resting on a link shows where it leads.
void peek(const Model& m, const Window& w, Pdf& p) {
    auto& s = *w.pages;
    const auto on = link_under(m, w);
    if (!on) { s.peek.reset(); return; }
    if (s.peek && s.peek->link == *on) return;
    const auto& to = s.words.find(static_cast<int>(*on >> 12))->second->links[*on & 0xFFFu];
    const Vec2 size = s.sizes[static_cast<std::size_t>(to.page)];
    const float tall = std::min(size.y, size.x * Pages::kPeek.y / Pages::kPeek.x), y = std::clamp(to.y - 12, 0.0f, size.y - tall), dpi = mayag::ctx().dpi_scale;
    s.peek = PagesState::Peek{.link = *on, .page = to.page, .y = y};
    p.reader->ask("part " + std::to_string(to.page * 8 + (s.dark ? 1 : 0)) + " " + std::to_string(std::lround(Pages::kPeek.x * dpi)) + " " + std::to_string(std::lround(Pages::kPeek.x * dpi * tall / size.x)) +
                  " 0 " + std::to_string(y) + " " + std::to_string(size.x) + " " + std::to_string(y + tall));
}

} // namespace

void table_open(Model& m, Window& w, const eemacs::core::BufferView& b, const Window*) {
    auto& k = kept(g_tables, w.id, b.id, 16);
    w.table = k.state;
    w.vp.scroll = k.scroll;
    w.table->view.show(b.doc, b.name, [] { web::wake(); });
    table_pick_found(m, w);
}

void pages_open(Model&, Window& w, const eemacs::core::BufferView& b, const Window*) {
    auto& k = kept(g_pages, w.id, b.id, 6);
    w.pages = k.state;
    w.vp.scroll = k.scroll;
    std::error_code ec;
    const auto written = std::filesystem::last_write_time(b.file, ec);
    Pdf* p = pdf_of(k.state);
    if (p != nullptr && p->file == b.file && (ec || p->written == written || p->changing > 0)) return;
    if (p == nullptr) {
        g_pdfs.push_back(std::make_unique<Pdf>());
        p = g_pdfs.back().get();
        p->of = k.state;
    }
    // new, or written again (LaTeX ran): what is on screen stays until the new pages come
    p->file = k.state->file = b.file;
    if (k.state->sizes.empty()) p->placed = take_up(*k.state);
    p->written = written;
    start(*p);
}

void previews_decorate(const Model& m, Window& w) {
    if (w.table) table_pick_found(m, w);
    if (!w.pages) return;
    auto& s = *w.pages;
    Pdf* p = pdf_of(w.pages);
    const Vec2 pane = pane_of(w);
    if (p == nullptr || !p->reader || s.sizes.empty() || pane.x <= 0) return;
    if (s.filling && w.id == m.selected) s.filling->seen = true;
    else if (s.filling && s.filling->seen) filled(w);   // (another pane has the keys)
    // what Find is at, or a page asked for: point is in its text
    const auto* f = m.snapshot && m.snapshot->find && w.id == m.selected ? &*m.snapshot->find : nullptr;
    const bool listed = s.panel == PagesState::Panel::finds;
    s.find = f != nullptr ? small_letters(f->query) : listed ? s.finds_for : std::string();
    if (const std::string of = s.find + "\n" + std::to_string(w.vp.text->doc.line_count()); listed && f != nullptr && of != p->listed_for) {
        p->listed_for = of;
        s.finds_for = s.find;
        s.finds = all_finds(w.vp.text->doc, s.find);
        s.panel_scroll->offset = {};
    }
    const std::string now = (f != nullptr ? s.find + "\n" + std::to_string(f->current) : std::string()) + "\n" + std::to_string(w.vp.point.line) + (f != nullptr ? ":" + std::to_string(w.vp.point.col) : std::string());
    if (now != p->found_for) {
        const bool first = p->found_for.empty();
        p->found_for = now;
        s.found.reset();
        if (f != nullptr && !s.find.empty() && f->current > 0) s.found = found_at(w.vp.text->doc, s.find, w.vp.point);
        if (s.found) s.go = PagesState::Place{s.found->first, 1.0f}, p->seek = true;
        else if (f == nullptr && (!first || (w.vp.point.line > 0 && !p->placed))) s.go = PagesState::Place{page_of_line(w.vp.text->doc, w.vp.point.line)};
    }
    if (s.found && p->seek) {   // to its line, once the page's words are here
        const auto it = s.words.find(s.found->first);
        if (it != s.words.end() && it->second && !s.find.empty()) {
            p->seek = false;
            const std::string low = small_letters(it->second->text);
            std::size_t at = std::string::npos;
            for (int i = 0; i <= s.found->second; ++i) {
                const std::size_t next = low.find(s.find, at == std::string::npos ? 0 : at + s.find.size());
                if (next == std::string::npos) break;
                at = next;
            }
            if (at != std::string::npos) {
                const auto i = static_cast<std::size_t>(std::ranges::lower_bound(it->second->starts, at) - it->second->starts.begin());
                if (i < it->second->boxes.size()) s.go = PagesState::Place{s.found->first, std::max(1.0f, it->second->boxes[i].origin.y)};
            }
        }
    }
    if (p->outlined && !p->decided) {   // a contents list shows by itself where there is room, unless the reader closes them
        p->decided = true;
        if (!s.chosen && s.panel == PagesState::Panel::none && !s.outline.empty() && pane.x >= 900 && !panel_unwanted()) show_panel(s, PagesState::Panel::outline);
    }
    // the pages in sight, then the ones a page away, two at a time: those a
    // fling went past are never drawn
    const float dpi = mayag::ctx().dpi_scale;
    // (a pane of another width has pages of another height: the same words stay at its top)
    if (p->pane.x > 0 && (p->pane.x != pane.x || p->pane.y != pane.y) && !s.go) s.go = p->at;
    Pages::arrive(s, *w.vp.scroll);
    p->pane = pane, p->at = Pages::here(s, *w.vp.scroll);
    leave(s, *w.vp.scroll);
    const auto [first, last] = Pages::seen(s, pane, w.vp.scroll->offset.y);
    const int look = s.look();
    s.inks = !m.preview_drag;   // (once the drag that selects is over)
    std::vector<int> want;
    for (int i = first; i <= last; ++i) want.push_back(i);
    for (const int i : {last + 1, first - 1, last + 2}) if (i >= 0 && i < static_cast<int>(s.sizes.size())) want.push_back(i);
    for (const int i : want) {
        if (!p->wording.contains(i) && !s.words.contains(i)) p->wording.insert(i), p->reader->ask("words " + std::to_string(i));
        if (p->drawing.size() >= 2 || p->drawing.contains(i)) continue;
        const mayag::Rect r = Pages::place(s, pane, i);
        const float fit = std::min(1.0f, 6000.0f / std::max({r.size.x * dpi, r.size.y * dpi, 1.0f}));
        const int pw = std::max(1, static_cast<int>(std::lround(r.size.x * dpi * fit))), ph = std::max(1, static_cast<int>(std::lround(r.size.y * dpi * fit)));
        if (const auto it = s.shots.find(i); it != s.shots.end() && it->second.w == pw && it->second.h == ph && it->second.look == look) continue;
        p->drawing.insert(i);
        p->reader->ask("draw " + std::to_string(i * 8 + look) + " " + std::to_string(pw) + " " + std::to_string(ph));
    }
    using Panel = PagesState::Panel;
    peek(m, w, *p);
    PagesPanel::follow(s, PagesPanel::page(s, *w.vp.scroll));
    if (s.panel == Panel::thumbs && p->drawing.empty()) {
        const auto [from, to] = PagesPanel::seen(s, std::max(300.0f, s.panel_scroll->viewport.y));
        for (int i = std::max(0, from); i <= to && p->thumbing.size() < 2; ++i) {
            if (const auto it = s.thumbs.find(i); p->thumbing.contains(i) || (it != s.thumbs.end() && it->second.w > 0 && it->second.look == look)) continue;
            const Vec2 z = PagesPanel::thumb(s, i);
            p->thumbing.insert(i);
            p->reader->ask("thumb " + std::to_string(i * 8 + look) + " " + std::to_string(std::lround(z.x * dpi)) + " " + std::to_string(std::lround(z.y * dpi)));
        }
    }
    if (s.panel == Panel::about && !std::exchange(p->told, true)) p->reader->ask("about");
    // the marks and fields in sight; all of them, a few pages at a time, for the panel's list and for Tab through a form
    if (const int n = static_cast<int>(s.sizes.size()); !p->marking) {
        while (p->marks_to < n && p->marked.contains(p->marks_to)) ++p->marks_to;
        int from = -1;
        for (int i = first; i <= last && from < 0; ++i) if (!p->marked.contains(i)) from = i;
        const bool here = from >= 0;
        if (!here && (s.panel == Panel::marks || !s.fields.empty()) && p->marks_to < n) from = p->marks_to;
        if (from >= 0) p->marking = true, p->reader->ask("marks " + std::to_string(from) + (here ? " 1" : " 40"));
    }
}

Cmd pages_settle(Model& m) {
    for_each_window(m.tree, [&](Window& w) {   // a large table's rows are here, or sorted
        if (w.table) w.table->view.show(w.vp.text->doc, w.buffer.name, [] { web::wake(); });
    });
    std::vector<Cmd> cmds;
    for (auto& p : g_pdfs) {
        const auto s = p->of.lock();
        if (!s) {
            m.pictures_done.insert(m.pictures_done.end(), p->handles.begin(), p->handles.end());
            p->handles.clear();
            continue;
        }
        if (!p->reader) continue;
        for (pdf::Said& x : p->reader->settle()) {
            using What = pdf::Said::What;
            if (x.what == What::sizes) {
                if (x.sizes.empty() && !s->sizes.empty()) continue;   // (half written: the next change brings it)
                s->why = std::move(x.why);
                s->words.clear(), s->marks.clear(), s->fields.clear(), s->labels.clear();
                for (auto* all : {&s->shots, &s->thumbs}) for (auto& [page, shot] : *all) shot.w = shot.h = 0;   // (shown until drawn anew)
                s->resize(std::move(x.sizes));
                if (!s->sizes.empty()) p->reader->ask("outline");
            } else if (x.what == What::locked) {
                s->why = "locked";
                for_each_window(m.tree, [&](const Window& w) { if (w.pages == s) g_engine->post("(eemacs-pages-password " + id_of(w.id) + (x.page > 0 ? " t)" : " nil)")); });
            } else if (x.what == What::labels) s->labels = std::move(x.labels);
            else if (x.what == What::outline) {
                std::vector<bool> open;
                for (const auto& h : s->outline) open.push_back(h.open);
                s->outline = std::move(x.outline);
                p->outlined = true;
                if (open.size() == s->outline.size()) for (std::size_t i = 0; i < open.size(); ++i) s->outline[i].open = open[i];   // (written again: what was unfolded stays)
            } else if (x.what == What::marks) {
                p->marking = false;
                for (int i = 0; i < std::max(1, x.w); ++i) {
                    const int page = x.page + i;
                    const auto at = static_cast<std::size_t>(i);
                    p->marked.insert(page);
                    if (at < x.marks.size() && !x.marks[at].empty()) s->marks[page] = std::move(x.marks[at]);
                    else s->marks.erase(page);
                    if (at < x.fields.size() && !x.fields[at].empty()) s->fields[page] = std::move(x.fields[at]);
                    else s->fields.erase(page);
                }
                if (auto& t = s->filling; t && t->text.text == t->was)   // nothing typed yet: it says what its twin was given
                    if (const auto* f = field_of(*s, t->page, t->index); f != nullptr && f->kind == 3 && f->says != t->was) t->text.set(t->was = f->says), t->text.select_all();
            } else if (x.what == What::changed) {
                p->changing = std::max(0, p->changing - 1);
                if (!x.why.empty()) g_engine->post("(message \"%s\" " + lisp_str("That couldn't be saved. " + x.why + ".") + ")");
                if (x.w == 1 && !x.why.empty()) { start(*p); break; }   // (its process has what the file hasn't)
                p->marked.erase(x.page), p->marks_to = std::min(p->marks_to, x.page);
                if (x.w != 1) continue;
                std::error_code ec;
                p->written = std::filesystem::last_write_time(p->file, ec);
                const bool form = s->fields.contains(x.page);   // (what is filled in on one page may be on others too)
                if (form) p->marked.clear(), p->marks_to = 0;
                for (auto* all : {&s->shots, &s->thumbs}) for (auto& [page, shot] : *all) if (form || page == x.page) shot.w = shot.h = 0;
            } else if (x.what == What::about) {
                s->about.clear();
                for (std::size_t i = 0, e; i < x.why.size(); i = e + 1) {
                    e = std::min(x.why.find('\n', i), x.why.size());
                    const std::string line = x.why.substr(i, e - i);
                    if (const auto tab = line.find('\t'); tab != std::string::npos) s->about.emplace_back(line.substr(0, tab), line.substr(tab + 1));
                }
            } else if (x.what == What::extracted) {
                g_engine->post("(message \"%s\" " + lisp_str(x.why.empty() ? "Saved." : "It isn't saved. " + x.why + ".") + ")");
            } else if (x.what == What::ended) {
                if (s->sizes.empty()) s->why = std::move(x.why);
            } else if (x.what == What::clip) {
                g_engine->post(x.why.empty() ? "(message \"That couldn't be copied.\")" : "(message \"Copied as a picture\")");
                if (!x.why.empty()) cmds.push_back(Cmd{mayag::WriteClipboardData{{{"image/png", std::move(x.why)}}}});
            } else if (x.what == What::words) {
                p->wording.erase(x.page);
                s->words[x.page] = std::move(x.words);
                if (!p->to_mark || !p->wording.empty()) continue;
                const auto k = *std::exchange(p->to_mark, std::nullopt);   // (what is selected now may be something else)
                if (s->from != k.from || s->to != k.to) continue;
                if (Window* w = nullptr; (for_each_window(m.tree, [&](Window& one) { if (one.pages == s) w = &one; }), w)) mark(*w, k.what, k.says);
            } else if (x.what == What::part) {
                if (!s->peek || s->peek->page != x.page || s->peek->shot.w != 0) continue;   // (the pointer went on)
                mayag::ImageData d{.rgba = std::move(x.rgba), .width = x.w, .height = x.h};
                if (!d.valid()) continue;
                if (p->part != 0) m.pictures_done.push_back(p->part), std::erase(p->handles, p->part);
                p->handles.push_back(p->part = m.next_picture++);
                s->peek->shot = {p->part, x.w, x.h, x.look};
                cmds.push_back(mayag::upload(p->part, std::move(d)));
            } else if (x.what == What::drawn || x.what == What::thumb) {
                const bool small = x.what == What::thumb;
                auto& all = small ? s->thumbs : s->shots;
                (small ? p->thumbing : p->drawing).erase(x.page);
                auto& shot = all[x.page];
                shot.w = x.w, shot.h = x.h, shot.look = x.look;
                mayag::ImageData d{.rgba = std::move(x.rgba), .width = x.w, .height = x.h};
                if (!d.valid()) continue;
                if (shot.handle == 0) p->handles.push_back(shot.handle = m.next_picture++);
                cmds.push_back(mayag::upload(shot.handle, std::move(d)));
                // pages far from here give their textures back
                if (all.size() > (small ? 80u : 14u)) {
                    const auto far = std::ranges::max_element(all, {}, [&](const auto& q) { return std::abs(q.first - x.page); });
                    if (far->second.handle != 0) m.pictures_done.push_back(far->second.handle), std::erase(p->handles, far->second.handle);
                    all.erase(far);
                }
            }
        }
    }
    std::erase_if(g_pdfs, [](const auto& p) { return p->of.expired(); });
    return Cmd::batch(std::move(cmds));
}

bool preview_press(Model& m, const Target& t, Vec2 local, mayag::MouseButton button, mayag::Mods mods) {
    if (const auto* link = std::get_if<target::DocLink>(&t)) {
        const Window* w = window(m, link->window);
        return w != nullptr && w->pages != nullptr;   // (a click)
    }
    if (const auto* e = std::get_if<target::PagesEdge>(&t)) {
        if (Window* w = window(m, e->window); w != nullptr && w->pages) w->pages->edge = w->pages->panel_w, m.preview_drag = Model::PreviewDrag{w->id, local};
        return true;
    }
    if (std::holds_alternative<target::PagesRow>(t) || std::holds_alternative<target::PagesFold>(t) || std::holds_alternative<target::PagesGround>(t)) return true;   // (clicks)
    if (std::holds_alternative<target::PagesInk>(t)) return true;   // (a click)
    if (const auto* k = std::get_if<target::PagesField>(&t)) {
        Window* w = window(m, k->window);
        if (w == nullptr || !w->pages || button != mayag::MouseButton::left) return true;
        auto& s = *w->pages;
        if (w->id != m.selected) g_engine->post("(eemacs-focus-pane " + id_of(w->id) + ")");
        fill_in(*w, static_cast<int>(k->index >> 12), static_cast<int>(k->index & 0xFFFu));
        if (const auto* f = s.filling ? field_of(s, s.filling->page, s.filling->index) : nullptr; f != nullptr && f->kind == 3)
            s.filling->text.anchor = s.filling->text.caret = Pages::typed_at(mayag::ctx(), m.look, *f, s.filling->text, Pages::scale(s, pane_of(*w)), local);
        return true;
    }
    if (const auto* k = std::get_if<target::PagesMark>(&t)) {   // the page under it is pressed
        const Window* w = window(m, k->window);
        const auto* at = w != nullptr && w->pages ? mark_of(*w->pages, k->index) : nullptr;
        if (at == nullptr) return true;
        const auto page = static_cast<std::size_t>(k->index >> 12);
        const Vec2 pane = pane_of(*w);
        const mayag::Rect r = Pages::place(*w->pages, pane, static_cast<int>(page)), a = Pages::turned(at->at, w->pages->sizes[page], w->pages->turns);
        const float by = Pages::scale(*w->pages, pane);
        return preview_press(m, target::TextArea{k->window}, {r.origin.x + a.origin.x * by - w->vp.scroll->offset.x + local.x, r.origin.y + a.origin.y * by - w->vp.scroll->offset.y + local.y}, button, mods);
    }
    const auto* ta = std::get_if<target::TextArea>(&t);
    Window* w = ta ? window(m, ta->window) : nullptr;
    if (w == nullptr || (!w->table && !w->pages)) return false;
    if (w->id != m.selected) g_engine->post("(eemacs-focus-pane " + id_of(w->id) + ")");
    const Vec2 pane = pane_of(*w);
    if (w->pages) {
        w->pages->edge.reset();
        filled(*w);
        if (w->pages->boxing && button == mayag::MouseButton::left) {
            if (w->pages->sizes.empty()) return true;
            const auto [page, at] = spot_at(*w, local);
            w->pages->box_from = at, w->pages->box = {page, mayag::Rect{at, {0, 0}}};
            m.preview_drag = Model::PreviewDrag{w->id, local};
        } else if (button == mayag::MouseButton::left) {
            const auto at = Pages::letter(*w->pages, pane, on_pages(*w, local));
            if (at && mods.shift && w->pages->from) w->pages->to = at;
            else w->pages->from = w->pages->to = at;
            m.preview_drag = Model::PreviewDrag{w->id, local};
        } else if (button == mayag::MouseButton::right) {
            m.lisp_menu_title.reset();
            w->pages->pressed = spot_under(m, *w);
            const auto on = mark_under(m, *w);
            const auto* k = on ? mark_of(*w->pages, *on) : nullptr;
            g_engine->post("(eemacs-pages-menu " + id_of(w->id) + " " + (chosen(*w).empty() ? "nil" : "t") + (w->pages->outline.empty() ? " nil" : " t") + (k == nullptr ? std::string() : " " + lisp_str(std::to_string(*on >> 12) + " " + std::to_string(k->index)) + " " + lisp_str(k->note)) + ")");
        }
        return true;
    }
    auto& s = *w->table;
    const auto hit = Table::at(s, m.look, pane, local);
    using K = Table::Hit::Kind;
    using H = TableState::Hold;
    s.hold = H::none;
    s.at = local;
    if (button == mayag::MouseButton::right) {
        if (hit.kind != K::cell && hit.kind != K::number) return true;
        const auto r = s.view.chosen();
        if (hit.kind == K::number) s.view.pick(hit.row, 0);
        else if (hit.row < r.top || hit.row > r.bottom || hit.col < r.left || hit.col > r.right) s.view.pick(hit.row, hit.col);
        (void)s.view.take_reveal();
        table_menu(m, *w);
        return true;
    }
    if (button != mayag::MouseButton::left) return true;
    switch (hit.kind) {
        case K::cell:
            if (mods.shift) s.view.extend(hit.row, hit.col);
            else s.view.pick(hit.row, hit.col);
            (void)s.view.take_reveal();   // (it is under the pointer: nothing moves)
            s.hold = H::cells;
            break;
        case K::number:   // the row
            s.view.pick(hit.row, s.view.sheet()->columns() - 1);
            s.view.extend(hit.row, 0);
            (void)s.view.take_reveal();
            break;
        case K::edge: s.hold = H::edge, s.column = hit.col, s.was = static_cast<float>(s.view.width(hit.col)); break;
        case K::down: case K::across: {
            s.hold = hit.kind == K::down ? H::down : H::across;
            // what it is of its whole way: a drag adds to that
            TableState end;
            end.view = s.view;
            end.top = 1e12, end.left = 1e12f;
            Table::scroll_by(end, m.look, pane, {});
            s.was = hit.kind == K::down ? static_cast<float>(s.top / std::max(1e-9, end.top)) : s.left / std::max(1e-6f, end.left);
            break;
        }
        default: break;
    }
    m.preview_drag = Model::PreviewDrag{w->id, local};
    return true;
}

bool preview_drag(Model& m, const mayag::Dragged& g) {
    if (!m.preview_drag) return false;
    Window* w = window(m, m.preview_drag->window);
    if (w == nullptr || (!w->table && !w->pages)) return false;
    const Vec2 pane = pane_of(*w), at{m.preview_drag->from.x + g.travel.x(), m.preview_drag->from.y + g.travel.y()};
    // past the edge what is under it comes along
    const float over = at.y < 0 ? at.y : at.y > pane.y ? at.y - pane.y : 0.0f, side = at.x < 0 ? at.x : at.x > pane.x ? at.x - pane.x : 0.0f;
    if (w->pages && w->pages->edge) {
        w->pages->panel_w = std::clamp(*w->pages->edge + g.travel.x(), PagesPanel::kLeast, PagesPanel::kMost);
        return true;
    }
    if (w->pages && w->pages->box) {   // (it ends where its page does)
        auto& s = *w->pages;
        const auto page = static_cast<std::size_t>(s.box->first);
        const mayag::Rect r = Pages::place(s, pane, s.box->first);
        const float k = Pages::scale(s, pane);
        const Vec2 to = on_pages(*w, at), size = s.sizes[page], p = Pages::unturned({(to.x - r.origin.x) / k, (to.y - r.origin.y) / k}, size, s.turns);
        s.box->second = mayag::Rect::from_bounds({std::clamp(s.box_from.x, 0.0f, size.x), std::clamp(s.box_from.y, 0.0f, size.y)}, {std::clamp(p.x, 0.0f, size.x), std::clamp(p.y, 0.0f, size.y)});
        return true;
    }
    if (w->pages) {
        if (over != 0) w->vp.scroll->scroll_by({0, -over * 0.25f});
        if (const auto to = Pages::letter(*w->pages, pane, on_pages(*w, {at.x, std::clamp(at.y, 0.0f, pane.y)})); to && w->pages->from) w->pages->to = to;
        return true;
    }
    auto& s = *w->table;
    using H = TableState::Hold;
    switch (s.hold) {
        case H::edge: s.view.set_width(s.column, Table::widened(m.look, s.was, g.travel.x())); break;
        case H::down: Table::drag_thumb(s, m.look, pane, true, s.was, g.travel.y()); break;
        case H::across: Table::drag_thumb(s, m.look, pane, false, s.was, g.travel.x()); break;
        case H::cells: {
            if (over != 0 || side != 0) Table::scroll_by(s, m.look, pane, {-side * 0.25f, -over * 0.25f});
            const Vec2 in{std::clamp(at.x, 0.0f, pane.x - 16), std::clamp(at.y, 40.0f, pane.y - 44)};
            if (const auto h = Table::at(s, m.look, pane, in); h.kind == Table::Hit::Kind::cell) {
                if (h.row != s.view.row() || h.col != s.view.col()) s.view.extend(h.row, h.col);
                (void)s.view.take_reveal();
            }
            break;
        }
        default: break;
    }
    return true;
}

void pages_release(Model& m) {
    Window* w = m.preview_drag ? window(m, m.preview_drag->window) : nullptr;
    if (w == nullptr || !w->pages || !w->pages->box) return;
    const auto [page, r] = *std::exchange(w->pages->box, std::nullopt);
    if (r.size.x < 3 || r.size.y < 3) return;   // (a click: still to be dragged)
    w->pages->boxing = false;
    copy_picture(*w, page, r);
}

bool pages_paste(Model& m, const ShellPaste& p) {
    if (p.name != kField) return false;
    if (Window* w = window(m, m.selected); w != nullptr && w->pages && w->pages->filling) w->pages->filling->text.insert(p.text);
    return true;
}

bool preview_click(Model& m, const Target& t, Vec2 local, int count, mayag::MouseButton button) {
    if (const auto* k = std::get_if<target::PagesField>(&t)) {
        Window* w = window(m, k->window);
        const int page = static_cast<int>(k->index >> 12);
        const auto* f = w != nullptr && w->pages && button == mayag::MouseButton::left ? field_of(*w->pages, page, static_cast<int>(k->index & 0xFFFu)) : nullptr;
        if (f == nullptr || f->fixed) return true;
        if (f->kind != 3) press_field(m, *w, page, *f, true);
        else if (count == 2 && w->pages->filling) w->pages->filling->text.select_word();
        else if (count == 3 && w->pages->filling) w->pages->filling->text.select_all();
        return true;
    }
    if (const auto* l = std::get_if<target::DocLink>(&t)) {
        Window* w = window(m, l->window);
        if (w == nullptr || !w->pages) return false;
        const auto it = w->pages->words.find(static_cast<int>(l->index >> 12));
        const auto i = static_cast<std::size_t>(l->index & 0xFFFu);
        if (button != mayag::MouseButton::left || it == w->pages->words.end() || !it->second || i >= it->second->links.size()) return true;
        const auto& to = it->second->links[i];
        if (to.page >= 0) Pages::jump(*w->pages, *w->vp.scroll, {to.page, to.y});
        else if (to.to.starts_with("http:") || to.to.starts_with("https:") || to.to.starts_with("mailto:")) g_engine->post("(eemacs-follow-link " + lisp_str(to.to) + " " + id_of(w->id) + ")");
        return true;
    }
    if (const auto* i = std::get_if<target::PagesInk>(&t)) {
        Window* w = window(m, i->window);
        if (w == nullptr || !w->pages || button != mayag::MouseButton::left) return true;
        if (i->what == Pages::copy) copy_chosen(*w);
        else if (i->what == Pages::note) g_engine->post("(eemacs-pages-note " + id_of(w->id) + " \"mark-note\")");
        else mark(*w, i->what);
        return true;
    }
    if (const auto* k = std::get_if<target::PagesMark>(&t)) {
        Window* w = window(m, k->window);
        if (w == nullptr || !w->pages || button != mayag::MouseButton::left) return true;
        if (const auto* at = mark_of(*w->pages, k->index); at != nullptr && count == 1 && at->kind == 1 && !Pages::selected(*w->pages).size()) ask_note(*w, k->index);
        else if (count >= 2) return preview_click(m, target::TextArea{k->window}, {m.preview_drag ? m.preview_drag->from : local}, count, button);
        return true;
    }
    if (const auto* r = std::get_if<target::PagesRow>(&t)) {
        if (Window* w = window(m, r->window); w != nullptr && w->pages && button == mayag::MouseButton::left) {
            if (w->id != m.selected) g_engine->post("(eemacs-focus-pane " + id_of(w->id) + ")");
            panel_row(*w, r->index);
        }
        return true;
    }
    if (const auto* f = std::get_if<target::PagesFold>(&t)) {
        if (Window* w = window(m, f->window); w != nullptr && w->pages && f->index < w->pages->outline.size()) w->pages->outline[f->index].open = !w->pages->outline[f->index].open;
        return true;
    }
    if (const auto* e = std::get_if<target::PagesEdge>(&t)) {
        if (Window* w = window(m, e->window); w != nullptr && w->pages && count == 2) w->pages->panel_w = PagesState{}.panel_w;
        return true;
    }
    if (std::holds_alternative<target::PagesGround>(t)) return true;
    if (const auto* a = std::get_if<target::PaneAct>(&t); a && a->what >= Do::pages_panel && a->what <= Do::pages_view) {
        Window* w = window(m, a->window);
        if (w == nullptr || !w->pages || button != mayag::MouseButton::left) return true;
        if (a->what == Do::pages_panel) pages_do(*w, "panel");
        else if (a->what == Do::pages_back) pages_do(*w, "back");
        else if (a->what == Do::pages_view) view_menu(m, *w);
        else if (a->what == Do::pages_chapter) ask_chapter(*w);
        else {
            show_panel(*w->pages, static_cast<PagesState::Panel>(static_cast<int>(a->what) - static_cast<int>(Do::pages_panel)));
            choose_panel(*w->pages);
        }
        return true;
    }
    const auto* ta = std::get_if<target::TextArea>(&t);
    Window* w = ta ? window(m, ta->window) : nullptr;
    if (w == nullptr || (!w->table && !w->pages)) return false;
    if (button != mayag::MouseButton::left) return true;
    if (w->pages && w->pages->why == "locked") {   // the question was called off: again
        g_engine->post("(eemacs-pages-password " + id_of(w->id) + " nil)");
        return true;
    }
    const Vec2 pane = pane_of(*w);
    if (w->pages) {
        if (const auto at = count >= 2 ? Pages::letter(*w->pages, pane, on_pages(*w, local)) : std::nullopt) count == 2 ? Pages::pick_word(*w->pages, *at) : Pages::pick_line(*w->pages, *at);
        return true;
    }
    auto& s = *w->table;
    const auto held = std::exchange(s.hold, TableState::Hold::none);
    const auto hit = Table::at(s, m.look, pane, local);
    using K = Table::Hit::Kind;
    if (hit.kind == K::name && held == TableState::Hold::none) s.view.sort(hit.col);
    else if (hit.kind == K::edge && count == 2) s.view.set_width(hit.col, 0);
    else if (hit.kind == K::cell && count == 2) edit_cell(*w, &hit);
    return true;
}

bool preview_wheel(Model& m, Window& w, Vec2 delta) {
    if (w.table) {
        if (std::exchange(m.side_wheel, false) && delta.x == 0) std::swap(delta.x, delta.y);
        Table::scroll_by(*w.table, m.look, pane_of(w), std::abs(delta.x) > std::abs(delta.y) ? Vec2{delta.x, 0} : Vec2{0, delta.y});
        return true;
    }
    if (!w.pages) return false;
    auto& s = *w.pages;
    auto& scroll = *w.vp.scroll;
    if (std::exchange(m.side_wheel, false) && delta.x == 0) std::swap(delta.x, delta.y);
    const bool end = delta.y < 0 ? scroll.at_bottom() : scroll.at_top();
    if (!s.single || !end || delta.y == 0 || s.sizes.empty()) { scroll.scroll_by(delta); m.list_wheel = 0; return true; }
    m.list_wheel += delta.y;   // a page at a time: a notch past its end is the next
    if (std::abs(m.list_wheel) >= 40) move_by(s, scroll, -m.list_wheel), m.list_wheel = 0;
    return true;
}

bool pages_panel_wheel(Model& m, const Target& t, Vec2 delta) {
    const auto of = [&]<class T>(const T*) { const auto* x = std::get_if<T>(&t); return x ? window(m, x->window) : nullptr; };
    Window* w = of(static_cast<const target::PagesRow*>(nullptr));
    if (w == nullptr) w = of(static_cast<const target::PagesFold*>(nullptr));
    if (w == nullptr) w = of(static_cast<const target::PagesGround*>(nullptr));
    if (w == nullptr || !w->pages) return false;
    w->pages->panel_scroll->scroll_by(delta);
    return true;
}

void pages_wheel_zoom(Model& m, Window& w, float by) {
    if (!w.pages || w.pages->sizes.empty()) return;
    auto& s = *w.pages;
    const Vec2 pane = pane_of(w);
    const auto it = m.text_rects.find(std::to_underlying(w.id));
    Vec2 under{pane.x / 2, pane.y / 2};
    if (m.pointer && it != m.text_rects.end() && it->second.ready()) { const Vec2 o = it->second.position.target(); under = {m.pointer->x - o.x, m.pointer->y - o.y}; }
    Pages::rescale(s, *w.vp.scroll, under, [&] { s.zoom = std::clamp(Pages::scale(s, pane) * std::exp(by / 300), Pages::kLeast, Pages::kMost); s.whole = false; });
}

bool pages_text(Model& m, std::string_view text) {
    Window* w = window(m, m.selected);
    if (w == nullptr || !w->pages || w->pages->sizes.empty() || !m.snapshot || m.snapshot->minibuffer || m.snapshot->find || m.snapshot->lisp_menu || m.open_menu) return false;
    auto& s = *w->pages;
    if (const auto* f = s.filling ? field_of(s, s.filling->page, s.filling->index) : nullptr; f != nullptr && f->kind == 3) {
        if (!text.empty() && static_cast<unsigned char>(text[0]) >= 0x20) s.filling->text.insert(text);
        return true;
    }
    if (std::exchange(g_chord, false) || text.size() != 1) return false;
    auto& scroll = *w->vp.scroll;
    switch (text[0]) {
        case ' ': return true;   // (its key scrolled)
        case 'j': move_by(s, scroll, 56); return true;
        case 'k': move_by(s, scroll, -56); return true;
        case 'n': turn(s, scroll, 1); return true;
        case 'p': turn(s, scroll, -1); return true;
        case 'f': return pages_do(*w, "whole");
        case 'w': return pages_do(*w, "width");
        case 'a': return pages_do(*w, "actual");
        case 'c': return pages_do(*w, "single");
        case 't': return pages_do(*w, s.side == PagesState::Side::one ? "two" : "one");
        case 'r': return pages_do(*w, "right");
        case 'R': return pages_do(*w, "left");
        case 'i': return pages_do(*w, "dark");
        case ']': return pages_do(*w, "next-chapter");
        case '[': return pages_do(*w, "previous-chapter");
        case 'g': ask_chapter(*w); return true;
        case 'x': copy_part(s); return true;
        case 'h': case 'u': case 's':
            if (Pages::selected(s).empty()) g_engine->post("(message \"Select some text first, to mark it.\")");
            else mark(*w, text[0] == 'h' ? 0 : text[0] == 'u' ? Pages::underline : Pages::strike);
            return true;
        case 'm':   // a note: with what is selected, or where the pointer is
            if (Pages::selected(s).empty()) s.pressed = spot_under(m, *w);
            g_engine->post("(eemacs-pages-note " + id_of(w->id) + (Pages::selected(s).empty() ? " \"note-here\")" : " \"mark-note\")"));
            return true;
        default: break;
    }
    if (text[0] < '1' || text[0] > '9') return false;
    g_engine->post("(eemacs-pages-go " + id_of(w->id) + " " + lisp_str(text) + ")");
    return true;
}

void pages_asked(Model& m, std::string_view what, const std::string& id, std::string_view rest) {
    Window* w = window(m, static_cast<WindowId>(std::atoi(id.c_str())));
    if (w == nullptr || !w->pages) return;
    auto& s = *w->pages;
    what.remove_prefix(std::min<std::size_t>(6, what.size()));   // "pages-"
    if (what == "password") {
        if (Pdf* p = pdf_of(w->pages); p != nullptr && p->reader) p->reader->ask("password " + pdf::hex(rest));
    } else if (what == "go" && !s.sizes.empty()) {   // as the page calls itself, or counted from the first
        const auto it = std::ranges::find(s.labels, rest);
        const int page = it != s.labels.end() ? static_cast<int>(it - s.labels.begin()) : std::atoi(std::string(rest).c_str()) - 1;
        if (page >= 0) Pages::jump(s, *w->vp.scroll, {std::min(page, static_cast<int>(s.sizes.size()) - 1)});
    } else if (what == "about") {
        show_panel(s, PagesState::Panel::about);
        choose_panel(s);
    } else if (what == "extract") {   // INDEX FILE
        const auto e = rest.find(' ');
        if (Pdf* p = pdf_of(w->pages); p != nullptr && p->reader && e != std::string_view::npos) p->reader->ask("extract " + std::string(rest.substr(0, e)) + " " + pdf::hex(rest.substr(e + 1)));
    } else if (what == "chapters") ask_chapter(*w);
    else if (what == "mark") mark(*w, static_cast<std::uint8_t>(rest == "underline" ? Pages::underline : rest == "strike" ? Pages::strike : 0));
    else if (what == "mark-note") mark(*w, 0, rest);
    else if (what == "note-here") {   // a note where the menu was opened; without that, near the top of what is in sight
        const auto here = Pages::here(s, *w->vp.scroll);
        const auto [page, at] = s.pressed.value_or(std::pair{here.page, Vec2{40, std::max(0.0f, here.y) + 60}});
        if (page < static_cast<int>(s.sizes.size())) change(*w, "mark " + std::to_string(page) + " 1 " + std::to_string(Pages::kInks[0]) + " x" + pdf::hex(rest) + " " + std::to_string(at.x) + "," + std::to_string(at.y) + "," + std::to_string(at.x + 20) + "," + std::to_string(at.y + 20) + ";");
    } else if (what == "note") {   // PAGE INDEX TEXT
        const auto e = rest.find(' '), f = rest.find(' ', e == std::string_view::npos ? e : e + 1);
        if (e != std::string_view::npos) change(*w, "note " + std::string(rest.substr(0, f)) + " " + pdf::hex(f == std::string_view::npos ? std::string_view{} : rest.substr(f + 1)));
    } else if (what == "fill") {   // PAGE ID TEXT
        const auto e = rest.find(' '), f = rest.find(' ', e == std::string_view::npos ? e : e + 1);
        if (f != std::string_view::npos) change(*w, "fill " + std::string(rest.substr(0, f)) + " " + pdf::hex(rest.substr(f + 1)));
    } else if (what == "copy") copy_chosen(*w);
    else if (what == "all") choose_all(s);
    else if (what == "copy-part") copy_part(s);
    else if (what == "copy-page") {   // the one the menu was opened on
        const int page = s.pressed ? s.pressed->first : PagesPanel::page(s, *w->vp.scroll);
        if (page < static_cast<int>(s.sizes.size())) copy_picture(*w, page, {{0, 0}, s.sizes[static_cast<std::size_t>(page)]});
    } else if (what == "unmark") change(*w, "unmark " + std::string(rest));   // PAGE INDEX
    else if (what == "chapter") {
        if (const int i = std::atoi(std::string(rest).c_str()); i >= 0 && i < static_cast<int>(s.outline.size()) && s.outline[static_cast<std::size_t>(i)].page >= 0) {
            const auto& h = s.outline[static_cast<std::size_t>(i)];
            Pages::jump(s, *w->vp.scroll, {h.page, h.y});
        }
    } else pages_do(*w, what);
}

void pages_leave() {
    std::lock_guard lk(g_left_mu);
    write_left();
}

bool pages_zoom(Model&, Window& w, int how) {
    if (!w.pages || w.pages->sizes.empty()) return false;
    auto& s = *w.pages;
    const Vec2 pane = pane_of(w);
    const auto what = static_cast<PictureZoom>(how);
    if (what == PictureZoom::whole) return pages_do(w, "width");
    if (what == PictureZoom::own) return pages_do(w, "actual");
    Pages::rescale(s, *w.vp.scroll, {pane.x / 2, pane.y / 2}, [&] {
        s.zoom = std::clamp(eemacs::gui::Picture::step(Pages::scale(s, pane) / kOwn, what == PictureZoom::in ? 1 : -1) * kOwn, Pages::kLeast, Pages::kMost);
        s.whole = false;
    });
    return true;
}

std::optional<Cmd> preview_key(Model& m, const mayag::KeyEvent& k) {
    Window* w = window(m, m.selected);
    if (w == nullptr || (!w->table && !w->pages) || (m.snapshot && (m.snapshot->minibuffer || m.snapshot->lisp_menu)) || m.open_menu) return std::nullopt;
    using K = mayag::Key;
    const bool command = m.keymap == mayag::Keymap::mac ? k.mods.super : k.mods.ctrl;
    const bool plain = !k.mods.ctrl && !k.mods.alt && !k.mods.super;
    if (w->pages && w->pages->filling && !(m.snapshot && m.snapshot->find))
        if (auto done = field_key(m, *w, k, command)) return done;
    if (w->pages) {
        g_chord = k.mods.ctrl && (k.key == K::x || k.key == K::k || k.key == K::h || k.key == K::u) ? true : k.mods.ctrl || k.mods.alt ? false : g_chord;
        if (k.mods.alt && !k.mods.ctrl && (k.key == K::left || k.key == K::right)) return pages_do(*w, k.key == K::left ? "back" : "forward"), Cmd{};
        if (plain && k.key == K::f9) return pages_do(*w, "panel"), Cmd{};
    }
    if (k.mods.alt) return std::nullopt;
    const auto copy = [&](const std::string& text) {
        g_engine->post("(progn (kill-new " + lisp_str(text) + ") (message \"Copied\"))");
        return Cmd{};
    };
    if (w->pages) {
        auto& s = *w->pages;
        if (command && !k.mods.shift && k.key == K::c) return copy_chosen(*w), Cmd{};
        if (s.sizes.empty()) return std::nullopt;
        if (command && !k.mods.shift && k.key == K::a) return choose_all(s), Cmd{};
        if (command && k.mods.shift && k.key == K::c) {
            const int at = PagesPanel::page(s, *w->vp.scroll);
            return copy_picture(*w, at, {{0, 0}, s.sizes[static_cast<std::size_t>(at)]}), Cmd{};
        }
        auto& scroll = *w->vp.scroll;
        const float page = std::max(80.0f, scroll.viewport.y - 60);
        const auto end = [&](bool last) { Pages::jump(s, scroll, {last ? static_cast<int>(s.sizes.size()) - 1 : 0}); return Cmd{}; };
        if (command && (k.key == K::home || k.key == K::end)) return end(k.key == K::end);
        if (!plain) return std::nullopt;
        switch (k.key) {
            case K::tab:   // into a form
                if (std::ranges::all_of(s.fields, [](const auto& of) { return std::ranges::all_of(of.second, &eemacs::gui::PageField::fixed); })) return std::nullopt;
                next_field(*w, 1);
                break;
            case K::escape:
                if (std::exchange(s.boxing, false)) { s.box.reset(); break; }
                if (!s.from || s.from == s.to || (m.snapshot && m.snapshot->find)) return std::nullopt;
                s.from.reset(), s.to.reset();
                break;
            case K::down: move_by(s, scroll, 56); break;
            case K::up: move_by(s, scroll, -56); break;
            case K::del: case K::backspace:   // the mark under the pointer
                if (const auto on = mark_under(m, *w)) unmark(*w, *on);
                else return std::nullopt;
                break;
            case K::space: move_by(s, scroll, k.mods.shift ? -page : page); break;
            case K::page_down: move_by(s, scroll, page); break;
            case K::page_up: move_by(s, scroll, -page); break;
            case K::home: case K::end: return end(k.key == K::end);
            case K::left: case K::right:   // to the page before, or after; sideways when it is wider than the pane
                if (scroll.max_offset.x > 1) scroll.scroll_to({scroll.offset.x + (k.key == K::right ? 56.0f : -56.0f), scroll.offset.y});
                else turn(s, scroll, k.key == K::right ? 1 : -1);
                break;
            default: return std::nullopt;
        }
        return Cmd{};
    }
    auto& v = w->table->view;
    if (!v.sheet()) return std::nullopt;
    using M = eemacs::core::SheetView::Move;
    const auto move = [&](M how) { v.move(how, Table::page(m.look, pane_of(*w)), k.mods.shift); return Cmd{}; };
    if (command) switch (k.key) {
        case K::c: case K::insert: if (k.mods.shift) return std::nullopt; return copy(v.copied());
        case K::a: if (k.mods.shift) return std::nullopt;
            v.pick(v.sheet()->rows() - 1, v.sheet()->columns() - 1);
            v.extend(0, 0);
            (void)v.take_reveal();
            return Cmd{};
        case K::home: v.move(M::home, 0, k.mods.shift); return move(M::first);
        case K::end: v.move(M::end, 0, k.mods.shift); return move(M::last);
        case K::up: return move(M::first);
        case K::down: return move(M::last);
        case K::left: return move(M::home);
        case K::right: return move(M::end);
        default: return std::nullopt;
    }
    if (!plain) return std::nullopt;
    switch (k.key) {
        case K::left: return move(M::left);
        case K::right: return move(M::right);
        case K::up: return move(M::up);
        case K::down: return move(M::down);
        case K::page_up: return move(M::page_up);
        case K::page_down: return move(M::page_down);
        case K::home: return move(M::home);
        case K::end: return move(M::end);
        case K::tab: v.move(k.mods.shift ? M::left : M::right, 1); return Cmd{};
        case K::enter: case K::f2:
            if (m.snapshot && m.snapshot->find) return std::nullopt;   // (the next match)
            edit_cell(*w);
            return Cmd{};
        case K::escape:
            if (v.chosen().one() || (m.snapshot && m.snapshot->find)) return std::nullopt;
            v.pick(v.row(), v.col());
            return Cmd{};
        default: return std::nullopt;
    }
}

} // namespace eemacs::app
