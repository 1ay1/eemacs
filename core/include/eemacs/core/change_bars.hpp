#pragma once
// eemacs::core — the gutter's change bars for each file, as both frontends
// draw them (diff-hl): the project's git status, the committed text of each
// file (read once, on first use) and the diff against the buffer's current
// text (rerun only when the document changes; windows on one buffer share it).
//
// Not thread-safe: a frontend reading git off its UI thread guards it.

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "changes.hpp"
#include "document.hpp"
#include "git.hpp"

namespace eemacs::core {

class ChangeBars {
public:
    ChangeBars() = default;
    ChangeBars(std::filesystem::path root, std::shared_ptr<const GitStatus> status);

    /// A new git status (start, focus, save): forget HEAD texts and diffs.
    void reset(std::filesystem::path root, std::shared_ptr<const GitStatus> status);

    /// The marks for `file` (absolute) showing `doc`: every line `added` for
    /// a new or untracked file, the diff against HEAD otherwise, none outside
    /// the project or git. Valid until the next call.
    [[nodiscard]] const std::vector<ChangedLine>& of(std::string_view file, const Document& doc);

private:
    struct Cached {
        std::shared_ptr<const Document> doc;
        std::vector<ChangedLine>        marks;
    };
    std::filesystem::path                                                  root_;
    std::shared_ptr<const GitStatus>                                       status_;
    std::map<std::string, std::optional<std::vector<std::string>>, std::less<>> head_;
    std::map<std::string, Cached, std::less<>>                             cached_;
};

} // namespace eemacs::core
