#pragma once
// What the two sides of a player say to each other: lines, their fields apart
// by tabs, and three frames in memory both have open.
//
//   to the player    s NAME VALUE    a property of mpv's
//                    c WORD...       a command of mpv's
//                    go N AT HOW     to that second, `exact` or `quick`; N counts them
//                    size W H        how large frames are drawn from now on
//                    free N          frame N has been read
//   from it          p NAME VALUE    a property's value
//                    t N AT LANDED   where it is, once jump N was made; LANDED 1: its frame is there
//                    f N W H         frame N is new
//                    ask next | previous   the desktop did: another file is the editor's to open
//                    open | failed WHY | missing

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::media {

inline constexpr int         kSlots = 3, kMostWide = 3840, kMostHigh = 2400;
inline constexpr std::size_t kSlotBytes = std::size_t{kMostWide} * kMostHigh * 4;
inline constexpr char        kItem = '\x1e', kPart = '\x1f';   // between the items of a list, and an item's parts

[[nodiscard]] inline std::string packed(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else if (c != '\r' && c != '\0') out += c;
    }
    return out;
}
[[nodiscard]] inline std::string unpacked(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 == s.size()) out += s[i];
        else out += s[++i] == 'n' ? '\n' : s[i] == 't' ? '\t' : s[i];
    }
    return out;
}
[[nodiscard]] inline std::vector<std::string_view> split(std::string_view s, char at) {
    std::vector<std::string_view> out;
    for (;;) {
        const auto e = s.find(at);
        out.push_back(s.substr(0, e));
        if (e == std::string_view::npos) return out;
        s.remove_prefix(e + 1);
    }
}

} // namespace eemacs::media
