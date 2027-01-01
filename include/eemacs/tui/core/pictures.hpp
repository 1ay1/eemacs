#pragma once
// eemacs::tui — Pictures: picture files, ready for the cells they stand in.
//
// A file's size is read at once, from its header, so a layout has the right
// room for it from the start; its pixels are read and scaled on a worker, and
// `wake` is called when they are there. Who shows a picture holds it: when
// nobody does any more the terminal forgets it too (maya/terminal/graphics.hpp).

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <maya/element/picture.hpp>

namespace eemacs::tui {

/// The cells a picture takes, and its size in pixels there.
struct PictureBox {
    int cols = 0, rows = 0, w = 0, h = 0;
    friend bool operator==(const PictureBox&, const PictureBox&) = default;
};
/// `w` by `h` pixels in at most `cols` by `rows` cells: its own size, or as much smaller as it must be.
[[nodiscard]] PictureBox fit_picture(double w, double h, int cols, int rows, maya::graphics::CellPixels cell);

/// What is behind a picture, as 0x00RRGGBB, and is that a dark page?
[[nodiscard]] std::uint32_t page_ground();
[[nodiscard]] bool page_is_dark();

class Pictures {
public:
    using Ready = std::shared_ptr<const maya::graphics::Picture>;
    struct Info {
        int            w = 0, h = 0;       // 0: it can't be shown
        std::string    format;             // "PNG"; "" when it is no picture
        std::uintmax_t bytes = 0;
        bool           coming = false;     // on its way from another machine
        std::int64_t   written = 0;        // when, to tell one version from the next
        [[nodiscard]] bool ok() const noexcept { return w > 0 && h > 0; }
    };

    /// Can this terminal show any?
    [[nodiscard]] static bool here() noexcept { return maya::graphics::support() != maya::graphics::Support::none; }
    [[nodiscard]] Info info(const std::string& file);
    /// `file` in `box`, null while a worker makes it.
    [[nodiscard]] Ready get(const std::string& file, const PictureBox& box);
    /// Goes up when what info() says of a file changed by itself: it came, or was no picture after all.
    [[nodiscard]] unsigned changes() const;
    /// Called on a worker when there is something new to draw.
    void on_ready(std::function<void()> wake);

    /// A picture that moves (GIF, APNG, animated WebP), played on a thread of its
    /// own. The frame after the one last taken waits until somebody takes it: out of sight it costs nothing.
    class Player {
    public:
        struct State;
        explicit Player(std::shared_ptr<State> s) : s_(std::move(s)) {}
        Player(const Player&) = delete;
        Player& operator=(const Player&) = delete;
        ~Player();
        /// The next frame, in `box`, when it is due; null: the last one stands.
        [[nodiscard]] Ready frame(const PictureBox& box);
        /// Playing, or not; nullopt when it holds only one picture (or that isn't known yet).
        [[nodiscard]] std::optional<bool> playing() const;
        /// Pause, go on, or play again from the start.
        void toggle();

    private:
        std::shared_ptr<State> s_;
    };
    /// A player for `file`; null when it can't move, or this terminal can't be sent that many pixels.
    [[nodiscard]] std::unique_ptr<Player> play(const std::string& file);

private:
    struct Shared;
    std::shared_ptr<Shared> shared_ = make();
    static std::shared_ptr<Shared> make();
    static void work(std::shared_ptr<Shared> s);
};
[[nodiscard]] Pictures& pictures();

} // namespace eemacs::tui
