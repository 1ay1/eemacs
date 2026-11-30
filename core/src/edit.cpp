#include <eemacs/core/edit.hpp>

#include <algorithm>

namespace eemacs::core {

namespace {

[[nodiscard]] bool continuation(unsigned char c) noexcept { return (c & 0xC0) == 0x80; }

} // namespace

std::size_t col_to_byte(std::string_view line, int col) noexcept {
    std::size_t i = 0;
    for (int c = 0; c < col && i < line.size(); ++c) {
        ++i;
        while (i < line.size() && continuation(static_cast<unsigned char>(line[i]))) ++i;
    }
    return i;
}

int code_points(std::string_view line) noexcept {
    int n = 0;
    for (const char ch : line) n += continuation(static_cast<unsigned char>(ch)) ? 0 : 1;
    return n;
}

TextEdit replace_range(std::span<const std::string> lines, TextPos beg, TextPos end, std::string_view text) {
    TextEdit e;
    e.lines.assign(lines.begin(), lines.end());
    if (e.lines.empty()) e.lines.emplace_back();
    const int n = static_cast<int>(e.lines.size());
    const auto clamp = [&](TextPos p) {
        p.line = std::clamp(p.line, 0, n - 1);
        p.col = std::clamp(p.col, 0, code_points(e.lines[static_cast<std::size_t>(p.line)]));
        return p;
    };
    beg = clamp(beg);
    end = clamp(end);
    if (end < beg) std::swap(beg, end);

    const std::string& bl = e.lines[static_cast<std::size_t>(beg.line)];
    const std::string& el = e.lines[static_cast<std::size_t>(end.line)];
    const std::string head = bl.substr(0, col_to_byte(bl, beg.col));
    const std::string tail = el.substr(col_to_byte(el, end.col));

    std::vector<std::string> parts;
    for (std::size_t from = 0;;) {
        const auto nl = text.find('\n', from);
        parts.emplace_back(text.substr(from, nl == std::string_view::npos ? std::string_view::npos : nl - from));
        if (nl == std::string_view::npos) break;
        from = nl + 1;
    }
    const int last_cols = code_points(parts.back());
    parts.front().insert(0, head);
    parts.back() += tail;

    e.first = beg.line;
    e.removed = end.line - beg.line;
    e.added = static_cast<int>(parts.size()) - 1;
    e.changed = beg != end || !text.empty();
    e.point = {beg.line + e.added, (e.added == 0 ? beg.col : 0) + last_cols};
    e.first_to = beg == end && beg.col == 0 && e.added > 0 ? beg.line + e.added : beg.line;

    const auto at = e.lines.begin() + beg.line;
    e.lines.erase(at, at + e.removed + 1);
    e.lines.insert(e.lines.begin() + beg.line, std::make_move_iterator(parts.begin()), std::make_move_iterator(parts.end()));
    return e;
}

TextEdit delete_backward(std::span<const std::string> lines, TextPos p) {
    if (p.col > 0) return replace_range(lines, {p.line, p.col - 1}, p, "");
    if (p.line > 0 && p.line < static_cast<int>(lines.size()))
        return replace_range(lines, {p.line - 1, code_points(lines[static_cast<std::size_t>(p.line - 1)])}, p, "");
    return replace_range(lines, p, p, "");   // at the start: nothing to delete
}

TextEdit delete_forward(std::span<const std::string> lines, TextPos p) {
    if (p.line < 0 || p.line >= static_cast<int>(lines.size())) return replace_range(lines, p, p, "");
    const int cols = code_points(lines[static_cast<std::size_t>(p.line)]);
    if (p.col < cols) return replace_range(lines, p, {p.line, p.col + 1}, "");
    if (p.line + 1 >= static_cast<int>(lines.size())) return replace_range(lines, p, p, "");   // the end: nothing after
    return replace_range(lines, p, {p.line + 1, 0}, "");   // joins the next line
}

std::optional<int> moved_line(const TextEdit& e, int line) noexcept {
    if (line == e.first) return e.first_to;
    if (line < e.first) return line;
    if (line <= e.first + e.removed) return std::nullopt;
    return line + e.shift();
}

bool touched_line(const TextEdit& e, int line) noexcept {
    return e.changed && line >= e.first && line <= e.first + e.added;
}

int follow_line(const TextEdit& e, int line) noexcept {
    if (line < 0) return -1;
    return moved_line(e, line).value_or(e.first);
}

std::vector<LineState> line_states(std::span<const ChangedLine> marks, std::span<const LineHistory> history) {
    std::vector<LineState> out;
    for (const auto& c : marks) {
        if (std::ranges::any_of(out, [&](const LineState& s) { return s.line == c.line; })) continue;
        LineState s{c.line, c.kind, {}};
        for (const auto& h : history)
            if (h.line == c.line) s.was.assign(h.was.begin(), h.was.end());
        out.push_back(std::move(s));
    }
    std::ranges::sort(out, {}, &LineState::line);
    return out;
}

void track_edit(std::vector<LineState>& s, const TextEdit& e, std::span<const std::string> old) {
    if (!e.changed) return;
    const std::string was_first = e.first < static_cast<int>(old.size()) ? old[static_cast<std::size_t>(e.first)] : std::string{};
    std::optional<LineState> first;
    if (const auto it = std::ranges::find(s, e.first, &LineState::line); it != s.end()) {
        first = std::move(*it);
        s.erase(it);
    }
    // the rest move; lines joined into `first` are gone
    std::erase_if(s, [&](const LineState& x) { return x.line > e.first && x.line <= e.first + e.removed; });
    for (auto& x : s)
        if (x.line > e.first) x.line += e.shift();

    // Enter at the end or the start of a line opens new lines and leaves that
    // line's text whole, just moved: only the new lines are added
    int intact = -1;
    if (e.removed == 0 && e.added > 0) {
        if (e.lines[static_cast<std::size_t>(e.first)] == was_first) intact = e.first;
        else if (e.lines[static_cast<std::size_t>(e.first + e.added)] == was_first) intact = e.first + e.added;
    }
    if (intact >= 0) {
        if (first) { first->line = intact; s.push_back(std::move(*first)); }
        for (int li = e.first; li <= e.first + e.added; ++li)
            if (li != intact) s.push_back({li, ChangeKind::added, {}});
    } else {
        // a removal mark's removed lines can't follow the line being rewritten
        if (!first || first->kind == ChangeKind::removed) first = LineState{e.first, ChangeKind::modified, {was_first}};
        first->line = e.first;
        const bool back = first->kind == ChangeKind::modified && first->was.size() == 1 &&
                          first->was.front() == e.lines[static_cast<std::size_t>(e.first)];
        if (!back) s.push_back(std::move(*first));   // edited back to what it was: unchanged again
        for (int li = e.first + 1; li <= e.first + e.added; ++li) s.push_back({li, ChangeKind::added, {}});
    }
    std::ranges::sort(s, {}, &LineState::line);
}

std::vector<LineHistory> history_of(std::span<const LineState> s) {
    std::vector<LineHistory> out;
    for (const auto& x : s) {
        if (x.was.empty()) continue;
        LineHistory h{x.line, {}};
        for (const auto& w : x.was) h.was.emplace_back(w);
        out.push_back(std::move(h));
    }
    return out;
}

std::string_view edit_label(EditKind k) noexcept {
    return k == EditKind::typing ? "typing" : "deleting";
}

bool continues(const std::optional<EditRun>& run, std::string_view buffer, EditKind kind, TextPos start,
               std::size_t depth) noexcept {
    return run && run->buffer == buffer && run->kind == kind && run->end == start && run->depth == depth && run->count < 20;
}

std::string read_only_message(std::string_view buffer, bool beginner) {
    if (beginner) return "This file is read-only, so it can't be changed here";
    return "Buffer is read-only: " + std::string(buffer);
}

} // namespace eemacs::core
