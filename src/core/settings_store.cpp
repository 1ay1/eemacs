// eemacs::core — settings ⇄ custom.el ⇄ init.el.

#include <eemacs/core/settings_store.hpp>

namespace eemacs::core {

namespace {

/// A Lisp value back to the setting's int; themes look the name up.
[[nodiscard]] std::optional<int> value_of(const SettingsAccess& a, Setting s, std::string_view lisp) {
    if (s != Setting::theme) return setting_parse(s, lisp);
    const std::string name = lisp_unquote(lisp);
    for (std::size_t i = 0; i < a.theme_names.size(); ++i)
        if (a.theme_names[i] == name) return static_cast<int>(i);
    return std::nullopt;
}

[[nodiscard]] std::string lisp_of(const SettingsAccess& a, Setting s, int v) {
    const auto k = static_cast<std::size_t>(v);
    return setting_value(s, v, s == Setting::theme && k < a.theme_names.size() ? a.theme_names[k] : std::string());
}

/// Profile first (it reshapes the layout), then the rest in page order.
template <class F> void in_apply_order(const SettingsAccess& a, F&& f) {
    for (const Setting s : a.offered) if (s == Setting::emacs_mode) f(s);
    for (const Setting s : a.offered) if (s != Setting::emacs_mode) f(s);
}

} // namespace

Config snapshot_settings(const SettingsAccess& a, const Locks& locks) {
    Config c;
    for (const Setting s : a.offered)
        if (!locks.contains(s)) c.set(setting_symbol(s, a.frontend), lisp_of(a, s, a.get(s)));
    return c;
}

bool restore_settings(const SettingsAccess& a, const Config& c) {
    if (!c.get(setting_symbol(Setting::emacs_mode, a.frontend))) return false;   // never saved
    in_apply_order(a, [&](Setting s) {
        if (const auto lisp = c.get(setting_symbol(s, a.frontend)))
            if (const auto v = value_of(a, s, *lisp)) a.set(s, *v);
    });
    return true;
}

Locks apply_init(const SettingsAccess& a, const InitScan& scan) {
    Locks locks;
    in_apply_order(a, [&](Setting s) {
        const auto ov = init_override(scan, s, a.frontend);
        if (!ov) return;
        if (const auto v = value_of(a, s, ov->lisp)) {
            a.set(s, *v);
            locks.emplace(s, *ov);
        }
    });
    return locks;
}

Config merged_for_save(const Config& loaded, const SettingsAccess& a, const Locks& locks) {
    Config c = loaded;
    c.merge(snapshot_settings(a, locks));
    return c;
}

std::string lock_note(const InitSetting& s) {
    return s.line > 0 ? "Set in init.el, line " + std::to_string(s.line) : std::string("Set in init.el");
}

} // namespace eemacs::core
