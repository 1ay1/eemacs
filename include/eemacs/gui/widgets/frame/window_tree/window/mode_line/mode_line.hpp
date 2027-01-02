#pragma once
// Frame › WindowTree › Window › ModeLine
//
// A doom-modeline–style mode line, in pixels: a rounded window-number badge,
// buffer state, file icon + name, position; diagnostics, branch, major and
// minor modes, encoding on the right. The selected window's bar is tinted
// with the accent; the others recede. Every segment is its own target
// (`target::ModeLineSeg`) with a hover wash and a tooltip saying what a click
// does; the bar itself is `target::ModeLine` (drag = resize the stack).
// Like doom-modeline, narrow windows drop segments by priority (minor modes,
// then encoding, branch, diagnostics) instead of squeezing them.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

enum class Eol : std::uint8_t { lf, crlf, cr };

struct DiagnosticCounts {
    int errors = 0, warnings = 0, notes = 0;
    [[nodiscard]] constexpr bool any() const noexcept { return errors + warnings + notes > 0; }
};

/// What the chrome says about a buffer (tab line, header line, mode line).
struct BufferInfo {
    std::string                name;
    std::vector<std::string>   dirs;            // path crumbs above the file
    bool                       modified = false;
    bool                       readonly = false;
    std::string                major_mode = "Fundamental";
    std::vector<std::string>   minor_modes;
    std::optional<std::string> vc_branch;
    std::string                encoding = "UTF-8";
    Eol                        eol = Eol::lf;
    DiagnosticCounts           diagnostics{};
    std::optional<std::string> which_function;  // header-line leaf
};

/// Its encoding and line ends for a beginner: "" when they are UTF-8 and LF, "CRLF", "Windows-1252 CRLF".
[[nodiscard]] std::string plain_encoding(const BufferInfo& b);

struct ModeLine {
    WindowId    window{};
    Look        look{};
    int         number = 1;
    bool        active = true;
    BufferInfo  buffer{};
    Pos         point{};
    int         total_lines = 1;
    std::optional<std::string> recording;     // "Def" while defining a macro
    float       avail = 1e9f;                 // the window's width: segments drop to fit
    bool        page = false;                 // showing a rendered page: no position / mode / encoding

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
