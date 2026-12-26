#pragma once
// eemacs::core — things drawn over a buffer's text, indexed for drawing.
//
// GNU Emacs keeps overlays in interval lists that redisplay walks per glyph,
// and every buffer edit adjusts every overlay after it: 50,000 isearch
// highlights make each keystroke and each frame slow. Here:
//
//   * an Overlays value is an immutable, shared index: copying it (into an
//     undo step, into each window showing the buffer) is one pointer;
//   * a renderer asks on(line) for the overlays touching one visible line,
//     O(log n + k), and density() for the overview ruler's ticks;
//   * an edit makes a new index lazily: lines move by an offset recorded
//     per edit (applied on lookup), so typing never touches the 50,000
//     entries; the index is compacted once the log grows.
//
// A Kind says what an overlay is; each frontend maps kinds to its faces.

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace eemacs::core {

/// cursor / region: the other cursors of multiple-cursor editing (a
/// zero-width span at a column) and their selections.
enum class OverlayKind : std::uint8_t {
    search, current_match, paren, error, warning, note, cursor, region,
    occurrence,   // another place the selected text, or the name under the cursor, appears
    unused,       // what the language server says nothing uses (an include, a variable): faded
    deprecated,   // what it says is deprecated: struck through
    scope,        // the lines a find-and-replace is kept to: a faint wash under everything
    face,         // any other overlay whose face has a background (a difference, a form's field): that colour
};

/// A span of one or more lines: [beg, end) in (line, column) order.
struct Overlay {
    int         beg_line = 0, beg_col = 0;
    int         end_line = 0, end_col = 0;
    OverlayKind kind = OverlayKind::search;
    std::uint16_t face = 0;   // OverlayKind::face: its style (FaceSet::styles)
};

/// The part of an overlay on one line: columns [beg, end); end = INT_MAX
/// runs past the end of the line.
struct OverlayOnLine {
    int         beg = 0, end = 0;
    OverlayKind kind = OverlayKind::search;
    std::uint16_t face = 0;
};

class Overlays {
  public:
    Overlays() = default;
    explicit Overlays(std::vector<Overlay> overlays);

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }
    /// Every overlay, at its current lines (materialized: O(n)).
    [[nodiscard]] std::vector<Overlay> all() const;

    /// Overlays touching `line`, clipped to it, in column order. `out` is
    /// cleared and reused (no allocation once it has grown).
    void on(int line, std::vector<OverlayOnLine>& out) const;

    /// Overlays starting in each of `buckets` equal slices of [0, lines):
    /// the overview ruler's ticks, one pass, never one node per overlay.
    struct Bucket {
        std::uint16_t search = 0, problems = 0;
        OverlayKind   worst = OverlayKind::search;   // the most severe problem there
    };
    void density(int lines, int buckets, std::vector<Bucket>& out) const;

    /// The index after an edit that rewrote line `first` and moved every
    /// line after it by `shift` (lines first+1 .. first+removed were joined
    /// away). Overlays on rewritten or joined lines are dropped. O(log n)
    /// amortized: the move is recorded, not applied to every entry.
    [[nodiscard]] Overlays edited(int first, int removed, int shift) const;

    /// Same index (shared)?
    [[nodiscard]] bool same(const Overlays& o) const noexcept { return data_ == o.data_; }

  private:
    struct Data;
    std::shared_ptr<const Data> data_;
};

/// Every whole occurrence of `word` in lines [0, count) of `line(i)`, as
/// search overlays (columns in code points); the `current`-th (0-based, if
/// any) is the current match. isearch's lazy highlight, in one pass.
template <class LineFn>
[[nodiscard]] Overlays search_matches(int count, LineFn&& line, std::string_view word, int current = -1) {
    std::vector<Overlay> out;
    if (word.empty()) return Overlays{};
    const auto cols = [](std::string_view s) {
        int n = 0;
        for (const char ch : s) n += (static_cast<unsigned char>(ch) & 0xC0) != 0x80;
        return n;
    };
    const int w = cols(word);
    for (int li = 0; li < count; ++li) {
        const std::string_view s = line(li);
        for (std::size_t at = s.find(word); at != std::string_view::npos; at = s.find(word, at + 1)) {
            const int c = cols(s.substr(0, at));
            const auto kind = static_cast<int>(out.size()) == current ? OverlayKind::current_match : OverlayKind::search;
            out.push_back({li, c, li, c + w, kind});
        }
    }
    return Overlays{std::move(out)};
}

}  // namespace eemacs::core
