#pragma once
// eemacs::app — web fonts as the font engine reads them: WOFF2 and WOFF
// unpacked into a plain sfnt (TrueType, OpenType), which passes through as it
// is. Brotli is the system's (libbrotlidec, which curl brings along). Pure
// otherwise: any thread, any process.

#include <cstdint>
#include <span>
#include <vector>

namespace eemacs::app {

/// The sfnt in `bytes`; empty when it isn't a font, or is a broken one.
[[nodiscard]] std::vector<std::uint8_t> unpack_font(std::span<const std::uint8_t> bytes);

} // namespace eemacs::app
