#include <eemacs/core/tabs.hpp>

#include <algorithm>

namespace eemacs::core {

Tabs Tabs::named(std::vector<std::string> n) {
    Tabs t;
    if (n.empty()) return t;
    t.names = std::move(n);
    t.ids.clear();
    for (std::size_t i = 0; i < t.names.size(); ++i) t.ids.push_back(static_cast<int>(i));
    t.next_id = static_cast<int>(t.names.size());
    return t;
}

void Tabs::add() {
    int n = 2;
    const auto taken = [&](int k) {
        return std::ranges::find(names, "tab " + std::to_string(k)) != names.end();
    };
    while (taken(n)) ++n;
    const auto at = names.begin() + current + 1;
    names.insert(at, "tab " + std::to_string(n));
    ids.insert(ids.begin() + current + 1, next_id++);
    ++current;
}

bool Tabs::close() {
    if (names.size() <= 1) return false;
    names.erase(names.begin() + current);
    ids.erase(ids.begin() + current);
    current = std::max(0, current - 1);
    return true;
}

bool Tabs::close_at(int i) {
    if (names.size() <= 1 || i < 0 || i >= static_cast<int>(names.size())) return false;
    if (i == current) return close();
    names.erase(names.begin() + i);
    ids.erase(ids.begin() + i);
    if (i < current) --current;
    return true;
}

int Tabs::close_others() {
    const int closed = static_cast<int>(names.size()) - 1;
    names = {names[static_cast<std::size_t>(current)]};
    ids = {ids[static_cast<std::size_t>(current)]};
    current = 0;
    return closed;
}

void Tabs::next() { current = (current + 1) % static_cast<int>(names.size()); }

void Tabs::previous() {
    const int n = static_cast<int>(names.size());
    current = (current + n - 1) % n;
}

void Tabs::select(int i) { current = std::clamp(i, 0, static_cast<int>(names.size()) - 1); }

void Tabs::rename(std::string_view name) {
    if (!name.empty()) names[static_cast<std::size_t>(current)] = std::string(name);
}

std::string tab_message(const Tabs& t, bool beginner) {
    const std::string pos = std::to_string(t.current + 1) + " of " + std::to_string(t.names.size());
    return beginner ? "Tab " + pos + ": " + t.current_name() : "Tab " + pos + " \u00B7 " + t.current_name();
}

} // namespace eemacs::core
