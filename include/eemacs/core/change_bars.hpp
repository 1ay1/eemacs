#pragma once
// eemacs::core — the gutter's change bars for each file, as both frontends
// draw them (diff-hl): the project's git status, the committed text of each
// file (read once, on first use) and the diff against the buffer's current
// text (rerun only when the document changes; windows on one buffer share it).
//
// Not thread-safe. A UI thread asks with Head::elsewhere, which never runs
// git: it reads take_missing() on a worker and hands the texts to adopt_head.

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <eemacs/core/changes.hpp>
#include <eemacs/core/document.hpp>
#include <eemacs/core/git.hpp>

namespace eemacs::core {

class ChangeBars {
public:
    ChangeBars() = default;
    ChangeBars(std::filesystem::path root, std::shared_ptr<const GitStatus> status);

    /// A new git status (start, focus, save): HEAD texts are read again. Until
    /// they are, Head::elsewhere keeps showing the marks against the old ones.
    void reset(std::filesystem::path root, std::shared_ptr<const GitStatus> status);

    enum class Head : std::uint8_t { read_now, elsewhere };

    /// The marks for `file` (absolute) showing `doc`: every line `added` for
    /// a new or untracked file, the diff against HEAD otherwise, none outside
    /// the project or git. Valid until the next call.
    [[nodiscard]] const std::vector<ChangedLine>& of(std::string_view file, const Document& doc, Head head = Head::read_now);

    /// Files `of` wanted the committed text of (relative paths), each once.
    [[nodiscard]] std::vector<std::string> take_missing() { return std::exchange(missing_, {}); }
    /// Is every line of `file` new (untracked, or just added)? With
    /// Head::elsewhere `of` lists nothing for it: ask this instead.
    [[nodiscard]] bool all_new(std::string_view file);

    /// A long file's diff for a worker: with Head::elsewhere `of` keeps the
    /// last marks while typing, and the new ones come through adopt_diff.
    struct Diff {
        std::string                                    rel;
        std::uint64_t                                  generation = 0;
        std::shared_ptr<const std::vector<std::string>> head;
        Document                                       doc;
        std::vector<ChangedLine>                       marks;   // what the worker fills in
        void run() { marks = line_changes(std::span<const std::string>(*head), doc); }
    };
    [[nodiscard]] std::optional<Diff> take_diff() { return std::exchange(wanted_, std::nullopt); }
    /// True if the marks shown may differ now.
    bool adopt_diff(const Diff& d);
    /// Which reset() a missing file was asked under.
    [[nodiscard]] std::uint64_t generation() const noexcept { return generation_; }
    /// The committed text of `rel`, read for `generation` (ignored when git
    /// moved on since). True if its marks may differ now.
    bool adopt_head(std::uint64_t generation, const std::string& rel, std::optional<std::vector<std::string>> lines);

private:
    /// Under root_, and its git status there.
    [[nodiscard]] const std::optional<std::string>& relative(std::string_view file);
    [[nodiscard]] bool added(const std::string& rel) const;

    struct Cached {
        std::shared_ptr<const Document> doc;
        bool                            all_added = false;
        std::vector<ChangedLine>        marks;
    };
    struct HeadText {
        std::shared_ptr<const std::vector<std::string>> lines;   // null: not committed
        bool                                    fresh = false;   // read since the last reset
        bool                                    asked = false;   // in missing_, or being read
    };
    std::filesystem::path                                        root_;
    std::shared_ptr<const GitStatus>                             status_;
    std::uint64_t                                                generation_ = 0;
    std::vector<std::string>                                     missing_;
    std::optional<Diff>                                          wanted_;
    std::map<std::string, std::optional<std::string>, std::less<>> rel_;   // absolute -> under root_
    std::map<std::string, HeadText, std::less<>>                 head_;
    std::map<std::string, Cached, std::less<>>                   cached_;
};

} // namespace eemacs::core
