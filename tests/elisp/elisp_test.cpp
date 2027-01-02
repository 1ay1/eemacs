// eemacs-elisp-tests — elispp as the backend: init.el, and the engine
// (keys in, snapshots out, buffers mirrored by change events).
//
// Skipped (passes, saying so) when no Emacs Lisp tree is installed: elispp
// needs Emacs's own lisp/ (subr.el, use-package, nadvice).

#include <eemacs/core/mouse.hpp>
#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/elisp/elisp.hpp>
#include <eemacs/elisp/engine.hpp>

#include "mirror.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>
#include <fstream>
#include <random>
#include <sstream>

#include <unistd.h>

namespace {

int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            ++failures;                                                          \
            std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);        \
        }                                                                        \
    } while (0)

std::filesystem::path write_init(const char* name, const char* text) {
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "init.el") << text;
    return dir;
}

/// Is it so? Both, when it isn't.
[[nodiscard]] bool says(const std::string& got, const std::string& want) {
    if (got != want) std::printf("  got:    %s\n  wanted: %s\n", got.c_str(), want.c_str());
    return got == want;
}

#include "engine_tests.inc"

} // namespace

int main() {
    struct StopLisp { ~StopLisp() { eemacs::elisp::shutdown_engine(); } } stop_lisp;
    using namespace eemacs::core;
    eemacs::elisp::install();
    {
        std::printf("init.el runs: settings made in functions and use-package are found, with their line\n");
        const auto dir = write_init("eemacs-elisp-test-1",
            ";;; init.el  -*- lexical-binding: t -*-\n"          // 1
            "(setq display-line-numbers-type 'relative)\n"       // 2
            "(defun my-ui ()\n"                                   // 3
            "  (global-hl-line-mode -1)\n"                        // 4
            "  (setq-default show-trailing-whitespace t))\n"      // 5
            "(use-package emacs\n"                                // 6
            "  :config (global-display-fill-column-indicator-mode -1))\n"   // 7
            "(my-ui)\n"                                           // 8
            "(when nil (setq-default indent-guides t))\n"         // 9
            "(load-theme 'nord t)\n"                              // 10
            "(message \"hello from init\")\n");                   // 11
        const auto r = read_init(dir);
        if (!r.evaluated) {
            std::printf("  skipped: no Emacs Lisp tree for elispp\n");
            std::filesystem::remove_all(dir);
            test_line_index();
            test_append_utf8();
            return failures ? 1 : 0;
        }
        const auto at = [&](Setting s) { return init_override(r.sets, s, Frontend::gui); };
        auto v = at(Setting::line_numbers);
        CHECK(v && v->lisp == "'relative" && v->line == 2);
        v = at(Setting::hl_line);   // set inside my-ui: the line of the call
        CHECK(v && setting_parse(Setting::hl_line, v->lisp) == 0 && v->line == 8);
        v = at(Setting::trailing_ws);
        CHECK(v && v->lisp == "t" && v->line == 8);
        v = at(Setting::fill_column);   // the line-length guide, from use-package's :config
        CHECK(v && setting_parse(Setting::fill_column, v->lisp) == 0 && v->line == 6);
        v = at(Setting::theme);
        CHECK(v && lisp_unquote(v->lisp) == "nord" && v->line == 10);
        CHECK(!at(Setting::indent_guides));   // never ran
        CHECK(!r.error);
        if (r.error) std::printf("  init.el error: %s\n", init_error_message(*r.error, false).c_str());
        CHECK(!r.messages.empty() && r.messages.back() == "hello from init");
        std::filesystem::remove_all(dir);
    }
    {
        std::printf("init.el stops at its first error; what ran before it stands\n");
        const auto dir = write_init("eemacs-elisp-test-2",
            "(setq show-trailing-whitespace nil)\n"
            "(with-current-buffer (get-buffer-create \"x\") (insert \"junk\"))\n"
            "(no-such-function 1)\n"
            "(global-hl-line-mode -1)\n");
        const auto r = read_init(dir);
        CHECK(r.evaluated && r.error && r.error->line == 3);
        CHECK(r.error && r.error->message.find("no-such-function") != std::string::npos);
        CHECK(r.sets.contains("show-trailing-whitespace") && !r.sets.contains("global-hl-line-mode"));
        std::filesystem::remove_all(dir);
    }
    {
        std::printf("startup never stalls: a question errors, packages aren't fetched, bad syntax is an error\n");
        auto dir = write_init("eemacs-elisp-test-3",
            "(package-install 'magit)\n"
            "(setq show-trailing-whitespace nil)\n"
            "(if (y-or-n-p \"Sure? \") 1 2)\n");
        auto r = read_init(dir);
        CHECK(r.error && r.error->line == 3);
        CHECK(r.sets.contains("show-trailing-whitespace"));
        std::filesystem::remove_all(dir);

        dir = write_init("eemacs-elisp-test-4", "(setq show-trailing-whitespace nil)\n\n(setq broken (+ 1\n");
        r = read_init(dir);
        CHECK(r.error && r.error->line == 3 && r.sets.contains("show-trailing-whitespace"));
        std::filesystem::remove_all(dir);
    }
    test_line_index();
    test_append_utf8();
    test_engine();
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
