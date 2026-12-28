#pragma once
// Frame › WindowTree › Window › TabLine › FileTab
//
// One tab: the file's icon (a prompt glyph for a shell), its name (italic
// while it is only a preview), and at its end the × that closes it — a dot
// instead while it has unsaved changes, a pin when it is pinned. The current
// tab merges into the window (its background, an accent edge on top); the
// others recede into the bar.
//
// Targets: `BufferTab{window, index}` (the tab: show it, drag it),
// `BufferTabClose{window, index}` (its ×).

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct FileTab {
    struct Tab {
        std::string name;
        bool        modified = false;
        bool        pinned = false;    // a pin where the close button would be
        bool        preview = false;   // italic: the next file opened takes its place
        std::string label{};   // shown instead of the buffer's name when set
        std::string tip{};     // where the file is, for the tooltip
        bool        waiting = false;   // a terminal's: its program wants the person
        bool        busy = false;      // ... or is at work

        [[nodiscard]] const std::string& text() const noexcept { return label.empty() ? name : label; }
        /// "main.py<src>" (two open files of one name): "main.py" and "src".
        [[nodiscard]] std::pair<std::string_view, std::string_view> parts() const noexcept {
            const std::string_view t = text();
            const auto at = t.ends_with('>') ? t.rfind('<') : std::string_view::npos;
            if (at == std::string_view::npos || at == 0) return {t, {}};
            return {t.substr(0, at), t.substr(at + 1, t.size() - at - 2)};
        }
    };

    Look         look{};
    WindowId     window{};
    std::uint8_t index = 0;
    Tab          tab{};
    bool         current = false;    ///< the one its window shows
    bool         active = true;      ///< its window is the selected one
    bool         lifted = false;     ///< being dragged elsewhere: faint where it was
    float        width = 160;

    /// What a tab takes beside its name: pad + icon + gap + gap + close + pad (+ separator).
    static constexpr float kChrome = 10 + 16 + 7 + 7 + 18 + 10 + 1;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
