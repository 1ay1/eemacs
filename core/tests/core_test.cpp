// eemacs-core-tests — the frontend-independent layer: names, keys, search.

#include <cstdio>
#include <filesystem>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/fuzzy.hpp>
#include <eemacs/core/project.hpp>
#include <eemacs/core/settings.hpp>

namespace {

int g_failed = 0, g_passed = 0;

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (cond) ++g_passed;                                                               \
        else { ++g_failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

using namespace eemacs::core;

void test_table() {
    std::printf("table: every command named both ways, unique names\n");
    for (const auto& c : commands()) {
        CHECK(!c.name.empty() && !c.title.empty() && !c.summary.empty());
        CHECK(&info(c.id) == &c);
        CHECK(command_named(c.name) == c.id);
        CHECK(command_named(c.title) == c.id);
    }
    for (const auto& b : c_x_map())
        if (b.command) CHECK(info(*b.command).name == b.description);
}

void test_keys() {
    std::printf("keys: Emacs notation in Mac / PC styles\n");
    CHECK(pretty_keys("C-x C-f", KeyStyle::mac) == "\u2303X \u2303F");
    CHECK(pretty_keys("C-x C-f", KeyStyle::pc) == "Ctrl+X, Ctrl+F");
    CHECK(pretty_keys("C-x o", KeyStyle::pc) == "Ctrl+X, o");   // bare letters stay lowercase
    CHECK(pretty_keys("M-x", KeyStyle::pc) == "Alt+X");
    CHECK(pretty_keys("M-w", KeyStyle::emacs) == "M-w");
    const Naming mac_gui = naming(Profile::beginner, true, true);
    const Naming tui = naming(Profile::beginner, false, false);
    const Naming emacs = naming(Profile::emacs, true, true);
    CHECK(keys_for(mac_gui, Command::save_buffer) == "\u2318S");
    CHECK(keys_for(tui, Command::save_buffer) == "Ctrl+X, Ctrl+S");
    CHECK(keys_for(emacs, Command::save_buffer) == "C-x C-s");
    CHECK(accelerator(mac_gui, 's', false) == Command::save_buffer);
    CHECK(accelerator(mac_gui, 'p', true) == Command::execute_command);
    CHECK(accelerator(mac_gui, 'p', false) == Command::quick_open);
    CHECK(!accelerator(tui, 's', false));
    CHECK(!accelerator(emacs, 's', false));
}

void test_search() {
    std::printf("search: beginners find by title, symbol or summary\n");
    const Naming easy = naming(Profile::beginner, false, false);
    auto r = search_commands(easy, "split-window-right");
    CHECK(r.size() == 1 && r[0].text == "Split Right" && r[0].group == std::string("PANES"));
    r = search_commands(easy, "side by side");
    CHECK(!r.empty() && r[0].id == Command::split_right);
    r = search_commands(naming(Profile::emacs, false, false), "split-window-right");
    CHECK(r.size() == 1 && r[0].text == "split-window-right" && !r[0].group);
    CHECK(orderless("split-window-right", "win rig").has_value());
    CHECK(!orderless("save-buffer", "split").has_value());
}

void test_fuzzy() {
    std::printf("fuzzy: in-order letters, word starts and runs score higher\n");
    const auto m = fuzzy("text_area.cpp", "tac");
    CHECK(m && m->matches == std::vector<int>({0, 5, 10}));
    CHECK(!fuzzy("text_area.cpp", "zz"));
    CHECK(fuzzy("text_area.cpp", "") && fuzzy("text_area.cpp", "")->matches.empty());
    CHECK(fuzzy("TextArea", "ta")->matches == std::vector<int>({0, 4}));   // camelCase humps
    // "ta" means text_area more than it means tab_bar (two word starts beat one)
    CHECK(fuzzy("text_area.cpp", "ta")->score > fuzzy("tab_bar.cpp", "ta")->score);
    // a run beats scattered letters
    CHECK(fuzzy("frame.cpp", "fram")->score > fuzzy("fxrxaxm.cpp", "fram")->score);

    // Quick Open over the sample project: "tac" is exactly text_area.cpp
    const auto r = search_files(sample_project(), "tac");
    CHECK(r.size() == 1 && r[0].file.name == "text_area.cpp" && r[0].file.dir == "gui/src/text_area");
    CHECK(search_files(sample_project(), "zzzq").empty());
    CHECK(search_files(sample_project(), "").size() == files_of(sample_project()).size());
}

} // namespace

int main() {
    test_table();
    test_keys();
    test_search();
    test_fuzzy();
    {
        std::printf("settings: both names, messages\n");
        for (const auto& s : settings()) CHECK(!s.title.empty() && !s.summary.empty() && !s.group.empty());
        CHECK(lisp_for(Setting::hl_line, 1) == "(global-hl-line-mode 1)");
        CHECK(lisp_for(Setting::theme, 0, "nord") == "(load-theme 'nord t)");
        CHECK(setting_message(Setting::line_numbers, 1, true) == "Line numbers: Absolute");
        CHECK(setting_message(Setting::hl_line, 0, false) == "(global-hl-line-mode -1)");
        CHECK(setting_message(Setting::theme, 2, true).empty());
    }
    {
        std::printf("config: parse, format, save, load, merge\n");
        auto c = parse_config("# hi\n emacs_mode = 1 \nline_numbers=2\nbad line\n= nokey\ngui.theme = nord\n");
        CHECK(c.get_int("emacs_mode") == 1 && c.get_int("line_numbers") == 2 && c.get("gui.theme") == "nord");
        CHECK(c.values.size() == 3 && !c.get("missing") && !c.get_int("gui.theme"));
        CHECK(parse_config(format_config(c)) == c);
        const auto dir = std::filesystem::temp_directory_path() / "eemacs-core-test";
        std::filesystem::remove_all(dir);
        const auto p = dir / "sub" / "settings.conf";
        CHECK(load_config(p).values.empty());   // missing → empty
        CHECK(save_config(p, c) && load_config(p) == c);
        Config over;
        over.set("line_numbers", "0");
        over.set("tui.theme", "dracula");
        c.merge(over);
        CHECK(c.get_int("line_numbers") == 0 && c.get("gui.theme") == "nord" && c.get("tui.theme") == "dracula");
        std::filesystem::remove_all(dir);
        for (const auto& s : settings()) CHECK(!setting_key(s.id).empty());
    }
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
