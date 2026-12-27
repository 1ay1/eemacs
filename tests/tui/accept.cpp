// eemacs-tui-accept — the acceptance harness (elisp/acceptance.hpp) on the
// terminal frontend: the live reducer and engine, laid out headlessly; clicks
// are the SGR mouse events a terminal sends, at the cells that were painted.
//
//   eemacs-tui-accept OUT_DIR beginner|emacs contract|scenarios|crawl|all

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include <maya/core/hit.hpp>
#include <maya/dsl.hpp>
#include <maya/print.hpp>

#include "live/app.hpp"

#include <eemacs/elisp/acceptance.hpp>
#include <eemacs/elisp/startup.hpp>

namespace {

namespace accept = eemacs::elisp::acceptance;
using accept::Button;
using accept::Spot;
using namespace eemacs::tui;

struct TuiHost final : accept::Host {
    static constexpr int kCols = 140, kLines = 40;
    live::Model m;
    eemacs::elisp::Engine& e;
    const bool easy;
    std::string last;
    TuiHost(eemacs::elisp::Engine& en, bool beginner) : e(en), easy(beginner) {
        (void)live::App::init(m);
        (void)live::App::update(m, live::Resized{kCols, kLines});
    }

    void draw() {
        using namespace maya::dsl;
        last = maya::render_to_string((box()(live::frame(m).build()) | width(kCols) | height(kLines)).build(), kCols);
    }
    void settle() override {
        for (int round = 0; round < 2; ++round) {   // popups are anchored to last frame's rects
            stalled |= !e.wait_idle(5.0);
            (void)live::App::update(m, live::EngineFrame{});
            draw();
        }
    }
    void restore() override {   // the start page can switch Emacs Mode
        // a test's reset, not something a user does: the panel as it starts
        m.sidebar = easy;
        m.sidebar_top = 0;
        m.tree_filter.reset();
        if (live::g_project) {
            m.tree_open = eemacs::core::initial_open(live::g_project->tree());
            m.tree_rows = eemacs::core::visible_rows(live::g_project->tree(), m.tree_open);
        }
        if (e.snapshot()->beginner == easy) return;
        (void)e.eval(std::string("(eemacs-set-profile '") + (easy ? "beginner" : "emacs") + " 'pc)");
        settle();
    }
    std::vector<Spot> spots() override {
        // every id some cell answers with, at the middle of the cells it owns
        std::vector<std::pair<maya::HitId, std::vector<std::pair<int, int>>>> found;
        for (int y = 0; y < kLines; ++y)
            for (int x = 0; x < kCols; ++x)
                if (const auto id = maya::hit_test(x, y)) {
                    auto it = std::ranges::find(found, *id, [](const auto& f) { return f.first; });
                    if (it == found.end()) it = found.insert(found.end(), {*id, {}});
                    it->second.emplace_back(x, y);
                }
        std::vector<Spot> out;
        for (const auto& [id, cells] : found)
            if (const auto t = decode(id)) {
                const auto [x, y] = cells[cells.size() / 2];
                out.push_back(accept::spot_of(*t, static_cast<float>(x), static_cast<float>(y)));
            }
        return out;
    }
    std::optional<Spot> cell(int window, int line, int col) override {
        const WindowId id{static_cast<std::uint16_t>(window)};
        const auto* w = find_window(m.tree, id);
        const auto r = maya::hit_rect(encode(target::TextArea{id}));
        if (!w || !r) return std::nullopt;
        return Spot{"text", {window, line, col}, static_cast<float>(r->x + col - w->vp.hscroll),
                    static_cast<float>(r->y + line - w->vp.top)};
    }
    void mouse(const Spot& s, maya::MouseButton b, maya::MouseEventKind k) {
        const maya::MouseEvent ev{b, k, maya::Columns{static_cast<int>(s.x) + 1}, maya::Rows{static_cast<int>(s.y) + 1}, {}};
        (void)live::App::update(m, live::Mouse{ev});
    }
    void click(const Spot& s, Button b, int count) override {
        const auto btn = b == Button::right ? maya::MouseButton::Right : b == Button::middle ? maya::MouseButton::Middle
                                                                                            : maya::MouseButton::Left;
        m.press = {};   // the clicks before this one are long past
        for (int i = 0; i < count; ++i) {
            mouse(s, btn, maya::MouseEventKind::Press);
            mouse(s, btn, maya::MouseEventKind::Release);
            if (count > 1) settle();   // frames are drawn between a person's clicks
        }
    }
    void drag(const Spot& a, const Spot& b) override {
        m.press = {};
        mouse(a, maya::MouseButton::Left, maya::MouseEventKind::Press);
        mouse(b, maya::MouseButton::Left, maya::MouseEventKind::Move);
        mouse(b, maya::MouseButton::Left, maya::MouseEventKind::Release);
    }
    void wheel(const Spot& s, int down) override {
        for (int i = 0; i < down; ++i) {
            mouse(s, maya::MouseButton::ScrollDown, maya::MouseEventKind::Press);
            settle();
        }
    }
    int top(int window) override {
        const auto* w = find_window(m.tree, WindowId{static_cast<std::uint16_t>(window)});
        return w ? w->vp.top : -1;
    }
    std::uint64_t picture() override { return std::hash<std::string>{}(last); }
    std::vector<std::string> audit() override {
        std::vector<std::string> out;
        std::string drawn, lisp;
        int selected = 0;
        for_each_window(m.tree, [&](const Window& w) {
            drawn += "[" + w.buffer.name + "]";
            if (w.selected) selected = std::to_underlying(w.id);
            const auto r = maya::hit_rect(encode(target::TextArea{w.id}));
            if (!w.page && (!r || r->w < 1 || r->h < 1)) out.push_back(w.buffer.name + "'s text has no room");
            else if (r && (r->x < 0 || r->y < 0 || r->x + r->w > kCols || r->y + r->h > kLines))
                out.push_back(w.buffer.name + "'s text runs off the screen");
        });
        for (const auto& w : m.snapshot->windows)
            if (const auto* b = m.snapshot->buffer(w.buffer)) {
                bool child = false;
                for (const auto& c : m.snapshot->child_frames) child |= c.window == w.id;
                if (!child) lisp += "[" + b->name + "]";
            }
        if (drawn != lisp) out.push_back("drawn " + drawn + ", Lisp has " + lisp);
        if (selected != m.snapshot->selected && !m.snapshot->minibuffer) out.push_back("the wrong window looks selected");
        return out;
    }
    void shot(const std::string& path) override { std::ofstream(path + ".txt") << last << '\n'; }
};

} // namespace

int main(int argc, char** argv) {
    eemacs::elisp::LispScope lisp;
    if (const auto rc = eemacs::elisp::run_batch(argc, argv)) return *rc;
    const auto out = std::filesystem::absolute(argc > 1 ? argv[1] : "accept");
    const bool beginner = argc <= 2 || std::string_view(argv[2]) != "emacs";
    const std::string part = argc > 3 ? argv[3] : "all";
    std::filesystem::remove_all(out);
    accept::sample_project(out);
    auto started = eemacs::elisp::start({.args = {(out / "project").string()}, .config = (out / "config").string(),
                                         .emacs_init = {}, .force_emacs = !beginner, .force_beginner = beginner,
                                         .faces_lisp = eemacs::elisp::faces_setup_lisp()});
    if (!started) {
        std::printf("skipped: no Emacs Lisp for elispp\n");
        return accept::kSkipped;
    }
    live::g_project = std::move(started->project);
    auto& e = eemacs::elisp::engine();
    live::g_engine = &e.link();
    TuiHost host(e, beginner);
    return accept::run(e, host, beginner, out, part, EEMACS_LISP_DIR);
}
