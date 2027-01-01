#include "editor/documents.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>

#include <unistd.h>

#include <mayag/font/svg_text.hpp>

#include <eemacs/core/figure.hpp>
#include <eemacs/core/markdown.hpp>
#include <eemacs/core/mouse.hpp>

#include "editor/backend.hpp"
#include "editor/images.hpp"

namespace eemacs::app {

namespace {

namespace md = eemacs::core::markdown;
using eemacs::core::mouse::lisp_str;
using eemacs::gui::DocPage;
using eemacs::gui::DocPicture;

/// The file whose text a preview shows ("Preview: notes.md" is notes.md's).
[[nodiscard]] std::string document_file(const Model& m, const Window& w) {
    constexpr std::string_view kPreview = "Preview: ";
    if (!m.snapshot) return {};
    if (!w.buffer.name.starts_with(kPreview)) {   // (a song's page is its own file's)
        const auto* v = m.snapshot->window(std::to_underlying(w.id));
        const auto* b = v ? m.snapshot->buffer(v->buffer) : nullptr;
        return b ? b->file : std::string();
    }
    for (const auto& b : m.snapshot->all_buffers)
        if (b.name == std::string_view(w.buffer.name).substr(kPreview.size())) return b.file;
    return {};
}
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
[[nodiscard]] std::string hex(const mayag::Color<mayag::Srgb>& c) {
    char b[8];
    const auto n = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
    std::snprintf(b, sizeof b, "#%02x%02x%02x", static_cast<unsigned>(n(c.c0)), static_cast<unsigned>(n(c.c1)), static_cast<unsigned>(n(c.c2)));
    return b;
}
/// `a` over `b`, `k` of it: a theme's faint colours as solid ones.
[[nodiscard]] std::string mixed(const mayag::Color<mayag::Srgb>& a, const mayag::Color<mayag::Srgb>& b, float k) {
    auto c = b;
    k *= a.a;
    c.c0 += (a.c0 - b.c0) * k;
    c.c1 += (a.c1 - b.c1) * k;
    c.c2 += (a.c2 - b.c2) * k;
    return hex(c);
}

constexpr const char* kLetters = "Inter, 'SF Pro Text', 'Segoe UI', 'Noto Sans', sans-serif";   // a diagram's: near the interface's own

[[nodiscard]] eemacs::core::FigureStyle figure_style(const Model& m) {
    const auto& t = current_theme(m);
    eemacs::core::FigureStyle s;
    const auto& g = t.bg_window;
    s.ink = mixed(t.fg_default, g, 1);
    s.dim = mixed(t.fg_dim, g, 1);
    s.line = mixed(t.fg_default, g, 0.42f);
    s.ground = hex(g);
    s.fill = mixed(t.fg_default, g, 0.07f);
    s.accent = mixed(t.fg_accent, g, 1);
    s.tones = {mixed(t.fg_info, g, 1), mixed(t.fg_success, g, 1), mixed(t.fg_warning, g, 1), mixed(t.fg_error, g, 1),
               mixed(t.fl_keyword, g, 1), mixed(t.fl_function, g, 1), mixed(t.fl_string, g, 1), mixed(t.fl_number, g, 1)};
    s.px = m.look.ui + 0.5f;
    s.font = kLetters;
    s.measure = [](std::string_view text, float px, bool bold) {   // by the letters it will be drawn with
        float w = 0;
        if (const auto& shape = mayag::imageio::svg_text_shaper())
            for (const auto& glyph : shape(text, {.family = kLetters, .size = px, .weight = bold ? 700 : 400})) w += glyph.advance;
        return w;
    };
    return s;
}

/// The texture of a picture that is `w` by `h` on the page, asked for if it is new.
void texture(Model& m, DocPicture& p, const eemacs::core::ImageSpec& spec, float w, float h) {
    const auto key = std::tuple{spec.key, std::max(1, static_cast<int>(std::lround(w))), std::max(1, static_cast<int>(std::lround(h)))};
    auto [it, fresh] = m.pictures.try_emplace(key);
    if (fresh) m.pictures_wanted.emplace_back(spec, std::get<1>(key), std::get<2>(key));
    p.handle = it->second.handle;
    p.failed = it->second.failed;
}
[[nodiscard]] eemacs::core::ImageSpec drawn_spec(const DocPicture& p) {
    return {.key = std::hash<std::string>{}(*p.svg) | 1u, .type = "svg", .data = p.svg};
}
[[nodiscard]] float sharpness(const DocPicture& p) { return std::min(2.0f, 4096.0f / std::max({p.w, p.h, 1.0f})); }   // (for twice the density; no more than a texture holds)

/// The windows' documents, but `not_this`.
[[nodiscard]] bool shown_elsewhere(Model& m, const DocState* not_this, const std::string& name) {
    bool is = false;
    for_each_window(m.tree, [&](const Window& o) { is |= o.markdown && o.vp.doc.get() != not_this && o.vp.doc->pictures.contains(name); });
    return is;
}

constexpr std::string_view kPicture = "\x02picture";   // a paste for no terminal

} // namespace

bool document_paste(Model&, const ShellPaste& p) {
    if (p.name != kPicture) return false;
    if (p.picture.empty()) { g_engine->post("(message \"There is nothing to paste\")"); return true; }
    std::error_code ec;
    std::string at = (std::filesystem::temp_directory_path(ec) / "eemacs-picture-XXXXXX").string();
    const int fd = ::mkstemp(at.data());
    if (fd < 0) return true;
    ::close(fd);
    std::ofstream(at, std::ios::binary) << p.picture;
    g_engine->post("(unwind-protect (eemacs-markdown-insert-picture " + lisp_str(at) + ") (delete-file " + lisp_str(at) + "))");
    return true;
}

void document_pictures(Model& m, Window& w) {
    static std::once_flag letters;
    std::call_once(letters, [] { mayag::imageio::use_system_svg_fonts(); });
    auto& doc = *w.vp.doc;
    const auto& t = current_theme(m);
    std::uint64_t inked = 17;
    for (const float v : {t.fg_default.c0, t.fg_default.c1, t.bg_window.c0, t.bg_window.c1, t.bg_window.c2, t.fg_accent.c0, t.fg_accent.c1, m.look.ui})
        inked = inked * 1099511628211ull ^ std::hash<float>{}(v);
    const auto pref = m.lisp_prefs.find(eemacs::core::Setting::web_pictures);
    const bool web = pref != m.lisp_prefs.end() && pref->second == 1;
    inked = inked * 2 + web;
    const bool changed = doc.of != w.vp.text.get() || !doc.blocks;
    if (changed || doc.inked != inked) {
        if (changed) {
            std::string source;
            for (int i = 0; i < w.vp.text->line_count(); ++i) source += std::string(w.vp.text->line(i)) + "\n";
            doc.blocks = std::make_shared<const std::vector<md::Block>>(md::parse(source));
            doc.of = w.vp.text.get();
        }
        const bool same_ink = std::exchange(doc.inked, inked) == inked;
        const std::string file = document_file(m, w);
        gui::DocPictures now;
        const auto keep = [&](const std::string& name, auto&& usable) {
            const auto had = doc.pictures.find(name);
            if (had == doc.pictures.end() || !usable(had->second)) return false;
            now[name] = had->second;
            return true;
        };
        const auto drawn = [&](const std::string& name, auto&& draw) {
            if (now.contains(name) || (same_ink && keep(name, [](const DocPicture&) { return true; }))) return;
            eemacs::core::Figure f = draw();
            DocPicture p{.baseline = f.baseline, .error = std::move(f.error)};
            if (f.ok()) {
                p.w = std::max(1.0f, f.w);
                p.h = std::max(1.0f, f.h);
                p.svg = std::make_shared<const std::string>(std::move(f.svg));
            }
            now[name] = std::move(p);
        };
        const std::string ink = mixed(t.fg_default, t.bg_window, 1);
        const float px = m.look.ui + 1.5f;
        const auto picture = [&](const std::string& name) {
            if (name.empty() || name.starts_with("data:") || now.contains(name)) return;
            if (name.starts_with("http://") || name.starts_with("https://")) {   // (one on the web stays a link unless asked for: reading a document tells nobody)
                if (web && !keep(name, [](const DocPicture& p) { return !p.failed; })) now[name] = DocPicture{.file = name};
                return;
            }
            if (name.contains("://") || file.empty()) return;
            const auto at = (std::filesystem::path(file).parent_path() / unescaped(name)).lexically_normal().string();
            if (!keep(name, [&](const DocPicture& p) { return p.file == at && !p.failed; })) now[name] = DocPicture{.file = at};
        };
        const auto spans = [&](const std::vector<md::Span>& l) {
            for (const auto& s : l) {
                if (s.math) drawn(DocPage::math_name(s.text, s.code), [&] { return eemacs::core::math_figure(s.text, s.code, px * 1.12f, ink); });
                else if (s.image) picture(s.link), picture(s.dark);
            }
        };
        for (const auto& b : *doc.blocks) {
            spans(b.spans);
            for (const auto& r : b.rows) for (const auto& c : r) spans(c);
            if (b.kind == md::Block::Kind::math) drawn(DocPage::math_name(b.text, true), [&] { return eemacs::core::math_figure(b.text, true, px * 1.2f, ink); });
            if (b.kind == md::Block::Kind::code && b.lang.starts_with("mermaid"))
                drawn(DocPage::diagram_name(b.text), [&] { return eemacs::core::diagram_figure(b.text, figure_style(m)); });
        }
        // a drawing that is gone (a formula while it was typed) gives its texture back
        for (const auto& [name, p] : doc.pictures) {
            if (!p.svg || (now.contains(name) && now[name].svg == p.svg) || shown_elsewhere(m, &doc, name)) continue;
            const float k = sharpness(p);
            const auto it = m.pictures.find({drawn_spec(p).key, std::max(1, static_cast<int>(std::lround(p.w * k))), std::max(1, static_cast<int>(std::lround(p.h * k)))});
            if (it == m.pictures.end() || it->second.handle == 0) continue;
            m.pictures_done.push_back(it->second.handle);
            m.pictures.erase(it);
        }
        doc.pictures = std::move(now);
        ++doc.pictured;
    }
    for (auto& [name, p] : doc.pictures) {
        if (p.handle || p.failed) continue;
        const float was = p.w;
        if (p.svg) texture(m, p, drawn_spec(p), p.w * sharpness(p), p.h * sharpness(p));
        else if (!p.file.empty()) {
            const auto here = picture_here(p.file);
            if (!here) continue;
            std::error_code ec;
            const auto when = std::filesystem::last_write_time(*here, ec).time_since_epoch().count();
            const eemacs::core::ImageSpec spec{.key = std::hash<std::string>{}(*here + "\n" + std::to_string(when)) | 1u, .file = *here};
            const auto nat = ec ? std::nullopt : measure_image(spec);
            if (!nat || nat->first < 1 || nat->second < 1) { p.failed = true; ++doc.pictured; continue; }
            p.w = std::max(1.0f, nat->first);
            p.h = std::max(1.0f, nat->second);
            const float k = std::min(picture_format(spec) == pictures::Format::svg ? 2.0f : 1.0f, 2048.0f / std::max(p.w, p.h));   // (no more than a pane can show)
            texture(m, p, spec, p.w * k, p.h * k);
        }
        if (p.w != was || p.failed) ++doc.pictured;
    }
}

void document_find(const Model& m, Window& w) {
    auto& doc = *w.vp.doc;
    const bool finding = m.snapshot && m.snapshot->find && w.id == m.selected;
    const std::string query = finding ? m.snapshot->find->query : std::string();
    const int line = w.vp.point.line;
    if (query == doc.find && line == doc.find_line) return;
    if ((finding && !query.empty()) || (doc.find_line < 0 && line > 0)) doc.want = std::max(0, line - 3), doc.goal = -1, doc.to_end = false;
    doc.find = query;
    doc.find_line = line;
}

bool document_press(Model& m, const Target& t, mayag::Vec2 local, mayag::MouseButton button) {
    if (const auto* b = std::get_if<target::DocBody>(&t)) {
        g_engine->post("(eemacs-focus-pane " + std::to_string(std::to_underlying(b->window)) + ")");
        Window* w = window(m, b->window);
        if (!w || !w->markdown) return true;
        if (button == mayag::MouseButton::left) {
            w->vp.doc->press = local;
            m.doc_drag = Model::DocDrag{b->window, local, w->vp.scroll->offset.y};
        } else if (button == mayag::MouseButton::right) {
            m.lisp_menu_title.reset();   // at the pointer
            g_engine->post("(eemacs-preview-menu " + std::to_string(std::to_underlying(b->window)) + " " + std::to_string(Markdown::line_at(*w->vp.doc, local) + 1) + " " +
                           lisp_str(Markdown::selected(*w->vp.doc)) + ")");
        }
        return true;
    }
    return std::holds_alternative<target::DocLink>(t) || std::holds_alternative<target::DocFold>(t) || std::holds_alternative<target::DocCheck>(t) ||
           std::holds_alternative<target::DocCopy>(t);   // (a click)
}

bool document_drag(Model& m, const mayag::Dragged& g) {
    if (!m.doc_drag) return false;
    if (Window* w = window(m, m.doc_drag->window); w && w->markdown) {
        const mayag::Vec2 at{m.doc_drag->from.x + g.travel.x(), m.doc_drag->from.y + g.travel.y() + w->vp.scroll->offset.y - m.doc_drag->offset};
        w->vp.doc->drag = at;
        // past the pane's edge the page comes along
        auto& s = *w->vp.scroll;
        const float y = at.y + Markdown::kAbove - s.offset.y, past = y < 0 ? y : y > s.viewport.y ? y - s.viewport.y : 0.0f;
        if (past != 0) s.scroll_by({0, -past * 0.25f});
    }
    return true;
}

bool document_click(Model& m, const Target& t, mayag::Vec2 local, int count, mayag::MouseButton button) {
    const auto id = [](WindowId w) { return std::to_string(std::to_underlying(w)); };
    if (const auto* b = std::get_if<target::DocBody>(&t)) {   // twice: to its text
        const Window* w = window(m, b->window);
        if (w && w->markdown && count == 2 && button == mayag::MouseButton::left)
            g_engine->post("(eemacs-preview-to-text " + id(b->window) + " " + std::to_string(Markdown::line_at(*w->vp.doc, local) + 1) + ")");
        return true;
    }
    if (const auto* c = std::get_if<target::DocCheck>(&t)) {
        g_engine->post("(eemacs-preview-tick " + id(c->window) + " " + std::to_string(c->line + 1) + ")");
        return true;
    }
    if (const auto* f = std::get_if<target::DocFold>(&t)) {
        if (Window* w = window(m, f->window); w && w->markdown)
            if (auto& folds = w->vp.doc->folds; !folds.erase(static_cast<int>(f->index))) folds.insert(static_cast<int>(f->index));
        return true;
    }
    if (const auto* c = std::get_if<target::DocCopy>(&t)) {
        if (const Window* w = window(m, c->window); w && w->markdown && w->vp.doc->page && c->part < w->vp.doc->page->parts.size())
            g_engine->post("(progn (kill-new " + lisp_str(w->vp.doc->page->parts[c->part].code) + ") (message \"Copied the code\"))");
        return true;
    }
    if (const auto* l = std::get_if<target::DocLink>(&t)) {
        Window* w = window(m, l->window);
        if (!w || !w->markdown || !w->vp.doc->page || l->index >= w->vp.doc->page->links.size()) return true;
        const std::string to = w->vp.doc->page->links[l->index];
        if (!to.starts_with('#')) g_engine->post("(eemacs-follow-link " + lisp_str(to) + " " + id(l->window) + ")");
        else if (!Markdown::go_to(*w->vp.doc, std::string_view(to).substr(1)))   // a heading of its own: the view goes there
            g_engine->post("(message \"No heading here is called %s\" " + lisp_str(to.substr(1)) + ")");
        return true;
    }
    return false;
}

std::optional<Cmd> document_key(Model& m, const mayag::KeyEvent& k) {
    Window* w = window(m, m.selected);
    if (w && !w->markdown && m.clipboard_wordless && beginner(m) && k.key == mayag::Key::v && (k.mods.ctrl || k.mods.super) && !k.mods.alt && !k.mods.shift &&
        w->vp.text && w->vp.text->doc.lang() == eemacs::core::Lang::markdown && !w->buffer.readonly && !(m.snapshot && m.snapshot->minibuffer))
        return Cmd{mayag::ReadClipboardData<Msg>{{"image/png"}, [](mayag::ClipboardData d) -> Msg {
            ShellPaste p{std::string(kPicture), {}, {}};
            for (auto& i : d.items) if (i.mime == "image/png") p.picture = std::move(i.data);
            return p;
        }}};
    if (!w || !w->markdown || !w->vp.doc->page || !beginner(m)) return std::nullopt;
    auto& doc = *w->vp.doc;
    const bool command = (k.mods.ctrl || k.mods.super) && !k.mods.alt && !k.mods.shift;
    if (command && k.key == mayag::Key::a) {
        doc.from = 0;
        doc.to = static_cast<std::uint32_t>(doc.page->words.size());
        return Cmd{};
    }
    if (doc.from == doc.to) return std::nullopt;
    if (command && k.key == mayag::Key::c) {
        const std::string text = Markdown::selected(doc);
        g_engine->post("(progn (kill-new " + lisp_str(text) + ") (message \"Copied\"))");
        return Cmd{};
    }
    if (k.key == mayag::Key::escape) { doc.from = doc.to = 0; return Cmd{}; }
    return std::nullopt;
}

} // namespace eemacs::app
