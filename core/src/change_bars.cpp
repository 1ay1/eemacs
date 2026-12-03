#include <eemacs/core/change_bars.hpp>

#include <span>
#include <system_error>
#include <utility>

namespace eemacs::core {

namespace {

[[nodiscard]] std::optional<std::string> rel_to(const std::filesystem::path& root, std::string_view file) {
    if (root.empty() || file.empty()) return std::nullopt;
    std::error_code ec;
    const auto rel = std::filesystem::relative(std::filesystem::path(file), root, ec);
    if (ec || rel.empty() || rel.native().starts_with("..")) return std::nullopt;
    return rel.generic_string();
}

} // namespace

ChangeBars::ChangeBars(std::filesystem::path root, std::shared_ptr<const GitStatus> status) {
    reset(std::move(root), std::move(status));
}

void ChangeBars::reset(std::filesystem::path root, std::shared_ptr<const GitStatus> status) {
    root_   = std::move(root);
    status_ = std::move(status);
    head_.clear();
    cached_.clear();
}

const std::vector<ChangedLine>& ChangeBars::of(std::string_view file, const Document& doc) {
    static const std::vector<ChangedLine> none;
    const auto rel = rel_to(root_, file);
    if (!rel || !status_) return none;
    auto& cached = cached_[*rel];
    if (cached.doc && cached.doc->same(doc)) return cached.marks;
    cached.doc = std::make_shared<const Document>(doc);
    cached.marks.clear();
    if (const auto st = status_->find(*rel); st != status_->end() && (st->second == '?' || st->second == 'A')) {
        // a new file: every line is added (diff-hl marks it so)
        const int n = doc.line_count();
        cached.marks.reserve(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) cached.marks.push_back({i, ChangeKind::added});
        return cached.marks;
    }
    auto head = head_.find(*rel);
    if (head == head_.end()) head = head_.emplace(*rel, git_head_lines(root_, *rel)).first;
    if (head->second) cached.marks = line_changes(std::span<const std::string>(*head->second), doc);
    return cached.marks;
}

} // namespace eemacs::core
