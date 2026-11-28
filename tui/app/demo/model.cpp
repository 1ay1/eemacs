// demo — sample buffers and the initial frame layout.

#include "demo/model.hpp"

#include <maya/device/theme_canvas.hpp>

namespace demo {

namespace {

constexpr std::string_view kCpp = R"cpp(// text_area.cpp — the body of a window: Gutter │ text │ ScrollBar.
#include <eemacs/tui/frame/window_tree/window/text_area/text_area.hpp>

#include <algorithm>
#include <maya/dsl.hpp>

namespace eemacs::tui {

/// Face of the syntax span covering byte `b`.
[[nodiscard]] Face syntax_at(const std::vector<FaceSpan>& spans, std::size_t b) noexcept {
    auto it = std::ranges::upper_bound(spans, b, {}, &FaceSpan::beg);
    if (it == spans.begin()) return Face::default_;
    --it;
    return b < it->beg + it->len ? it->face : Face::default_;
}

Element TextArea::view() const {
    return maya::dsl::component([self = *this](int w, int h) {
        return self.render(w, h);
    }).grow(1).build();
}

Element TextArea::render(int w, int rows) const {
    const Text& t = *vp.text;
    Gutter g{.window = window, .first_line = vp.top, .rows = rows};
    const int tw = std::max(1, w - g.width() - 1);

    std::vector<Element> lines;
    lines.reserve(static_cast<std::size_t>(rows));
    for (int r = 0; r < rows; ++r)
        lines.push_back(line(vp.top + r, tw));   
    return h(g, v(std::move(lines)) | width(tw), ScrollBar{}).build();
}

Pos TextArea::pos_at(const Text& t, int top, int hscroll, Cell local) noexcept {
    const int li = std::clamp(top + local.y, 0, t.line_count() - 1);
    const auto s = t.line(li);
    return {li, std::min(col_at_display(s, hscroll, local.x), col_count(s))};
}

template <class Runs>
concept StyledLine = requires(Runs r) { r.add("x", Face::region); r.width(); };

static_assert(sizeof(Pos) == 2 * sizeof(int), "Pos is two ints");
constexpr int kTabWidth = 8;   // TODO: honour tab-width per buffer

} // namespace eemacs::tui
)cpp";

constexpr std::string_view kInit = R"el(;;; init.el --- eemacs configuration  -*- lexical-binding: t; -*-

;;; Commentary:
;; The UI is a tree of widgets; this file only says which ones you want.

;;; Code:

(use-package eemacs-ui
  :custom
  (eemacs-theme 'eemacs-mocha)
  (display-line-numbers-type 'relative)
  (scroll-bar-mode t)
  (tab-line-mode t)
  :config
  (menu-bar-mode 1)
  (tab-bar-mode 1)
  (which-key-mode 1))

(defun my/open-config ()
  "Visit this file."
  (interactive)
  (find-file (expand-file-name "init.el" user-emacs-directory)))

(keymap-set global-map "C-c i" #'my/open-config)

(use-package vertico :init (vertico-mode 1))
(use-package marginalia :init (marginalia-mode 1))
(use-package corfu :custom (corfu-auto t) :init (global-corfu-mode 1))

(setq mouse-wheel-scroll-amount '(3 ((shift) . hscroll))
      mouse-drag-copy-region t
      pixel-scroll-precision-mode t)

(provide 'init)
;;; init.el ends here
)el";

constexpr std::string_view kScratch = R"el(;; This buffer is for text that is not saved, and for Lisp evaluation.
;; To create a file, visit it with C-x C-f and enter text in its buffer.

(+ 1 2 3)

(mapcar (lambda (w) (window-buffer w)) (window-list))
)el";

constexpr std::string_view kReadme = R"md(# eemacs

A modern Emacs, TUI first.

- every surface is a widget, the widget tree is the file tree
- faces resolve against a live theme (load-theme repaints everything)
- the mouse is first-class: click, double/triple-click, drag, wheel, hover

## Keys in this demo

  M-x       command palette (vertico + marginalia)
  C-x       which-key            C-x 2/3/0/o   windows
  C-x g     magit transient      M-/          corfu at point
  F10       menu bar             C-c t        next theme
  C-q       quit
)md";

[[nodiscard]] std::vector<Decoration> matches_of(const Text& t, std::string_view word, Face f) {
    std::vector<Decoration> out;
    for (int li = 0; li < t.line_count(); ++li) {
        const auto s = t.line(li);
        for (std::size_t at = s.find(word); at != std::string_view::npos; at = s.find(word, at + 1)) {
            const int c = col_count(s.substr(0, at));
            out.push_back({{{li, c}, {li, c + col_count(word)}}, f});
        }
    }
    return out;
}

[[nodiscard]] std::vector<ScrollMark> marks_of(const std::vector<Decoration>& ds) {
    std::vector<ScrollMark> out;
    for (const auto& d : ds) out.push_back({d.range.beg.line, Face::scroll_bar_mark});
    return out;
}

[[nodiscard]] std::vector<Buffer> sample_buffers() {
    std::vector<Buffer> bs;

    Buffer cpp{
        .info = {
            .name = "text_area.cpp",
            .dirs = {"eemacs", "src", "ui", "text_area"},
            .modified = true,
            .major_mode = "C++",
            .minor_modes = {"Eglot", "Corfu", "Flymake"},
            .vc_branch = "main",
            .diagnostics = {.errors = 1, .warnings = 2},
            .which_function = "TextArea::render",
        },
        .text = Text::make(kCpp, Lang::cpp),
    };
    cpp.decorations = matches_of(*cpp.text, "rows", Face::lazy_highlight);
    if (!cpp.decorations.empty()) cpp.decorations[2].face = Face::match;
    cpp.scroll_marks = marks_of(cpp.decorations);
    cpp.scroll_marks.push_back({33, Face::fringe_error});
    cpp.fringe = {
        {21, FringeMark::modified}, {22, FringeMark::modified}, {23, FringeMark::added},
        {24, FringeMark::added}, {33, FringeMark::error}, {48, FringeMark::warning},
        {49, FringeMark::warning}, {15, FringeMark::breakpoint}, {41, FringeMark::removed},
    };
    cpp.point = {27, 18};
    bs.push_back(std::move(cpp));

    Buffer init{
        .info = {
            .name = "init.el",
            .dirs = {"~", ".config", "eemacs"},
            .major_mode = "ELisp/l",
            .minor_modes = {"Paredit", "ElDoc"},
            .vc_branch = "dotfiles",
            .diagnostics = {.notes = 1},
            .which_function = "use-package eemacs-ui",
        },
        .text = Text::make(kInit, Lang::elisp),
        .fringe = {{8, FringeMark::added}, {9, FringeMark::added}, {29, FringeMark::modified}},
    };
    init.point = {10, 22};
    bs.push_back(std::move(init));

    bs.push_back(Buffer{
        .info = {.name = "*scratch*", .major_mode = "Lisp Interaction", .minor_modes = {"ElDoc"}},
        .text = Text::make(kScratch, Lang::elisp),
        .point = {3, 9},
    });
    bs.push_back(Buffer{
        .info = {.name = "README.md", .dirs = {"eemacs"}, .readonly = true, .major_mode = "Markdown",
                 .vc_branch = "main"},
        .text = Text::make(kReadme, Lang::plain),
    });
    return bs;
}

[[nodiscard]] std::vector<TabLine::Tab> tabs_for(const std::vector<Buffer>& bs) {
    std::vector<TabLine::Tab> out;
    for (const auto& b : bs) out.push_back({b.info.name, b.info.modified});
    return out;
}

} // namespace

const Buffer* buffer_named(const Model& m, std::string_view name) {
    for (const auto& b : m.buffers)
        if (b.info.name == name) return &b;
    return nullptr;
}

Window* selected_window(Model& m) { return find_window(m.tree.root, m.selected); }

void show(Model& m, Window& w, const Buffer& b) {
    w.buffer = b.info;
    w.vp = Viewport{
        .text = b.text,
        .top = std::max(0, b.point.line - 6),
        .point = b.point,
        .decorations = b.decorations,
        .fringe = b.fringe,
        .scroll_marks = b.scroll_marks,
    };
    if (w.tabs)
        for (std::size_t i = 0; i < w.tabs->size(); ++i)
            if ((*w.tabs)[i].name == b.info.name) w.current_tab = static_cast<int>(i);
    (void)m;
}

void message(Model& m, std::string text, echo::Severity s) {
    m.echo = echo::Message{s, std::move(text)};
}

void apply_theme(Model& m, std::size_t index) {
    const auto all = themes::all();
    m.theme = index % all.size();
    maya::app_set_theme(*all[m.theme].theme);
    message(m, "Loaded theme \u2018" + std::string(all[m.theme].name) + "\u2019");
}

Model initial_model() {
    Model m;
    m.buffers = sample_buffers();
    const auto tabs = tabs_for(m.buffers);

    Window left{.id = WindowId{1}, .tabs = tabs};
    show(m, left, m.buffers[0]);
    Window top_right{.id = WindowId{2}, .tabs = tabs};
    show(m, top_right, m.buffers[1]);
    Window bottom_right{.id = WindowId{3}, .header_line = false};
    show(m, bottom_right, m.buffers[2]);
    bottom_right.display.numbers = LineNumbers::off;
    bottom_right.display.fill_column.reset();

    Split right{.id = SplitId{2}, .axis = Axis::column, .weights = {2.f, 1.f}};
    right.children.push_back({std::move(top_right)});
    right.children.push_back({std::move(bottom_right)});
    Split root{.id = SplitId{1}, .axis = Axis::row, .weights = {1.15f, 1.f}};
    root.children.push_back({std::move(left)});
    root.children.push_back({std::move(right)});
    m.tree.root = WindowNode{std::move(root)};
    m.selected = WindowId{1};
    return m;
}

} // namespace demo
