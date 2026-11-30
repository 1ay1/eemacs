// eemacs::core — the settings file.

#include <eemacs/core/config.hpp>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace eemacs::core {

namespace {

[[nodiscard]] std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

} // namespace

std::optional<std::string> Config::get(std::string_view key) const {
    if (const auto it = values.find(key); it != values.end()) return it->second;
    return std::nullopt;
}

std::optional<int> Config::get_int(std::string_view key) const {
    const auto v = get(key);
    if (!v || v->empty()) return std::nullopt;
    char* end = nullptr;
    const long n = std::strtol(v->c_str(), &end, 10);
    if (end == nullptr || *end != '\0') return std::nullopt;
    return static_cast<int>(n);
}

void Config::set(std::string_view key, std::string value) { values.insert_or_assign(std::string(key), std::move(value)); }

void Config::merge(const Config& over) {
    for (const auto& [k, v] : over.values) values.insert_or_assign(k, v);
}

Config parse_config(std::string_view text) {
    Config c;
    while (!text.empty()) {
        const auto nl = text.find('\n');
        std::string_view line = trim(text.substr(0, nl));
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (line.empty() || line.front() == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        const auto key = trim(line.substr(0, eq));
        if (key.empty()) continue;
        c.set(key, std::string(trim(line.substr(eq + 1))));
    }
    return c;
}

std::string format_config(const Config& c) {
    std::string out = "# eemacs settings \u2014 written by the Settings page; safe to edit.\n";
    for (const auto& [k, v] : c.values) out += k + " = " + v + "\n";
    return out;
}

std::filesystem::path default_config_path() {
    if (const char* p = std::getenv("EEMACS_CONFIG"); p && *p) return p;
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) return std::filesystem::path(x) / "eemacs" / "settings.conf";
    if (const char* h = std::getenv("HOME"); h && *h) return std::filesystem::path(h) / ".config" / "eemacs" / "settings.conf";
    return {};
}

Config load_config(const std::filesystem::path& p) {
    std::ifstream in(p);
    if (!in) return {};
    std::stringstream ss;
    ss << in.rdbuf();
    return parse_config(ss.str());
}

bool save_config(const std::filesystem::path& p, const Config& c) {
    if (p.empty()) return false;
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    auto tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return false;
        out << format_config(c);
        if (!out) return false;
    }
    std::filesystem::rename(tmp, p, ec);
    return !ec;
}

} // namespace eemacs::core
