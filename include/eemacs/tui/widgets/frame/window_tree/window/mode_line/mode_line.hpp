#pragma once
// Frame › WindowTree › Window › ModeLine
//
// A doom-modeline–style mode line. Segments are typed, each is its own
// mouse target (`target::ModeLineSeg`), and the bar as a whole is
// `target::ModeLine` — dragging it resizes the window (Emacs's
// mode-line drag). It is responsive: when the window is narrow, segments
// drop in priority order instead of wrapping or truncating mid-word.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <eemacs/tui/core/geometry.hpp>
#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

enum class Eol : std::uint8_t { lf, crlf, cr };

struct Diagnostics {
    int errors = 0, warnings = 0, notes = 0;
    [[nodiscard]] constexpr bool any() const noexcept { return errors + warnings + notes > 0; }
};

/// What the chrome says about a buffer (shared by tab line, header, mode line).
struct BufferInfo {
    std::string                name;
    std::vector<std::string>   dirs;              // path crumbs above the file
    bool                       modified = false;
    bool                       readonly = false;
    std::string                major_mode = "Fundamental";
    std::vector<std::string>   minor_modes;
    std::optional<std::string> vc_branch;
    std::string                encoding = "UTF-8";
    Eol                        eol = Eol::lf;
    Diagnostics                diagnostics{};
    std::optional<std::string> which_function;    // header-line leaf
};

/// Its encoding and line ends for a beginner: "" when they are UTF-8 and LF, "CRLF", "Windows-1252 CRLF".
[[nodiscard]] std::string plain_encoding(const BufferInfo& b);

struct ModeLine : widget {
    WindowId    window{};
    int         number = 1;       // winum-style window number in the badge
    bool        active = true;
    BufferInfo  buffer{};
    Pos         point{};
    int         total_lines = 1;
    std::optional<std::string> recording;   // keyboard macro / mode flag
    Interaction ix{};

    [[nodiscard]] Element view() const;

private:
    [[nodiscard]] Element render(int w) const;
};

} // namespace eemacs::tui
