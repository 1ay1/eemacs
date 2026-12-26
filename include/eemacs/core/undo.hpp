#pragma once
// eemacs::core — an undo history (undo / undo-redo), for any state a
// frontend snapshots: each recorded step keeps the state before and after
// and a short label. Undo hands back the "before", redo the "after"; a new
// step after an undo drops what was undone, as editors do.

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace eemacs::core {

template <class State>
class UndoHistory {
  public:
    struct Step {
        State       before, after;
        std::string label;   // "putting back 2 lines"
    };

    void record(State before, State after, std::string label) {
        if (done_.size() < saved_) dirty_since_save_ = true;   // the saved state can't come back by undo any more
        done_.push_back({std::move(before), std::move(after), std::move(label)});
        undone_.clear();
    }
    /// Fold a new "after" into the last step (a run of keystrokes undoes as
    /// one). Refused when there's nothing to merge into, something was undone
    /// since, or the last step is already saved; then record a new step.
    [[nodiscard]] bool merge_last(State after) {
        if (done_.empty() || !undone_.empty() || done_.size() <= saved_) return false;
        done_.back().after = std::move(after);
        return true;
    }
    [[nodiscard]] bool can_undo() const noexcept { return !done_.empty(); }
    [[nodiscard]] bool can_redo() const noexcept { return !undone_.empty(); }
    [[nodiscard]] std::size_t depth() const noexcept { return done_.size(); }
    /// The steps that are in effect (oldest first): what has been done and not undone.
    [[nodiscard]] const std::vector<Step>& done() const noexcept { return done_; }

    /// Save: the state as it is now is what's on "disk". Unsaved means the
    /// history moved since (a new edit, an undo or a redo).
    void mark_saved() noexcept { saved_ = done_.size(); dirty_since_save_ = false; }
    [[nodiscard]] bool unsaved() const noexcept { return done_.size() != saved_ || dirty_since_save_; }

    /// The step undone (its `before` is the state to restore), or nothing to undo.
    [[nodiscard]] std::optional<Step> undo() {
        if (done_.empty()) return std::nullopt;
        Step s = std::move(done_.back());
        done_.pop_back();
        undone_.push_back(s);
        return s;
    }
    /// The step redone (its `after` is the state to restore), or nothing to redo.
    [[nodiscard]] std::optional<Step> redo() {
        if (undone_.empty()) return std::nullopt;
        Step s = std::move(undone_.back());
        undone_.pop_back();
        done_.push_back(s);
        return s;
    }

  private:
    std::vector<Step> done_, undone_;
    std::size_t       saved_ = 0;              // depth of the saved state (the start counts as saved)
    bool              dirty_since_save_ = false;
};

/// "Undid putting back 2 lines" / "Redid …" (beginners); Emacs's "Undo" / "Redo".
[[nodiscard]] std::string undo_message(std::string_view label, bool redo, bool beginner);
/// "Nothing to undo" / Emacs's "No further undo information".
[[nodiscard]] std::string nothing_to_undo(bool redo, bool beginner);
/// The label a revert records: "putting back 2 lines".
[[nodiscard]] std::string revert_label(int lines);

} // namespace eemacs::core
