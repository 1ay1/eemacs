#include <eemacs/gui/widgets/frame/echo_area/dock/dock.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

namespace eemacs::gui {

Node Dock::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const auto button = [&](Icon i, Do what, bool on_, const char* tip, const char* keys) {
        return IconButton{.icon = i, .box = {26, l.echo_h - 6}, .ink = on_ ? face::fg_accent : face::fg_dim,
                          .target = target::Act{what, 0}, .tip = tip, .keys = keys}.view(c);
    };
    std::vector<Node> docks;
    const int panel = open & 15;
    docks.push_back(button(Icon::files, Do::files_panel, panel == 1, "Project Panel", "Ctrl+B"));
    docks.push_back(button(Icon::git_branch, Do::git_panel, panel == 2, "Git Panel", "Ctrl+Shift+G"));
    docks.push_back(button(Icon::outline, Do::outline_panel, panel == 3, "Outline Panel", "Ctrl+Shift+B"));
    docks.push_back(button(Icon::bug, Do::debug_panel, panel == 4, "Debugger", "F4"));
    docks.push_back(button(Icon::search, Do::search, false, "Find in Project", "Ctrl+Shift+F"));
    Node term = button(Icon::terminal, Do::terminal, (open & 16) != 0, (open & 32) != 0 ? "A program in the terminal wants your attention" : "Terminal", "Ctrl+J");
    if ((open & 32) != 0)
        term = z(node(std::move(term)), h(node(Dot{.ink = face::fg_accent, .size = 6}.view(c))) | absolute(17, 3)).build();
    docks.push_back(std::move(term));
    return (h_list(std::move(docks), 1) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
