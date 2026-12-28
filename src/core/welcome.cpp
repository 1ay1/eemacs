#include <eemacs/core/welcome.hpp>

namespace eemacs::core {

Welcome welcome(const Naming& n, bool terminal) {
    const bool easy = n.beginner();
    Welcome w;
    if (easy)
        w.tagline = terminal ? "A fast, friendly editor with the power of Emacs underneath. "
                               "Everything is a click or a search away \u2014 no Lisp required."
                             : "A fast, beautiful editor with the power of Emacs underneath. "
                               "Everything is a click or a search away \u2014 no Lisp required.";
    else
        w.tagline = terminal ? "Emacs in your terminal, with a modern face. Every key, every command, every buffer."
                             : "Emacs, drawn on the GPU. Every key, every command, every buffer \u2014 with a modern face.";
    for (const Command c : {Command::execute_command, Command::find_file, Command::quick_open,
                            Command::open_folder, Command::settings, Command::connect_server}) {
        const CommandInfo& ci = info(c);
        std::string title(easy ? ci.title : ci.name);
        if (easy && title.ends_with("\u2026")) title.resize(title.size() - 3);
        w.rows.push_back({c, std::move(title), std::string(easy ? ci.summary : ci.doc), keys_for(n, c)});
    }
    w.footer = easy ? "Coming from Emacs?" : "Prefer plain names and familiar shortcuts?";
    w.footer_link = easy ? "Turn on Emacs Mode" : "Turn off Emacs Mode";
    return w;
}

} // namespace eemacs::core
