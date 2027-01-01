#pragma once
// eemacs::pictures — what a JPEG spends its time on: blocks of frequencies to
// pixels, coarser colour to the picture's size, YCbCr to RGB. Eight at a time,
// by whatever the processor has (found out once, when first asked).

#include <cstddef>
#include <cstdint>

namespace eemacs::pictures {

struct JpegKernels {
    /// 64 frequencies, a column after another, to 8 by 8 pixels.
    void (*block)(const std::int16_t* c, const std::uint16_t* q, std::uint8_t* out, std::size_t stride);
    /// A row between two of colour half as wide, or as wide: `near` counts three times.
    void (*twice_both)(const std::uint8_t* near, const std::uint8_t* far, std::uint8_t* out, std::size_t w, std::uint16_t* spare);
    void (*twice_down)(const std::uint8_t* near, const std::uint8_t* far, std::uint8_t* out, std::size_t w);
    void (*rgb)(const std::uint8_t* y, const std::uint8_t* cb, const std::uint8_t* cr, std::uint8_t* out, std::size_t w);
};
[[nodiscard]] const JpegKernels& jpeg_kernels() noexcept;

/// 4, 2 or 1 pixels each way, from the frequencies that small a picture has.
void small_block(const std::int16_t* c, const std::uint16_t* q, std::uint8_t* out, std::size_t stride, int side) noexcept;

} // namespace eemacs::pictures
