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
#include <eemacs/core/document.hpp>

namespace eemacs::elisp {

/// A key press as Emacs names it. `ch` for a character (with modifiers:
/// C-x is {'x', ctrl}), or `name` for a function key in Emacs's spelling:
/// "return" "tab" "backspace" "escape" "delete" "up" "down" "left" "right"
/// "home" "end" "prior" "next" "insert" "f1"…"f12".
struct Key {
    char32_t    ch = 0;
    std::string name;
    bool        ctrl = false, meta = false, shift = false, super = false, hyper = false, alt = false;

    /// "C-x", "M-<return>", "a" — parsed as `kbd' would (one key, no spaces).
    [[nodiscard]] static std::optional<Key> parse(std::string_view kbd);
};

/// One buffer the frame shows.
struct BufferView {
    std::uint64_t  id = 0;       // stable for the buffer's life (never reused)
    std::string    name;         // "frame.cpp", "*scratch*"
    std::string    file;         // "" if it visits none
    bool           modified = false;
    bool           read_only = false;
    std::string    mode;         // "C++", "ELisp/l"
    core::Document doc;          // its text: copying is O(1)
};

/// One window: which buffer, where point is.
struct WindowView {
    int                          id = 0;
    std::uint64_t                buffer = 0;
    core::TextPos                point{};
    int                          start_line = 0;   // window-start's line
    std::optional<core::TextPos> mark;             // the region's other end, while active
};

/// The window tree: a window, or windows side by side / stacked.
struct Layout {
    enum class Kind : std::uint8_t { window, side_by_side, stacked };
    Kind                kind = Kind::window;
    int                 window = 0;
    std::vector<Layout> kids;
};

struct MinibufferView {
    std::string prompt;   // "Find file: "
    std::string input;    // what's typed
    int         cursor = 0;
};

struct Snapshot {
    std::uint64_t                 seq = 0;         // events consumed when it was taken
    int                           selected = 0;    // window id
    Layout                        layout;
    std::vector<WindowView>       windows;
    std::vector<BufferView>       buffers;
    std::string                   echo;            // the echo area's message
    std::optional<MinibufferView> minibuffer;
    bool                          alive = true;    // false once kill-emacs ran

    [[nodiscard]] const WindowView* window(int id) const noexcept;
    [[nodiscard]] const BufferView* buffer(std::uint64_t id) const noexcept;
    [[nodiscard]] const WindowView* selected_window() const noexcept { return window(selected); }
};

struct EngineOptions {
    /// Called on the Lisp thread after each new snapshot: wake the UI.
    std::function<void()> on_publish;
};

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

    /// The frame's size in character cells (what C-v scrolls by).
    void resize(int columns, int lines);

    struct Impl;

  private:
    std::unique_ptr<Impl> impl_;
};

/// The process's engine, started on first use (there is one Lisp world per
/// process). install() makes core::read_init answer from it.
Engine& engine(const EngineOptions& opt = {});
[[nodiscard]] bool engine_started() noexcept;

} // namespace eemacs::elisp
