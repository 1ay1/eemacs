// eemacs::core — what a terminal's tab is called (program_title.hpp).

#include <eemacs/core/program_title.hpp>

#include <algorithm>
#include <cstddef>

namespace eemacs::core {

ProgramTitle program_title(std::string_view title) {
    ProgramTitle out;
    // the marks in front: anything that isn't the start of a word, a path or a
    // bracket. Three-byte UTF-8 from U+2000 to U+2BFF is punctuation, arrows,
    // dingbats and Braille; U+E000.. are icon fonts' own; four bytes, emoji.
    while (!title.empty()) {
        const auto b = [&](std::size_t i) { return i < title.size() ? static_cast<unsigned char>(title[i]) : 0u; };
        std::size_t n = 0;
        if (b(0) <= ' ' || title[0] == '*' || title[0] == '-' || title[0] == '|' || title[0] == ':') n = 1;
        else if (b(0) == 0xE2 && b(1) < 0xB0) {
            out.busy = out.busy || (b(1) >= 0xA0 && b(1) <= 0xA3);   // U+2800..U+28FF
            n = 3;
        } else if (b(0) == 0xEE || (b(0) == 0xEF && b(1) <= 0xA3) || (b(0) == 0xEF && b(1) == 0xB8)) n = 3;   // (and variation selectors)
        else if (b(0) == 0xF0) n = 4;
        if (n == 0) break;
        title.remove_prefix(std::min(n, title.size()));
    }
    while (!title.empty() && static_cast<unsigned char>(title.back()) <= ' ') title.remove_suffix(1);
    out.text = title;
    return out;
}

std::string program_name(std::span<const std::string> argv) {
    const auto base = [](std::string_view p) {
        p = p.substr(0, p.find(' '));   // (a program that renamed itself: "claude --resume" in one piece)
        if (const auto slash = p.rfind('/'); slash != std::string_view::npos) p.remove_prefix(slash + 1);
        if (p.starts_with('-')) p.remove_prefix(1);   // a login shell
        return p;
    };
    if (argv.empty()) return {};
    std::string_view name = base(argv[0]);
    const bool runs_another = name == "node" || name == "bun" || name == "deno" || name == "ruby" || name == "perl" || name.starts_with("python");
    if (runs_another)
        for (const auto& a : argv.subspan(1)) {
            if (a == "-c" || a == "-e") break;   // (what follows is a program, not the name of one)
            if (a.starts_with('-') || a.empty()) continue;
            std::string_view script = base(a);
            for (const std::string_view ext : {".js", ".mjs", ".cjs", ".ts", ".py", ".rb", ".pl"})
                if (script.ends_with(ext)) { script.remove_suffix(ext.size()); break; }
            if (!script.empty()) name = script;
            break;
        }
    return std::string(name);
}

} // namespace eemacs::core
