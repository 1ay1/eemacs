// eemacs::media — which files are played, those beside one, and where the place in each is kept.

#include <eemacs/media/player.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

#include <unistd.h>

namespace eemacs::media {

namespace fs = std::filesystem;

namespace {

/// "9 x" before "10 x"
[[nodiscard]] bool comes_before(std::string_view a, std::string_view b) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            while (i < a.size() && a[i] == '0') ++i;
            while (j < b.size() && b[j] == '0') ++j;
            std::size_t x = i, y = j;
            while (x < a.size() && digit(a[x])) ++x;
            while (y < b.size() && digit(b[y])) ++y;
            if (x - i != y - j) return x - i < y - j;
            if (const int o = a.substr(i, x - i).compare(b.substr(j, y - j)); o != 0) return o < 0;
            i = x, j = y;
        } else if (low(a[i]) != low(b[j])) return low(a[i]) < low(b[j]);
        else ++i, ++j;
    }
    return a.size() - i < b.size() - j;
}

} // namespace

std::string keep_folder() {
    const char* state = std::getenv("XDG_STATE_HOME");
    const char* home = std::getenv("HOME");
    if ((state == nullptr || *state == '\0') && home == nullptr) return "";
    const fs::path at = (state != nullptr && *state != '\0' ? fs::path(state) : fs::path(home) / ".local/state") / "eemacs" / "played";
    std::error_code ec;
    fs::create_directories(at, ec);
    // (the last thousand are enough)
    std::vector<std::pair<fs::file_time_type, fs::path>> all;
    for (fs::directory_iterator it(at, ec), end; !ec && it != end; it.increment(ec)) all.emplace_back(it->last_write_time(ec), it->path());
    if (all.size() > 1000) {
        std::ranges::sort(all);
        for (std::size_t i = 0; i + 1000 < all.size(); ++i) fs::remove(all[i].second, ec);
    }
    return at.string();
}

namespace {
[[nodiscard]] fs::path choices_file() {
    const std::string keep = keep_folder();
    return keep.empty() ? fs::path() : fs::path(keep).parent_path() / "player";
}
} // namespace

std::vector<std::pair<std::string, std::string>> kept_choices() {
    std::vector<std::pair<std::string, std::string>> out;
    std::ifstream in(choices_file());
    for (std::string l; out.size() < 100 && std::getline(in, l);)
        if (const auto e = l.find('='); e != std::string::npos && e > 0) out.emplace_back(l.substr(0, e), l.substr(e + 1));
    return out;
}

void keep_choice(const std::string& name, const std::string& value) {
    auto all = kept_choices();
    const auto it = std::ranges::find(all, name, &std::pair<std::string, std::string>::first);
    if (it != all.end() ? it->second == value : value.empty()) return;
    if (it != all.end()) all.erase(it);
    if (!value.empty() && !value.contains('\n')) all.emplace_back(name, value);
    const fs::path at = choices_file();
    if (at.empty()) return;
    // (written beside and put in its place: two windows never leave half a file)
    const fs::path fresh = at.string() + "." + std::to_string(::getpid());
    {
        std::ofstream o(fresh);
        for (const auto& [n, v] : all) o << n << '=' << v << '\n';
        if (!o.flush()) return;
    }
    std::error_code ec;
    fs::rename(fresh, at, ec);
}

std::string beside(const std::string& file, int which) {
    const fs::path at(file);
    const std::string own = at.filename().string();
    std::string best;
    std::error_code ec;
    int seen = 0;
    for (fs::directory_iterator it(at.parent_path(), ec), end; !ec && it != end && ++seen < 20000; it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (name == own || name.starts_with('.') || !plays(name)) continue;
        if (which < 0 ? comes_before(name, own) && (best.empty() || comes_before(best, name)) : comes_before(own, name) && (best.empty() || comes_before(name, best))) best = std::move(name);
    }
    return best.empty() ? best : (at.parent_path() / best).string();
}

std::vector<std::string> in_order(const std::string& folder, bool (*like)(std::string_view)) {
    std::vector<std::string> all;
    std::error_code ec;
    int seen = 0;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end && ++seen < 100000; it.increment(ec))
        if (std::string name = it->path().filename().string(); !name.starts_with('.') && like(name)) all.push_back(std::move(name));
    // ("1.jpg" and "01.jpg" are the same number, and two files)
    std::ranges::sort(all, [](const std::string& a, const std::string& b) { return comes_before(a, b) || (!comes_before(b, a) && a < b); });
    return all;
}

namespace {

[[nodiscard]] bool ends_in(std::string_view file, std::string_view all) {
    const auto dot = file.rfind('.');
    if (dot == std::string_view::npos) return false;
    std::string e(file.substr(dot + 1));
    for (char& c : e) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return all.contains(" " + e + " ");
}

} // namespace

bool is_words(std::string_view file) noexcept { return ends_in(file, " srt ass ssa vtt sub idx sup lrc smi sbv ttml "); }
bool is_song(std::string_view file) noexcept {
    return ends_in(file, " mp3 mp2 mp1 mpc m4a m4b aac ac3 eac3 dtshd thd truehd flac alac ogg oga opus wav wave aif aiff aifc au snd wma wv ape tak tta amr awb caf mka weba dsf dff xm s3m spx ra adts w64 ");
}
bool plays(std::string_view file) noexcept {
    // (not .ts, .mts, .mod, .dts or .nut: those are source code far more often)
    return is_song(file) || ends_in(file, " mp4 m4v mkv mk3d webm mov qt avi wmv asf flv f4v ogv ogm mpg mpeg mpe m2v m2ts vob 3gp 3g2 mxf divx rm rmvb y4m ivf dv ");
}

} // namespace eemacs::media
