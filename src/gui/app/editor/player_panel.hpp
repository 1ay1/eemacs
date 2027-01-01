#pragma once
// eemacs::app — what is in a player's panel (media_panel.hpp), and what each of its rows does.

#include "editor/reduce.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <eemacs/gui/widgets/frame/window_tree/window/media/media.hpp>
#include <eemacs/media/player.hpp>

namespace eemacs::app {

struct PanelRow {
    eemacs::gui::MediaState::Row shown;
    std::function<Cmd(int op)>   does;   // as target::MediaSet
};

/// What of a player its panel may change.
struct PanelOf {
    eemacs::media::Player&              player;
    eemacs::gui::MediaState&            state;
    std::map<std::string, std::string>& chosen;     // properties set from here, for this film or for all
    int&                                stops_in;   // minutes until it stops by itself; 0: it doesn't; -1: at the end of this
    std::string                         id;         // the pane's, for Lisp
    std::function<Cmd(std::string)>     say;        // words over the picture
    std::function<Cmd()>                stop_timer;
};

[[nodiscard]] std::vector<PanelRow> panel_rows(const PanelOf& of);

} // namespace eemacs::app
