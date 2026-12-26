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
    if (root != root_) {
        head_.clear();
        cached_.clear();
        rel_.clear();
    }
    root_   = std::move(root);
    status_ = std::move(status);
    ++generation_;
    missing_.clear();
    for (auto& [_, h] : head_) h.fresh = h.asked = false;
}

bool ChangeBars::adopt_head(std::uint64_t generation, const std::string& rel, std::optional<std::vector<std::string>> lines) {
    if (generation != generation_) return false;
    auto& h = head_[rel];
    h.fresh = true;
    h.asked = false;
    if (h.lines ? lines && *h.lines == *lines : !lines) return false;
    h.lines = lines ? std::make_shared<const std::vector<std::string>>(std::move(*lines)) : nullptr;
    cached_.erase(rel);
    return true;
}

const std::optional<std::string>& ChangeBars::relative(std::string_view file) {
    auto known = rel_.find(file);
    if (known == rel_.end()) known = rel_.emplace(std::string(file), rel_to(root_, file)).first;
    return known->second;
}

bool ChangeBars::added(const std::string& rel) const {
    const auto st = status_->find(rel);
    return st != status_->end() && (st->second == '?' || st->second == 'A');
}

bool ChangeBars::all_new(std::string_view file) {
    if (!status_) return false;
    const auto& rel = relative(file);
    return rel && added(*rel);
}

bool ChangeBars::adopt_diff(const Diff& d) {
    if (d.generation != generation_) return false;
    const auto h = head_.find(d.rel);
    if (h == head_.end() || h->second.lines != d.head) return false;   // committed since
    auto& cached = cached_[d.rel];
    const bool changed = cached.marks != d.marks;
    cached.doc = std::make_shared<const Document>(d.doc);
    cached.all_added = false;
    cached.marks = d.marks;
    return changed;
}

const std::vector<ChangedLine>& ChangeBars::of(std::string_view file, const Document& doc, Head from) {
    static const std::vector<ChangedLine> none;
    if (!status_) return none;
    const auto& rel = relative(file);
    if (!rel) return none;
    const bool all_added = added(*rel);
    if (all_added && from == Head::elsewhere) return none;   // all_new() says it
    if (!all_added) {
        if (from == Head::read_now) {
            if (!head_[*rel].fresh) (void)adopt_head(generation_, *rel, git_head_lines(root_, *rel));
        } else if (auto& h = head_[*rel]; !h.fresh && !h.asked) {
            h.asked = true;
            missing_.push_back(*rel);
        }
    }
    auto& cached = cached_[*rel];
    if (cached.doc && cached.all_added == all_added && cached.doc->same(doc)) return cached.marks;
    if (from == Head::elsewhere && !all_added && doc.line_count() > 2000) {   // too long to diff at each key
        const auto& head = head_[*rel].lines;
        if (!head) return none;
        wanted_ = Diff{*rel, generation_, head, doc, {}};
        return cached.marks;
    }
    cached.doc = std::make_shared<const Document>(doc);
    cached.all_added = all_added;
    cached.marks.clear();
    if (all_added) {
        // a new file: every line is added (diff-hl marks it so)
        const int n = doc.line_count();
        cached.marks.reserve(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) cached.marks.push_back({i, ChangeKind::added});
        return cached.marks;
    }
    if (const auto& head = head_[*rel].lines) cached.marks = line_changes(std::span<const std::string>(*head), doc);
    return cached.marks;
}

} // namespace eemacs::core
