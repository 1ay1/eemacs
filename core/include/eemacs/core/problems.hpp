#pragma once
// eemacs::core — problems (flymake / eglot diagnostics) as both frontends
// word them: severity labels, counts for the status bar, and the problems
// the preview shows in its sample C++ buffer. A real build gets them from
// the language server; each frontend underlines the word, marks the gutter,
// shows the message at the end of the line ("Inline problems") and puts it
// first in a hover card.

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/hover.hpp>
#include <eemacs/core/settings.hpp>

namespace eemacs::core {

enum class ProblemSeverity : std::uint8_t { error, warning, note };

/// A problem on one word of the sample buffer (line from 0).
struct SampleProblem {
    int              line = 0;
    std::string_view word;
    ProblemSeverity  severity = ProblemSeverity::error;
    std::string_view message;
};

/// The GUI and the terminal show different sample code, so each has its own.
[[nodiscard]] std::span<const SampleProblem> sample_problems(Frontend f) noexcept;

/// The problems still in the buffer: a problem whose word is no longer on its
/// line (that line was edited or reverted) is gone. `line(i)` is buffer line i.
[[nodiscard]] std::vector<SampleProblem> live_problems(std::span<const SampleProblem> ps,
                                                       const std::function<std::string_view(int)>& line);

/// The first whole-word occurrence of `word` in `line`, in code-point columns.
[[nodiscard]] std::optional<WordSpan> find_word(std::string_view line, std::string_view word) noexcept;

struct ProblemCounts {
    int errors = 0, warnings = 0, notes = 0;
};
[[nodiscard]] ProblemCounts count_problems(std::span<const SampleProblem> ps) noexcept;

/// "Error" / "Warning" / "Note" for beginners, flymake's "error" / "warning"
/// / "note" in Emacs Mode.
[[nodiscard]] std::string_view problem_label(ProblemSeverity s, bool beginner) noexcept;

/// The Problems list (flymake-show-buffer-diagnostics / consult-flymake):
/// the problems whose message matches `input` (orderless), worst first, then
/// by line, with the matched code points of the message.
struct ProblemHit {
    const SampleProblem* problem = nullptr;
    std::vector<int>     matches;
};
[[nodiscard]] std::vector<ProblemHit> search_problems(std::span<const SampleProblem> ps, std::string_view input);

/// "text_area.cpp:32" (1-based line), the list's location column.
[[nodiscard]] std::string problem_location(std::string_view file, int line);

/// The group a beginner's list files a problem under: "ERRORS", "WARNINGS", "NOTES".
[[nodiscard]] std::string_view problem_group(ProblemSeverity s) noexcept;

/// Next / previous problem (flymake-goto-next-error, M-g n / M-g p): given
/// where each problem sits and where point is, the index of the problem
/// after point (or before it, going back), in buffer order. Past the last
/// it wraps to the first and says so.
struct ProblemAt { int line = 0, col = 0; };
struct ProblemStep {
    std::size_t index = 0;    // into the `at` span
    bool        wrapped = false;
};
[[nodiscard]] std::optional<ProblemStep> step_problem(std::span<const ProblemAt> at, int line, int col,
                                                     bool forward) noexcept;

} // namespace eemacs::core
