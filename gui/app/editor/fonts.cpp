// eemacs::app — fonts.

#include "editor/program.hpp"

namespace eemacs::app {

std::shared_ptr<mayag::typo::FontStack> fonts() {
    namespace sys = mayag::typo::system;
    auto stack = sys::default_stack();
    static constexpr std::string_view kMono[] = {
        "JetBrains Mono", "JetBrainsMono Nerd Font", "Iosevka", "Cascadia Code", "Fira Code",
        "SF Mono", "Menlo", "DejaVu Sans Mono", "Noto Sans Mono",
    };
    (void)sys::attach_family(*stack, mayag::FontFamily::mono, kMono);
    return stack;
}

} // namespace eemacs::app
