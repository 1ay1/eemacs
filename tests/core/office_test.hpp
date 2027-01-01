#pragma once
// The containers documents are in, made in a test: a ZIP archive with its parts not packed, and the one from before.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

namespace office_test {

using Parts = std::vector<std::pair<std::string, std::string>>;

inline std::string zip(const Parts& parts) {
    std::string out, list;
    const auto n = [](std::string& s, std::uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) s += static_cast<char>(v >> (8 * i) & 255); };
    for (const auto& [name, data] : parts) {
        std::uint32_t crc = ~0u;
        for (const char c : data) { crc ^= static_cast<unsigned char>(c); for (int i = 0; i < 8; ++i) crc = crc >> 1 ^ (crc & 1 ? 0xedb88320u : 0u); }
        crc = ~crc;
        const auto at = static_cast<std::uint32_t>(out.size()), size = static_cast<std::uint32_t>(data.size()), len = static_cast<std::uint32_t>(name.size());
        n(out, 0x04034b50, 4), n(out, 20, 2), n(out, 0, 2), n(out, 0, 2), n(out, 0, 4), n(out, crc, 4), n(out, size, 4), n(out, size, 4), n(out, len, 2), n(out, 0, 2);
        out += name + data;
        n(list, 0x02014b50, 4), n(list, 20, 2), n(list, 20, 2), n(list, 0, 2), n(list, 0, 2), n(list, 0, 4), n(list, crc, 4), n(list, size, 4), n(list, size, 4), n(list, len, 2);
        n(list, 0, 2), n(list, 0, 2), n(list, 0, 2), n(list, 0, 2), n(list, 0, 4), n(list, at, 4);
        list += name;
    }
    const auto at = static_cast<std::uint32_t>(out.size()), count = static_cast<std::uint32_t>(parts.size());
    out += list;
    n(out, 0x06054b50, 4), n(out, 0, 4), n(out, count, 2), n(out, count, 2), n(out, static_cast<std::uint32_t>(list.size()), 4), n(out, at, 4), n(out, 0, 2);
    return out;
}

/// The low bytes of `v` first.
inline std::string low(std::uint32_t v, int bytes) { std::string s; for (int i = 0; i < bytes; ++i) s += static_cast<char>(v >> (8 * i) & 255); return s; }
inline std::string wide(std::string_view s) { std::string out; for (const char c : s) out += c, out += '\0'; return out; }

/// The container of Office's files before 2007, with those files in it (64 KB in all, at most).
inline std::string ole(const Parts& parts) {
    std::vector<std::uint32_t> next, small_next;
    std::string pieces, little;
    const auto add = [](std::string& to, std::vector<std::uint32_t>& list, std::string data, std::size_t piece) {
        if (data.empty()) return 0xFFFFFFFEu;
        const auto first = static_cast<std::uint32_t>(list.size());
        data.resize((data.size() + piece - 1) / piece * piece);
        for (std::size_t i = 1; i < data.size() / piece; ++i) list.push_back(static_cast<std::uint32_t>(list.size() + 1));
        list.push_back(0xFFFFFFFE), to += data;
        return first;
    };
    const auto numbers = [](const std::vector<std::uint32_t>& list) { std::string s; for (const auto n : list) s += low(n, 4); s.resize((s.size() + 511) / 512 * 512, '\xFF'); return s; };
    const auto entry = [](std::string_view name, int kind, std::uint32_t after, std::uint32_t child, std::uint32_t start, std::size_t size) {
        std::string s = wide(name);
        s.resize(64);
        s += low(static_cast<std::uint32_t>(name.size() * 2 + 2), 2) + static_cast<char>(kind) + '\1' + low(~0u, 4) + low(after, 4) + low(child, 4);
        s.resize(116);
        return s + low(start, 4) + low(static_cast<std::uint32_t>(size), 4) + low(0, 4);
    };
    next.push_back(0xFFFFFFFD), pieces.resize(512);   // (the list itself, written last)
    std::string entries;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const auto& [name, data] = parts[i];
        const std::uint32_t at = data.size() < 4096 ? add(little, small_next, data, 64) : add(pieces, next, data, 512);
        entries += entry(name, 2, i + 1 < parts.size() ? static_cast<std::uint32_t>(i + 2) : ~0u, ~0u, at, data.size());
    }
    const auto size = little.size();
    const std::uint32_t held = add(pieces, next, little, 512), small = add(pieces, next, numbers(small_next), 512);
    const std::uint32_t folder = add(pieces, next, entry("Root Entry", 5, ~0u, parts.empty() ? ~0u : 1, held, size) + entries, 512);
    pieces.replace(0, 512, numbers(next).substr(0, 512));
    std::string head = "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1";
    head.resize(24);
    head += low(0x3E, 2) + low(3, 2) + low(0xFFFE, 2) + low(9, 2) + low(6, 2);
    head.resize(44);
    head += low(1, 4) + low(folder, 4) + low(0, 4) + low(4096, 4) + low(small, 4) + low(1, 4) + low(0xFFFFFFFE, 4) + low(0, 4) + low(0, 4);
    head.resize(512, '\xFF');
    return head + pieces;
}

/// A folder of the test's own, gone when it ends.
struct Folder {
    std::filesystem::path at = std::filesystem::temp_directory_path() / ("eemacs-office-" + std::to_string(::getpid()));
    Folder() { std::filesystem::create_directories(at); }
    ~Folder() { std::error_code ec; std::filesystem::remove_all(at, ec); }
    std::string file(const std::string& name, std::string_view bytes) const {
        std::ofstream(at / name, std::ios::binary) << bytes;
        return (at / name).string();
    }
};

} // namespace office_test
