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

std::span<const LineHistory> sample_history(bool gui) noexcept {
    // the terminal sample (tui text_area.cpp): render's signature and its comment changed,
    // a TODO above StyledLine was deleted
    static const std::vector<LineHistory> tui = {
        {21, {"/// Paint the visible rows."}},
        {22, {"Element TextArea::render(int width, int height) const {"}},
        {41, {"// TODO: wide characters take two cells", "// (see maya::unicode::char_width)"}},
    };
    // the GUI sample (gui text_area.cpp)
    static const std::vector<LineHistory> gui_h = {
        {17, {"    const Text& text = *vp.text;"}},
        {18, {"    const float lh = look.line_h;"}},
        {26, {"    layers.shrink_to_fit();"}},
    };
    return gui ? std::span<const LineHistory>(gui_h) : std::span<const LineHistory>(tui);
}

ChangeCard change_card(ChangeKind kind, std::span<const std::string_view> was, bool beginner) {
    ChangeCard c;
    switch (kind) {
    case ChangeKind::modified:
        c.title = beginner ? "Changed since the last commit" : "diff-hl: modified";
        if (!was.empty()) c.body.push_back("Was:");
        break;
    case ChangeKind::added:
        c.title = beginner ? "New since the last commit" : "diff-hl: added";
        c.body.push_back(beginner ? "This line isn't in the last commit yet." : "Not in HEAD.");
        break;
    case ChangeKind::removed:
        c.title = beginner ? "Lines removed here" : "diff-hl: deleted";
        if (!was.empty()) c.body.push_back(beginner ? "Removed:" : "-");
        break;
    }
    for (const auto& l : was) c.body.push_back("  " + std::string(l));
    if (kind == ChangeKind::modified && !was.empty())
        c.footer = beginner ? "Right-click to put it back" : "C-x v n revert \u00B7 C-x v ] next hunk";
    else
        c.footer = beginner ? "All changes: Tools \u203A Show Changes" : "C-x v ] next hunk \u00B7 C-x v = diff";
    return c;
}

std::optional<std::vector<LineRevert>> revert_plan(const Hunk& h, std::span<const LineHistory> history) {
    if (h.kind != ChangeKind::modified) return std::nullopt;
    std::vector<LineRevert> out;
    for (int li = h.first; li <= h.last; ++li) {
        const LineHistory* found = nullptr;
        for (const auto& lh : history)
            if (lh.line == li) found = &lh;
        if (!found || found->was.size() != 1) return std::nullopt;   // would change the line count
        out.push_back({li, found->was.front()});
    }
    return out;
}

std::string revert_message(int lines, bool beginner) {
    const std::string n = std::to_string(lines) + (lines == 1 ? " line" : " lines");
    return beginner ? "Put back " + n + " as they were in the last commit" : "Reverted hunk (" + n + ")";
}

std::string revert_refusal(std::optional<ChangeKind> kind, bool beginner) {
    if (!kind) return beginner ? "There's no change here to put back" : "diff-hl-revert-hunk: no hunk at point";
    if (*kind == ChangeKind::modified)
        return beginner ? "This preview doesn't know what these lines were" : "diff-hl-revert-hunk: no base text (UI demo)";
    return beginner ? "Putting back added or removed lines comes with the editing core"
                    : "diff-hl-revert-hunk: only modified hunks in the UI demo";
}

std::vector<ChangeMenuRow> change_menu(ChangeKind kind, bool revertible, bool beginner, bool staged_ok) {
    using K = ChangeMenuRow::Kind;
    std::vector<ChangeMenuRow> out;
    out.push_back({K::header, change_card(kind, {}, beginner).title, {}, std::nullopt, true});
    const auto key = [&](std::string_view k) { return beginner ? std::string() : std::string(k); };
    out.push_back({K::item, beginner ? "Undo This Change" : "Revert Hunk", key("C-x v n"), ChangeAction::revert, revertible});
    out.push_back({K::item, beginner ? "Stage This Change" : "Stage Hunk", {}, ChangeAction::stage, staged_ok});
    out.push_back({K::separator, {}, {}, std::nullopt, true});
    out.push_back({K::item, beginner ? "Next Change" : "Next Hunk", key("C-x v ]"), ChangeAction::next, true});
    out.push_back({K::item, beginner ? "Previous Change" : "Previous Hunk", key("C-x v ["), ChangeAction::previous, true});
    out.push_back({K::item, beginner ? "All Changes in This File" : "Diff Summary", key("C-x v ="), ChangeAction::summary, true});
    return out;
}

std::string hunk_message(std::span<const Hunk> hunks, std::size_t index, bool wrapped, bool beginner) {
    if (index >= hunks.size()) return {};
    std::string s = wrapped ? (beginner ? "Back to the first \u00B7 " : "Wrapped \u00B7 ") : "";
    return s + "Change " + std::to_string(index + 1) + " of " + std::to_string(hunks.size()) + " \u00B7 " +
           describe(hunks[index], beginner);
}

} // namespace eemacs::core
