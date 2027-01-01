#pragma once
// eemacs::media — films and songs, played by mpv's library in a process of
// its own: a broken or hostile file can end that process, never the editor.
// Whatever mpv plays, this does; the library is looked for as it runs, never
// linked. Frames come through memory both share, all else as lines of text.
//
// Both frontends show the same Player; what it draws on is theirs.

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace eemacs::media {

struct Track {
    enum class Kind : std::uint8_t { film, sound, words };
    Kind        kind{};
    int         id = 0;
    std::string title, language, codec;
    bool        chosen = false, cover = false, beside = false;   // cover: a still picture; beside: from a file of its own
    int         stream = -1;       // which of its file's streams
    std::string file;              // that file, if beside
    /// "English — Commentary (AC-3)"
    [[nodiscard]] std::string name() const;
};
struct Chapter { double at = 0; std::string title; };

/// What a player last said of itself.
struct Now {
    enum class Is : std::uint8_t { opening, open, failed, missing } is{};   // missing: there is no libmpv
    std::string          why;                 // it failed
    double               at = 0, length = 0;  // seconds
    int                  wants = 0;           // asked on the keyboard or by the desktop: 1 the next file, -1 the one before
    unsigned             wanted = 0;          // how many times it was
    unsigned             asked = 0, landed = 0;   // jumps: how many were asked for, and the last whose frame is there
    bool                 paused = true, ended = false, seekable = false, waiting = false, muted = false, again = false;   // again: from its end to its start
    double               volume = 100, speed = 1;
    int                  w = 0, h = 0;        // its picture, as wide and high as it is to look; 0: there is none
    std::string          title, artist, album, date, genre, comment, film_codec, sound_codec, decoder, words;   // words: the subtitle, or the line of the song, of this moment
    int                  rate = 0, channels = 0;
    double               fps = 0, film_bits = 0, sound_bits = 0;
    double               from = -1, to = -1;  // the part that is played over and over
    int                  second = 0;          // the subtitles over the first ones; 0: none
    std::string          second_words;
    double               words_late = 0, sound_late = 0;
    int                  turned = 0;          // degrees
    std::vector<float>   wave;                // Options::wave: how loud it is along its length, 0 to 1
    std::vector<Track>   tracks;
    std::vector<Chapter> chapters;
    std::vector<std::pair<std::string, std::string>> outs;   // where sound can go: its name for the player, and for people

    [[nodiscard]] bool film() const noexcept;    // it moves: more than sound and its cover
    [[nodiscard]] bool playing() const noexcept { return is == Is::open && !paused && !ended; }
    [[nodiscard]] const Track* chosen(Track::Kind k) const noexcept;
};

/// "1:02:09", "3:07"
[[nodiscard]] std::string clock(double seconds, double length = 0);

struct Frame { int w = 0, h = 0; std::vector<std::uint8_t> rgba; };

/// All of it is for the UI thread; `wake` is called on another when there is something new.
class Player {
  public:
    struct Options {
        bool        small = false;   // only for looking at frames while the pointer is on the time line: no sound, quick
        bool        wave = false;    // only to hear how loud it is: played as fast as it can be, into nothing
        std::vector<std::pair<std::string, std::string>> chosen{};   // properties it starts with
        std::string keep;            // the folder where it was is remembered in; "": nowhere
    };
    Player(const std::string& file, Options how, std::function<void()> wake);
    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    /// What it said; `serial` goes up with every change.
    [[nodiscard]] std::shared_ptr<const Now> now() const;
    [[nodiscard]] std::uint64_t serial() const noexcept;
    /// The newest frame, once.
    [[nodiscard]] std::optional<Frame> frame();

    /// Draw frames this large from now on; 0: none (it is out of sight, and goes on sounding).
    void size(int w, int h);
    void pause(bool on);
    void toggle();                        // play, pause, or from the start once it is over
    void go(double seconds, bool exact);  // exact: this very frame, not the nearest that is quick to show
    void skip(double seconds);
    void step(int frames);                // one on, or back
    void volume(double percent);          // up to 130
    void mute(bool on);
    void speed(double times);
    void choose(Track::Kind k, int id);   // 0: none
    void chapter(int by);
    void again(bool on);
    void turn(int degrees);
    void picture(const std::string& to);  // the frame on screen, into a file
    void add_words(const std::string& file);
    void set(std::string_view name, std::string_view value);
    void tell(std::initializer_list<std::string_view> command);

  private:
    struct Session;
    std::shared_ptr<Session> s_;
    int w_ = -1, h_ = -1;
};

/// The process itself, `eemacs --play FILE KEEP SMALL`; the shared memory is its descriptor 3.
[[nodiscard]] int child(int argc, char** argv);
inline constexpr std::string_view kChild = "--play";

/// Is this a name mpv is asked to play?
[[nodiscard]] bool plays(std::string_view file) noexcept;
[[nodiscard]] bool is_words(std::string_view file) noexcept;   // subtitles
[[nodiscard]] bool is_song(std::string_view file) noexcept;
/// The one before (-1) or after (1) `file` in its folder, as people count (9 before 10); "": there is none.
[[nodiscard]] std::string beside(const std::string& file, int which);
/// What was chosen for every film and song (how loud, how large subtitles are): properties and their values.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> kept_choices();
/// Keep one; "": as it is by itself again.
void keep_choice(const std::string& name, const std::string& value);
/// The names of a folder's files that are `like` it, as people count them.
[[nodiscard]] std::vector<std::string> in_order(const std::string& folder, bool (*like)(std::string_view));
/// Where players keep the place they were at (Options::keep): files of mpv's, one for each.
[[nodiscard]] std::string keep_folder();

} // namespace eemacs::media
