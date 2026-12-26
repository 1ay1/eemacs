#include <eemacs/gui/widgets/frame/echo_area/dock/dock.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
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
    docks.push_back(button(Icon::files, Do::files_panel, open == 1, "Project Panel", "Ctrl+Shift+E"));
    docks.push_back(button(Icon::git_branch, Do::git_panel, open == 2, "Git Panel", "Ctrl+Shift+G"));
    docks.push_back(button(Icon::outline, Do::outline_panel, open == 3, "Outline Panel", "Ctrl+Shift+B"));
    docks.push_back(button(Icon::bug, Do::debug_panel, open == 4, "Debugger", "F4"));
    docks.push_back(button(Icon::search, Do::search, false, "Find in Project", "Ctrl+Shift+F"));
    docks.push_back(button(Icon::terminal, Do::terminal, false, "Terminal", "Ctrl+`"));
    return (h_list(std::move(docks), 1) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
