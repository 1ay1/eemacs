// demo — sample buffers and the initial frame layout.

#include "demo/commands.hpp"

#include <maya/device/theme_canvas.hpp>

#include <eemacs/core/problems.hpp>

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
    cpp.fringe = {
        {21, FringeMark::modified}, {22, FringeMark::modified}, {23, FringeMark::added},
        {24, FringeMark::added}, {15, FringeMark::breakpoint}, {41, FringeMark::removed},
    };
    // problems: the word underlined, a dot in the gutter, a tick on the scroll bar
    for (const auto& p : eemacs::core::sample_problems(eemacs::core::Frontend::tui)) {
        const auto at = eemacs::core::find_word(cpp.text->line(p.line), p.word);
        if (!at) continue;
        const bool err = p.severity == eemacs::core::ProblemSeverity::error;
        const Severity s = err ? Severity::error
                         : p.severity == eemacs::core::ProblemSeverity::warning ? Severity::warning : Severity::note;
        cpp.diagnostics.push_back({{{p.line, at->beg}, {p.line, at->end}}, s, std::string(p.message)});
        cpp.fringe.push_back({p.line, err ? FringeMark::error : FringeMark::warning});
        cpp.scroll_marks.push_back({p.line, err ? Face::fringe_error : Face::fringe_warning});
    }
    const auto n = eemacs::core::count_problems(eemacs::core::sample_problems(eemacs::core::Frontend::tui));
    cpp.info.diagnostics = {.errors = n.errors, .warnings = n.warnings, .notes = n.notes};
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
    // drawn as the start page (welcome_page), never as text
    bs.push_back(Buffer{.info = {.name = "Welcome", .readonly = true, .major_mode = "Start Page"},
                        .text = Text::make("", Lang::plain)});
    bs.push_back(Buffer{.info = {.name = "Settings", .readonly = true, .major_mode = "Settings"},
                        .text = Text::make("", Lang::plain)});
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
        .diagnostics = b.diagnostics,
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

    // Beginner: code | start page, two calm panes. set_profile(emacs) turns
    // the right pane into the classic init.el-over-*scratch* column.
    Window left{.id = WindowId{1}, .tabs = tabs};
    show(m, left, m.buffers[0]);
    Window right{.id = WindowId{2}, .tabs = tabs};
    show(m, right, *buffer_named(m, "Welcome"));
    right.display.numbers = LineNumbers::off;
    right.display.fill_column.reset();

    Split root{.id = SplitId{1}, .axis = Axis::row, .weights = {1.15f, 1.f}};
    root.children.push_back({std::move(left)});
    root.children.push_back({std::move(right)});
    m.tree.root = WindowNode{std::move(root)};
    m.selected = WindowId{1};
    m.tabs = eemacs::core::Tabs::named({"main"});
    m.tree_open = eemacs::core::initial_open(eemacs::core::sample_project());
    set_profile(m, Profile::beginner);
    m.echo = echo::Message{echo::Severity::hint,
        "Welcome to eemacs \u2014 everything is clickable. " + keys_for(m, Command::execute_command) +
        " finds any command, F10 opens the menus, Help \u203a Emacs Mode for the classic setup."};
    return m;
}

void set_profile(Model& m, Profile p) {
    const bool changed = m.profile != p;
    m.profile = p;
    const auto swap_in = [&](Window& w, std::string_view name) {
        if (const Buffer* b = buffer_named(m, name)) show(m, w, *b);
    };
    // The layout follows the profile: Emacs splits the README pane into
    // init.el over *scratch*; Beginner closes *scratch* and puts the README back.
    if (changed) m.sidebar = p == Profile::beginner;   // treemacs is opt-in for Emacs users
    if (changed && p == Profile::emacs) {
        std::optional<WindowId> readme;
        for_each_window(m.tree.root, [&](const Window& w) {
            if (!readme && (w.buffer.name == "Welcome" || w.buffer.name == "README.md")) readme = w.id;
        });
        if (readme) {
            Window* w = find_window(m.tree.root, *readme);
            Window scratch = *w;
            scratch.id = WindowId{m.next_window++};
            scratch.tabs.reset();
            scratch.header_line = false;
            swap_in(*w, "init.el");
            w->display = Display{};
            if (const Buffer* b = buffer_named(m, "*scratch*")) show(m, scratch, *b);
            scratch.display.numbers = LineNumbers::off;
            scratch.display.fill_column.reset();
            const SplitId sid{m.next_split++};
            split_window(m.tree.root, *readme, Axis::column, scratch, sid);
            if (Split* s = find_split(m.tree.root, sid)) s->weights = {2.f, 1.f};
        }
        if (m.tabs.names.size() == 1) m.tabs = eemacs::core::Tabs::named({"main", "notes", "magit"});
    } else if (changed) {
        std::vector<WindowId> gone;
        for_each_window(m.tree.root, [&](const Window& w) { if (w.buffer.name.starts_with('*')) gone.push_back(w.id); });
        for (const WindowId id : gone) {
            if (!std::holds_alternative<Split>(m.tree.root.node)) break;   // never close the last pane
            delete_window(m.tree.root, id);
            if (m.selected == id) m.selected = WindowId{1};
        }
    }
    std::vector<TabLine::Tab> tabs;
    for (const auto& b : m.buffers)
        if (!hidden_for(m, b)) tabs.push_back({b.info.name, b.info.modified});
    for_each_window(m.tree.root, [&](Window& w) {
        if (w.tabs) w.tabs = tabs;
        if (changed && p == Profile::beginner) {
            if (const Buffer* b = buffer_named(m, w.buffer.name); b && hidden_for(m, *b)) {
                swap_in(w, "Welcome");
                w.display.numbers = LineNumbers::off;
                w.display.fill_column.reset();
            }
        }
        if (w.tabs)
            for (std::size_t i = 0; i < w.tabs->size(); ++i)
                if ((*w.tabs)[i].name == w.buffer.name) w.current_tab = static_cast<int>(i);
    });
}

} // namespace demo
