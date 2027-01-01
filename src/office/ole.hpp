#pragma once
// eemacs::office — the container Word, Excel and PowerPoint kept their files in
// before 2007: a small disk in a file, with folders, and files in pieces.

#include "zip.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::office {

class Ole {
  public:
    explicit Ole(Bytes b);   // nothing in it when it is none

    [[nodiscard]] static bool is(Bytes b) { return text(b).starts_with("\xD0\xCF\x11\xE0"); }
    /// Is there a file of that name ("folder/name" for one in a folder)? Capitals don't matter.
    [[nodiscard]] bool has(std::string_view name) const { return find(name) != nullptr; }
    /// What is in it, or as much as can be found; "" without it.
    [[nodiscard]] std::string read(std::string_view name) const;

  private:
    struct Entry { std::string name; std::uint32_t start = 0; std::uint64_t size = 0; };
    [[nodiscard]] const Entry* find(std::string_view name) const;
    [[nodiscard]] Bytes sector(std::uint32_t n) const { return part(b_, (static_cast<std::size_t>(n) + 1) << shift_, std::size_t{1} << shift_); }
    /// The pieces that follow each other from `start`, at most `most` bytes.
    [[nodiscard]] std::string chain(std::uint32_t start, std::uint64_t most) const;
    void directory(std::uint32_t start);

    Bytes                      b_;
    unsigned                   shift_ = 9, small_shift_ = 6;
    static constexpr std::uint32_t kSmall = 4096;   // files shorter than this are in `little_`
    std::vector<std::uint32_t> next_, small_next_;
    std::string                little_;
    std::vector<Entry>         entries_;
};

/// Two bytes a letter, the low one first, as UTF-8.
[[nodiscard]] std::string wide(Bytes b);
/// The character set Windows calls by that number: 1252 is "windows-1252".
[[nodiscard]] std::string code_page(std::uint32_t n);

} // namespace eemacs::office
