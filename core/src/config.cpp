// eemacs::core — custom.el and the init.el scan.

#include <eemacs/core/config.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

#include "sexp.hpp"

namespace eemacs::core {

namespace {

[[nodiscard]] std::string read_file(const std::filesystem::path& p) {
    std::ifstream in(p);
    if (!in) return {};
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

/// '(SYMBOL VALUE …) entries of one custom-set-variables form.
void read_custom_form(const sexp::Reader& r, const sexp::Datum& form, auto&& emit) {
    for (std::size_t k = 1; k < form.kids.size(); ++k) {
        const sexp::Datum* entry = form.kids[k].quoted();
        if (!entry || entry->kind != sexp::Datum::Kind::list || entry->kids.size() < 2) continue;
        const auto& sym = entry->kids[0];
        if (sym.kind != sexp::Datum::Kind::atom) continue;
        emit(sym.text, r.source(entry->kids[1]), form.line);
    }
}

/// The settings.conf this replaced: `key = value`, ints and theme names.
[[nodiscard]] Config migrate_settings_conf(std::string_view text) {
    static constexpr std::array<std::pair<std::string_view, Setting>, 11> kOld{{
        {"line_numbers", Setting::line_numbers},        {"highlight_current_line", Setting::hl_line},
        {"indent_guides", Setting::indent_guides},      {"line_length_guide", Setting::fill_column},
        {"show_trailing_spaces", Setting::trailing_ws}, {"inline_problems", Setting::sideline},
        {"overview_scroll_bar", Setting::scroll_bar},   {"file_tabs", Setting::file_tabs},
        {"breadcrumbs", Setting::breadcrumbs},          {"project_panel", Setting::project_panel},
        {"emacs_mode", Setting::emacs_mode},
    }};
    Config c;
    while (!text.empty()) {
        const auto nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        const auto eq = line.find('=');
        if (line.empty() || line.front() == '#' || eq == std::string_view::npos) continue;
        auto trim = [](std::string_view s) {
            while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
            return s;
        };
        const auto key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
        if (key == "gui.theme") c.set(setting_symbol(Setting::theme, Frontend::gui), "'" + std::string(val));
        else if (key == "tui.theme") c.set(setting_symbol(Setting::theme, Frontend::tui), "'" + std::string(val));
        else
            for (const auto& [old, s] : kOld)
                if (key == old) c.set(setting_symbol(s, Frontend::gui), setting_value(s, std::atoi(std::string(val).c_str())));
    }
    return c;
}

} // namespace

std::optional<std::string> Config::get(std::string_view symbol) const {
    if (const auto it = values.find(symbol); it != values.end()) return it->second;
    return std::nullopt;
}

void Config::set(std::string_view symbol, std::string v) { values.insert_or_assign(std::string(symbol), std::move(v)); }

void Config::erase(std::string_view symbol) {
    if (const auto it = values.find(symbol); it != values.end()) values.erase(it);
}

void Config::merge(const Config& over) {
    for (const auto& [k, v] : over.values) values.insert_or_assign(k, v);
}

Config parse_custom(std::string_view text) {
    Config c;
    sexp::Reader r(text);
    for (const auto& form : r.read_all())
        if (form.head() == "custom-set-variables")
            read_custom_form(r, form, [&](std::string_view sym, std::string_view val, int) { c.set(sym, std::string(val)); });
    return c;
}

std::string format_custom(const Config& c) {
    std::string out =
        ";;; custom.el --- written by the eemacs Settings page  -*- lexical-binding: t -*-\n"
        ";; Change these from Settings, or here. Your own Lisp belongs in init.el,\n"
        ";; which loads after this file \u2014 anything it sets wins.\n\n"
        "(custom-set-variables";
    for (const auto& [k, v] : c.values) out += "\n '(" + k + " " + v + ")";
    out += ")\n";
    return out;
}

std::filesystem::path emacs_init_file() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const char* h = std::getenv("HOME");
    std::vector<fs::path> cands;
    if (h && *h) {
        const fs::path home = h;
        cands = {home / ".emacs", home / ".emacs.el", home / ".emacs.d" / "init.el"};
    }
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) cands.push_back(fs::path(x) / "emacs" / "init.el");
    else if (h && *h) cands.push_back(fs::path(h) / ".config" / "emacs" / "init.el");
    for (const auto& c : cands)
        if (fs::is_regular_file(c, ec)) return c;
    return {};
}

std::filesystem::path config_dir() {
    if (const char* p = std::getenv("EEMACS_CONFIG_DIR"); p && *p) return p;
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) return std::filesystem::path(x) / "eemacs";
    if (const char* h = std::getenv("HOME"); h && *h) return std::filesystem::path(h) / ".config" / "eemacs";
    return {};
}

Config load_custom(const std::filesystem::path& dir) {
    if (dir.empty()) return {};
    std::error_code ec;
    if (std::filesystem::exists(dir / "custom.el", ec)) return parse_custom(read_file(dir / "custom.el"));
    if (std::filesystem::exists(dir / "settings.conf", ec)) return migrate_settings_conf(read_file(dir / "settings.conf"));
    return {};
}

bool save_custom(const std::filesystem::path& dir, const Config& c) {
    if (dir.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto p = dir / "custom.el";
    auto tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return false;
        out << format_custom(c);
        if (!out) return false;
    }
    std::filesystem::rename(tmp, p, ec);
    return !ec;
}

InitScan scan_init(std::string_view text) {
    InitScan out;
    sexp::Reader r(text);
    const auto record = [&](std::string_view sym, std::string_view val, int line) {
        out.insert_or_assign(std::string(sym), InitSetting{std::string(val), line});
    };
    const auto walk = [&](const auto& self, const sexp::Datum& d) -> void {
        if (d.kind != sexp::Datum::Kind::list) return;
        const auto h = d.head();
        if (h == "setq" || h == "setopt" || h == "setq-default" || h == "setq-local") {
            for (std::size_t k = 1; k + 1 < d.kids.size(); k += 2)
                if (d.kids[k].kind == sexp::Datum::Kind::atom) record(d.kids[k].text, r.source(d.kids[k + 1]), d.line);
        } else if ((h == "customize-set-variable" || h == "set-default" || h == "set") && d.kids.size() >= 3) {
            if (const auto* q = d.kids[1].quoted(); q && q->kind == sexp::Datum::Kind::atom)
                record(q->text, r.source(d.kids[2]), d.line);
        } else if (h == "load-theme" && d.kids.size() >= 2) {
            record("load-theme", r.source(d.kids[1]), d.line);
        } else if (h == "custom-set-variables") {
            read_custom_form(r, d, record);
        } else if (!h.empty() && d.kids.size() == 2) {
            // (global-hl-line-mode 1), or a use-package :custom entry (sym value)
            record(h, r.source(d.kids[1]), d.line);
        } else if (!h.empty() && d.kids.size() == 1 && h.ends_with("-mode")) {
            record(h, "t", d.line);   // (tab-line-mode): enabling, no argument
        }
        for (const auto& k : d.kids) self(self, k);
    };
    for (const auto& d : r.read_all()) walk(walk, d);
    return out;
}

std::optional<InitSetting> init_override(const InitScan& scan, Setting s, Frontend f) {
    const auto look = [&](std::string_view sym) -> std::optional<InitSetting> {
        if (sym.empty()) return std::nullopt;
        if (const auto it = scan.find(sym); it != scan.end()) return it->second;
        return std::nullopt;
    };
    if (auto v = look(setting_symbol(s, f))) return v;
    for (const auto a : info(s).aliases)
        if (auto v = look(a)) return v;
    return std::nullopt;
}

std::vector<std::string> init_symbols() {
    std::vector<std::string> out;
    const auto add = [&](std::string_view s) {
        if (s.empty() || s == "load-theme") return;
        if (std::ranges::find(out, s) == out.end()) out.emplace_back(s);
    };
    for (const auto& i : settings()) {
        if (i.id == Setting::theme) {
            add(setting_symbol(i.id, Frontend::gui));
            add(setting_symbol(i.id, Frontend::tui));
        }
        add(i.symbol);
        for (const auto a : i.aliases) add(a);
    }
    return out;
}

namespace {
constinit InitRunner g_runner = nullptr;
}

void set_init_runner(InitRunner r) noexcept { g_runner = r; }

InitResult read_init(const std::filesystem::path& dir) {
    if (dir.empty()) return {};
    return read_init_file(dir / "init.el");
}

InitResult read_init_file(const std::filesystem::path& file) {
    std::error_code ec;
    if (file.empty() || !std::filesystem::exists(file, ec)) return {};
    if (g_runner)
        if (auto r = g_runner(file)) return std::move(*r);
    return {.sets = scan_init(read_file(file))};
}

std::string init_error_message(const InitError& e, bool beginner) {
    const std::string at = e.line > 0 ? std::to_string(e.line) : std::string("?");
    if (beginner) return "Your init.el stopped at line " + at + ": " + e.message;
    return "init.el, line " + at + ": " + e.message;
}

} // namespace eemacs::core
