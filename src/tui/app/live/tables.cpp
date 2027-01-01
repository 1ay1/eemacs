// live — a table in the terminal: what the snapshot, the keys and the mouse do to it.

#include "live/live.hpp"

#include <algorithm>
#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/mouse.hpp>

namespace live {

namespace {

using eemacs::core::mouse::lisp_str;
using Move = eemacs::core::SheetView::Move;

[[nodiscard]] std::string id_of(const Window& w) { return std::to_string(std::to_underlying(w.id)); }

/// What Lisp needs to know of the cell picked: "LINE COL LENGTH MISSING SEPARATOR WAS".
struct Place { int row = 0, line = 0; std::string rest; };
[[nodiscard]] Place place_of(const Window& w) {
    const auto& v = w.table->view;
    const int row = v.record(v.row()), col = v.col();
    const auto p = v.sheet()->place(row, col);
    std::vector<std::string_view> cells;
    v.sheet()->cells(row, cells);
    const int missing = p.there ? 0 : col - static_cast<int>(cells.size()) + 1;
    return {row, p.line, std::to_string(p.col) + " " + std::to_string(p.length) + " " + std::to_string(missing) + " " + lisp_str(std::string(1, v.sheet()->separator())) + " " +
                             lisp_str(v.sheet()->cell(row, col))};
}
void edit_cell(const Window& w) {
    if (!w.table->view.sheet() || w.table->view.sheet()->rows() <= 0) return;
    const Place p = place_of(w);
    g_engine->post("(eemacs-table-edit " + id_of(w) + " " + std::to_string(p.line) + " " + p.rest + ")");
}

} // namespace

void table_open(const Model& m, Window& w, const eemacs::core::BufferView& b, const Window* prev) {
    if (!b.table) { w.table.reset(); return; }
    if (!prev || !prev->table || prev->buffer.name != b.name) w.table = std::make_shared<TableState>();
    auto& t = *w.table;
    // (its Lisp runs an empty form: the frame after that finds what the thread put down)
    t.view.show(b.doc, b.name, [] { if (g_engine) g_engine->post("(ignore)"); });
    const bool finding = m.snapshot && m.snapshot->find && w.selected;
    std::string find = finding ? m.snapshot->find->query : std::string();
    for (char& c : find) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    const int line = w.vp.point.line;
    if (t.view.sheet() && (line != t.find_line || find != t.find)) {
        if (t.find_line >= 0 ? line != t.find_line || !find.empty() : line > 0) t.view.pick_line(line, find);
        t.find_line = line;
    }
    t.find = std::move(find);
}

bool table_key(const Window& w, const maya::KeyEvent& k) {
    if (!w.table || !w.table->view.sheet()) return false;
    auto& t = *w.table;
    const auto* ch = std::get_if<maya::CharKey>(&k.key);
    const auto* sk = std::get_if<maya::SpecialKey>(&k.key);
    if (k.mods.alt || k.mods.super_) return false;
    const auto move = [&](Move how) { t.view.move(how, std::max(1, t.height() - 1), k.mods.shift); return true; };
    if (ch) {
        const bool copy = (k.mods.ctrl && ch->codepoint == U'c') || ch->codepoint == 3;
        if (copy) { g_engine->post("(progn (kill-new " + lisp_str(t.view.copied()) + ") (message \"Copied\"))"); return true; }
        return false;
    }
    using S = maya::SpecialKey;
    switch (*sk) {
        case S::Up:       return move(k.mods.ctrl ? Move::first : Move::up);
        case S::Down:     return move(k.mods.ctrl ? Move::last : Move::down);
        case S::Left:     return move(k.mods.ctrl ? Move::home : Move::left);
        case S::Right:    return move(k.mods.ctrl ? Move::end : Move::right);
        case S::PageUp:   return move(Move::page_up);
        case S::PageDown: return move(Move::page_down);
        case S::Home:     if (k.mods.ctrl) (void)move(Move::first); return move(Move::home);
        case S::End:      if (k.mods.ctrl) (void)move(Move::last); return move(Move::end);
        case S::Tab:      t.view.move(k.mods.shift ? Move::left : Move::right, 1); return true;
        case S::BackTab:  t.view.move(Move::left, 1); return true;
        case S::Enter: case S::F2: edit_cell(w); return true;
        default: return false;
    }
}

void table_press(Model& m, Window& w, int x, int y, Cell local, bool right, bool shift) {
    const int id = std::to_underlying(w.id);
    auto& t = *w.table;
    const auto now = std::chrono::steady_clock::now();
    const bool again = m.press.window == id && m.press.x == x && m.press.y == y && now - m.press.at < std::chrono::milliseconds(400);
    m.press = Model::Press{.window = id, .x = x, .y = y, .count = again ? 2 : 1, .at = now};
    g_engine->post("(eemacs-focus-pane " + std::to_string(id) + ")");
    const auto hit = t.at(local);
    using K = TableState::Hit::Kind;
    if (hit.kind == K::name && !right) { t.view.sort(hit.col); return; }
    if (hit.kind == K::number) {
        t.view.pick(hit.row, t.view.sheet()->columns() - 1);
        t.view.extend(hit.row, 0);
        if (!right) return;
    }
    if (hit.kind != K::cell && hit.kind != K::number) return;
    const auto r = t.view.chosen();
    if (hit.kind == K::cell) {
        if (right ? hit.row < r.top || hit.row > r.bottom || hit.col < r.left || hit.col > r.right : !shift) t.view.pick(hit.row, hit.col);
        else if (!right) t.view.extend(hit.row, hit.col);
    }
    if (!right) { if (again) edit_cell(w); return; }
    m.menu_at = Cell{x, y};
    m.lisp_menu_title.reset();   // at the pointer
    const Place p = place_of(w);
    const auto& s = *t.view.sheet();
    g_engine->post("(eemacs-table-menu " + id_of(w) + " " + std::to_string(s.line(p.row)) + " " + std::to_string(s.lines(p.row)) + " " + p.rest + " " +
                   lisp_str(std::string(static_cast<std::size_t>(std::max(0, s.columns() - 1)), s.separator())) + " " + lisp_str(t.view.copied()) + ")");
}

} // namespace live
