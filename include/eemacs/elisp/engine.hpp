#pragma once
// eemacs::elisp — the engine: elispp as the backend of everything.
//
// One Lisp thread owns all editor state: buffers, point and mark, windows,
// keymaps, the command loop, the minibuffer. A frontend talks to it two
// ways and never touches Lisp objects:
//
//   in   send(Key) / type(text) — events, queued; Lisp's command loop reads
//        them as an Emacs keyboard would deliver them (C-x C-f runs
//        find-file because global-map says so, and init.el can say otherwise)
//   out  snapshot() — an immutable picture of what to draw, published at
//        Emacs's redisplay points (Lisp waits for input, or calls
//        `redisplay'). Buffers arrive as core::Document versions kept equal
//        to the Lisp buffers by applying each change, never by re-reading.
//
// No elispp types cross this header; core and the widget libraries stay
// engine-free. See VISION.md.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <eemacs/core/config.hpp>
#include <eemacs/core/engine_view.hpp>

namespace eemacs::elisp {

// what crosses the boundary is core's: frontends and their tests use it
// without the engine
using core::BufferView;
using core::Key;
using core::Layout;
using core::MinibufferView;
using core::Snapshot;
using core::WindowView;

struct EngineOptions {
    /// Called on the Lisp thread after each new snapshot: wake the UI.
    std::function<void()> on_publish;
};

/// Lisp that is the same at every start of this program, evaluated after
/// eemacs's own as the startup snapshot is made and kept in it. Set before the
/// engine is made: another text is another snapshot.
inline std::string g_preload_lisp;
/// FILE is about to be opened: what its kind of file compiled last time is made
/// ready on other cores while Lisp starts. Before the engine is asked for.
void prepare_for(std::string_view file);

/// How wide the frontend draws `text` in a CSS font-family, in pixels: what
/// the browser lays pages out with (eemacs--web-measure). Set before Lisp runs.
inline double (*g_text_width)(const std::string& text, const std::string& family, double size, int weight, bool italic) = nullptr;
/// A face's ascent, descent, line gap, x-height and the width of its "0", for a size of 1.
struct TextMetrics { double ascent = 0.93, descent = 0.24, gap = 0, x_height = 0.5, zero = 0.5; };
inline TextMetrics (*g_text_metrics)(const std::string& family, int weight, bool italic) = nullptr;
/// A web font's file unpacked (WOFF2, WOFF); "" when it isn't one.
inline std::string (*g_unpack_font)(const std::string& bytes) = nullptr;
/// The program that keeps a browser tab's connections (run with --web-net); "" when there is none.
inline std::string g_web_net;
/// This process is a headless Lisp child (--batch-eval): what Lisp prints goes
/// to its standard output, as a batch Emacs's does; there is no echo area.
inline bool g_headless = false;
/// `eemacs --batch ...` (or --script): be a headless GNU Emacs for the rest of the
/// command line, as the processes packages start expect (gnu_batch.cpp), and
/// return its exit status. Nothing when the command line isn't one.
[[nodiscard]] std::optional<int> run_gnu_batch(int argc, char** argv);
/// Something a page's script draws on a <canvas> (web-canvas.el), and what
/// carries them out: the canvas's number, what to do, what to answer.
struct CanvasOp { int kind = 0; std::vector<double> n; std::string text; };
inline std::string (*g_canvas)(int id, const std::vector<CanvasOp>& ops, const std::string& ask) = nullptr;

class Engine {
  public:
    /// Starts the Lisp thread: bootstrap, init.el, then the command loop.
    explicit Engine(EngineOptions opt = {});
    ~Engine();   // runs kill-emacs if it is still alive, and joins
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    /// False if Emacs's Lisp couldn't be loaded (no Emacs installed). Waits
    /// for startup.
    [[nodiscard]] bool ok();
    /// Run an init.el now, between commands, recording what it sets.
    [[nodiscard]] core::InitResult run_init(const std::filesystem::path& file);
    /// Who to wake after each new snapshot (called on the Lisp thread).
    void set_on_publish(std::function<void()> f);
    /// The frontend draws images: how it measures one, and its cell size
    /// (see core::EngineLink::set_image_measure).
    void set_image_measure(core::EngineLink::ImageMeasure f, float cell_w, float cell_h);

    /// Queue input. Returns the event's sequence number.
    std::uint64_t send(const Key& k);
    /// Each character of `text` as a key (typing, an IME commit, a paste).
    std::uint64_t type(std::string_view utf8);
    /// "C-x C-f /tmp/a.c RET" — keys as `kbd' reads them.
    std::uint64_t keys(std::string_view kbd);

    /// The latest picture. Never blocks on Lisp.
    [[nodiscard]] std::shared_ptr<const Snapshot> snapshot() const;
    /// Block until every event up to `seq` is consumed and drawn (tests,
    /// headless tools); false on timeout or if the engine died.
    bool wait_for(std::uint64_t seq, double timeout_s = 10.0);
    /// Block until Lisp is idle with nothing queued.
    bool wait_idle(double timeout_s = 10.0);

    /// Evaluate Lisp on the Lisp thread between commands; the printed value
    /// or the error message. For tools and tests — the UI sends keys.
    std::string eval(std::string_view source, bool* ok = nullptr);
    /// Queue a Lisp form to run between commands, in order with the keys;
    /// returns at once. Errors go to the echo area, as a command's would.
    std::uint64_t post(std::string source);

    /// The frame's size in character cells (what C-v scrolls by); TEXT_COLUMNS,
    /// if given, the columns Lisp's windows really get (the frontend's side
    /// panel and gutters take the rest; the minibuffer spans COLUMNS), from
    /// TEXT_LEFT columns in.
    void resize(int columns, int lines, int text_columns = -1, int text_left = 0);

    /// This engine as a frontend sees it (core::EngineLink: no Lisp types).
    [[nodiscard]] core::EngineLink& link();

    struct Impl;

  private:
    std::unique_ptr<Impl>             impl_;
    std::unique_ptr<core::EngineLink> link_;
};

/// The process's engine, started on first use (there is one Lisp world per
/// process). install() makes core::read_init answer from it.
Engine& engine(const EngineOptions& opt = {});
[[nodiscard]] bool engine_started() noexcept;
/// Stop the process's engine (kill-emacs, join the Lisp thread). Runs at
/// exit automatically, before elispp's statics are destroyed.
void shutdown_engine() noexcept;

} // namespace eemacs::elisp
