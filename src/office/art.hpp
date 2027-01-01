#pragma once
// eemacs::office — the drawings in Word's and PowerPoint's files from before
// 2007: records in records, and the pictures they name by number.

#include "zip.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace eemacs::office {

struct Rec { std::uint32_t is = 0, kind = 0; bool holds = false; Bytes in; std::size_t at = 0; };   // `holds`: records in it; `at`: where it begins

/// The records in `b`, one after the other, to `see`.
template <class See> void records(Bytes b, const See& see) {
    for (std::size_t at = 0; at + 8 <= b.size();) {
        const std::uint32_t head = le16(b, at), size = le32(b, at + 4);
        see(Rec{le16(b, at + 2), head >> 4, (head & 15) == 15, part(b, at + 8, size), at});
        at += 8 + std::size_t{size};
    }
}
/// The first of that kind in `b`.
[[nodiscard]] std::optional<Rec> within(Bytes b, std::uint32_t is);
/// What a shape's record says of `what` (0x104: its picture's number, 0x80: its words'), or 0.
[[nodiscard]] std::uint32_t option(Bytes shape, std::uint32_t what);
/// The first picture in these records, as the file it would be; "" for a kind that can't be shown.
[[nodiscard]] std::string picture_in(Bytes b, int deep = 0);

/// A file's pictures, by their numbers (from 1).
class Gallery {
  public:
    Gallery() = default;
    /// `about` has the list of them (record F000), `kept` is where most of them are.
    Gallery(Bytes about, Bytes kept);
    [[nodiscard]] std::string picture(std::uint32_t n) const;

  private:
    std::vector<Bytes> list_;
    Bytes              kept_;
};

} // namespace eemacs::office
