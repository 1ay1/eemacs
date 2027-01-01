#include "editor/images.hpp"

#include <eemacs/gui/widgets/frame/window_tree/window/web_view/web_view.hpp>

#include <eemacs/pictures/pictures.hpp>

#include "editor/gradient.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <thread>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

#include <eemacs/core/remote.hpp>

#include "editor/backend.hpp"

#include <cerrno>
#include <chrono>
#include <spawn.h>
#include <sys/wait.h>
#include <system_error>
#include <tuple>

extern char** environ;

namespace eemacs::app {

namespace {

[[nodiscard]] std::string read_file(const std::string& path, std::size_t limit = 0) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    if (limit) {
        std::string s(limit, '\0');
        f.read(s.data(), static_cast<std::streamsize>(limit));
        s.resize(static_cast<std::size_t>(f.gcount()));
        return s;
    }
    // (no picture is this large: a disc's image by the name of one would take all the memory there is)
    std::error_code ec;
    if (std::filesystem::file_size(path, ec) > kLargestPicture && !ec) return {};
    return {std::istreambuf_iterator<char>(f), {}};
}

/// The bytes of the picture: :data, else the file.
[[nodiscard]] std::string bytes_of(const eemacs::core::ImageSpec& s, std::size_t limit = 0) {
    if (s.data) return limit ? s.data->substr(0, limit) : *s.data;
    return s.file.empty() ? std::string() : read_file(s.file, limit);
}

[[nodiscard]] pictures::Bytes raw(std::string_view b) { return {reinterpret_cast<const std::uint8_t*>(b.data()), b.size()}; }

/// A drawing or an XPM that Lisp or its name says is one, and whose start
/// doesn't (a licence is written there first): from where it does.
[[nodiscard]] std::string plain_start(std::string b, const eemacs::core::ImageSpec& s) {
    if (pictures::format(raw(b)) != pictures::Format::unknown) return b;
    if (s.type == "xpm") return "/* XPM */\n" + b;
    if (s.type == "svg" || s.file.ends_with(".svg"))
        if (const auto at = b.find("<svg"); at != std::string::npos) b.erase(0, at);
    return b;
}

constexpr float kMostSide = 8192;   // of a texture

std::mutex                                                          g_m;
std::map<std::uint64_t, std::optional<std::pair<float, float>>>     g_sizes;   // natural sizes by spec key

} // namespace

pictures::Format picture_format(const eemacs::core::ImageSpec& s) {
    if (s.type == "gradient" || s.type == "rgba") return pictures::Format::unknown;
    if (s.type == "svg") return pictures::Format::svg;
    const auto f = pictures::format(raw(bytes_of(s, 2048)));
    return f == pictures::Format::unknown && s.file.ends_with(".svg") ? pictures::Format::svg : f;
}

namespace {
/// A picture on the web, kept for the next time it is looked at: got by curl,
/// a few at a time. "" when it can't be had.
[[nodiscard]] std::optional<std::string> web_picture(const std::string& url) {
    enum class Is { waiting, here, none };
    static std::mutex mu;
    static auto& known = *new std::map<std::string, Is>();   // (a worker may outlive main)
    static auto& line = *new std::vector<std::pair<std::string, std::string>>();
    static int workers = 0;
    std::error_code ec;
    const char *cache = std::getenv("XDG_CACHE_HOME"), *home = std::getenv("HOME");
    const auto dir = (cache && *cache ? std::filesystem::path(cache) : std::filesystem::path(home ? home : ".") / ".cache") / "eemacs" / "pictures";
    const std::string to = (dir / std::to_string(std::hash<std::string>{}(url))).string();
    std::lock_guard lk(mu);
    if (const auto it = known.find(url); it != known.end()) {
        if (it->second == Is::waiting) return std::nullopt;
        return it->second == Is::here ? to : std::string();
    }
    const auto when = std::filesystem::last_write_time(to, ec);
    if (!ec && std::filesystem::file_time_type::clock::now() - when < std::chrono::hours(24)) {   // (a badge says something else tomorrow)
        known[url] = Is::here;
        return to;
    }
    std::filesystem::create_directories(dir, ec);
    known[url] = Is::waiting;
    line.emplace_back(url, to);
    if (workers >= 6) return std::nullopt;
    ++workers;
    std::thread([] {
        for (;;) {
            std::string url_, to_;
            {
                std::lock_guard hold(mu);
                if (line.empty()) { --workers; return; }
                std::tie(url_, to_) = line.back();
                line.pop_back();
            }
            const std::string part = to_ + ".part";
            const char* const args[] = {"curl", "-fsSL", "--proto", "=http,https", "--proto-redir", "=http,https", "--max-time", "20", "--max-filesize", "20000000",
                                        "-A", "eemacs", "-o", part.c_str(), "--", url_.c_str(), nullptr};
            pid_t pid = 0;
            int status = 1;
            const bool ran = ::posix_spawnp(&pid, "curl", nullptr, nullptr, const_cast<char* const*>(args), environ) == 0;
            while (ran && ::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
            std::error_code e;
            if (ran && WIFEXITED(status) && WEXITSTATUS(status) == 0) std::filesystem::rename(part, to_, e);
            else std::filesystem::remove(part, e);
            const bool here = std::filesystem::is_regular_file(to_, e);   // (or the one from before)
            {
                std::lock_guard hold(mu);
                known[url_] = here ? Is::here : Is::none;
            }
            if (g_engine) g_engine->post("(setq eemacs--picture-came t)");
        }
    }).detach();
    return std::nullopt;
}
} // namespace

std::optional<std::string> picture_here(const std::string& file) {
    namespace remote = eemacs::core::remote;
    if (file.starts_with("http://") || file.starts_with("https://")) return web_picture(file);
    const auto at = remote::place(file);
    if (!at) return file;
    struct Copy { std::string path; std::int64_t written = 0; bool coming = true, looking = false; std::chrono::steady_clock::time_point looked{}; };
    static std::mutex mu;
    static auto& copies = *new std::map<std::string, Copy>();   // (a worker may outlive main)
    std::lock_guard lk(mu);
    if (const auto it = copies.find(file); it != copies.end()) {
        if (it->second.coming) return std::nullopt;
        // the copy serves while a worker asks whether it is still the same there
        const auto now = std::chrono::steady_clock::now();
        if (it->second.looking || now - it->second.looked < std::chrono::seconds(2)) return it->second.path;
        it->second.looking = true;
    } else copies[file] = {};
    std::thread([file, at = *at] {
        const std::int64_t written = remote::stat(at.host, at.path).modified;
        {
            std::lock_guard hold(mu);
            Copy& c = copies[file];
            c.looking = false;
            c.looked = std::chrono::steady_clock::now();
            if (!c.coming && (written == 0 || written == c.written)) return;
        }
        std::error_code ec;
        const char* run = std::getenv("XDG_RUNTIME_DIR");
        const auto dir = (run && *run ? std::filesystem::path(run) : std::filesystem::temp_directory_path(ec)) / ("eemacs-pictures-" + std::to_string(::getpid()));
        std::filesystem::create_directories(dir, ec);
        const std::string to = (dir / (std::to_string(std::hash<std::string>{}(file) ^ static_cast<std::size_t>(written)) + std::filesystem::path(at.path).extension().string())).string();
        const bool ok = remote::get(at.host, at.path, to).ok;
        {
            std::lock_guard hold(mu);
            copies[file] = {ok ? to : std::string(), written, false, false, std::chrono::steady_clock::now()};
        }
        if (g_engine) g_engine->post("(setq eemacs--picture-came t)");
    }).detach();
    return std::nullopt;
}

std::optional<std::pair<float, float>> measure_image(const eemacs::core::ImageSpec& s) {
    {
        std::lock_guard lk(g_m);
        if (const auto it = g_sizes.find(s.key); it != g_sizes.end()) return it->second;
    }
    std::optional<std::pair<float, float>> r;
    if (s.type != "gradient" && s.type != "rgba") {
        constexpr std::size_t start = 1 << 20;   // (a camera's notes come first)
        std::string b = bytes_of(s, start);
        if (b.size() == start && pictures::says_later(raw(b))) b = bytes_of(s);
        const auto size = pictures::size(raw(plain_start(std::move(b), s)));
        if (size) r = std::pair{static_cast<float>(size->first), static_cast<float>(size->second)};
    }
    std::lock_guard lk(g_m);
    if (g_sizes.size() > 4096) g_sizes.clear();
    g_sizes[s.key] = r;
    return r;
}

namespace {
[[nodiscard]] mayag::ImageData decode_any(const eemacs::core::ImageSpec& s, int w, int h) {
    mayag::ImageData out;
    std::string b = bytes_of(s);
    if (s.type == "rgba") {   // a page's canvas: "W H\n" and its pixels (web_canvas.cpp)
        const auto nl = b.find('\n'), sp = b.find(' ');
        if (nl == std::string::npos || sp > nl) return out;
        const int pw = std::atoi(b.c_str()), ph = std::atoi(b.c_str() + sp);
        if (pw <= 0 || ph <= 0 || b.size() - nl - 1 != static_cast<std::size_t>(pw) * static_cast<std::size_t>(ph) * 4) return out;
        out.width = pw;
        out.height = ph;
        out.rgba.assign(b.begin() + static_cast<std::ptrdiff_t>(nl) + 1, b.end());
        return out;
    }
    if (s.type == "gradient") return decode_gradient(b, w, h);
    b = plain_start(std::move(b), s);
    // a drawing is made at the size it is shown: as crisp as text. Of a
    // photograph twice that is kept, for a screen of twice the density
    const int way = s.type.starts_with("way ") ? s.type[4] - '0' : 1;   // (viewers.hpp)
    if (way >= 5) std::swap(w, h);
    if (const int longest = std::max(w, h); longest > 0 && pictures::format(raw(b)) != pictures::Format::svg) {
        const float k = std::min(2.0f, kMostSide / static_cast<float>(longest));
        w = std::max(1, static_cast<int>(static_cast<float>(w) * k));
        h = std::max(1, static_cast<int>(static_cast<float>(h) * k));
    }
    pictures::Picture p = pictures::decode(raw(b), w, h, {.ink = s.ink, .ground = s.ground});
    if (w > 0 && h > 0 && p.w > w && p.h > h) p = pictures::scaled(p, w, h);
    if (!p.ok()) return out;
    p = pictures::turned(std::move(p), way);
    out.width = p.w;
    out.height = p.h;
    out.rgba = std::move(p.rgba);
    return out;
}
} // namespace

mayag::ImageData decode_image(const eemacs::core::ImageSpec& s, int w, int h) {
    mayag::ImageData out = decode_any(s, w, h);
    if (s.mask)
        for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4) out.rgba[i] = out.rgba[i + 1] = out.rgba[i + 2] = 255;
    if (s.under >= 0 && !s.mask) {
        std::array<std::uint8_t, 32 * 256> seen{};   // for each of 32 greys, each alpha
        for (std::size_t i = 0; i < seen.size(); ++i)
            seen[i] = static_cast<std::uint8_t>(std::lround(eemacs::gui::seen_alpha(static_cast<float>(i & 255) / 255, static_cast<float>(i >> 8) / 31, s.under) * 255));
        for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4) {
            const std::uint8_t a = out.rgba[i + 3];
            if (a == 0 || a == 255) continue;
            const std::size_t grey = (54u * out.rgba[i] + 183u * out.rgba[i + 1] + 19u * out.rgba[i + 2]) >> 11;
            out.rgba[i + 3] = seen[grey << 8 | a];
        }
    }
    return out;
}

} // namespace eemacs::app
