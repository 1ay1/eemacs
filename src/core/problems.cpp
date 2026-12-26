#include <eemacs/core/problems.hpp>

#include <algorithm>
#include <array>
#include <cctype>

#include <eemacs/core/commands.hpp>

namespace eemacs::core {

namespace {

using S = ProblemSeverity;

// gui/src/text_area/text_area.cpp as the GUI preview shows it
constexpr auto kGui = std::to_array<SampleProblem>({
    {20, "height", S::error, "use of undeclared identifier 'height'"},
    {19, "offset", S::warning, "'offset' shadows a member of 'TextArea'"},
    {18, "cw", S::warning, "unused variable 'cw'"},
});

// tui/src/.../text_area.cpp as the terminal preview shows it
constexpr auto kTui = std::to_array<SampleProblem>({
    {31, "h", S::error, "use of undeclared identifier 'h'; did you mean 'maya::dsl::h'?"},
    {23, "t", S::warning, "unused variable 't'"},
    {44, "kTabWidth", S::warning, "unused variable 'kTabWidth'"},
});

[[nodiscard]] bool word_byte(char c) noexcept {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

[[nodiscard]] int cols_to(std::string_view s, std::size_t byte) noexcept {
    int c = 0;
    for (std::size_t i = 0; i < byte && i < s.size(); ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) ++c;
    return c;
}

} // namespace

std::span<const SampleProblem> sample_problems(Frontend f) noexcept {
    if (f == Frontend::gui) return kGui;
    return kTui;
}

std::vector<SampleProblem> live_problems(std::span<const SampleProblem> ps,
                                        const std::function<std::string_view(int)>& line) {
    std::vector<SampleProblem> out;
    for (const auto& p : ps)
        if (find_word(line(p.line), p.word)) out.push_back(p);
    return out;
}

std::optional<WordSpan> find_word(std::string_view line, std::string_view word) noexcept {
    if (word.empty()) return std::nullopt;
    for (std::size_t at = line.find(word); at != std::string_view::npos; at = line.find(word, at + 1)) {
        const std::size_t end = at + word.size();
        if ((at == 0 || !word_byte(line[at - 1])) && (end >= line.size() || !word_byte(line[end]))) {
            const int c = cols_to(line, at);
            return WordSpan{c, c + cols_to(word, word.size())};
        }
    }
    return std::nullopt;
}

ProblemCounts count_problems(std::span<const SampleProblem> ps) noexcept {
    ProblemCounts n;
    for (const auto& p : ps) {
        switch (p.severity) {
        case S::error: ++n.errors; break;
        case S::warning: ++n.warnings; break;
        case S::note: ++n.notes; break;
        }
    }
    return n;
}

std::string_view problem_label(ProblemSeverity s, bool beginner) noexcept {
    switch (s) {
    case S::error: return beginner ? "Error" : "error";
    case S::warning: return beginner ? "Warning" : "warning";
    case S::note: return beginner ? "Note" : "note";
    }
    return {};
}

std::vector<ProblemHit> search_problems(std::span<const SampleProblem> ps, std::string_view input) {
    std::vector<ProblemHit> out;
    for (const auto& p : ps)
        if (auto m = orderless(p.message, input)) out.push_back({&p, std::move(*m)});
    std::ranges::stable_sort(out, [](const ProblemHit& a, const ProblemHit& b) {
        if (a.problem->severity != b.problem->severity) return a.problem->severity < b.problem->severity;
        return a.problem->line < b.problem->line;
    });
    return out;
}

std::string problem_location(std::string_view file, int line) {
    return std::string(file) + ":" + std::to_string(line + 1);
}

std::string_view problem_group(ProblemSeverity s) noexcept {
    switch (s) {
    case S::error: return "ERRORS";
    case S::warning: return "WARNINGS";
    case S::note: return "NOTES";
    }
    return {};
}

std::optional<ProblemStep> step_problem(std::span<const ProblemAt> at, int line, int col, bool forward) noexcept {
    if (at.empty()) return std::nullopt;
    const auto before = [](ProblemAt a, ProblemAt b) { return a.line < b.line || (a.line == b.line && a.col < b.col); };
    const ProblemAt here{line, col};
    std::optional<std::size_t> best, edge;   // nearest past point; the wrap target
    for (std::size_t i = 0; i < at.size(); ++i) {
        const ProblemAt p = at[i];
        if (forward) {
            if (before(here, p) && (!best || before(p, at[*best]))) best = i;
            if (!edge || before(p, at[*edge])) edge = i;   // the first
        } else {
            if (before(p, here) && (!best || before(at[*best], p))) best = i;
            if (!edge || before(at[*edge], p)) edge = i;   // the last
        }
    }
    if (best) return ProblemStep{*best, false};
    return ProblemStep{*edge, true};
}

} // namespace eemacs::core
