// eemacs-gui — the window frontend, on the GPU.
//
//   eemacs-gui [FOLDER | FILE...]  edit a project: Emacs (elispp) is the backend
//   eemacs-gui --demo              the widget test bench (sample buffers)
//
// With Emacs Lisp linked and an Emacs install found, every buffer, window and
// key is Lisp's (VISION.md): C-x C-f opens real files, C-x C-s writes them,
// and init.el's bindings are the editor's. Without it, the test bench runs.

#include "demo/program.hpp"

#include <filesystem>
#include <string>
#include <vector>

#if EEMACS_HAVE_ELISP
#include <eemacs/elisp/elisp.hpp>
#include <eemacs/elisp/engine.hpp>
#endif

namespace {

/// A path as a Lisp string literal.
[[nodiscard]] std::string lisp_path(const std::string& path) {
    std::string s = "\"";
    for (const char c : path) {
        if (c == '"' || c == '\\') s += '\\';
        s += c;
    }
    return s + "\"";
}

/// "(find-file \"/abs/path\")".
[[nodiscard]] std::string find_file_form(const std::string& path) {
    return "(find-file " + lisp_path(std::filesystem::absolute(path).string()) + ")";
}

} // namespace

int main(int argc, char** argv) {
    // A first launch asks "new to Emacs / know Emacs"; the answer and every
    // setting are kept in ~/.config/eemacs/custom.el (Customize's format),
    // and ~/.config/eemacs/init.el — your own Lisp — loads after it and wins.
    // `--emacs` / `--beginner` pick a setup for this launch; `--no-config`
    // reads and writes nothing.
    demo::g_first_run = true;
    demo::g_config_path = eemacs::core::config_dir().string();
    bool bench = false;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--emacs" || a == "--beginner") demo::g_first_run = false;
        if (a == "--emacs") demo::g_start_emacs = true;
        if (a == "--beginner") demo::g_start_beginner = true;
        if (a == "--no-config") demo::g_config_path.clear();
        if (a == "--demo") bench = true;
        if (!a.starts_with("--")) files.emplace_back(a);
    }
#if EEMACS_HAVE_ELISP
    eemacs::elisp::install();   // init.el runs in the engine, before the frame
    if (!bench) {
        auto& engine = eemacs::elisp::engine();
        if (engine.ok()) {
            // ⌘S, ⌘P, ⌘Z… as Lisp bindings (s- keys), like GNU Emacs on a Mac
            (void)engine.eval(eemacs::core::cmd_keys_lisp());
            // the project: a folder given on the command line, else the
            // repository the first file is in, else where we were started
            std::filesystem::path where = std::filesystem::current_path();
            std::vector<std::string> to_open;
            for (const auto& f : files) {
                std::error_code ec;
                if (std::filesystem::is_directory(f, ec)) where = f;
                else to_open.push_back(f);
            }
            if (!to_open.empty() && files.size() == to_open.size()) where = to_open.front();
            const auto root = eemacs::core::Project::root_of(where);
            demo::g_project = std::make_shared<const eemacs::core::Project>(eemacs::core::Project::scan(root));
            (void)engine.eval("(setq default-directory " + lisp_path(root.string() + "/") + ")");
            for (const auto& f : to_open) (void)engine.eval(find_file_form(f));
            engine.wait_idle();
            demo::g_engine = &engine.link();
        }
    }
#else
    (void)bench;
#endif
    mayag::AppConfig cfg;
    cfg.title = "eemacs";
    cfg.size  = {1440, 900};
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    cfg.fonts = demo::fonts();
    return mayag::run<demo::App>(std::move(cfg));
}
