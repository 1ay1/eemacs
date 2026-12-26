// eemacs::app — sample buffers and the initial frame layout.

#include "editor/backend.hpp"
#include "editor/commands.hpp"

#include <algorithm>

#include <eemacs/core/problems.hpp>

namespace eemacs::app {

namespace {

constexpr std::string_view kCpp = R"cpp(// text_area.cpp — the body of a window: Gutter │ text │ ScrollBar.
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/text_area.hpp>

#include <algorithm>
#include <cmath>

namespace eemacs::gui {

/// Face of the syntax span covering byte `b`.
[[nodiscard]] Syn syntax_at(const std::vector<SynSpan>& spans, std::size_t b) noexcept {
    auto it = std::ranges::upper_bound(spans, b, {}, &SynSpan::beg);
    if (it == spans.begin()) return Syn::text;
    --it;
    return b < it->beg + it->len ? it->syn : Syn::text;
}

Node TextArea::view(const Ctx& c) const {
    const Text& t = *vp.text;
    const float lh = look.line_h, cw = look.cell_w;
    const int first = static_cast<int>(std::floor(offset / lh));
    const int last = first + static_cast<int>(std::ceil(height / lh)) + 2;

    std::vector<Node> layers;
    layers.reserve(static_cast<std::size_t>(last - first));
    for (int li = first; li < last; ++li)
        layers.push_back(line_runs(t, li, look));   
    return scroll_node(std::move(layers), *vp.scroll);
}

Pos TextArea::pos_at(const Text& t, const ScrollState& s, Vec2 local) noexcept {
    const int li = std::clamp(int(std::floor((local.y + s.offset.y) / lh)), 0, t.line_count() - 1);
    return {li, std::clamp(int(std::round(local.x / cw)), 0, col_count(t.line(li)))};
}

template <class W>
concept Widget = requires(const W& w, const Ctx& c) { { w.view(c) } -> std::same_as<Node>; };

static_assert(sizeof(Pos) == 2 * sizeof(int), "Pos is two ints");
constexpr int kTabWidth = 8;   // TODO: honour tab-width per buffer

} // namespace eemacs::gui
)cpp";

constexpr std::string_view kInit = R"el(;;; init.el --- eemacs configuration  -*- lexical-binding: t; -*-

;;; Commentary:
;; The UI is a tree of widgets; this file only says which ones you want.

;;; Code:

(use-package eemacs-gui
  :custom
  (eemacs-theme 'eemacs-mocha)
  (display-line-numbers-type 'relative)
  (pixel-scroll-precision-mode t)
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
(use-package corfu
  :custom (corfu-auto t) (corfu-popupinfo-delay 0.2)
  :init (global-corfu-mode 1))

(setq mouse-wheel-scroll-amount '(3 ((shift) . hscroll))
      mouse-drag-copy-region t)

(provide 'init)
;;; init.el ends here
)el";

constexpr std::string_view kScratch = R"el(;; This buffer is for text that is not saved, and for Lisp evaluation.
;; To create a file, visit it with C-x C-f and enter text in its buffer.

(+ 1 2 3)

(mapcar (lambda (w) (window-buffer w)) (window-list))
)el";

constexpr std::string_view kReadme = R"md(# eemacs

A modern Emacs. This is the GUI frontend, drawn on the GPU by mayag.

- every surface is a widget, and the widget tree is the file tree
- faces resolve against a live theme: load-theme restyles everything
- the mouse is first-class: click, double/triple-click, drag, wheel, hover

## Keys

    M-x       command palette (vertico + marginalia)
    C-x       which-key            C-x 2/3/0/o   windows
    C-x g     magit transient      M-/           corfu at point
    F10       menu bar             C-c t         next theme
    C-q       quit
)md";

[[nodiscard]] std::vector<Buffer> sample_buffers() {
    std::vector<Buffer> bs;

    Buffer cpp{
        .info = {
            .name = "text_area.cpp",
            .dirs = {"eemacs", "gui", "src", "text_area"},
            .modified = true,
            .major_mode = "C++",
            .minor_modes = {"Eglot", "Corfu", "Flymake"},
            .vc_branch = "main",
            .diagnostics = {.errors = 1, .warnings = 2},
            .which_function = "TextArea::view",
        },
        .text = Text::make(kCpp, Lang::cpp),
    };
    cpp.decorations = eemacs::core::search_matches(cpp.text->line_count(), [&](int i) { return cpp.text->line(i); }, "first", 2);
    cpp.fringe = {
        {17, FringeMark::modified}, {18, FringeMark::modified}, {23, FringeMark::added},
        {24, FringeMark::added}, {26, FringeMark::removed}, {12, FringeMark::breakpoint},
    };
    // each problem underlines the word it names (found in the text, not hard-coded
    // columns); problems and change marks follow edits from here
    start_tracking(cpp);
    cpp.point = {25, 31};
    bs.push_back(std::move(cpp));

    Buffer init{
        .info = {
            .name = "init.el",
            .dirs = {"~", ".config", "eemacs"},
            .major_mode = "ELisp/l",
            .minor_modes = {"Paredit", "ElDoc"},
            .vc_branch = "dotfiles",
            .diagnostics = {.notes = 1},
            .which_function = "use-package eemacs-gui",
        },
        .text = Text::make(kInit, Lang::elisp),
        .fringe = {{8, FringeMark::added}, {9, FringeMark::added}, {29, FringeMark::modified}},
    };
    init.diagnostics = {{{{19, 7}, {19, 21}}, Severity::note, "my/open-config is not documented as a command"}};
    init.point = {10, 22};
    start_tracking(init);
    bs.push_back(std::move(init));

    bs.push_back(Buffer{
        .info = {.name = "*scratch*", .major_mode = "Lisp Interaction", .minor_modes = {"ElDoc"}},
        .text = Text::make(kScratch, Lang::elisp),
        .point = {3, 9},
    });
    bs.push_back(Buffer{
        .info = {.name = "README.md", .dirs = {"eemacs"}, .readonly = true, .major_mode = "Markdown",
                 .vc_branch = "main"},
        .text = Text::make(kReadme, Lang::markdown),
    });
    // Written by set_profile() from the command table, in the profile's keys.
    bs.push_back(Buffer{
        .info = {.name = "Welcome", .readonly = true, .major_mode = "Markdown"},
        .text = Text::make("", Lang::markdown),
    });
    bs.push_back(Buffer{
        .info = {.name = "Settings", .readonly = true, .major_mode = "Customize"},
        .text = Text::make("", Lang::plain),
    });
    return bs;
}

[[nodiscard]] std::vector<TabLine::Tab> tabs_for(const std::vector<Buffer>& bs) {
    std::vector<TabLine::Tab> out;
    for (const auto& b : bs) out.push_back({b.info.name, b.info.modified});
    return out;
}

} // namespace

const EmacsTheme& current_theme(const Model& m) {
    const EmacsTheme& base = m.preview_theme ? *m.preview_theme
                             : m.hover_theme ? themes::at(*m.hover_theme)   // tried on from Settings
                             : m.lisp_theme  ? *m.lisp_theme   // Lisp's faces: a package theme, set-face-attribute ...
                                             : themes::at(m.theme);
    // the theme as chosen, then as the look's settings shape it: the accent,
    // contrast, how much of the desktop shows through (made when any changes)
    const auto opt = [&](eemacs::core::Setting s) {
        const auto it = m.look_opts.find(s);
        return it == m.look_opts.end() ? 0 : it->second;
    };
    const int a = m.prefs.accent > static_cast<int>(base.hues.size()) ? 0 : std::max(0, m.prefs.accent);
    const int contrast = opt(eemacs::core::Setting::contrast);
    const int opacity = std::clamp(opt(eemacs::core::Setting::window_opacity), 0, 3);
    if (a == 0 && contrast == 0 && opacity == 0) return base;
    const int key = a | contrast << 8 | opacity << 12;
    if (m.tint.of != &base || m.tint.accent != key) {
        constexpr float kOpacity[] = {1.0f, 0.95f, 0.9f, 0.8f};
        EmacsTheme t = a > 0 ? themes::accented(base, base.hues[static_cast<std::size_t>(a - 1)]) : base;
        if (contrast != 0) t = themes::contrasted(std::move(t));
        if (opacity != 0) t = themes::translucent(std::move(t), kOpacity[opacity]);
        m.tint.theme = std::move(t);
        m.tint.of = &base;
        m.tint.accent = key;
    }
    return m.tint.theme;
}

const Buffer* buffer_named(const Model& m, std::string_view name) {
    for (const auto& b : m.buffers)
        if (b.info.name == name) return &b;
    return nullptr;
}

Window* window(Model& m, WindowId id) {
    if (Window* w = find_window(m.tree, id)) return w;
    for (auto& cf : m.child_frames)   // a child frame's window (posframe, corfu)
        if (cf.window.id == id) return &cf.window;
    return nullptr;
}
Window* selected_window(Model& m) { return window(m, m.selected); }

void show(Window& w, const Buffer& b) {
    w.buffer = b.info;
    w.vp.text = b.text;
    w.vp.point = b.point;
    w.vp.mark.reset();
    w.vp.decorations = b.decorations;
    w.vp.diagnostics = b.diagnostics;
    w.vp.fringe = b.fringe;
    w.vp.scroll = std::make_shared<mayag::ScrollState>();
    w.vp.pos = {};
    w.vp.pos.to(std::max(0, b.point.line - 6), b.text->line_count());   // point in view, a little context above
    if (w.tabs)
        for (std::size_t i = 0; i < w.tabs->size(); ++i)
            if ((*w.tabs)[i].name == b.info.name) w.current_tab = static_cast<int>(i);
}

void reveal(Window& w, const Look& l) { TextArea::reveal(w.vp, l); }

void message(Model& m, std::string text, echo::Severity s) {
    m.echo = echo::Message{s, std::move(text)};
    m.said = std::get<echo::Message>(m.echo);
}

void apply_theme(Model& m, std::size_t index) {
    m.theme = index % themes::count();
    const auto name = std::string(themes::name(m.theme));
    if (g_engine) {
        // The theme is Lisp's: load it there (a deftheme), and draw what
        // Lisp's faces become. While settings load, a theme init.el already
        // loaded wins over the saved one.
        if (m.loading_settings)
            if (const auto s = g_engine->snapshot(); s && s->faces && !s->faces->theme.empty()) return;
        g_engine->post("(eemacs-load-theme '" + name + ")");
        if (m.loading_settings) return;
    }
    message(m, beginner(m) ? "Theme: " + eemacs::core::friendly_theme(name) : "Loaded theme \u2018" + name + "\u2019",
            echo::Severity::success);
}

void apply_faces(Model& m, std::shared_ptr<const eemacs::core::FaceSet> faces) {
    if (!faces || faces == m.faces) return;
    m.faces = std::move(faces);
    m.tint.of = nullptr;   // Lisp's theme is made again below: tint it again
    // Lisp's faces are Emacs's stock ones (no theme, and init.el didn't
    // touch `default'): load the house theme there too, so every package's
    // faces (links, dired, magit) are the theme's, not GNU's defaults.
    if (m.faces->stock && g_engine && !m.house_theme_posted) {
        m.house_theme_posted = true;
        g_engine->post("(unless custom-enabled-themes (eemacs-load-theme '" +
                       std::string(themes::name(m.theme)) + "))");
    }
    if (const auto* house = themes::house_for(*m.faces)) {
        if (const auto i = themes::index_of(house->name)) m.theme = *i;   // the picker and Settings show it
        m.lisp_theme.reset();
        return;
    }
    if (m.faces->stock) m.lisp_theme.reset();
    else m.lisp_theme = themes::from_faces(*m.faces, themes::at(m.theme));
}

void open_minibuffer(Model& m, Reading r) {
    m.open_menu.reset();
    m.overlay = overlay::None{};
    m.keys.clear();
    m.minibuffer = MinibufferState{.reading = r};
}

void set_profile(Model& m, Profile p) {
    const bool changed = m.profile != p;
    m.profile = p;
    if (m.snapshot) {
        // the editor: windows and buffers are Lisp's, so the profile only
        // renames things (naming(m)) and tells Lisp; nothing is rearranged
        if (changed && g_engine) {
            g_engine->post(profile_form(m));
            m.engine_profile = static_cast<int>(p);
            m.profile_asked = true;
        }
        return;
    }
    // Welcome is written in the shortcuts this profile shows.
    for (auto& b : m.buffers)
        if (b.info.name == "Welcome") b.text = Text::make(welcome_text(m), Lang::markdown);

    // Tab lines list only what the profile shows; a window showing a now
    // hidden buffer moves to the closest visible one.
    const auto visible_tabs = [&] {
        std::vector<TabLine::Tab> out;
        for (const auto& b : m.buffers)
            if (!hidden_for(m, b)) out.push_back({b.info.name, b.info.modified});
        return out;
    }();
    const auto swap_in = [&](Window& w, std::string_view name) {
        if (const Buffer* b = buffer_named(m, name)) show(w, *b);
    };
    // The layout follows the profile. Emacs: the Welcome pane becomes the
    // classic init.el-over-*scratch* column. Beginner: a *scratch* pane
    // closes and init.el gives way to the start page again.
    // The project panel is how editors look to a newcomer; an Emacs user
    // asks for it (treemacs) when they want it.
    if (changed) m.sidebar = p == Profile::beginner;
    if (changed && p == Profile::emacs) {
        std::optional<WindowId> welcome;
        for_each_window(m.tree, [&](const Window& w) { if (!welcome && w.buffer.name == "Welcome") welcome = w.id; });
        if (welcome) {
            Window* w = find_window(m.tree, *welcome);
            Window scratch = *w;
            scratch.id = WindowId{m.next_window++};
            scratch.tabs.reset();
            scratch.header_line = false;
            scratch.page.reset();
            swap_in(*w, "init.el");
            w->display = Display{};
            if (const Buffer* b = buffer_named(m, "*scratch*")) show(scratch, *b);
            scratch.display.numbers = LineNumbers::off;
            scratch.display.fill_column.reset();
            scratch.display.indent_guides = false;
            split_window(m.tree, *welcome, Axis::column, scratch, SplitId{m.next_split++});
            if (Split* s = find_split(m.tree, SplitId{static_cast<std::uint16_t>(m.next_split - 1)}))
                s->weights = {2.f, 1.f};
        }
    } else if (changed) {
        std::vector<WindowId> scratch;
        for_each_window(m.tree, [&](const Window& w) { if (w.buffer.name.starts_with('*')) scratch.push_back(w.id); });
        for (const WindowId id : scratch) {
            if (!std::holds_alternative<Split>(m.tree.node)) break;   // never close the last pane
            delete_window(m.tree, id);
            if (m.selected == id) m.selected = WindowId{1};
        }
    }
    for_each_window(m.tree, [&](Window& w) {
        if (w.tabs) w.tabs = visible_tabs;
        if (w.buffer.name == "Welcome") swap_in(w, "Welcome");   // fresh text in the profile's keys
        else if (changed && p == Profile::beginner && hidden_for(m, *buffer_named(m, w.buffer.name)))
            swap_in(w, "Welcome");
        if (is_page(w.buffer.name)) {
            w.display.numbers = LineNumbers::off;
            w.display.fill_column.reset();
            w.display.indent_guides = false;
        }
        if (w.tabs)
            for (std::size_t i = 0; i < w.tabs->size(); ++i)
                if ((*w.tabs)[i].name == w.buffer.name) w.current_tab = static_cast<int>(i);
    });
}

void dismiss(Model& m) {
    m.open_menu.reset();
    m.menu_sel.reset();
    m.overlay = overlay::None{};
    m.minibuffer.reset();
    m.keys.clear();
}

Model initial_model() {
    Model m;
    m.buffers = sample_buffers();
    const auto tabs = tabs_for(m.buffers);

    // Code on the left, the start page on the right: two calm panes. Emacs
    // Mode (set_profile) brings the classic init.el-over-*scratch* column.
    Window left{.id = WindowId{1}, .tabs = tabs};
    show(left, m.buffers[0]);
    Window top_right{.id = WindowId{2}, .tabs = tabs};
    show(top_right, *buffer_named(m, "Welcome"));
    top_right.display.numbers = LineNumbers::off;
    top_right.display.fill_column.reset();
    top_right.display.indent_guides = false;

    Split root{.id = SplitId{1}, .axis = Axis::row, .weights = {1.15f, 1.f}};
    root.children.push_back({std::move(left)});
    root.children.push_back({std::move(top_right)});
    m.tree = WindowNode{std::move(root)};
    m.selected = WindowId{1};
    m.tabs = eemacs::core::Tabs::named({"main"});
    for (const auto& n : project_tree()) m.tree_open.push_back(n.open);
    const Profile start = m.profile;
    m.profile = Profile::beginner;
    set_profile(m, start);   // Emacs at start: rebuilds the classic layout
    if (start == Profile::beginner) set_profile(m, start);
    m.echo = echo::Message{echo::Severity::hint,
        "Welcome to eemacs. " + keys_for(m, Command::execute_command) +
        " finds any command, right-click for actions, and everything is clickable."};
    return m;
}

} // namespace eemacs::app
