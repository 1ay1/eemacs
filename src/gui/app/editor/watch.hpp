#pragma once
// eemacs::app — the project's folders, watched: a file made, removed, renamed
// or written by another program shows in the panel by itself.
//
// Linux tells of changes folder by folder (inotify); elsewhere there is
// nothing here, and the panel reads the disk again when the window comes back
// to the front, as it does on Linux too.

#include <functional>
#include <stop_token>
#include <string>
#include <vector>

namespace eemacs::app::watch {

/// Watch these folders instead of the ones before. Any thread.
void folders(std::vector<std::string> dirs);

/// Wait for changes until `st` stops, calling `changed` once they pause (and
/// at least once a second while they don't). At once when nothing can be watched.
void run(std::stop_token st, const std::function<void()>& changed);

} // namespace eemacs::app::watch
