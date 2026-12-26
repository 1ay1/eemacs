// eemacs::elisp — eemacs run as `emacs --batch`.
//
// Packages start the Emacs they run in to work in the background: async.el
// (`emacs -Q --batch -l async -f async-batch-invoke'), flycheck's Emacs Lisp
// checker, package.el's own compile steps, a package's Makefile. They find the
// program by `invocation-name' in `invocation-directory' and give it GNU's
// command line. So eemacs answers to it: with --batch (or --script) it is a
// headless Emacs, no window, no eemacs Lisp, no config: emacs.c takes its own
// options off and startup.el's `normal-top-level' does the rest (-l, --eval,
// -f, -L, files), exactly as elispp's own command does.

#include <eemacs/elisp/engine.hpp>

#include <unistd.h>

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include <elispp/elispp.hpp>

namespace eemacs::elisp {

std::optional<int> run_gnu_batch(int argc, char** argv) {
    bool batch = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--") break;
        if (a == "-batch" || a == "--batch" || a == "-script" || a == "--script" || a.starts_with("--script=")) batch = true;
    }
    if (!batch) return std::nullopt;
    g_headless = true;
    std::vector<std::string> args{"emacs"};
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--") { for (; i < argc; ++i) args.emplace_back(argv[i]); break; }
        if (a == "-batch" || a == "--batch") continue;
        if (a == "-script" || a == "--script" || a.starts_with("--script=")) {   // emacs.c: -batch plus "-scriptload FILE"
            args.emplace_back("-scriptload");
            args.push_back(a.starts_with("--script=") ? a.substr(9) : (i + 1 < argc ? std::string(argv[++i]) : std::string()));
            continue;
        }
        if (a == "--version" || a == "-version") { std::printf("GNU Emacs 31.1\n"); return 0; }
        if (a == "-nl" || a == "--no-loadup" || a == "-no-build-details" || a == "--no-build-details" || a == "-nsl" ||
            a == "--no-site-lisp" || a == "-no-comp-spawn" || a == "--no-comp-spawn" || a == "-nw" ||
            a == "--no-window-system" || a == "--no-windows")
            continue;
        if (a == "-chdir" || a == "--chdir") {
            if (i + 1 < argc && ::chdir(argv[++i]) != 0) { std::fprintf(stderr, "emacs: Can't chdir to %s\n", argv[i]); return 1; }
            continue;
        }
        if (a.starts_with("--chdir=")) { if (::chdir(a.c_str() + 8) != 0) return 1; continue; }
        args.push_back(a);
    }
    elispp::Options opt;
    opt.noninteractive = true;
    opt.run_startup = true;
    elispp::Runtime rt(opt);
    return rt.run([&] {
        rt.bootstrap();
        std::string list = "(list";
        for (const auto& s : args) {
            list += " \"";
            for (const char ch : s) {
                if (ch == '"' || ch == '\\') list.push_back('\\');
                list.push_back(ch);
            }
            list += "\"";
        }
        list += ")";
        rt.eval("(setq command-line-args " + list + " command-line-args-left nil)");
        rt.eval("(setq noninteractive t)");
        rt.call("normal-top-level", {});
        rt.call("kill-emacs", {});   // (in batch it returns once the arguments are done: Emacs leaves through kill-emacs-hook)
        return 0;
    });
}

} // namespace eemacs::elisp
