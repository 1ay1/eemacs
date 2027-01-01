#pragma once
// eemacs::pictures — a zlib stream into room that is given: a small file that
// unpacks without end stops where the picture does.

#include <eemacs/pictures/pictures.hpp>

namespace eemacs::pictures {

/// How many bytes came out before the end, or before something was broken.
/// The first two bytes of `in` are zlib's own and are not looked at.
[[nodiscard]] std::size_t inflate(Bytes in, std::span<std::uint8_t> out);

} // namespace eemacs::pictures
