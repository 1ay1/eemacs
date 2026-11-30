#include <eemacs/core/clipboard.hpp>

#include <algorithm>
#include <utility>

namespace eemacs::core {

namespace {

/// Byte offset of code point `col` in `s`, clamped to its end.
[[nodiscard]] std::size_t byte_of(std::string_view s, int col) noexcept {
    std::size_t b = 0;
    for (int c = 0; b < s.size() && c < col; ++c) {
        ++b;
        while (b < s.size() && (static_cast<unsigned char>(s[b]) & 0xC0) == 0x80) ++b;
    }
    return b;
}

[[nodiscard]] int code_points(std::string_view s) noexcept {
    int n = 0;
    for (const char ch : s)
        if ((static_cast<unsigned char>(ch) & 0xC0) != 0x80) ++n;
    return n;
}

} // namespace

std::string region_text(const std::function<std::string_view(int)>& line, int la, int ca, int lb, int cb) {
    if (la > lb || (la == lb && ca > cb)) {
        std::swap(la, lb);
        std::swap(ca, cb);
    }
    std::string out;
    for (int li = la; li <= lb; ++li) {
        const std::string_view s = line(li);
        const std::size_t from = li == la ? byte_of(s, ca) : 0;
        const std::size_t to = li == lb ? byte_of(s, cb) : s.size();
        if (to > from) out.append(s.substr(from, to - from));
        if (li < lb) out += '\n';
    }
    return out;
}

std::optional<std::string> tree_clipboard(TreeAction a, std::string_view path) {
    if (a == TreeAction::copy_path) return std::string(kProjectRoot) + "/" + std::string(path);
    if (a == TreeAction::copy_relative) return std::string(path);
    return std::nullopt;
}

std::string copy_message(std::string_view text, bool beginner) {
    if (text.empty()) return {};
    if (!beginner) return "Saved text to the kill ring";
    const auto lines = std::ranges::count(text, '\n') + 1;
    if (lines > 1) return "Copied " + std::to_string(lines) + " lines";
    const int n = code_points(text);
    return "Copied " + std::to_string(n) + (n == 1 ? " character" : " characters");
}

} // namespace eemacs::core
