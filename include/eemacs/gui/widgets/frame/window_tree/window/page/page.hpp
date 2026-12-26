#pragma once
// Frame › WindowTree › Window › Page
//
// A rendered page in place of a text area: the start page a newcomer sees
// first, Settings, Extensions. It is a centred column of its parts, each a
// widget of its own (page/…):
//
//     Page
//     ├── PageHero          the mark, the title, a line of purpose
//     ├── ActionCard*       things to do, with their shortcut      (START)
//     ├── RecentRow*        files opened lately                    (RECENT)
//     ├── SearchBox?        what is typed on the page lands here
//     ├── SectionTabs?      Appearance · Editor · Window …
//     ├── ExtensionRow*     an extension and what can be done with it
//     ├── SettingRow*       a setting and its control, in groups
//     │   └── Switch | Choices | ThemeGrid ── ThemeTile*
//     └── PageFooter?       a quiet link
//
// It scrolls with the window's ScrollState like any buffer, and every part
// is a typed target: `PageAction{window, i}`, `PageRecent{window, i}`,
// `PageSetting{window, i, option}`, `PageTab{window, i}`, `TextArea{window}`
// (the page body — the wheel scrolls it, like text).

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/action_card/action_card.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/extension_row/extension_row.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/recent_row/recent_row.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/search_box/search_box.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/setting_row/setting_row.hpp>

namespace eemacs::gui {

struct Page {
    using Action = ActionCard::Action;
    using Recent = RecentRow::Recent;
    /// One setting row (see SettingRow).
    using Setting = SettingRow::Setting;
    struct Group {
        std::string          heading;
        std::vector<Setting> items;
    };
    /// Extensions: a search box (typing on the page goes to it), then a row an
    /// extension. Targets: `Act{Do::ext_select | ext_act | ext_extra, row}`;
    /// the filter strip is `tabs` (`PageTab`).
    using Search = SearchBox::Search;
    using Extension = ExtensionRow::Extension;

    WindowId            window{};
    Look                look{};
    std::shared_ptr<mayag::ScrollState> scroll;
    std::string         title = "eemacs";
    std::string         tagline;
    std::vector<Action> actions;
    std::vector<Recent> recent;
    std::vector<Group>  settings;      // flattened index order = PageSetting::index
    /// Settings: a tab strip under the header (PageTab{window, i}); only the
    /// current tab's settings are in `settings`.
    std::vector<std::string> tabs;
    int                 tab = 0;
    std::string         tab_summary;   // one line under the strip
    std::optional<Search>  search;
    std::vector<Extension> extensions;
    int                 selected = -1;   // the extension the keys act on
    /// An extension row's height, and where the first one starts in the page
    /// (the header above it is of fixed size): for scrolling to the selected row.
    static constexpr float kExtensionRow = ExtensionRow::kHeight, kExtensionTop = 287;
    /// The brand header (the "e" mark, a big title) or a compact one with
    /// this icon (Settings).
    std::optional<mayag::dsl::Icon> badge;
    std::string         footer;        // "Coming from Emacs?"
    std::optional<int>  footer_action; // the Action index the footer link runs
    std::string         footer_link;   // "Turn on Emacs Mode"
    bool                active = true;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
