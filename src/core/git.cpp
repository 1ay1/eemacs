// eemacs::core — git status, committed text, and diff-hl's line marks.

#include <eemacs/core/git.hpp>
#include <eemacs/core/remote.hpp>

#include <algorithm>
#include <cstdio>
#include <sys/wait.h>

namespace eemacs::core {

namespace {

/// Single-quoted for /bin/sh.
[[nodiscard]] std::string sh_quote(std::string_view s) {
    std::string out = "'";
    for (const char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
}

/// Run a command; its stdout, and whether it exited 0.
[[nodiscard]] std::pair<std::string, bool> run(const std::string& cmd) {
    std::string out;
    FILE* f = ::popen(cmd.c_str(), "r");
    if (!f) return {out, false};
    char buf[65536];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    const int rc = ::pclose(f);
    return {out, rc != -1 && WIFEXITED(rc) && WEXITSTATUS(rc) == 0};
}

/// git with `args` in `root`, on the computer it is on.
[[nodiscard]] std::pair<std::string, bool> git(const std::filesystem::path& root, std::vector<std::string> args) {
    if (const auto far = remote::place(root.string())) {
        args.insert(args.begin(), {"git", "--no-optional-locks"});
        auto r = remote::run(far->host, far->path, args);
        const bool ok = r.ok && r.fields.size() == 3 && r.fields[0] == "0";
        return {ok ? std::move(r.fields[1]) : std::string(), ok};
    }
    std::string cmd = "git -C " + sh_quote(root.string()) + " --no-optional-locks";
    for (const auto& a : args) cmd += " " + sh_quote(a);
    return run(cmd + " 2>/dev/null");
}

} // namespace

GitStatus git_status(const std::filesystem::path& root) {
    GitStatus out;
    const auto [text, ok] = git(root, {"status", "--porcelain=v1", "-z", "--untracked-files=all"});
    if (!ok) return out;
    // entries: "XY path\0", renames add "orig\0"
    std::size_t i = 0;
    while (i + 3 < text.size()) {
        const char x = text[i], y = text[i + 1];
        const std::size_t end = text.find('\0', i + 3);
        if (end == std::string::npos) break;
        std::string path = text.substr(i + 3, end - i - 3);
        i = end + 1;
        if (x == 'R' || x == 'C') i = text.find('\0', i) + 1;   // skip the original name
        char c = 'M';
        if (x == '?' && y == '?') c = '?';
        else if (x == 'U' || y == 'U' || (x == 'A' && y == 'A') || (x == 'D' && y == 'D')) c = 'U';
        else if (x == 'A') c = 'A';
        else if (x == 'D' || y == 'D') c = 'D';
        else if (x == 'R') c = 'R';
        out[path] = c;
        // the folders above it: a closed folder still says something changed inside
        for (auto slash = path.rfind('/'); slash != std::string::npos && slash > 0; slash = path.rfind('/', slash - 1)) {
            auto [it, fresh] = out.try_emplace(path.substr(0, slash), 'M');
            if (!fresh) break;   // already marked: so are its parents
        }
    }
    return out;
}

std::optional<std::vector<std::string>> git_head_lines(const std::filesystem::path& root, std::string_view rel) {
    const auto [text, ok] = git(root, {"show", "HEAD:" + std::string(rel)});
    if (!ok) return std::nullopt;
    std::vector<std::string> lines;
    std::size_t s = 0;
    for (std::size_t e; (e = text.find('\n', s)) != std::string::npos; s = e + 1) lines.push_back(text.substr(s, e - s));
    lines.push_back(text.substr(s));   // the last line (empty after a final newline, as a Document has it)
    return lines;
}

std::vector<ChangedLine> detail::line_changes(std::span<const std::string> before, int now_count,
                                              std::string_view (*line)(const void*, int), const void* now) {
    std::vector<ChangedLine> out;
    const int n = static_cast<int>(before.size()), m = now_count;
    const auto eq = [&](int a, int b) { return before[static_cast<std::size_t>(a)] == line(now, b); };
    int pre = 0;
    while (pre < n && pre < m && eq(pre, pre)) ++pre;
    int suf = 0;
    while (suf < n - pre && suf < m - pre && eq(n - 1 - suf, m - 1 - suf)) ++suf;
    const int a0 = pre, a1 = n - suf, b0 = pre, b1 = m - suf;   // the middle: before [a0,a1), now [b0,b1)
    if (a0 == a1 && b0 == b1) return out;

    // the middle's edit script, as runs of (deleted before-lines, inserted now-lines)
    struct Run { int del_at, del = 0, ins_at, ins = 0; };
    std::vector<Run> runs;
    const int N = a1 - a0, M = b1 - b0;
    const auto emit = [&](int i, int j, bool del) {   // i, j: positions in the middle
        if (runs.empty() || runs.back().del_at + runs.back().del != i || runs.back().ins_at + runs.back().ins != j)
            runs.push_back({i, 0, j, 0});
        (del ? runs.back().del : runs.back().ins)++;
    };
    // Myers' O(ND), keeping each round's furthest points to walk back: round d
    // only ever reads diagonals -d-1..d+1, so that is all it keeps. D rounds
    // cost D^2/2 steps, on the UI thread, at every keystroke in a changed
    // file: past kRounds the middle is one modified block (a rewrite that
    // large reads as "all changed" anyway).
    const int max = N + M;
    constexpr int kRounds = 1000;
    const int dmax = std::min(max, kRounds);
    std::vector<int> v(static_cast<std::size_t>(2 * dmax + 3), 0);
    std::vector<std::vector<int>> trace;   // trace[d][k + d + 1]
    const int off = dmax + 1;
    const auto at = [&](const std::vector<int>& w, int k) { return w[static_cast<std::size_t>(off + k)]; };
    int dfound = -1;
    for (int d = 0; d <= dmax && dfound < 0; ++d) {
        trace.emplace_back(v.begin() + (off - d - 1), v.begin() + (off + d + 2));
        for (int k = -d; k <= d; k += 2) {
            int x = (k == -d || (k != d && at(v, k - 1) < at(v, k + 1))) ? at(v, k + 1) : at(v, k - 1) + 1;
            int y = x - k;
            while (x < N && y < M && eq(a0 + x, b0 + y)) ++x, ++y;
            v[static_cast<std::size_t>(off + k)] = x;
            if (x >= N && y >= M) { dfound = d; break; }
        }
    }
    if (dfound < 0) {
        runs.push_back({0, N, 0, M});
    } else {
        struct Step { int i, j; bool del; };   // delete before[i], or insert now[j]
        std::vector<Step> steps;
        int x = N, y = M;
        for (int d = dfound; d > 0; --d) {
            const auto& kept = trace[static_cast<std::size_t>(d)];
            const auto pv = [&](int diag) { return kept[static_cast<std::size_t>(diag + d + 1)]; };
            const int k = x - y;
            const bool down = k == -d || (k != d && pv(k - 1) < pv(k + 1));
            const int pk = down ? k + 1 : k - 1;
            const int px = pv(pk), py = px - pk;
            while (x > px + (down ? 0 : 1) && y > py + (down ? 1 : 0)) --x, --y;   // the snake
            if (down) steps.push_back({x, y - 1, false});
            else steps.push_back({x - 1, y, true});
            x = px;
            y = py;
        }
        for (std::size_t s = steps.size(); s-- > 0;) emit(steps[s].i, steps[s].j, steps[s].del);
    }
    // runs -> marks on now's lines
    for (const auto& r : runs) {
        const int first = b0 + r.ins_at;
        const int changed = std::min(r.del, r.ins);
        for (int k = 0; k < changed; ++k) out.push_back({first + k, ChangeKind::modified});
        for (int k = changed; k < r.ins; ++k) out.push_back({first + k, ChangeKind::added});
        if (r.del > r.ins) out.push_back({std::min(first + r.ins, std::max(0, m - 1)), ChangeKind::removed});
    }
    return out;
}

} // namespace eemacs::core
