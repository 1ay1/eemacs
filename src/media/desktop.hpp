#pragma once
// eemacs::media — what the desktop knows of a file that plays: the keys and
// panels that play and pause (MPRIS), and a screen that stays awake while a
// film runs. For the player's process, in its one loop; where there is no such
// desktop, or no libsystemd to reach it with, all of this does nothing.

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::media {

struct State {
    std::string title, artist, album, url, art;   // art: the url of its cover
    double      length = 0, position = 0;         // seconds
    double      speed = 1, volume = 1;            // volume: 1 is all of it, and mpv goes a little over
    bool        paused = true, ended = false, muted = false, loop = false, film = false;
    bool        can_next = false, can_previous = false;
};

class Desktop {
  public:
    /// "play" "pause" "toggle" "stop" "next" "previous" "seek" (seconds from here) "go" (seconds from
    /// the start) "volume" (as in State) "speed" "loop" (1 or 0). Called from process().
    using Asked = std::function<void(std::string_view what, double value)>;
    explicit Desktop(Asked asked);
    ~Desktop();
    Desktop(const Desktop&) = delete;
    Desktop& operator=(const Desktop&) = delete;

    /// For poll(): one descriptor (-1: none) that stays the same, and how long it may wait (-1: for ever).
    [[nodiscard]] int fd() const noexcept;
    [[nodiscard]] short events() const noexcept;
    [[nodiscard]] int timeout_ms() const;
    /// After each poll(), whatever it said.
    void process();
    /// How it is now, as often as one likes: only what changed is passed on. The first makes it known.
    void now(const State& s);

  private:
    struct Bus;
    std::unique_ptr<Bus> bus_;
};

/// Takes one of mpv's properties into `s`, by the names child.cpp tells the editor.
void hear(State& s, std::string_view name, std::string_view value);
/// What mpv is to do for what was asked; nothing for "next" and "previous", which are the editor's.
[[nodiscard]] std::vector<std::vector<std::string>> commands(std::string_view what, double value, const State& s);

/// "file:///a%20b.mp3"
[[nodiscard]] std::string url_of(const std::string& file);
/// The url of the cover in the file's folder; "": there is none.
[[nodiscard]] std::string cover_of(const std::string& file);

} // namespace eemacs::media
