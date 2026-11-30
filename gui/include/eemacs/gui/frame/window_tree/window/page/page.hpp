#pragma once
// Frame › WindowTree › Window › Page
//
// A rendered page in place of a text area: the start page a newcomer sees
// first. A hero (mark, name, one line of purpose), action cards with their
// shortcut, recently opened files, and a quiet footer link. It scrolls with
// the window's ScrollState like any buffer, and every card is a typed target.
//
// Targets: `PageAction{window, i}`, `PageRecent{window, i}`,
// `PageSetting{window, i, option}`, `TextArea{window}` (the page body — the
// wheel scrolls it, like text).

#include <optional>
#include <string>
#include <vector>

#include <mayag/widget/icons.hpp>

#include "../../../../core/look.hpp"
#include "../../../../core/widget.hpp"

namespace eemacs::gui {

struct Page {
    struct Action {
        mayag::dsl::Icon icon = mayag::dsl::Icon::command;
        std::string      title;
        std::string      summary;
        std::string      keys;   // a key cap, "" for none
    };
    struct Recent {
        std::string name;    // "text_area.cpp"
        std::string where;   // "~/eemacs/gui/src"
    };
    /// One setting row: a title and a plain description on the left, its
    /// control on the right. The control is a switch (no options), a
    /// segmented choice, or a row of theme previews (`themes`).
    struct Setting {
        std::string              title;
        std::string              summary;
        std::string              lisp;      // shown in mono under the summary (Emacs Mode), "" = none
        std::vector<std::string> options;   // empty: a switch
        int                      value = 0; // switch: 0/1; choice: option index
        bool                     themes = false;   // options are theme names: draw previews
        /// init.el sets it: the control is shown dimmed and inert, with this
        /// note ("Set in init.el, line 14") and an "Edit" link that runs
        /// PageAction{window, edit_action}.
        std::string              locked;
        int                      edit_action = 0;
        /// Its PageSetting::index (the page shows one tab's rows, so it's not
        /// the row's position); -1: its position.
        int                      index = -1;
        /// Meaningless right now (the guide column while the guide is off):
        /// drawn dimmed, still clickable.
        bool                     disabled = false;
    };
    struct Group {
        std::string          heading;
        std::vector<Setting> items;
    };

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
