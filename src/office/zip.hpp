#pragma once
// eemacs::office — files on disk, and the ZIP archives most documents are.

#include <eemacs/office/office.hpp>

#include <algorithm>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::office {

using Bytes = std::span<const std::uint8_t>;

[[nodiscard]] inline std::string_view text(Bytes b) { return {reinterpret_cast<const char*>(b.data()), b.size()}; }
[[nodiscard]] inline Bytes bytes(std::string_view s) { return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()}; }

// numbers in a file; 0 past its end
[[nodiscard]] inline std::uint32_t at8(Bytes b, std::size_t i) { return i < b.size() ? b[i] : 0u; }
[[nodiscard]] inline std::uint32_t le16(Bytes b, std::size_t i) { return at8(b, i) | at8(b, i + 1) << 8; }
[[nodiscard]] inline std::uint32_t le32(Bytes b, std::size_t i) { return le16(b, i) | le16(b, i + 2) << 16; }
[[nodiscard]] inline std::uint64_t le64(Bytes b, std::size_t i) { return le32(b, i) | static_cast<std::uint64_t>(le32(b, i + 4)) << 32; }
[[nodiscard]] inline std::uint32_t be16(Bytes b, std::size_t i) { return at8(b, i) << 8 | at8(b, i + 1); }
[[nodiscard]] inline std::uint32_t be32(Bytes b, std::size_t i) { return be16(b, i) << 16 | be16(b, i + 2); }
[[nodiscard]] inline std::uint64_t be64(Bytes b, std::size_t i) { return static_cast<std::uint64_t>(be32(b, i)) << 32 | be32(b, i + 4); }
/// `n` bytes from `at`, or as many as there are.
[[nodiscard]] inline Bytes part(Bytes b, std::size_t at, std::size_t n) { return at >= b.size() ? Bytes{} : b.subspan(at, std::min(n, b.size() - at)); }

/// A file, seen without being read in.
class File {
  public:
    explicit File(const std::string& name);   // Trouble when it can't be opened
    ~File();
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    [[nodiscard]] Bytes all() const noexcept { return all_; }

  private:
    Bytes all_;
};

class Zip {
  public:
    struct Entry {
        std::string   name;
        std::uint64_t packed = 0, size = 0, at = 0;   // `at`: its local header
        std::uint32_t when = 0;                       // DOS date << 16 | time
        std::uint32_t method = 0;
        bool          locked = false;
        [[nodiscard]] bool folder() const { return name.ends_with('/'); }
    };
    explicit Zip(Bytes b);   // no entries when it is no ZIP

    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return entries_; }
    [[nodiscard]] const Entry* find(std::string_view name) const;
    [[nodiscard]] bool has(std::string_view name) const { return find(name) != nullptr; }
    /// What is in it: "" when it isn't there, is locked, or is broken from its first byte.
    [[nodiscard]] std::string read(const Entry& e, std::size_t most = kMost) const;
    [[nodiscard]] std::string read(std::string_view name) const { const Entry* e = find(name); return e ? read(*e) : std::string(); }

    static constexpr std::size_t kMost = 300u << 20;   // of one part, unpacked

  private:
    void directory();
    void walk();   // without its directory: from one header to the next

    Bytes                              b_;
    std::vector<Entry>                 entries_;
    std::map<std::string, std::size_t, std::less<>> by_name_;
    mutable std::size_t                left_ = std::size_t{1} << 30;   // all parts together, unpacked
};

/// `target` as the part `from` names it: "../media/a.png" of "word/document.xml" is "media/a.png".
[[nodiscard]] std::string beside(std::string_view from, std::string_view target);

} // namespace eemacs::office
