#pragma once
// eemacs::elisp — a buffer's mirror: the core::Document the frontends draw,
// kept equal to an elispp buffer's text by applying each change elispp
// reports (BufferObserver), never by re-reading or diffing the buffer.
//
// Emacs positions are character offsets; a Document is lines. LineIndex
// maps one to the other: line lengths in characters (newline included),
// in blocks with running sums, so locating a position and replacing lines
// cost O(blocks + block size) — microseconds on a 100k-line file.

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/document.hpp>

namespace eemacs::elisp {

class LineIndex {
  public:
    /// Of the lines of `text`.
    explicit LineIndex(std::string_view text);
    LineIndex() = default;

    [[nodiscard]] int lines() const noexcept { return count_; }
    [[nodiscard]] std::int64_t chars() const noexcept { return total_; }
    /// The line and column (code points) of 0-based character offset `pos`
    /// (clamped to the text).
    [[nodiscard]] core::TextPos locate(std::int64_t pos) const noexcept;
    /// The 0-based character offset of a line's start.
    [[nodiscard]] std::int64_t start_of(int line) const noexcept;
    /// Lines [first, first + n) now have these lengths (newline included,
    /// except the last line of the text).
    void replace(int first, int n, const std::vector<std::int32_t>& lengths);

  private:
    static constexpr std::size_t kBlock = 512;
    struct Block {
        std::vector<std::int32_t> len;
        std::int64_t              sum = 0;
    };
    std::vector<Block> blocks_;
    std::int64_t       total_ = 0;
    int                count_ = 0;
    void rebuild_sums(Block& b) noexcept;
};

/// UTF-8 for a run of Emacs characters (raw bytes and invalid code points
/// become U+FFFD: one character each, so columns still line up).
void append_utf8(std::string& out, const char32_t* s, std::size_t n);
/// ... and for a whole buffer's text, in the runs it lies in: a big one in pieces side by side.
[[nodiscard]] std::string utf8_of(const std::vector<std::u32string_view>& runs);
/// (of ASCII: as it lies there)
[[nodiscard]] std::string utf8_of(const std::vector<std::string_view>& runs);

struct Mirror {
    core::Document doc;
    LineIndex      index;
    bool           font_lock = false;   // coloured by Lisp's faces, not core's lexer
    bool           parsing = false;     // ... which come when its parser is done: till then, the lexer's are shown
    bool           over = false;        // coloured by core's lexer, with Lisp's faces over it (semantic tokens)
    std::int64_t   gen = -1;            // the buffer's text_gen this equals
    /// Changes since it was last asked for. A flood of them (a terminal
    /// printing a build's log) isn't followed one by one: the mirror goes
    /// `stale` and is read from the buffer again when next wanted.
    std::size_t    burst = 0;
    bool           stale = false;
    /// The lines sticky scroll pins over the window last asked about (its
    /// first line, the text then), and whether Lisp has coloured them.
    std::vector<int> pinned;
    int              pinned_top = -1;
    std::int64_t     pinned_gen = -1;
    bool             pinned_done = false;

    Mirror(const std::shared_ptr<const std::string>& utf8, core::Lang lang, bool external);
    /// The next one of `was`, whose text is now `utf8`.
    Mirror(const Mirror& was, const std::shared_ptr<const std::string>& utf8);

    /// The buffer's characters [start, old_end) (1-based, as Emacs reports
    /// them) were replaced by `inserted` (UTF-8). A same-length change whose
    /// text didn't change (a text property, an overlay) leaves it alone.
    void change(std::int64_t start, std::int64_t old_end, std::string_view inserted);

    /// 1-based Emacs position → line and column.
    [[nodiscard]] core::TextPos pos(std::int64_t emacs_pos) const noexcept { return index.locate(emacs_pos - 1); }
};

} // namespace eemacs::elisp
