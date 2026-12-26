// eemacs::app — fonts. Declared in program.hpp, which costs a minute to
// compile and this needs nothing of.

#include "fonts.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <mayag/font/system.hpp>

#include <eemacs/core/settings.hpp>

namespace eemacs::app {

[[nodiscard]] std::shared_ptr<mayag::typo::FontStack> fonts();

namespace {

std::shared_ptr<mayag::typo::FontStack> g_stack;
int g_code_font = 0;

constexpr std::string_view kMono[] = {
    "JetBrains Mono", "JetBrainsMono Nerd Font", "Iosevka", "Cascadia Code", "Fira Code",
    "SF Mono", "Menlo", "DejaVu Sans Mono", "Noto Sans Mono",
};

/// The families the Code font setting names (its options after "Automatic").
[[nodiscard]] const std::vector<std::string_view>& choices() {
    return eemacs::core::info(eemacs::core::Setting::code_font).options;
}
[[nodiscard]] const std::vector<std::string_view>& ui_choices() {
    return eemacs::core::info(eemacs::core::Setting::ui_font).options;
}
int g_ui_font = 0;

/// The options of `names` (after the first, "Automatic") whose family is installed.
[[nodiscard]] std::vector<int> installed(const std::vector<std::string_view>& names) {
    std::vector<int> out{0};
    const auto& db = mayag::typo::system::Database::instance();
    for (std::size_t i = 1; i < names.size(); ++i)
        if (!db.family(names[i]).empty()) out.push_back(static_cast<int>(i));
    return out;
}

} // namespace

std::shared_ptr<mayag::typo::FontStack> fonts() {
    namespace sys = mayag::typo::system;
    auto stack = sys::default_stack();
    (void)sys::attach_family(*stack, mayag::FontFamily::mono, kMono);
    g_stack = stack;
    return stack;
}

const std::vector<int>& installed_code_fonts() {
    static const std::vector<int> have = installed(choices());
    return have;
}

const std::vector<int>& installed_ui_fonts() {
    static const std::vector<int> have = installed(ui_choices());
    return have;
}

void use_ui_font(int choice) {
    const auto& names = ui_choices();
    if (!g_stack || choice == g_ui_font || choice <= 0 || choice >= static_cast<int>(names.size())) return;
    const std::string_view one[] = {names[static_cast<std::size_t>(choice)]};
    if (mayag::typo::system::attach_family(*g_stack, mayag::FontFamily::ui, one)) g_ui_font = choice;
}

std::optional<std::string> ui_font_wanted(int choice) {
    const auto& names = ui_choices();
    if (!g_stack || choice == g_ui_font || choice < 0 || choice >= static_cast<int>(names.size())) return std::nullopt;
    namespace sys = mayag::typo::system;
    const auto& db = sys::Database::instance();
    const std::string_view one[] = {names[static_cast<std::size_t>(choice)]};
    const auto* e = choice > 0 ? db.first_available(one) : nullptr;
    if (e == nullptr) e = db.first_available(sys::ui_font_families());   // Automatic: the desktop's own
    g_ui_font = choice;
    return e == nullptr ? std::nullopt : std::optional<std::string>(e->family);
}

float first_baseline(mayag::FontFamily role, float size, float line) {
    if (!g_stack) return line * 0.78f;
    return mayag::typo::text_first_baseline(g_stack->metrics(size, role), line);
}

std::uint64_t code_font_generation() noexcept { return g_stack ? g_stack->generation() : 0; }

void use_code_font(int choice) {
    const auto& names = choices();
    if (!g_stack || choice == g_code_font || choice < 0 || choice >= static_cast<int>(names.size())) return;
    namespace sys = mayag::typo::system;
    // the chosen family first; the usual list behind it, should it be gone
    std::vector<std::string_view> list;
    if (choice > 0) list.push_back(names[static_cast<std::size_t>(choice)]);
    list.insert(list.end(), std::begin(kMono), std::end(kMono));
    if (sys::attach_family(*g_stack, mayag::FontFamily::mono, list)) g_code_font = choice;
}

std::optional<std::string> code_font_wanted(int choice) {
    const auto& names = choices();
    if (!g_stack || choice == g_code_font || choice < 0 || choice >= static_cast<int>(names.size())) return std::nullopt;
    const auto& db = mayag::typo::system::Database::instance();
    const std::string_view one[] = {names[static_cast<std::size_t>(choice)]};
    const auto* e = choice > 0 ? db.first_available(one) : nullptr;
    if (e == nullptr) e = db.first_available(kMono);   // Automatic, or a family gone since
    g_code_font = choice;
    if (e == nullptr || e->family == g_stack->family_name(mayag::FontFamily::mono)) return std::nullopt;
    return e->family;
}

} // namespace eemacs::app
