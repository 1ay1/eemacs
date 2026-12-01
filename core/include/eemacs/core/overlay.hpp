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
#include <vector>

namespace eemacs::core {

enum class OverlayKind : std::uint8_t { search, current_match, paren, error, warning, note };

/// A span of one or more lines: [beg, end) in (line, column) order.
struct Overlay {
    int         beg_line = 0, beg_col = 0;
    int         end_line = 0, end_col = 0;
    OverlayKind kind = OverlayKind::search;
};

/// The part of an overlay on one line: columns [beg, end); end = INT_MAX
/// runs past the end of the line.
struct OverlayOnLine {
    int         beg = 0, end = 0;
    OverlayKind kind = OverlayKind::search;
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

}  // namespace eemacs::core
