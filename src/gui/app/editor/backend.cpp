// eemacs::app — the backend link: snapshots in, keys and clicks out (backend.hpp).

#include "editor/backend.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>

#include <eemacs/core/frame_plan.hpp>
#include <eemacs/core/palette.hpp>
#include <eemacs/core/mouse.hpp>
#include <eemacs/core/scopes.hpp>
#include <eemacs/core/colour_literals.hpp>
#include <eemacs/gui/core/command_icon.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/picture/picture.hpp>
#include <eemacs/core/faces_setup.hpp>

#include "editor/commands.hpp"
#include "editor/images.hpp"
#include "editor/reduce.hpp"
#include "editor/terminal.hpp"
#include "editor/vcs.hpp"

namespace eemacs::app {

namespace {

using mayag::Key;

/// The character a printable key types, US layout.
[[nodiscard]] char32_t key_char(Key k, bool shift) {
    const auto u = std::to_underlying(k);
    if (k >= Key::a && k <= Key::z) {
        const char32_t c = U'a' + static_cast<char32_t>(u - std::to_underlying(Key::a));
        return shift ? c - 32 : c;
    }
    if (k >= Key::n0 && k <= Key::n9) {
        static constexpr char32_t plain[] = U"0123456789", shifted[] = U")!@#$%^&*(";
        const auto i = static_cast<std::size_t>(u - std::to_underlying(Key::n0));
        return shift ? shifted[i] : plain[i];
    }
    switch (k) {
        case Key::space:         return U' ';
        case Key::minus:         return shift ? U'_' : U'-';
        case Key::equal:         return shift ? U'+' : U'=';
        case Key::bracket_left:  return shift ? U'{' : U'[';
        case Key::bracket_right: return shift ? U'}' : U']';
        case Key::backslash:     return shift ? U'|' : U'\\';
        case Key::semicolon:     return shift ? U':' : U';';
        case Key::quote:         return shift ? U'"' : U'\'';
        case Key::comma:         return shift ? U'<' : U',';
        case Key::period:        return shift ? U'>' : U'.';
        case Key::slash:         return shift ? U'?' : U'/';
        case Key::grave:         return shift ? U'~' : U'`';
        default:                 return 0;
    }
}

/// The toolkit's function key as core names it; nullopt if it isn't one.
[[nodiscard]] std::optional<eemacs::core::NamedKey> named_key(Key k) {
    using N = eemacs::core::NamedKey;
    switch (k) {
        case Key::enter:     return N::ret;
        case Key::tab:       return N::tab;
        case Key::backspace: return N::backspace;
        case Key::del:       return N::del;
        case Key::insert:    return N::insert;
        case Key::escape:    return N::escape;
        case Key::left:      return N::left;
        case Key::right:     return N::right;
        case Key::up:        return N::up;
        case Key::down:      return N::down;
        case Key::home:      return N::home;
        case Key::end:       return N::end;
        case Key::page_up:   return N::page_up;
        case Key::page_down: return N::page_down;
        default: break;
    }
    if (k >= Key::f1 && k <= Key::f12)
        return static_cast<N>(std::to_underlying(N::f1) + (std::to_underlying(k) - std::to_underlying(Key::f1)));
    return std::nullopt;
}

[[nodiscard]] Pos pos_of(eemacs::core::TextPos p) { return Pos{p.line, p.col}; }

/// A window's display map with its images sized (measured from their
/// headers) and their textures found; pictures not decoded yet are queued
/// for update() to decode on a worker (drawn as an empty frame meanwhile).
/// The file whose text a preview shows ("Preview: notes.md" is notes.md's).
[[nodiscard]] std::string document_file(const Model& m, const Window& w) {
    constexpr std::string_view kPreview = "Preview: ";
    if (!m.snapshot || !w.buffer.name.starts_with(kPreview)) return {};
    for (const auto& b : m.snapshot->all_buffers)
        if (b.name == std::string_view(w.buffer.name).substr(kPreview.size())) return b.file;
    return {};
}
/// A document's pictures: found beside its file, measured, and asked for (a
/// worker decodes them, as an image Lisp shows).
void document_pictures(Model& m, Window& w) {
    auto& doc = *w.vp.doc;
    if (doc.of != w.vp.text.get()) {
        doc.of = w.vp.text.get();
        const std::string file = document_file(m, w);
        std::map<std::string, DocPicture> now;
        for (const auto& name : Markdown::pictures(*w.vp.text)) {
            if (name.contains("://") || file.empty()) continue;   // (one on the web stays a link: a document read here asks nobody)
            const auto p = (std::filesystem::path(file).parent_path() / name).lexically_normal().string();
            const auto had = doc.pictures.find(name);
            now[name] = had != doc.pictures.end() && had->second.file == p && !had->second.failed ? had->second : DocPicture{.file = p};
        }
        doc.pictures = std::move(now);
    }
    for (auto& [name, p] : doc.pictures) {
        if (p.handle || p.failed) continue;
        const auto here = picture_here(p.file);
        if (!here) continue;
        std::error_code ec;
        const auto when = std::filesystem::last_write_time(*here, ec).time_since_epoch().count();
        eemacs::core::ImageSpec spec{.key = std::hash<std::string>{}(*here + "\n" + std::to_string(when)) | 1u, .file = *here};
        const auto nat = ec ? std::nullopt : measure_image(spec);
        if (!nat || nat->first < 1 || nat->second < 1) { p.failed = true; continue; }
        const float k = std::min(1.0f, 1600.0f / std::max(nat->first, nat->second));   // (no more than a pane can show)
        p.w = std::max(1.0f, std::floor(nat->first * k));
        p.h = std::max(1.0f, std::floor(nat->second * k));
        const auto key = std::tuple{spec.key, static_cast<int>(p.w), static_cast<int>(p.h)};
        auto [it, fresh] = m.pictures.try_emplace(key);
        if (fresh) m.pictures_wanted.emplace_back(spec, static_cast<int>(p.w), static_cast<int>(p.h));
        p.handle = it->second.handle;
        p.failed = it->second.failed;
    }
}

/// A picture's file: its size, and its texture asked for (a drawing's again,
/// sharper, once it is zoomed).
void load_picture(Model& m, Window& w, const std::string& asked) {
    const auto here = picture_here(asked);
    if (!here) return;
    const std::string& file = *here;
    std::error_code ec;
    const auto written = static_cast<std::int64_t>(std::filesystem::last_write_time(file, ec).time_since_epoch().count());
    const eemacs::core::ImageSpec spec{.key = std::hash<std::string>{}(file + "\n" + std::to_string(written)) | 1u, .file = file};
    if (w.vp.doc->file != file) {
        w.vp.doc = std::make_shared<DocState>();   // (another pane may be showing the last one)
        w.vp.scroll = std::make_shared<mayag::ScrollState>();
        w.vp.doc->file = file;
    }
    auto& d = *w.vp.doc;
    if (d.written != written || !d.pictures.contains("1")) {
        d.written = written;
        d.pictures.clear();
        d.bytes = std::filesystem::file_size(file, ec);
        if (ec) d.bytes = 0;
        const auto size = measure_image(spec);
        d.natural = size ? mayag::Vec2{std::max(1.0f, size->first), std::max(1.0f, size->second)} : mayag::Vec2{};
        d.drawing = image_kind(spec) == ImageKind::svg;
    }
    if (d.natural.x <= 0) {
        d.pictures["1"].failed = true;
        return;
    }
    const float shown = Picture::scale(d, w.vp.scroll->viewport), longest = std::max(d.natural.x, d.natural.y);
    for (const int times : {1, 2, 4, 8, 16}) {   // (pixels are what they are; a drawing is drawn as large as it is looked at, for twice the density)
        if (times > 1 && (!d.drawing || static_cast<float>(times) >= shown * 4 || longest * static_cast<float>(times) > 4096)) break;
        auto& p = d.pictures[std::to_string(times)];
        if (p.handle || p.failed) continue;
        const float k = std::min(static_cast<float>(times), 8192.0f / longest);
        p.w = std::max(1.0f, std::floor(d.natural.x * k));
        p.h = std::max(1.0f, std::floor(d.natural.y * k));
        const auto key = std::tuple{spec.key, static_cast<int>(p.w), static_cast<int>(p.h)};
        auto [it, fresh] = m.pictures.try_emplace(key);
        if (fresh) m.pictures_wanted.emplace_back(spec, static_cast<int>(p.w), static_cast<int>(p.h));
        p.handle = it->second.handle;
        p.failed = it->second.failed;
    }
}

[[nodiscard]] std::shared_ptr<const eemacs::core::DisplayMap> with_pictures(Model& m, const eemacs::core::DisplayMap& dm,
                                                                           const std::vector<eemacs::core::ImageSpec>& images) {
    return dm.with_images(
        [&](int i) -> eemacs::core::DisplayMap::ImageFit {
            if (i < 1 || i > static_cast<int>(images.size())) return {};
            const auto& spec = images[static_cast<std::size_t>(i - 1)];
            const auto nat = measure_image(spec);
            if (!nat) return {};
            const auto [w, h] = eemacs::core::image_display_size(spec, nat->first, nat->second);
            const auto key = std::tuple{spec.key, static_cast<int>(w), static_cast<int>(h)};
            auto [it, fresh] = m.pictures.try_emplace(key);
            if (fresh) m.pictures_wanted.emplace_back(spec, static_cast<int>(w), static_cast<int>(h));
            return {.handle = it->second.handle, .w = w, .h = h};
        },
        m.look.cell_w, m.look.line_h);
}

[[nodiscard]] int modified_count(const eemacs::core::Snapshot& s) {
    int n = 0;
    for (const auto& t : s.tabs) n += t.modified;
    return n;
}

/// The window a new Lisp window copies its look from: a code window on
/// screen (line numbers, guides as the settings left them), never a page.
[[nodiscard]] Window like_any(const WindowNode& tree) {
    std::optional<Window> w;
    for_each_window(tree, [&](const Window& x) {
        if (!w && !is_page(x.buffer.name) && !x.page && !x.buffer.name.starts_with(' ')) w = x;
    });
    Window t = w ? *w : Window{};
    t.page.reset();
    t.tabs.reset();
    t.vp = Viewport{};
    t.header_line = true;
    return t;
}

constexpr float kChromeRows = 2.0f;   // a stacked window's own rows Lisp doesn't know: tab line, breadcrumbs

struct Build {
    Model&                         m;
    const eemacs::core::Snapshot&  s;
    const WindowNode&              old;
    const Window                   like;
    std::uint16_t                  next_split = 1;

    [[nodiscard]] WindowNode node(const eemacs::core::Layout& l) {
        if (l.kind == eemacs::core::Layout::Kind::window) return WindowNode{window(l.window)};
        Split sp;
        sp.id = SplitId{next_split++};
        sp.axis = l.kind == eemacs::core::Layout::Kind::side_by_side ? Axis::row : Axis::column;
        for (const auto& k : l.kids) sp.children.push_back(node(k));
        // Lisp's proportions until a divider is dragged (core decides; two rows
        // of native chrome per stacked window: tab line + breadcrumbs)
        auto lisp = eemacs::core::lisp_split_weights(l, kChromeRows);
        const auto* prev = split_in(old, sp.id);
        const bool same_shape = prev && prev->children.size() == sp.children.size();
        sp.weights = eemacs::core::choose_split_weights(lisp, same_shape ? &prev->lisp_weights : nullptr,
                                                        same_shape ? &prev->weights : nullptr, same_shape ? &prev->asked : nullptr);
        if (same_shape && eemacs::core::same_split_shares(prev->lisp_weights, lisp)) sp.asked = prev->asked;   // (its answer is still to come)
        sp.lisp_weights = std::move(lisp);
        return WindowNode{std::move(sp)};
    }

    [[nodiscard]] static const Split* split_in(const WindowNode& n, SplitId id) noexcept {
        const auto* sp = std::get_if<Split>(&n.node);
        if (!sp) return nullptr;
        if (sp->id == id) return sp;
        for (const auto& k : sp->children)
            if (const auto* f = split_in(k, id)) return f;
        return nullptr;
    }

    [[nodiscard]] Window window(int id) {
        const auto wid = WindowId{static_cast<std::uint16_t>(id)};
        const Window* prev = find_window(old, wid);
        Window w = prev ? *prev : like;
        w.id = wid;
        w.number = id;
        w.selected = id == s.selected;
        const auto* v = s.window(id);
        const auto* b = v ? s.buffer(v->buffer) : nullptr;
        if (!v || !b) return w;
        const bool same_buffer = prev && prev->buffer.name == b->name;
        const auto plan = eemacs::core::plan_window(*v, b, g_project ? g_project->root() : std::filesystem::path());
        w.buffer = BufferInfo{};   // only what Lisp and the disk say (problems and symbols: M4)
        w.buffer.name = b->name;
        w.buffer.modified = b->modified;
        w.buffer.readonly = b->read_only;
        w.buffer.major_mode = b->mode;
        w.buffer.dirs = plan.dirs;
        if (plan.in_project) w.buffer.vc_branch = m.branch;
        {
            auto txt = std::make_shared<Text>(*Text::of(b->doc));
            txt->faces = s.faces;   // faces Lisp named in the runs
            w.vp.text = std::move(txt);
        }
        if (plan.page) {   // the start page / Settings: drawn as a page (view() fills w.page)
            w.display.numbers = LineNumbers::off;
            w.display.fill_column.reset();
            w.display.indent_guides = false;
        } else if (!prev || is_page(prev->buffer.name) || prev->buffer.name.starts_with(' ')) {
            w.display = m.code_display;   // code, new here or back from a page: the look Settings chose
        }
        {
            // the buffer's Lisp chose (dashboard off, a mode hook on): it wins when
            // drawn, as in GNU; display.numbers stays the frontend's own setting
            using N = eemacs::core::BufferView::Numbers;
            using C = eemacs::core::BufferView::Cursor;
            w.app_buffer = plan.app;
            w.utility = plan.utility;
            w.no_trailing = !plan.trailing;
            w.caret.reset();
            if (plan.cursor != C::frontend)
                w.caret = plan.cursor == C::none ? Look::Caret::none : plan.cursor == C::bar ? Look::Caret::bar
                        : plan.cursor == C::underline ? Look::Caret::underline : Look::Caret::block;
            w.lisp_numbers.reset();
            if (plan.numbers)
                w.lisp_numbers = *plan.numbers == N::off ? LineNumbers::off
                               : *plan.numbers == N::relative ? LineNumbers::relative : LineNumbers::absolute;
        }
        w.page.reset();
        w.web.reset();
        if (v->web) w.web = WebBar{.url = v->web->url, .back = v->web->back, .forward = v->web->forward, .loading = v->web->loading};
        w.app_bar = v->app_bar;
        const Pos point = pos_of(v->point);
        const bool moved = !same_buffer || prev->vp.point != point;
        w.vp.point = point;
        // the breadcrumb's last part: the definitions the cursor is in (read from the text, like sticky scroll)
        if (m.breadcrumbs && !b->file.empty() && w.vp.text)
            if (std::string at = eemacs::core::scope_path(w.vp.text->doc, point.line, 4); !at.empty()) w.buffer.which_function = std::move(at);
        if (v->mark) w.vp.mark = pos_of(*v->mark);
        else w.vp.mark.reset();
        // isearch matches, the paren, problems: Lisp's overlays, drawn by core's index
        if (!prev || prev->vp.decorations.size() != v->overlays.size() || !v->overlays.empty())
            w.vp.decorations = Overlays(v->overlays);
        w.vp.display = v->display;   // folds, display strings, overlay strings
        if (v->display && !v->images.empty()) w.vp.display = with_pictures(m, *v->display, v->images);
        if (w.vp.display) w.vp.display = w.vp.display->with_cells();   // and tabs, at the buffer's width
        w.vp.wrap = b->wrap && !plan.page;
        w.markdown = b->preview;
        if (w.markdown) document_pictures(m, w);
        w.picture = b->picture && !b->file.empty();
        if (w.picture) {
            load_picture(m, w, b->file);
            w.app_bar.clear();
        }
        if (w.vp.wrap)   // the arrow keys go by the rows on screen: Lisp asks how wide they are
            if (const int cols = TextArea::wrap_columns(w.vp, m.look); std::exchange(w.vp.wrapped->told, cols) != cols && g_engine)
                g_engine->post("(eemacs-wrap-columns " + std::to_string(v->id) + " " + std::to_string(cols) + ")");
        if (w.vp.hover != v->hover) { w.vp.hover = v->hover; w.vp.hovered = -1; }
        w.vp.marks = v->marks;
        w.vp.folds = v->folds;
        w.vp.debug.reset();
        if (beginner(m) && !b->file.empty()) w.vp.debug = v->debug;
        w.vp.line_note.reset();
        if (s.blame && s.blame->window == v->id && !plan.page)
            w.vp.line_note = Viewport::LineNote{s.blame->line - 1, s.blame->text};
        w.vp.completing = w.selected && s.popup.has_value();
        w.vp.brackets.reset();
        if (v->bracket_depth >= 0 && !plan.page) w.vp.brackets = Viewport::BracketBase{v->start_line, v->bracket_depth};
        w.vp.left_margin = v->left_margin;
        w.vp.right_margin = v->right_margin;
        w.lisp_mode_line = v->mode_line;       // customized formats: Lisp's own lines
        w.lisp_header_line = v->header_line;
        w.lisp_tab_line = v->tab_line;
        w.faces = s.faces;
        // flymake's problems (eglot's when a server runs): underlines, gutter dots,
        // the message at the line's end, ticks on the scroll bar, mode-line counts
        w.vp.diagnostics.clear();
        for (const auto& d : b->diagnostics) {
            using S = eemacs::core::DiagnosticView::Severity;
            const Severity sev = d.severity == S::error ? Severity::error : d.severity == S::warning ? Severity::warning
                                                                                                  : Severity::note;
            Range r{pos_of(d.beg), pos_of(d.end)};
            if (r.end == r.beg) r.end.col = r.beg.col + 1;   // a point diagnostic: underline one character
            w.vp.diagnostics.push_back({r, sev, d.message});
            auto& n = w.buffer.diagnostics;
            (sev == Severity::error ? n.errors : sev == Severity::warning ? n.warnings : n.notes)++;
        }
        if (b->lsp) w.buffer.minor_modes = {"Eglot"};
        if (!same_buffer && !w.picture) {   // a new buffer here: start at Lisp's window-start
            w.vp.scroll = std::make_shared<mayag::ScrollState>();
            w.vp.pos = {};
            w.vp.left = 0;
            w.vp.pos.to(v->start_line, w.vp.text->line_count());
            w.vp.fringe.clear();
            w.vp.all_new = false;
        }
        const bool scrolled = same_buffer && w.vp.scrolled != v->scrolled;   // C-v, C-l: the view is Lisp's
        w.vp.scrolled = v->scrolled;
        if (scrolled) w.vp.pos.to(v->start_line, w.vp.text->line_count());
        const float y = TextArea::place(w.vp, m.look, point).y;
        const bool in_view = y >= 0 && y + m.look.line_h <= TextArea::view_height(w.vp);
        if (moved && !(scrolled && in_view)) {   // follow point, not the wheel
            const int was = w.vp.pos.top;
            TextArea::reveal(w.vp, m.look, w.selected && s.find.has_value());   // a search's match: in the middle
            // Lisp colours what its window-start shows: say which lines those are
            if (!plan.page && w.vp.pos.top != was && w.vp.pos.top != v->start_line && g_engine)
                g_engine->post(eemacs::core::mouse::scroll_to(v->id, w.vp.pos.top));
        }
        if (moved && !plan.page) TextArea::reveal_column(w.vp, m.look);
        return w;
    }
};

} // namespace

std::string profile_form(const Model& m) {
    return std::string("(eemacs-set-profile '") + (beginner(m) ? "beginner" : "emacs") + " '" +
           (m.keymap == mayag::Keymap::mac ? "mac" : "pc") + ")";
}

std::string faces_setup_lisp() {
    const auto dir = eemacs::core::theme_dir();
    return eemacs::core::faces_setup_lisp(themes::write_theme_files(dir.string()) ? dir : std::filesystem::path{});
}

bool page_scroll_key(Model& m, const mayag::KeyEvent& k, bool act) noexcept {
    const Window* doc = find_window(m.tree, m.selected);
    const bool ends = doc && doc->markdown && (k.key == mayag::Key::home || k.key == mayag::Key::end);   // (Ctrl+Home, Ctrl+End too)
    if ((k.mods.ctrl && !ends) || k.mods.alt || k.mods.super || k.mods.shift) return false;
    if (m.snapshot && (m.snapshot->minibuffer || m.snapshot->lisp_menu)) return false;   // a prompt or a menu has the keys
    if (m.open_menu || !std::holds_alternative<overlay::None>(m.overlay) || (m.tree_filter && m.tree_filter->typing) ||
        m.theme_browse.typing)
        return false;
    Window* w = find_window(m.tree, m.selected);
    if (!w || !w->vp.scroll || (!w->markdown && !w->picture && w->buffer.name != "Settings" && w->buffer.name != "Welcome")) return false;
    auto& s = *w->vp.scroll;
    const float page = std::max(80.0f, s.viewport.y - 60.0f);
    float to = s.offset.y;
    switch (k.key) {
    case mayag::Key::left: case mayag::Key::right:   // a picture larger than its pane
        if (!w->picture) return false;
        if (act) s.scroll_to({std::clamp(s.offset.x + (k.key == mayag::Key::right ? 56.0f : -56.0f), 0.0f, std::max(0.0f, s.max_offset.x)), to});
        return true;
    case mayag::Key::down:      to += 56; break;
    case mayag::Key::up:        to -= 56; break;
    case mayag::Key::page_down: to += page; break;
    case mayag::Key::page_up:   to -= page; break;
    case mayag::Key::home:      to = 0; break;
    case mayag::Key::end:       to = s.max_offset.y; break;
    case mayag::Key::space:     if (!w->markdown) return false; to += page; break;
    default: return false;
    }
    if (act) s.scroll_to({s.offset.x, std::clamp(to, 0.0f, std::max(0.0f, s.max_offset.y))});
    return true;
}

bool frame_owns_keys(const Model& m, const mayag::KeyEvent* k) noexcept {
    // the project panel has the keys: its own stay here (any other hands them back, program.hpp)
    if (tree_has_keys(m) && (!k || tree_owns_key(m, *k))) return true;
    // a page has no cursor to move: the keys that would move one scroll it
    if (k && page_scroll_key(const_cast<Model&>(m), *k, false)) return true;
    // F10 opens the menu bar, except where it is a program's own key: a
    // debugger stepping, a terminal (htop quits with it)
    const Window* sel = find_window(m.tree, m.selected);
    const bool programs = (m.snapshot && m.snapshot->debugging) || (sel && is_terminal(sel->buffer.name));
    if (k && k->key == mayag::Key::f10 && !k->mods.ctrl && !k->mods.alt && !programs && !m.open_menu) return true;
    if (m.open_menu) return true;
    if (m.snapshot && m.snapshot->lisp_menu) return true;   // Lisp's menu takes the keys while open
    if (m.tree_filter && m.tree_filter->typing) return true;
    if (m.theme_browse.typing) return true;   // Settings' theme search
    return std::holds_alternative<overlay::Onboarding>(m.overlay) || std::holds_alternative<overlay::QuitPrompt>(m.overlay) ||
           std::holds_alternative<overlay::Context>(m.overlay) || std::holds_alternative<overlay::TreeMenu>(m.overlay) ||
           std::holds_alternative<overlay::ChangeMenu>(m.overlay);
}

std::optional<eemacs::core::Key> emacs_key(const mayag::KeyEvent& k) {
    const auto named = named_key(k.key);
    return eemacs::core::make_key(named, named ? 0 : key_char(k.key, k.mods.shift),
                                  {.ctrl = k.mods.ctrl, .meta = k.mods.alt, .shift = k.mods.shift, .super = k.mods.super});
}

void apply_snapshot(Model& m, std::shared_ptr<const eemacs::core::Snapshot> snap) {
    if (!snap) return;
    // the Extensions page: the row the arrows moved to stays in view; a new search starts at the top
    if (snap->extensions && (!m.snapshot || m.snapshot->extensions != snap->extensions)) {
        const auto* was = m.snapshot ? m.snapshot->extensions.get() : nullptr;
        const auto& now = *snap->extensions;
        if (!was || was->selected != now.selected || was->query != now.query || was->filter != now.filter)
            for_each_window(m.tree, [&](Window& w) {
                if (w.buffer.name != "Extensions" || !w.vp.scroll) return;
                if (now.selected <= 0) w.vp.scroll->scroll_to({0, 0});
                else w.vp.scroll->reveal(mayag::Rect{0, Page::kExtensionTop + static_cast<float>(now.selected) * (Page::kExtensionRow + 1),
                                                     1, Page::kExtensionRow}, 14);
            });
    }
    // Find in Project: the same
    if (snap->find_page && (!m.snapshot || m.snapshot->find_page != snap->find_page)) {
        const auto* was = m.snapshot ? m.snapshot->find_page.get() : nullptr;
        const auto& now = *snap->find_page;
        if (!was || was->selected != now.selected || was->query != now.query)
            for_each_window(m.tree, [&](Window& w) {
                if (w.buffer.name != "Find in Project" || !w.vp.scroll) return;
                if (now.selected <= 1) w.vp.scroll->scroll_to({0, 0});
                else w.vp.scroll->reveal(mayag::Rect{0, static_cast<float>(now.selected) * FindPage::kRow, 1, FindPage::kRow}, FindPage::kRow * 2);
            });
    }
    // the outline: the definition the cursor is in stays in view
    if (snap->panel && snap->panel->kind == "outline") {
        const auto at = [](const eemacs::core::Snapshot& s) -> std::ptrdiff_t {
            if (!s.panel) return -1;
            const auto it = std::ranges::find_if(s.panel->rows, [](const auto& r) { return r.current; });
            return it == s.panel->rows.end() ? -1 : it - s.panel->rows.begin();
        };
        if (const auto now = at(*snap); now >= 0 && (!m.snapshot || at(*m.snapshot) != now || m.snapshot->panel->rows.size() != snap->panel->rows.size()))
            m.panel_scroll->reveal(mayag::Rect{0, static_cast<float>(now) * (m.look.tree_row + 1), 1, m.look.tree_row}, m.look.tree_row * 2);
    }
    // Ctrl+B ran in Lisp: the project panel is the frame's, a Setting
    if (m.snapshot && (snap->panel_toggles - m.snapshot->panel_toggles) % 2 != 0)
        m.sidebar = !m.sidebar;   // persist_settings saves it with the next input
    // the panel's New File / Rename / Delete ran: read the folder again, and
    // open the folders down to the file now shown (a new or renamed one)
    if (m.snapshot && snap->files_changed != m.snapshot->files_changed) {
        m.rescan_wanted = true;
        if (const auto* sv = snap->window(snap->selected))
            for (const auto& b : snap->buffers)
                if (b.id == sv->buffer && !b.file.empty()) m.reveal = b.file;
    }
    // the panel follows the file being edited, as Zed's does
    if (const auto* sv = snap->window(snap->selected))
        if (const auto* sb = snap->buffer(sv->buffer); sb && !sb->file.empty() && sb->file != m.shown_file) {
            m.shown_file = sb->file;
            reveal_in_tree(m, sb->file);
            show_in_tree(m, sb->file);
        }
    // A card explains a word of the file its pane showed. Another file there (Lisp
    // opened it, a jump, a timer: a key or a click has dropped the card already)
    // and it explained a line of something else: clang's error over a Go file.
    if ((m.hover || m.hover_pending) && m.snapshot) {
        const int id = std::to_underlying((m.hover ? *m.hover : *m.hover_pending).window);
        const auto* was = m.snapshot->window(id);
        const auto* now = snap->window(id);
        if (!was || !now || was->buffer != now->buffer) m.hover.reset(), m.hover_pending.reset();
    }
    m.snapshot = snap;
    const auto& s = *snap;
    if (s.minibuffer) m.hover.reset(), m.hover_pending.reset();   // the answer may change what a card explains
    apply_faces(m, s.faces);   // Lisp's faces are the frame's colours
    // the theme picker: the highlighted theme is tried on as the selection moves
    m.preview_theme = nullptr;
    if (s.minibuffer && s.minibuffer->category == "theme" && s.minibuffer->selected >= 0) {
        const auto k = static_cast<std::size_t>(std::max(0, s.minibuffer->selected - s.minibuffer->offset));
        if (k < s.minibuffer->rows.size()) {
            const std::string& pick = s.minibuffer->rows[k].text;
            if (const auto i = theme_pick(pick)) m.preview_theme = &themes::at(*i);
        }
    }
    // Settings changed a Customize option: save it once Lisp's page shows the
    // new value (a page computed after the change: its tick moved on; a
    // snapshot taken before the post ran still carries the old one)
    if (!m.custom_pending.empty() && s.custom && s.custom->tick != m.custom_pending_tick)
        for (const auto& it : s.custom->items)
            if (m.custom_pending.erase(it.symbol)) save_custom_option(m, it.symbol, it.lisp);
    // Lisp knows the profile (Escape in the minibuffer depends on it)
    if (g_engine && m.engine_profile != static_cast<int>(m.profile)) {
        m.engine_profile = static_cast<int>(m.profile);
        m.profile_asked = true;
        g_engine->post(profile_form(m));
    } else if (m.profile_asked) {
        if (s.beginner == beginner(m)) m.profile_asked = false;   // Lisp has it
    } else if (s.beginner != beginner(m)) {
        // ... and the window follows Lisp: the palette's "Emacs Mode" (and init.el) switch it there
        m.profile = s.beginner ? Profile::beginner : Profile::emacs;
        m.engine_profile = static_cast<int>(m.profile);
    }
    Build b{m, s, m.tree, like_any(m.tree)};
    m.tree = b.node(s.layout);
    // child frames: their windows are built like any window, but bare (no
    // tab line, header, mode line, gutter, scroll bar), and float over the frame
    m.child_frames.clear();
    for (const auto& cf : s.child_frames) {
        Window w = b.window(cf.window);
        // the minibuffer shown in a child frame (vertico-posframe): its lines
        // as Lisp composed them, overlay candidates included
        if (s.minibuffer && s.minibuffer->shown_in == cf.window && !s.minibuffer->lines.empty())
            w.lisp_lines = LispLines{s.minibuffer->lines, s.minibuffer->cursor_line, s.minibuffer->cursor_col};
        else w.lisp_lines.reset();
        w.tabs.reset();
        w.header_line = false;
        w.mode_line = false;
        w.lisp_mode_line.reset();
        w.lisp_header_line.reset();
        w.lisp_tab_line.reset();
        w.display.numbers = LineNumbers::off;
        w.display.scroll_bar = false;
        w.display.hl_line = false;
        w.display.fill_column.reset();
        w.display.indent_guides = false;
        w.display.sideline = false;
        w.display.trailing_whitespace = false;
        w.display.cursor = false;   // a child frame's cursor is hidden, as Emacs's tty child frames
        w.selected = false;
        m.child_frames.push_back({std::move(w), cf.left, cf.top, cf.width, cf.height, cf.border, cf.anchor, cf.dx, cf.dy});
    }
    m.selected = WindowId{static_cast<std::uint16_t>(s.selected)};
    m.minibuffer.reset();   // the engine's minibuffer is drawn from the snapshot
    // workspace tabs are Lisp's tab-bar; the frame's tab bar draws them
    if (!s.workspaces.empty()) {
        m.tabs = eemacs::core::Tabs::named(s.workspaces);
        m.tabs.select(s.workspace);
        m.shown_tab = m.tabs.current_id();
        m.tab_layouts.clear();
    }
    // the file tabs (tab-line-mode): every file buffer, the shown one current
    const std::string home = [] { const char* h = std::getenv("HOME"); return std::string(h ? h : ""); }();
    const auto tab_of = [&](const std::string& name, bool modified, bool pinned, bool preview) {
        const auto b = std::ranges::find_if(s.all_buffers, [&](const auto& x) { return x.name == name && !x.file.empty(); });
        const bool file = b != s.all_buffers.end();
        std::string tip = file ? b->file : std::string();
        if (!home.empty() && tip.starts_with(home + "/")) tip = "~" + tip.substr(home.size());
        return TabLine::Tab{name, modified, pinned, preview, (file && !name.starts_with('*')) || !beginner(m) ? std::string() : eemacs::core::plain_buffer_name(name),
                            std::move(tip)};
    };
    std::vector<TabLine::Tab> tabs;
    for (const auto& t : s.tabs) tabs.push_back(tab_of(t.name, t.modified, t.pinned, t.preview));
    const bool panes = std::ranges::any_of(s.windows, [](const auto& v) { return !v.tabs.empty(); });   // each has its own
    // a save (a buffer stopped being modified) can change git's view of it
    if (m.snapshot_prev_modified != modified_count(s)) {
        if (modified_count(s) < m.snapshot_prev_modified) m.rescan_wanted = true;
        m.snapshot_prev_modified = modified_count(s);
    }
    for_each_window(m.tree, [&](Window& w) {
        // change bars against HEAD (diff-hl), unsaved edits included
        const auto* v = s.window(static_cast<int>(std::to_underlying(w.id)));
        const auto* b = v ? s.buffer(v->buffer) : nullptr;
        if (b && !is_page(b->name)) apply_change_bars(m, w, b->file);
        w.display.colours = !b || b->file.empty() || !beginner(m) ? ColourBars::off
                          : eemacs::core::colours_file(b->file)   ? ColourBars::all : ColourBars::some;
        w.display.sticky = b && !b->file.empty() && !b->special && !is_page(b->name) && !w.utility;   // sticky scroll and the minimap: files of text only (not a picture, a PDF, an archive's list)
        w.header_line = m.breadcrumbs && !is_page(w.buffer.name);   // a setting, not window state
        if (beginner(m) && b && (b->file.empty() || !w.app_bar.empty())) w.header_line = false;   // no path to show: the tab names it
        // a utility window (which-key, transient, a package's " *popup*"): an
        // internal buffer with no mode line. GNU gives it no tab line; here it
        // gets no file tabs, crumbs, numbers or cursor either
        if (w.utility) {
            w.header_line = false;
            w.tabs.reset();
            w.lisp_numbers = LineNumbers::off;
            w.display.fill_column.reset();
            w.display.indent_guides = false;
            w.display.hl_line = false;
            w.display.scroll_bar = false;
            w.display.cursor = false;
            return;
        }
        const auto* pv = panes ? s.window(std::to_underlying(w.id)) : nullptr;
        w.panel = pv && pv->panel;
        if (beginner(m) && (w.panel || w.buffer.name == "*Debug Console*")) {   // a panel: a tab a shell
            w.tabs.emplace();
            if (w.panel && is_terminal(w.buffer.name))
                for (const auto& t : pv->tabs) w.tabs->push_back({t.name, false, false, false, eemacs::core::plain_buffer_name(t.name), {}});
            if (w.tabs->empty()) w.tabs->push_back({w.buffer.name, false, false, false, eemacs::core::plain_buffer_name(w.buffer.name), {}});
            w.current_tab = 0;
            for (std::size_t i = 0; i < w.tabs->size(); ++i)
                if ((*w.tabs)[i].name == w.buffer.name) w.current_tab = static_cast<int>(i);
            return;
        }
        if ((pv ? pv->tabs.empty() : tabs.empty()) || !m.file_tabs) {
            w.tabs.reset();
            return;
        }
        if (pv) {
            w.tabs.emplace();
            for (const auto& t : pv->tabs) w.tabs->push_back(tab_of(t.name, t.modified, t.pinned, t.preview));
        } else {
            w.tabs = tabs;
        }
        w.current_tab = -1;
        for (std::size_t i = 0; i < w.tabs->size(); ++i)
            if ((*w.tabs)[i].name == w.buffer.name) w.current_tab = static_cast<int>(i);
    });
    terminal_tabs(m);
    replay_ahead(m);
}

namespace {
/// A theme by the name a list has it under ("tokyo-night", "Tokyo Night"), or null.
[[nodiscard]] const eemacs::gui::EmacsTheme* theme_called(const std::string& name) {
    namespace themes = eemacs::gui::themes;
    static const auto by_name = [] {
        std::map<std::string, std::size_t> m;
        for (std::size_t i = 0; i < themes::count(); ++i) {
            m.emplace(themes::name(i), i);
            m.emplace(eemacs::core::friendly_theme(themes::name(i)), i);
        }
        return m;
    }();
    const auto it = by_name.find(name);
    return it == by_name.end() ? nullptr : &themes::at(it->second);
}

[[nodiscard]] Completions completions_of(const Model& m, const eemacs::core::MinibufferView& mb) {
    Completions c;
    c.total = std::max(mb.total, 1);   // windowed: rows are the visible slice
    c.offset = mb.offset;
    c.selected = mb.selected;
    c.rows = 10;
    // beginners never see Lisp (core::palette_rows, shared with the TUI)
    const bool files = mb.category == "quick-open" || mb.category == "project-file" || mb.category == "file" || mb.category == "buffer";
    const bool symbols = beginner(m) && mb.category == "symbol";
    for (auto& r : eemacs::core::palette_rows(mb, naming(m))) {
        Candidate k{.text = std::move(r.text), .annotation = std::move(r.annotation),
                    .keys = r.keys.empty() ? std::nullopt : std::optional(std::move(r.keys)),
                    .group = std::move(r.group), .matches = std::move(r.matches)};
        if (files) k.file = k.text;   // what it is, before its name
        if (beginner(m) && mb.category == "command") k.icon = r.command ? eemacs::gui::command_icon(*r.command) : mayag::dsl::Icon::command;
        if (mb.category == "theme") k.theme = theme_called(k.text);
        if (mb.category == "task") k.icon = mayag::dsl::Icon::terminal;
        if (symbols) {
            // "    def add": two spaces a level, the kind, the name (eemacs-go-to-symbol): the level
            // is an indent, the kind a tile, and the name is what is read
            const std::size_t indent = std::min(k.text.find_first_not_of(' '), k.text.size());
            std::size_t skip = indent;
            k.depth = mb.input.empty() ? static_cast<int>(indent / 2) : 0;   // (narrowed, the list is flat: what it nests in isn't there)
            k.kind = "symbol";
            if (const std::size_t sp = k.text.find(' ', indent); sp != std::string::npos && sp > indent) {
                bool known = false;
                const std::string word = k.text.substr(indent, sp - indent);
                (void)eemacs::gui::symbol_badge(m.look, word, &known);
                if (known) k.kind = word, skip = sp + 1;
                else if (k.annotation.empty()) k.annotation = word, skip = sp + 1;   // (what it is in: said beside it)
            }
            if (const std::size_t gap = k.text.find("  ", skip); gap != std::string::npos) {   // "class Store  src/main.py": where it is
                k.annotation = k.text.substr(gap + 2);
                k.text.erase(gap);
            }
            k.text.erase(0, skip);   // (ASCII up to here: a character a byte)
            std::vector<int> hits;
            for (const int i : k.matches)
                if (i >= static_cast<int>(skip)) hits.push_back(i - static_cast<int>(skip));
            k.matches = std::move(hits);
        }
        c.candidates.push_back(std::move(k));
    }
    return c;
}
} // namespace

EchoState engine_echo(const Model& m) {
    const auto& s = *m.snapshot;
    // the find bar says it all for a beginner (no "I-search:" in the echo area)
    if (s.find && beginner(m) && !s.minibuffer) return echo::Idle{};
    if (engine_palette(m)) return echo::Idle{};   // a beginner's prompts float
    if (s.minibuffer) {
        const auto& mb = *s.minibuffer;
        // vertico-posframe & co. show it in a child frame and scroll it away here
        using P = eemacs::core::MinibufferPlace;
        if (const auto place = eemacs::core::minibuffer_place(s); place == P::child_frame || place == P::hidden)
            return echo::Idle{};
        echo::Prompt p{.minibuffer = Minibuffer{.prompt = mb.prompt, .input = mb.input, .cursor = mb.cursor}};
        if (!mb.lines.empty()) {   // vertico / icomplete / fido draw the minibuffer: theirs, as composed
            p.lisp_lines = mb.lines;
            p.faces = s.faces;
            p.cursor_line = mb.cursor_line;
            p.cursor_col = mb.cursor_col;
            return p;
        }
        if (mb.completing) {
            p.minibuffer.count = std::to_string(mb.total ? mb.selected + 1 : 0) + "/" + std::to_string(mb.total);
            p.completions = completions_of(m, mb);
        }
        return p;
    }
    if (m.said) return *m.said;   // the frame's own word (a menu's switch, About): Lisp wasn't asked
    // Emacs's own remarks, on things a beginner never asked about
    static constexpr std::string_view kRemarks[] = {"Quit", "Mark set", "Mark activated", "Mark saved where search started",
                                                       "Undo", "Redo"};
    if (s.echo.empty() || (beginner(m) && std::ranges::contains(kRemarks, s.echo))) return echo::Idle{};
    return echo::Message{echo::Severity::info, s.echo};
}

std::optional<Palette> engine_palette(const Model& m) {
    if (!m.snapshot || !m.snapshot->minibuffer || !beginner(m)) return std::nullopt;
    const auto& mb = *m.snapshot->minibuffer;
    if (!mb.completing) {   // a plain question ("Go to line"): the same box, with nothing to pick
        // several lines: another completion UI (vertico) composed them
        using P = eemacs::core::MinibufferPlace;
        const auto place = eemacs::core::minibuffer_place(*m.snapshot);
        if (mb.lines.size() > 1 || place == P::child_frame || place == P::hidden) return std::nullopt;
        Palette q{.input = mb.input, .cursor = mb.cursor, .mark = mb.mark, .title = eemacs::core::prompt_placeholder(mb.prompt),
                  .small = true, .placeholder = "", .hint = "", .action = "accept"};
        if (q.title.starts_with("Go to line")) {   // how far there is to go, and where one is
            const Window* w = find_window(m.tree, m.selected);
            const int lines = w && w->vp.text ? w->vp.text->line_count() : 0;
            if (lines > 0) {
                q.placeholder = "A line, 1 to " + std::to_string(lines);
                q.hint = "Now on line " + std::to_string(w->vp.point.line + 1) + " of " + std::to_string(lines);
                q.action = "go";
            }
        }
        return q;
    }
    if (mb.prompt.starts_with("Write file"))   // Save As: a name to give, not a file to find
        return Palette{.input = mb.input, .cursor = mb.cursor, .mark = mb.mark, .title = "Save as", .placeholder = "",
                       .hint = "", .action = "save", .list = completions_of(m, mb)};
    if (mb.prompt.starts_with("Open folder"))   // a folder to work in: Enter opens the one typed
        return Palette{.input = mb.input, .cursor = mb.cursor, .mark = mb.mark, .title = "Open folder", .placeholder = "",
                       .hint = "Type a folder, or pick one to go into it", .action = "open this folder", .list = completions_of(m, mb)};
    if (mb.category == "choice")   // a question with its answers ("Save and close")
        return Palette{.input = mb.input, .cursor = mb.cursor, .mark = mb.mark, .title = eemacs::core::prompt_placeholder(mb.prompt),
                       .field = !mb.input.empty(), .small = true, .placeholder = "", .hint = "", .action = "choose",
                       .list = completions_of(m, mb)};
    // the field says what's being chosen, in a beginner's words (core's,
    // shared with the TUI); anything else keeps its prompt
    const auto words = eemacs::core::palette_text_for(mb.category);
    Completions list = completions_of(m, mb);
    if (mb.category == "task")   // anything may be typed, not only what is listed
        list.empty = mb.input.empty() ? "Type any command" : "Enter runs \u201C" + mb.input + "\u201D";
    else if (mb.category == "symbol" && mb.input.empty())
        list.empty = "Type part of a name";
    return Palette{.input = mb.input,
                   .cursor = mb.cursor, .mark = mb.mark,
                   .placeholder = words.placeholder.empty() ? eemacs::core::prompt_placeholder(mb.prompt)
                                                            : std::string(words.placeholder),
                   .count = eemacs::core::result_count(mb.total),
                   .hint = std::string(words.hint),
                   .action = std::string(words.action),
                   .list = std::move(list)};
}

std::optional<CompletionPopup> engine_popup(const Model& m) {
    if (!m.snapshot || !m.snapshot->popup || m.snapshot->minibuffer) return std::nullopt;
    const auto& p = *m.snapshot->popup;
    CompletionPopup out{.selected = p.selected - p.offset, .offset = 0, .rows = static_cast<int>(p.rows.size()),
                        .total = p.total, .first = p.offset};
    // the letters typed, where the name has them (as the list was narrowed: in order, any case)
    const auto lower = [](unsigned char ch) { return static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch); };
    const auto hits = [&](std::string_view label) {
        std::vector<int> out_hits;
        std::size_t t = 0;
        int cp = 0;
        for (std::size_t i = 0; i < label.size() && t < p.typed.size(); ++i) {
            const auto ch = static_cast<unsigned char>(label[i]);
            if ((ch & 0xC0) == 0x80) continue;   // inside a character
            if (ch == '(') break;                 // what it takes isn't its name
            if (lower(ch) == lower(static_cast<unsigned char>(p.typed[t]))) { out_hits.push_back(cp); ++t; }
            ++cp;
        }
        if (t < p.typed.size()) out_hits.clear();
        return out_hits;
    };
    for (const auto& r : p.rows) {
        using K = CompletionKind;
        const K kind = r.kind == "function" || r.kind == "method" || r.kind == "constructor" ? K::function
                     : r.kind == "variable" || r.kind == "constant" || r.kind == "value"     ? K::variable
                     : r.kind == "class" || r.kind == "struct" || r.kind == "interface" ||
                               r.kind == "enum" || r.kind == "type-parameter"               ? K::type
                     : r.kind == "keyword"                                                    ? K::keyword
                     : r.kind == "snippet"                                                    ? K::snippet
                     : r.kind == "field" || r.kind == "property" || r.kind == "enum-member"  ? K::field
                     : r.kind == "module" || r.kind == "file" || r.kind == "folder"          ? K::module
                                                                                              : K::text;
        out.items.push_back({.label = r.text, .kind = kind, .annotation = r.detail, .matches = hits(r.text)});
    }
    if (!p.doc.empty() && out.selected >= 0 && out.selected < static_cast<int>(out.items.size()))
        out.items[static_cast<std::size_t>(out.selected)].doc = p.doc;
    return out;
}

std::optional<FindBar> engine_find_bar(const Model& m) {
    if (!m.snapshot || !m.snapshot->find || !beginner(m)) return std::nullopt;
    const auto& f = *m.snapshot->find;
    const bool in_replace = f.replace && f.replace_active;
    FindBar b{.query = f.query, .cursor = f.caret >= 0 ? f.caret : col_count(in_replace ? *f.replace : f.query), .mark = f.mark, .current = f.current, .total = f.total,
              .failing = f.failing, .match_case = f.match_case, .whole_word = f.whole_word,
              .regexp = f.regexp, .replace = f.replace, .replace_active = in_replace, .asking = f.asking,
              .in_selection = f.in_selection, .note = f.note, .plain_text = f.plain};
    return b;
}

void send_frame_size(const Model& m) {
    if (!g_engine || m.look.cell_w <= 0 || m.look.line_h <= 0) return;
    // the frame, and the text columns decode_wanted measured once laid out
    const int cols = std::max(10, static_cast<int>(m.size.x / m.look.cell_w));
    const int lines = std::max(4, static_cast<int>(m.size.y / m.look.line_h));
    g_engine->resize(cols, lines, m.text_cols > 0 ? m.text_cols : -1, m.text_left);
}

void send_pane_sizes(Model& m, SplitId id) {
    if (!on_engine(m) || !g_engine) return;
    Split* sp = find_split(m.tree, id);
    if (!sp || sp->lisp_weights.size() != sp->children.size()) return;
    // Lisp counts in its windows' lines and columns (a page down, what is on
    // screen to highlight a match in): they are the panes' again
    const float chrome = sp->axis == Axis::row ? 0.0f : kChromeRows;
    auto weights = sp->weights;
    weights.resize(sp->children.size(), 1.0f);
    const auto cells = eemacs::core::lisp_pane_cells(sp->lisp_weights, weights, chrome);
    if (cells.empty()) return;
    std::vector<int> ids;
    for (const auto& k : sp->children) {
        int first = -1;
        for_each_window(k, [&](const Window& w) { if (first < 0) first = std::to_underlying(w.id); });
        ids.push_back(first);
    }
    sp->asked.clear();
    for (const int c : cells) sp->asked.push_back(static_cast<float>(c) + chrome);
    g_engine->post(eemacs::core::mouse::pane_sizes(sp->axis == Axis::row, ids, cells));
}

namespace {

[[nodiscard]] eemacs::core::mouse::Button btn(mayag::MouseButton b) noexcept {
    using B = eemacs::core::mouse::Button;
    return b == mayag::MouseButton::right ? B::right : b == mayag::MouseButton::middle ? B::middle : B::left;
}

/// The tab under a tab target: (window, index) → buffer name.
[[nodiscard]] const std::string* tab_name(const Model& m, WindowId wid, int index) {
    const Window* w = find_window(m.tree, wid);
    if (!w || !w->tabs || index < 0 || index >= static_cast<int>(w->tabs->size())) return nullptr;
    return &(*w->tabs)[static_cast<std::size_t>(index)].name;
}

} // namespace

std::optional<TabDrop> tab_drop(const Model& m) {
    if (!m.tab_drag || !m.tab_drag->moved || !m.pointer) return std::nullopt;
    using Where = DropZone::Where;
    std::optional<TabDrop> out;
    const mayag::Vec2 at = *m.pointer;
    const bool file = !m.tab_drag->path.empty();   // from the project panel: it has no pane it leaves
    for_each_window(m.tree, [&](const Window& w) {
        const auto it = m.pane_rects.find(std::to_underlying(w.id));
        if (out || !w.tabs || it == m.pane_rects.end() || !it->second.ready()) return;
        const mayag::Rect pane{it->second.position.target(), it->second.extent.target()};
        if (at.x < pane.origin.x || at.x >= pane.origin.x + pane.size.x || at.y < pane.origin.y || at.y >= pane.origin.y + pane.size.y) return;
        const bool shell = file && !terminal_of(m, w.id).empty();   // its path is typed there
        if (w.panel && !shell && (file || !is_terminal(m.tab_drag->name))) return;   // only a terminal goes in the panel
        TabDrop d{w.id, DropZone::where_at(pane, at, m.look.tab_h), pane};
        if ((w.panel || shell) && d.where != Where::strip) d.where = Where::centre;   // (which is never split)
        const bool own = !file && w.id == m.tab_drag->window;
        const int n = static_cast<int>(w.tabs->size());
        if (d.where == Where::strip) {
            if (file) d.where = Where::centre;   // (it opens here; where its tab goes is the pane's business)
            else {
                // in front of the first tab whose middle is right of the pointer; else after the last
                int mine = -1, last = -1;
                float end = pane.origin.x;
                for (int i = 0; i < n; ++i) {
                    if (own && (*w.tabs)[static_cast<std::size_t>(i)].name == m.tab_drag->name) mine = i;
                    const auto tr = m.tab_rects.find((std::uint32_t{std::to_underlying(w.id)} << 8) | static_cast<std::uint32_t>(i));
                    if (tr == m.tab_rects.end() || !tr->second.ready()) continue;
                    const float x = tr->second.position.target().x, wd = tr->second.extent.target().x;
                    if (x < pane.origin.x || x >= pane.origin.x + pane.size.x || wd <= 0) continue;   // (folded into "+N": not on screen)
                    if (d.before < 0 && at.x < x + wd / 2) { d.before = i; d.mark_x = x; }
                    if (i > last) { last = i; end = x + wd; }
                }
                if (d.before < 0) {
                    d.mark_x = end;
                    if (last >= 0 && last + 1 < n) d.before = last + 1;   // (where the mark is: in front of the tabs "+N" holds)
                }
                // where it is already: nothing would change
                if (own && (d.before == mine || d.before == mine + 1 || (d.before < 0 && mine == n - 1))) return;
            }
        }
        if (own && (d.where == Where::centre || (n < 2 && !w.panel))) return;   // nothing would change
        out = d;
    });
    return out;
}

[[nodiscard]] static ScrollBar bar_of(const Window& w, const Look& l) {
    const int lines = w.vp.text->line_count();
    return {.look = l, .total_lines = lines, .progress = w.vp.pos.progress(lines, l.line_h), .height_px = TextArea::view_height(w.vp)};
}

bool engine_press(Model& m, std::uint64_t node, mayag::Vec2 local, mayag::MouseButton button, mayag::Mods mods) {
    if (!on_engine(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    if (const auto* act = std::get_if<target::Act>(&*t); act && button == mayag::MouseButton::right && act->what == Do::panel_row) {
        m.lisp_menu_title.reset();   // at the pointer
        g_engine->post("(eemacs-panel-menu " + std::to_string(act->arg) + ")");
        return true;
    }
    if (const auto* act = std::get_if<target::Act>(&*t); act && button == mayag::MouseButton::right && act->what == Do::find_row) {
        m.lisp_menu_title.reset();   // at the pointer
        g_engine->post("(eemacs-find-page-menu " + std::to_string(act->arg) + ")");
        return true;
    }
    if (const auto* bt = std::get_if<target::BufferTab>(&*t); bt && button == mayag::MouseButton::right) {
        m.lisp_menu_title.reset();   // at the pointer
        if (const auto* name = tab_name(m, bt->window, bt->index))
            g_engine->post("(eemacs-tab-menu " + std::to_string(std::to_underlying(bt->window)) + " " + eemacs::core::mouse::lisp_str(*name) + ")");
        return true;
    }
    if (const auto* dl = std::get_if<target::DocLine>(&*t)) {   // a block of a document: a press only selects its pane
        g_engine->post("(eemacs-focus-pane " + std::to_string(std::to_underlying(dl->window)) + ")");
        return true;
    }
    if (std::holds_alternative<target::DocCheck>(*t) || std::holds_alternative<target::DocCopy>(*t)) return true;   // (a click)
    if (const auto* ta = std::get_if<target::TextArea>(&*t)) {
        Window* w = window(m, ta->window);
        if (!w) return true;
        if (w->picture && button == mayag::MouseButton::left) m.picture_drag = {ta->window, w->vp.scroll->offset};   // (moves it about)
        if (w->markdown || (w->picture && button != mayag::MouseButton::right)) {   // a document to read: a press only selects its pane
            g_engine->post("(eemacs-focus-pane " + std::to_string(std::to_underlying(ta->window)) + ")");
            return true;
        }
        const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
        switch (button) {
            case mayag::MouseButton::left:
                // ⌘-click (a Mac) or Ctrl-click: go to the definition, as every editor does
                if (m.keymap == mayag::Keymap::mac ? mods.super : mods.ctrl) {
                    g_engine->post(eemacs::core::mouse::definition_at(std::to_underlying(ta->window), pos.line, pos.col));
                    return true;
                }
                if (mods.alt && mods.shift && beginner(m)) {   // Alt+Shift+drag: a box, a cursor on each of its lines
                    const int col = std::max(0, static_cast<int>(std::round((local.x - TextArea::text_x(w->vp, m.look)) / m.look.cell_w)));
                    m.grab = grab::Column{ta->window, pos.line, col, pos.line, col};
                    g_engine->post(eemacs::core::mouse::column_select(std::to_underlying(ta->window), pos.line, col, pos.line, col));
                    return true;
                }
                if (mods.alt && beginner(m)) {   // Alt+click: another cursor (Option on a Mac)
                    g_engine->post(eemacs::core::mouse::cursor_add_at(std::to_underlying(ta->window), pos.line, pos.col));
                    return true;
                }
                m.grab = grab::Select{ta->window, pos};
                if (mods.shift) {   // Shift+click: the selection reaches from where the cursor was to here
                    g_engine->post(eemacs::core::mouse::drag(std::to_underlying(ta->window), pos.line, pos.col));
                    return true;
                }
                g_engine->post(eemacs::core::mouse::press(std::to_underlying(ta->window), pos.line, pos.col,
                                                          eemacs::core::mouse::Button::left, false));
                return true;
            case mayag::MouseButton::middle:   // X11's paste-at-click (mouse-yank-at-point: at point)
                g_engine->post(eemacs::core::mouse::press(std::to_underlying(ta->window), pos.line, pos.col,
                                                          eemacs::core::mouse::Button::middle, false));
                return true;
            default:
                // right: with context-menu-mode Lisp builds the menu (context-menu-functions);
                // otherwise the frame's own context menu, whose items run Lisp commands
            {
                const Window* rw = find_window(m.tree, ta->window);
                // (a web page, Dired, help: what they offer is Lisp's to say)
                const bool cmm = m.snapshot && (m.snapshot->context_menu_mode || (beginner(m) && rw && rw->app_buffer));
                if (cmm) m.lisp_menu_title.reset();   // at the pointer
                g_engine->post(eemacs::core::mouse::press(std::to_underlying(ta->window), pos.line, pos.col,
                                                          eemacs::core::mouse::Button::right, cmm));
                return cmm;
            }
        }
    }
    if (const auto* gu = std::get_if<target::Gutter>(&*t)) {   // a line number: select the line
        Window* w = window(m, gu->window);
        if (!w || button != mayag::MouseButton::left) return false;
        const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
        m.grab = grab::Select{gu->window, Pos{pos.line, 0}, true};
        g_engine->post(eemacs::core::mouse::select_line(std::to_underlying(gu->window), pos.line));
        return true;
    }
    if (const auto* ch = std::get_if<target::ChangeAt>(&*t)) {   // a change bar: what a right click on its line offers
        if (button == mayag::MouseButton::middle) return true;
        m.selected = ch->window;
        clear_hover(m);
        m.overlay = overlay::ChangeMenu{ch->window, static_cast<int>(ch->line)};
        return true;
    }
    if (const auto* sb = std::get_if<target::SideBar>(&*t)) {
        m.grab = grab::Thumb{sb->window, true};
        return engine_drag(m, local);
    }
    if (const auto* sb = std::get_if<target::ScrollBar>(&*t)) {   // jump the view there; Lisp follows
        const Window* w = window(m, sb->window);
        m.grab = grab::Thumb{.window = sb->window, .grip = w ? bar_of(*w, m.look).grip(local.y) : 0.0f};
        return engine_drag(m, local);
    }
    if (const auto* mm = std::get_if<target::Minimap>(&*t)) {   // likewise: the view's middle goes where the press is
        m.grab = grab::Thumb{mm->window, false, true};
        return engine_drag(m, local);
    }
    return false;
}

bool engine_click(Model& m, std::uint64_t node, mayag::Vec2 local, int count, mayag::MouseButton button) {
    if (!on_engine(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    if (const auto* dl = std::get_if<target::DocLine>(&*t)) {   // twice on a block: to its text
        if (count == 2 && button == mayag::MouseButton::left)
            g_engine->post("(eemacs-preview-to-text " + std::to_string(std::to_underlying(dl->window)) + " " + std::to_string(dl->line + 1) + ")");
        return true;
    }
    if (const auto* dc = std::get_if<target::DocCheck>(&*t)) {
        g_engine->post("(eemacs-preview-tick " + std::to_string(std::to_underlying(dc->window)) + " " + std::to_string(dc->line + 1) + ")");
        return true;
    }
    if (const auto* cp = std::get_if<target::DocCopy>(&*t)) {
        if (const Window* w = window(m, cp->window); w && w->markdown)
            g_engine->post("(progn (kill-new " + eemacs::core::mouse::lisp_str(Markdown::code(*w->vp.text, static_cast<int>(cp->line))) + ") (message \"Copied the code\"))");
        return true;
    }
    if (const auto* ta = std::get_if<target::TextArea>(&*t)) {
        Window* w = window(m, ta->window);
        if (!w || button != mayag::MouseButton::left) return true;
        if (w->picture) {   // twice: its own size, or whole again
            if (count == 2) zoom_picture(m, ta->window, w->vp.doc->zoom == 1.0f ? PictureZoom::whole : PictureZoom::own);
            return true;
        }
        // 2: a word, 3: a line; 1, not a drag: on a link (a button, a help
        // reference, a dired file, an org link) Lisp's keymaps decide
        const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
        g_engine->post(eemacs::core::mouse::click(std::to_underlying(ta->window), pos.line, pos.col, count));
        return true;   // a single click already moved point on press
    }
    if (const auto* br = std::get_if<target::BreakAt>(&*t)) {
        if (button == mayag::MouseButton::left)
            g_engine->post("(eemacs-debug-click " + std::to_string(std::to_underlying(br->window)) + " " + std::to_string(br->line) + ")");
        return true;
    }
    if (const auto* fm = std::get_if<target::FoldMark>(&*t)) {
        g_engine->post("(eemacs-fold-click " + std::to_string(std::to_underlying(fm->window)) + " " + std::to_string(fm->line) + ")");
        return true;
    }
    if (const auto* qf = std::get_if<target::QuickFix>(&*t)) {
        if (button == mayag::MouseButton::left)
            g_engine->post("(eemacs-quick-fix-click " + std::to_string(std::to_underlying(qf->window)) + ")");
        return true;
    }
    if (const auto* sl = std::get_if<target::StickyLine>(&*t)) {
        if (button == mayag::MouseButton::left)
            g_engine->post("(eemacs-sticky-click " + std::to_string(std::to_underlying(sl->window)) + " " + std::to_string(sl->line) + ")");
        return true;
    }
    if (const auto* aa = std::get_if<target::AppAct>(&*t)) {   // the bar over an app
        if (button != mayag::MouseButton::left) return true;
        m.lisp_menu_title.reset();   // (its menu opens at the pointer)
        g_engine->post("(eemacs-app-act " + std::to_string(std::to_underlying(aa->window)) + " " + std::to_string(aa->index) + ")");
        return true;
    }
    if (const auto* pa = std::get_if<target::PaneAct>(&*t)) {   // a pane's own button: that pane first
        if (button == mayag::MouseButton::right) return true;
        if (pa->what == Do::pic_text) {
            g_engine->post("(with-selected-window (or (eemacs--window " + std::to_string(std::to_underlying(pa->window)) + ") (selected-window)) (image-toggle-display))");
            return true;
        }
        if (pa->what >= Do::pic_out && pa->what <= Do::pic_fit) {   // the bar over a picture
            zoom_picture(m, pa->window, pa->what == Do::pic_out ? PictureZoom::out : pa->what == Do::pic_in ? PictureZoom::in
                                        : pa->what == Do::pic_full ? PictureZoom::own : PictureZoom::whole);
            return true;
        }
        if (pa->what == Do::split) {   // where the second view goes: Zed's menu, at the button
            m.lisp_menu_title.reset();
            g_engine->post("(eemacs--leave-prompt (eemacs-pane-menu " + std::to_string(std::to_underlying(pa->window)) + "))");
            return true;
        }
        if (pa->what >= Do::web_back) {   // the browser's bar
            static constexpr const char* kWeb[] = {"back", "forward", "reload", "address", "reader", "outside", "more"};
            m.lisp_menu_title.reset();
            g_engine->post("(eemacs-web-act " + std::to_string(std::to_underlying(pa->window)) + " '" +
                           kWeb[std::min<int>(static_cast<int>(pa->what) - static_cast<int>(Do::web_back), 6)] + ")");
            return true;
        }
        const std::string_view cmd = pa->what == Do::back ? "eemacs-go-back" : pa->what == Do::forward ? "eemacs-go-forward"
                                   : pa->what == Do::new_file ? "eemacs-new-file" : pa->what == Do::split ? "eemacs-split-right"
                                   : pa->what == Do::new_terminal ? "eemacs-terminal-new" : pa->what == Do::more_tabs ? "switch-to-buffer" : "";
        if (!cmd.empty())
            g_engine->post("(eemacs--leave-prompt (let ((w (eemacs--window " + std::to_string(std::to_underlying(pa->window)) +
                           "))) (when (and w (not (window-parameter w 'window-side))) (select-window w))) (call-interactively '" +
                           std::string(cmd) + "))");
        return true;
    }
    if (const auto* act = std::get_if<target::Act>(&*t)) {
        if (button == mayag::MouseButton::right) return true;   // its menu opened on the press
        const std::string arg = std::to_string(act->arg);
        const auto call = [&](std::string_view cmd) { g_engine->post("(eemacs--leave-prompt (call-interactively '" + std::string(cmd) + "))"); };
        switch (act->what) {
            case Do::files_panel:   show_panel(m, "files"); break;
            case Do::git_panel:     show_panel(m, "git"); break;
            case Do::outline_panel: show_panel(m, "outline"); break;
            case Do::debug_panel:   show_panel(m, "debug"); break;
            case Do::terminal:      call("eemacs-terminal-toggle"); break;   // (one click hides it, wherever the keys are)
            case Do::search:        call("eemacs-search-project"); break;
            case Do::back:          call("eemacs-go-back"); break;
            case Do::forward:       call("eemacs-go-forward"); break;
            case Do::new_file:      call("eemacs-new-file"); break;
            case Do::split:         call("eemacs-split-right"); break;
            case Do::open_folder:   call("eemacs-open-folder"); break;
            case Do::new_terminal:  call("eemacs-terminal-new"); break;
            case Do::branch:        call("eemacs-switch-branch"); break;
            case Do::host:          call("eemacs-remote-menu"); break;
            case Do::panel_row:     g_engine->post("(eemacs-panel-row " + arg + ")"); break;
            case Do::panel_check:   g_engine->post("(eemacs-panel-check " + arg + ")"); break;
            case Do::panel_button:  g_engine->post("(eemacs-panel-button " + arg + ")"); break;
            case Do::ext_select:    g_engine->post("(eemacs-ext-select " + arg + ")"); break;
            case Do::ext_act:       g_engine->post("(eemacs-ext-act " + arg + ")"); break;
            case Do::ext_extra:     g_engine->post("(eemacs--leave-prompt (eemacs-ext-extra " + arg + "))"); break;
            case Do::find_row:      g_engine->post("(eemacs-find-page-open " + arg + ")"); break;
            case Do::find_field:    g_engine->post("(eemacs-find-page-focus " + arg + ")"); break;
            case Do::find_toggle: {
                if (act->arg == 5) { call("eemacs-edit-results"); break; }
                static constexpr const char* kWhat[] = {"case", "word", "regexp", "replace", "scope"};
                g_engine->post("(eemacs-find-page-toggle '" + std::string(kWhat[std::min<int>(act->arg, 4)]) + ")");
                break;
            }
            case Do::find_replace:
                g_engine->post(act->arg == 0xFFFF ? "(eemacs-find-page-replace)" : "(eemacs-find-page-replace " + arg + ")");
                break;
            case Do::more_tabs: case Do::pic_out: case Do::pic_in: case Do::pic_full: case Do::pic_fit: case Do::pic_text:
            case Do::web_back: case Do::web_forward: case Do::web_reload: case Do::web_address:
            case Do::web_reader: case Do::web_outside: case Do::web_more: break;   // (PaneActs)
            case Do::link: {
                std::string to;
                const Window* in = nullptr;
                for_each_window(m.tree, [&](const Window& w) {
                    if (w.markdown && to.empty() && !(to = Markdown::link(*w.vp.text, act->arg)).empty()) in = &w;
                });
                if (in && to.starts_with('#')) {   // a heading of its own: the view goes there
                    if (const auto line = Markdown::anchor(*in->vp.text, std::string_view(to).substr(1))) in->vp.doc->want = *line, in->vp.doc->goal = -1;
                    else g_engine->post("(message \"No heading here is called %s\" " + eemacs::core::mouse::lisp_str(to.substr(1)) + ")");
                } else if (in)
                    g_engine->post("(eemacs-follow-link " + eemacs::core::mouse::lisp_str(to) + " " + std::to_string(std::to_underlying(in->id)) + ")");
                break;
            }
        }
        return true;
    }
    if (const auto* fs = std::get_if<target::FindStep>(&*t)) {
        static constexpr const char* kOption[] = {"case", "word", "regexp", "all"};
        if (fs->step >= 10) {   // a click in a field, and the arrow that shows the one that replaces
            g_engine->post(fs->step == 12 ? "(eemacs-find-toggle-replace)"
                                          : fs->step == 11 ? "(eemacs-find-focus t)" : "(eemacs-find-focus nil)");
            return true;
        }
        if (fs->step >= 6) {
            g_engine->post("(eemacs-find-option '" + std::string(kOption[std::min(fs->step - 6, 3)]) + ")");
            return true;
        }
        static constexpr const char* kStep[] = {"previous", "next", "close"};
        static constexpr const char* kAnswer[] = {"y", "n", "!"};   // query-replace is waiting for a key
        const bool asking = m.snapshot && m.snapshot->find && m.snapshot->find->asking;
        if (asking)
            g_engine->type(fs->step >= 3 ? kAnswer[std::min(fs->step - 3, 2)] : fs->step == 2 ? "q" : fs->step == 0 ? "^" : "n");
        else if (fs->step >= 3) g_engine->post(fs->step == 5 ? "(eemacs-find-replace-all)" : "(eemacs-find-replace-one)");
        else g_engine->post("(eemacs-find-step '" + std::string(kStep[std::min<int>(fs->step, 2)]) + ")");
        return true;
    }
    if (const auto* cd = std::get_if<target::Candidate>(&*t)) {
        // once: a double click's second must not answer the question that comes next
        if (count < 2) g_engine->post(eemacs::core::mouse::candidate(cd->index));
        return true;
    }
    if (const auto* pi = std::get_if<target::PopupItem>(&*t); pi && m.snapshot && m.snapshot->popup) {
        // the completion popup: a click inserts that candidate
        g_engine->post(eemacs::core::mouse::popup_insert(m.snapshot->popup->offset + pi->index));
        return true;
    }
    if (const auto* fp = std::get_if<target::FormatLinePart>(&*t)) {
        // Lisp's mode/header line: its local-map's [mode-line mouse-N] binding runs
        using L = eemacs::core::mouse::Line;
        g_engine->post(eemacs::core::mouse::format_line(std::to_underlying(fp->window),
                                                        fp->header == 2 ? L::tab : fp->header == 1 ? L::header : L::mode,
                                                        static_cast<int>(fp->charpos), btn(button)));
        return true;
    }
    if (const auto* seg = std::get_if<target::ModeLineSeg>(&*t)) {
        const char* name = nullptr;
        switch (seg->seg) {
            case ModeSeg::buffer:      name = "buffer"; break;
            case ModeSeg::major_mode:  name = "major_mode"; break;
            case ModeSeg::minor_modes: name = "minor_modes"; break;
            case ModeSeg::vc:          name = "vc"; break;
            case ModeSeg::encoding:    name = "encoding"; break;
            case ModeSeg::state:       name = "state"; break;
            case ModeSeg::position:    if (!beginner(m)) return false; name = "position"; break;
            default: return false;   // position (line numbers), problems: the frame's
        }
        g_engine->post(eemacs::core::mouse::mode_line_segment(std::to_underlying(seg->window), name));
        return true;
    }
    if (const auto* cr = std::get_if<target::HeaderCrumb>(&*t)) {
        const Window* w = find_window(m.tree, cr->window);
        if (!w) return true;
        const auto* v = m.snapshot ? m.snapshot->window(std::to_underlying(cr->window)) : nullptr;
        const auto* b = v ? m.snapshot->buffer(v->buffer) : nullptr;
        g_engine->post(eemacs::core::mouse::crumb(
            std::to_underlying(cr->window),
            eemacs::core::mouse::crumb_dir(b ? b->file : std::string(), w->buffer.dirs.size(), cr->index)));
        return true;
    }
    if (const auto* wt = std::get_if<target::Tab>(&*t)) {   // a workspace tab: tab-bar in Lisp
        g_engine->post(eemacs::core::mouse::workspace(wt->index, button == mayag::MouseButton::middle));
        return true;
    }
    if (const auto* wc = std::get_if<target::TabClose>(&*t)) {
        if (button == mayag::MouseButton::right) return true;   // a right-click on the cross closes nothing
        g_engine->post(eemacs::core::mouse::workspace(wc->index, true));
        return true;
    }
    const auto tab = [&](WindowId wid, int index, bool close) {
        if (const auto* name = tab_name(m, wid, index))
            g_engine->post(eemacs::core::mouse::tab(std::to_underlying(wid), *name, close));
        return true;
    };
    if (std::holds_alternative<target::BufferTab>(*t) && button == mayag::MouseButton::right) return true;   // its menu is open
    if (const auto* bt = std::get_if<target::BufferTab>(&*t); bt && count == 2 && button == mayag::MouseButton::left) {   // keeps a preview
        if (const auto* name = tab_name(m, bt->window, bt->index)) g_engine->post("(eemacs-tab-keep " + eemacs::core::mouse::lisp_str(*name) + ")");
        return true;
    }
    if (const auto* bt = std::get_if<target::BufferTab>(&*t))
        return tab(bt->window, bt->index, button == mayag::MouseButton::middle);
    if (const auto* bc = std::get_if<target::BufferTabClose>(&*t))
        return button == mayag::MouseButton::right ? true : tab(bc->window, bc->index, true);   // (not a right-click)
    return false;
}

bool engine_drag(Model& m, mayag::Vec2 local) {
    if (!on_engine(m) || !g_engine) return false;
    if (const auto* th = std::get_if<grab::Thumb>(&m.grab)) {
        // the scroll bar is the view's; Lisp follows so redisplay agrees with it
        Window* w = window(m, th->window);
        if (!w) return true;
        if (th->sideways) { TextArea::drag_side_bar(w->vp, local.x, m.look); return true; }   // the view's alone
        if (th->minimap) {
            const int lines = w->vp.text->line_count();
            const float vh = TextArea::view_height(w->vp);
            const double top = Minimap::top_for(local.y, lines, vh / m.look.line_h, vh);
            const int line = static_cast<int>(top);
            w->vp.pos.to(line, lines, static_cast<float>(top - line) * m.look.line_h);
            g_engine->post(eemacs::core::mouse::scroll_to(std::to_underlying(th->window), w->vp.pos.top));
            return true;
        }
        const auto bar = bar_of(*w, m.look);
        w->vp.pos = eemacs::core::LineScroll::at_progress(bar.progress_for(local.y - th->grip), bar.total_lines, m.look.line_h);
        g_engine->post(eemacs::core::mouse::scroll_to(std::to_underlying(th->window), w->vp.pos.top));
        return true;
    }
    if (auto* box = std::get_if<grab::Column>(&m.grab)) {
        Window* w = window(m, box->window);
        if (!w) return true;
        const float vh = TextArea::view_height(w->vp);
        if (local.y < 0) TextArea::scroll(w->vp, -m.look.line_h, m.look);
        else if (local.y > vh) TextArea::scroll(w->vp, m.look.line_h, m.look);
        const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
        const int col = std::max(0, static_cast<int>(std::round((local.x - TextArea::text_x(w->vp, m.look)) / m.look.cell_w)));
        if (pos.line == box->to_line && col == box->to_col) return true;   // the same box: nothing to say
        box->to_line = pos.line;
        box->to_col = col;
        g_engine->post(eemacs::core::mouse::column_select(std::to_underlying(box->window), box->line, box->col, box->to_line, box->to_col));
        return true;
    }
    const auto* s = std::get_if<grab::Select>(&m.grab);
    if (!s) return false;
    Window* w = window(m, s->window);
    if (!w) return true;
    // past the top or bottom edge: scroll toward the pointer while selecting
    const float vh = TextArea::view_height(w->vp);
    if (local.y < 0) TextArea::scroll(w->vp, -m.look.line_h, m.look);
    else if (local.y > vh) TextArea::scroll(w->vp, m.look.line_h, m.look);
    if (local.x < 0) TextArea::scroll_sideways(w->vp, -3 * m.look.cell_w, m.look);
    else if (local.x > w->vp.scroll->viewport.x) TextArea::scroll_sideways(w->vp, 3 * m.look.cell_w, m.look);
    Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
    if (s->anchor.col == 0 && s->lines) pos = Pos{pos.line + (pos.line >= s->anchor.line ? 1 : 0), 0};   // whole lines
    g_engine->post(eemacs::core::mouse::drag(std::to_underlying(s->window), pos.line, pos.col));
    return true;
}

bool engine_command(Model& m, eemacs::core::Command c) {
    if (!on_engine(m) || !g_engine) return false;
    using C = eemacs::core::Command;
    switch (c) {
        // workspace tabs are Lisp's tab-bar (each keeps its own windows)
        case C::new_tab:          g_engine->post(eemacs::core::mouse::workspace_new()); return true;
        case C::close_tab:        g_engine->post("(call-interactively 'tab-close)"); return true;
        case C::next_tab:         g_engine->post("(call-interactively 'tab-next)"); return true;
        case C::prev_tab:         g_engine->post("(call-interactively 'tab-previous)"); return true;
        case C::close_other_tabs: g_engine->post("(call-interactively 'tab-close-other)"); return true;
        // the frame's chrome over every window: settings, so they survive Lisp's window changes
        case C::toggle_tab_line:
            set_setting(m, eemacs::core::Setting::file_tabs, !m.file_tabs);
            return true;
        case C::toggle_header_line:
            set_setting(m, eemacs::core::Setting::breadcrumbs, !m.breadcrumbs);
            return true;
        // what the frontend draws or configures: not buffer state
        case C::load_theme: case C::next_theme: case C::toggle_line_numbers: case C::toggle_hl_line:
        case C::toggle_scroll_bar: case C::toggle_sidebar: case C::toggle_indent_guides: case C::toggle_sideline:
        case C::toggle_profile: case C::choose_setup:
        case C::describe_mouse: case C::about: case C::filter_tree:
            return false;
        default: break;
    }
    const std::string sym(eemacs::core::info(c).name);
    // a click isn't a key: nothing should wait on a pending prefix
    m.open_menu.reset();
    m.menu_sel.reset();
    m.overlay = overlay::None{};
    // the start page and Settings are buffers in Lisp's windows, drawn as pages
    if (c == C::welcome) { g_engine->post("(eemacs-welcome t)"); return true; }
    if (c == C::settings) { g_engine->post("(eemacs-show-page \"Settings\")"); return true; }
    if (beginner(m)) { g_engine->post(eemacs::core::command_lisp(c)); return true; }   // as the palette and the keys do
    g_engine->post("(if (commandp '" + sym + ") (call-interactively '" + sym +
                   ") (message \"%s isn't available yet\" '" + sym + "))");
    return true;
}

bool zoom_picture(Model& m, std::optional<WindowId> pane, PictureZoom how) {
    Window* w = window(m, pane.value_or(m.selected));
    if (!w || !w->picture || !on_engine(m)) return false;
    auto& d = *w->vp.doc;
    auto& s = *w->vp.scroll;
    const float was = Picture::scale(d, s.viewport);
    d.zoom = how == PictureZoom::whole ? 0.0f : how == PictureZoom::own ? 1.0f : Picture::step(was, how == PictureZoom::in ? 1 : -1);
    // what is in the pane's middle stays there
    const float k = Picture::scale(d, s.viewport) / was;
    const mayag::Vec2 half{s.viewport.x / 2, s.viewport.y / 2};
    s.offset = {std::max(0.0f, (s.offset.x + half.x) * k - half.x), std::max(0.0f, (s.offset.y + half.y) * k - half.y)};
    load_picture(m, *w, std::string(d.file));
    return true;
}
bool drag_picture(Model& m, const mayag::Dragged& g) {
    if (!m.picture_drag) return false;
    if (Window* w = window(m, m.picture_drag->window); w && w->picture) {
        auto& s = *w->vp.scroll;
        s.scroll_to({std::clamp(m.picture_drag->from.x - g.travel.x(), 0.0f, std::max(0.0f, s.max_offset.x)),
                     std::clamp(m.picture_drag->from.y - g.travel.y(), 0.0f, std::max(0.0f, s.max_offset.y))});
    }
    return true;
}

bool engine_wheel(Model& m, std::uint64_t node, mayag::Vec2 delta) {
    if (!on_engine(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    // a list that moves a selection: whole rows, a trackpad's small steps added up
    const auto rows_of = [&](float dy) {
        m.list_wheel += -dy / 30.0f;
        const int n = static_cast<int>(m.list_wheel);
        m.list_wheel -= static_cast<float>(n);
        return std::clamp(n, -12, 12);
    };
    const auto repeat = [](std::string_view form, int n) {
        std::string all = "(progn";
        for (int i = 0; i < n; ++i) all += std::string(" ") + std::string(form);
        return all + ")";
    };
    if (std::holds_alternative<target::Candidate>(*t) || std::holds_alternative<target::Minibuffer>(*t)) {
        if (const int n = rows_of(delta.y); n != 0) g_engine->post(repeat(eemacs::core::mouse::completion_wheel(n > 0), std::abs(n)));
        return true;
    }
    if (std::holds_alternative<target::PopupItem>(*t) && m.snapshot && m.snapshot->popup) {
        if (const int n = rows_of(delta.y); n != 0) g_engine->post(repeat(n > 0 ? "(eemacs-popup-next)" : "(eemacs-popup-previous)", std::abs(n)));
        return true;
    }
    // a menu, a hint, a button: the wheel over it moves nothing behind it
    if (std::holds_alternative<target::MenuItem>(*t) || std::holds_alternative<target::Popup>(*t) ||
        std::holds_alternative<target::FindStep>(*t) || std::holds_alternative<target::MenuTitle>(*t))
        return true;
    // a row of a page that is a list: the page scrolls
    if (const auto* act = std::get_if<target::Act>(&*t); act && act->what >= Do::ext_select && act->what <= Do::find_replace) {
        const std::string_view page = act->what >= Do::find_row ? "Find in Project" : "Extensions";
        for_each_window(m.tree, [&](Window& w) { if (w.buffer.name == page) w.vp.scroll->scroll_by(delta); });
        return true;
    }
    // (the lines pinned at the top of the text scroll it as the text under them does)
    const auto* over = std::get_if<target::StickyLine>(&*t);
    const auto* map = std::get_if<target::Minimap>(&*t);
    const auto* ta = std::get_if<target::TextArea>(&*t);
    if (!ta && !over && !map) return false;
    const WindowId wid = ta ? ta->window : over ? over->window : map->window;
    Window* w = window(m, wid);
    if (!w) return true;
    const bool ctrl = std::exchange(m.zoom_wheel, false);
    if (w->picture && ctrl) {
        if (delta.y != 0) zoom_picture(m, wid, delta.y > 0 ? PictureZoom::in : PictureZoom::out);
        return true;
    }
    if (w->page || w->find_page || w->markdown || w->picture || is_page(w->buffer.name)) {   // a rendered page scrolls in pixels; not buffer state
        w->vp.scroll->scroll_by(delta);
        return true;
    }
    if (std::exchange(m.side_wheel, false) && delta.x == 0) std::swap(delta.x, delta.y);
    if (std::abs(delta.x) > std::abs(delta.y)) {   // one way at a time: a trackpad's flick is never quite straight
        TextArea::scroll_sideways(w->vp, -delta.x, m.look);
        return true;
    }
    TextArea::scroll(w->vp, -delta.y, m.look);
    // Lisp's window-start follows, so C-v and redisplay agree with the view
    g_engine->post(eemacs::core::mouse::scroll_to(std::to_underlying(wid), w->vp.pos.top));
    return true;
}

} // namespace eemacs::app
