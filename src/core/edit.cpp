#include <eemacs/core/edit.hpp>

#include <algorithm>

namespace eemacs::core {

namespace {

[[nodiscard]] bool continuation(unsigned char c) noexcept { return (c & 0xC0) == 0x80; }

} // namespace

int code_points(std::string_view line) noexcept {
    int n = 0;   // every byte but the continuations (0x80..0xBF): a loop compilers vectorize
    for (const char ch : line) n += static_cast<signed char>(ch) > -65;
    return n;
}

std::size_t col_to_byte(std::string_view line, int col) noexcept {
    constexpr std::size_t kBlock = 256;
    std::size_t i = 0;
    // whole blocks before the column first: a minified file's line is a megabyte
    for (; i + kBlock <= line.size(); i += kBlock) {
        const int n = code_points(line.substr(i, kBlock));
        if (n > col) break;
        col -= n;
    }
    while (i < line.size() && continuation(static_cast<unsigned char>(line[i]))) ++i;
    for (int c = 0; c < col && i < line.size(); ++c) {
        ++i;
        while (i < line.size() && continuation(static_cast<unsigned char>(line[i]))) ++i;
    }
    return i;
}

namespace detail {

TextEdit replace_range(const LineReader& r, TextPos beg, TextPos end, std::string_view text) {
    TextEdit e;
    const int n = std::max(1, r.line_count());
    const auto clamp = [&](TextPos p) {
        p.line = std::clamp(p.line, 0, n - 1);
        p.col = std::clamp(p.col, 0, code_points(r.line(p.line)));
        return p;
    };
    beg = clamp(beg);
    end = clamp(end);
    if (end < beg) std::swap(beg, end);

    const std::string_view bl = r.line(beg.line);
    const std::string_view el = r.line(end.line);
    const std::string_view head = bl.substr(0, col_to_byte(bl, beg.col));
    const std::string_view tail = el.substr(col_to_byte(el, end.col));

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
    e.lines = std::move(parts);
    return e;
}

TextEdit delete_backward(const LineReader& r, TextPos p) {
    if (p.col > 0) return replace_range(r, {p.line, p.col - 1}, p, "");
    if (p.line > 0 && p.line < r.line_count())
        return replace_range(r, {p.line - 1, code_points(r.line(p.line - 1))}, p, "");
    return replace_range(r, p, p, "");   // at the start: nothing to delete
}

TextEdit delete_forward(const LineReader& r, TextPos p) {
    if (p.line < 0 || p.line >= r.line_count()) return replace_range(r, p, p, "");
    const int cols = code_points(r.line(p.line));
    if (p.col < cols) return replace_range(r, p, {p.line, p.col + 1}, "");
    if (p.line + 1 >= r.line_count()) return replace_range(r, p, p, "");   // the end: nothing after
    return replace_range(r, p, {p.line + 1, 0}, "");   // joins the next line
}

}  // namespace detail

std::vector<std::string> applied(std::span<const std::string> before, const TextEdit& e) {
    std::vector<std::string> out(before.begin(), before.end());
    if (out.empty()) out.emplace_back();
    if (!e.changed) return out;
    const auto at = out.begin() + e.first;
    out.erase(at, at + e.removed + 1);
    out.insert(out.begin() + e.first, e.lines.begin(), e.lines.end());
    return out;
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

void track_edit(std::vector<LineState>& s, const TextEdit& e, std::string_view was_first_line) {
    if (!e.changed) return;
    const std::string was_first(was_first_line);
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
        if (e.new_line(0) == was_first) intact = e.first;
        else if (e.new_line(e.added) == was_first) intact = e.first + e.added;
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
                          first->was.front() == e.new_line(0);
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
