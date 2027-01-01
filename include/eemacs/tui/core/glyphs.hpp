#pragma once
// eemacs::tui — glyphs. Nerd Font codepoints with box-drawing structure.
// One place to swap them (e.g. for an ASCII build).

#include <string_view>

namespace eemacs::tui::glyph {

using G = std::string_view;

// structure
inline constexpr G vbar         = "\u2502";  // │
inline constexpr G vbar_heavy   = "\u2503";  // ┃
inline constexpr G hbar         = "\u2500";  // ─
inline constexpr G left_half    = "\u258C";  // ▌
inline constexpr G left_eighth  = "\u258F";  // ▏
inline constexpr G full_block   = "\u2588";  // █
inline constexpr G dot          = "\u00B7";  // ·
inline constexpr G bullet       = "\u25CF";  // ●
inline constexpr G ring         = "\u25CB";  // ○
inline constexpr G ellipsis     = "\u2026";  // …
inline constexpr G chevron      = "\u203A";  // ›
inline constexpr G arrow_right  = "\u2192";  // →
inline constexpr G tri_right    = "\u25B8";  // ▸
inline constexpr G tri_down     = "\u25BE";  // ▾
inline constexpr G check        = "\u2713";  // ✓
inline constexpr G close        = "\u2715";  // ✕
inline constexpr G plus         = "+";
inline constexpr G wrap_mark    = "\u21AA";  // ↪
inline constexpr G trunc_mark   = "\u203A";  // ›
inline constexpr G eob          = "~";

// scroll bar (eighth blocks for sub-cell thumb ends)
inline constexpr G lower_eighths[9] = {
    " ", "\u2581", "\u2582", "\u2583", "\u2584", "\u2585", "\u2586", "\u2587", "\u2588",
};
inline constexpr G upper_eighth = "\u2594"; // ▔

// rounded popup frame
inline constexpr G tl = "\u256D", tr = "\u256E", bl = "\u2570", br = "\u256F"; // ╭╮╰╯

// nerd-font icons
inline constexpr G emacs      = "\ue632";      //  (emacs logo)
inline constexpr G branch     = "\ue0a0";      // 
inline constexpr G lock       = "\uf023";      // 
inline constexpr G modified   = "\u25CF";      // ●
inline constexpr G file       = "\uf15b";      // 
inline constexpr G folder     = "\uf07b";      // 
inline constexpr G cpp        = "\ue61d";      // 
inline constexpr G hpp        = "\uf0fd";      // 
inline constexpr G elisp      = "\ue632";      // 
inline constexpr G markdown   = "\ue73e";      // 
inline constexpr G cmake      = "\ue615";      // 
inline constexpr G lisp_fn    = "\u03BB";      // λ
inline constexpr G error      = "\uf057";      // 
inline constexpr G warning    = "\uf071";      // 
inline constexpr G info       = "\uf05a";      // 
inline constexpr G search     = "\uf002";      // 
inline constexpr G eye        = "\uf06e";      // an eye
inline constexpr G keyboard   = "\uf11c";      // 
inline constexpr G mouse      = "\U000F037D";  // 󰍽

// completion kinds (corfu / kind-icon)
inline constexpr G kind_function = "\U000F0295"; // 󰊕
inline constexpr G kind_variable = "\U000F0AE6"; // 󰫦
inline constexpr G kind_type     = "\U000F0BE8"; // 󰯨  (class)
inline constexpr G kind_keyword  = "\U000F030B"; // 󰌋
inline constexpr G kind_snippet  = "\U000F0C47"; // 󱃖-ish
inline constexpr G kind_field    = "\U000F0721"; // 󰜡
inline constexpr G kind_module   = "\U000F01A7"; // 󰆧
inline constexpr G kind_text     = "\U000F0219"; // 󰈙

} // namespace eemacs::tui::glyph
