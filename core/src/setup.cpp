// eemacs::core — the first-run question.

#include <eemacs/core/setup.hpp>

namespace eemacs::core {

SetupQuestion setup_question(bool cmd_keys) {
    return {
        .title = "How do you want to use eemacs?",
        .subtitle = "Same editor, same power \u2014 this only changes how it talks to you.",
        .hint = "You can switch any time in Settings.",
        .options = {
            {"I'm new to Emacs", "Plain names, familiar shortcuts and a start page. No Lisp in sight.",
             {"Commands like \u201CSplit Right\u201D and \u201CSave\u201D",
              cmd_keys ? "\u2318S, \u2318O, \u2318Z \u2014 the shortcuts you know"
                       : "Shortcuts shown the way your keyboard writes them",
              "Settings with switches, not code"}},
            {"I know Emacs", "Lisp command names, C-x notation, *scratch* and your init.el.",
             {"M-x with every symbol, which-key, magit", "Every Emacs key, exactly as you expect",
              "The modern look, none of the hand-holding"}},
        },
    };
}

std::string setup_message(int option, std::string_view palette_keys) {
    if (option == 1) return "Emacs setup \u2014 M-x, C-x and init.el are all yours";
    return "You're set. " + std::string(palette_keys) + " finds any command.";
}

} // namespace eemacs::core
