#include <eemacs/core/changes.hpp>

#include <algorithm>

namespace eemacs::core {

namespace {

[[nodiscard]] std::string lines_word(int n) { return std::to_string(n) + (n == 1 ? " line" : " lines"); }

[[nodiscard]] std::string describe(const Hunk& h, bool beginner) {
    switch (h.kind) {
    case ChangeKind::added: return lines_word(h.lines()) + " added";
    case ChangeKind::modified: return lines_word(h.lines()) + (beginner ? " changed" : " modified");
    case ChangeKind::removed: return beginner ? std::string("lines removed here") : std::string("deletion");
    }
    return {};
}

} // namespace

std::vector<Hunk> change_hunks(std::span<const ChangedLine> marks) {
    std::vector<ChangedLine> sorted(marks.begin(), marks.end());
    std::ranges::sort(sorted, [](const ChangedLine& a, const ChangedLine& b) { return a.line < b.line; });
    std::vector<Hunk> out;
    for (const auto& c : sorted) {
        if (!out.empty() && out.back().last == c.line) continue;   // a duplicate mark
        if (!out.empty() && out.back().kind == c.kind && out.back().last + 1 == c.line && c.kind != ChangeKind::removed)
            out.back().last = c.line;
        else
            out.push_back({c.line, c.line, c.kind});
    }
    return out;
}

std::string change_summary(std::span<const Hunk> hunks, bool beginner) {
    if (hunks.empty()) return beginner ? "No changes since the last commit" : "No changes (vc-diff: working tree clean)";
    int added = 0, modified = 0, removed = 0;
    for (const auto& h : hunks) {
        if (h.kind == ChangeKind::added) added += h.lines();
        else if (h.kind == ChangeKind::modified) modified += h.lines();
        else ++removed;
    }
    std::string s = std::to_string(hunks.size()) + (hunks.size() == 1 ? " change: " : " changes: ");
    std::string parts;
    const auto part = [&](const std::string& p) { parts += (parts.empty() ? "" : ", ") + p; };
    if (added) part(lines_word(added) + " added");
    if (modified) part(std::to_string(modified) + (beginner ? " changed" : " modified"));
    if (removed) part(std::to_string(removed) + (removed == 1 ? " deletion" : " deletions"));
    return s + parts;
}

std::string hunk_message(std::span<const Hunk> hunks, std::size_t index, bool wrapped, bool beginner) {
    if (index >= hunks.size()) return {};
    std::string s = wrapped ? (beginner ? "Back to the first \u00B7 " : "Wrapped \u00B7 ") : "";
    return s + "Change " + std::to_string(index + 1) + " of " + std::to_string(hunks.size()) + " \u00B7 " +
           describe(hunks[index], beginner);
}

} // namespace eemacs::core
