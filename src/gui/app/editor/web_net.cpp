// eemacs::app — the browser's connections (web_net.hpp), over libcurl's multi
// interface. The library is opened, not linked: the few functions and numbers
// used are declared here, as they have been in every libcurl.so.4.

#include "editor/web_net.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <memory>
#include <string_view>
#include <system_error>
#include <utility>

#if __has_include(<dlfcn.h>)
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#define EEMACS_WEB_NET 1
#endif

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace eemacs::app::web_net {

std::string program() {
#if defined(__APPLE__)
    char b[4096];
    std::uint32_t n = sizeof b;
    return ::_NSGetExecutablePath(b, &n) == 0 ? std::string(b) : std::string();
#else
    std::error_code ec;
    const auto p = std::filesystem::read_symlink("/proc/self/exe", ec);
    return !ec && std::filesystem::exists(p, ec) ? p.string() : "/proc/self/exe";   // (a new version took its place: this one still runs)
#endif
}

#if defined(EEMACS_WEB_NET)

namespace {

// ── libcurl ─────────────────────────────────────────────────────────────

struct Slist;
struct Easy;
struct Multi;
struct Message { int what; Easy* easy; union { void* any; int code; } data; };
struct WaitFd { int fd; short events, revents; };

namespace opt {
constexpr int write_data = 10001, url = 10002, error_buffer = 10010, post_fields = 10015, headers = 10023, header_data = 10029,
              custom_request = 10036, accept_encoding = 10102, private_ = 10103, write_function = 20011, header_function = 20079,
              post_size_large = 30120, low_speed_limit = 19, low_speed_time = 20, no_body = 44, post = 47, connect_timeout = 78,
              dns_cache_timeout = 92, buffer_size = 98, no_signal = 99, protocols = 181, tcp_keepalive = 213, pipe_wait = 237;
constexpr int info_private = 0x100000 + 21;
constexpr int multi_connections = 6, multi_host_connections = 7;
constexpr int http_and_https = 3, done = 1;
}

struct Curl {
    int (*global_init)(long) = nullptr;
    Easy* (*make)() = nullptr;
    int (*set)(Easy*, int, ...) = nullptr;
    int (*info)(Easy*, int, ...) = nullptr;
    void (*free)(Easy*) = nullptr;
    const char* (*why)(int) = nullptr;
    Slist* (*append)(Slist*, const char*) = nullptr;
    void (*free_list)(Slist*) = nullptr;
    Multi* (*multi)() = nullptr;
    int (*multi_set)(Multi*, int, ...) = nullptr;
    int (*add)(Multi*, Easy*) = nullptr;
    int (*remove)(Multi*, Easy*) = nullptr;
    int (*perform)(Multi*, int*) = nullptr;
    int (*poll)(Multi*, WaitFd*, unsigned, int, int*) = nullptr;
    Message* (*read)(Multi*, int*) = nullptr;

    [[nodiscard]] bool open() {
        void* lib = nullptr;
        for (const char* n : {"libcurl.so.4", "libcurl-gnutls.so.4", "libcurl.4.dylib", "/usr/lib/libcurl.4.dylib", "/opt/homebrew/opt/curl/lib/libcurl.4.dylib"})
            if (lib = ::dlopen(n, RTLD_NOW | RTLD_LOCAL); lib != nullptr) break;
        if (lib == nullptr) return false;
        bool all = true;
        const auto find = [&]<class F>(F*& f, const char* name) {
            f = reinterpret_cast<F*>(::dlsym(lib, name));
            all = all && f != nullptr;
        };
        find(global_init, "curl_global_init");
        find(make, "curl_easy_init");
        find(set, "curl_easy_setopt");
        find(info, "curl_easy_getinfo");
        find(free, "curl_easy_cleanup");
        find(why, "curl_easy_strerror");
        find(append, "curl_slist_append");
        find(free_list, "curl_slist_free_all");
        find(multi, "curl_multi_init");
        find(multi_set, "curl_multi_setopt");
        find(add, "curl_multi_add_handle");
        find(remove, "curl_multi_remove_handle");
        find(perform, "curl_multi_perform");
        find(poll, "curl_multi_poll");
        find(read, "curl_multi_info_read");
        return all && global_init(3) == 0;
    }
};

Curl curl;

// ── what is said ────────────────────────────────────────────────────────

/// Messages on their way to the tab: it may be busy, and the network isn't to wait for that.
class Out {
  public:
    void say(char kind, long id, std::string_view bytes) {
        text_ += kind;
        text_ += ' ';
        text_ += std::to_string(id);
        text_ += ' ';
        text_ += std::to_string(bytes.size());
        text_ += '\n';
        text_ += bytes;
    }
    [[nodiscard]] bool waiting() const { return at_ < text_.size(); }
    /// Write what fits; false: nobody reads any more.
    [[nodiscard]] bool flush() {
        while (waiting()) {
            const auto n = ::write(STDOUT_FILENO, text_.data() + at_, text_.size() - at_);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) return errno == EAGAIN;
            at_ += static_cast<std::size_t>(n);
        }
        text_.clear();
        at_ = 0;
        return true;
    }

  private:
    std::string text_;
    std::size_t at_ = 0;
};

// ── what is got ─────────────────────────────────────────────────────────

struct Transfer {
    long        id = 0;
    Easy*       easy = nullptr;
    Slist*      headers = nullptr;
    bool        stream = false, told = false;   // told: the headers have been handed on
    std::string sent, head, body;
    std::array<char, 256> why{};

    Transfer() = default;
    Transfer(const Transfer&) = delete;
    Transfer& operator=(const Transfer&) = delete;
    ~Transfer() {
        if (easy != nullptr) curl.free(easy);
        if (headers != nullptr) curl.free_list(headers);
    }
};

std::size_t take_body(char* p, std::size_t size, std::size_t n, void* t) {
    static_cast<Transfer*>(t)->body.append(p, size * n);
    return size * n;
}
std::size_t take_header(char* p, std::size_t size, std::size_t n, void* t) {
    std::string& head = static_cast<Transfer*>(t)->head;
    const std::string_view line(p, size * n);
    if (line.starts_with("HTTP/")) head.clear();   // (a proxy, or an early hint, may have answered before)
    head += line;
    return size * n;
}

class Net {
  public:
    Net() : multi_(curl.multi()) {
        (void)curl.multi_set(multi_, opt::multi_connections, 64L);
        (void)curl.multi_set(multi_, opt::multi_host_connections, 6L);   // as many as browsers make
    }

    int run() {
        for (;;) {
            int running = 0, left = 0;
            (void)curl.perform(multi_, &running);
            for (auto& [id, t] : going_) hand_on(*t);
            while (const Message* m = curl.read(multi_, &left))
                if (m->what == opt::done) over(m->easy, m->data.code);
            if (!out_.flush()) return 0;
            std::array<WaitFd, 2> also{{{STDIN_FILENO, 1, 0}, {STDOUT_FILENO, 4, 0}}};   // CURL_WAIT_POLLIN, CURL_WAIT_POLLOUT
            (void)curl.poll(multi_, also.data(), out_.waiting() ? 2 : 1, 30000, nullptr);
            if (!listen()) return 0;
        }
    }

  private:
    /// Read what the tab says; false: it is gone.
    [[nodiscard]] bool listen() {
        std::array<char, 65536> b;
        for (;;) {
            const auto n = ::read(STDIN_FILENO, b.data(), b.size());
            if (n == 0) return false;
            if (n < 0) {
                if (errno == EINTR) continue;
                if (errno != EAGAIN) return false;
                break;
            }
            in_.append(b.data(), static_cast<std::size_t>(n));
        }
        std::size_t at = 0;
        for (;;) {
            const std::size_t nl = in_.find('\n', at);
            if (nl == std::string::npos) break;
            std::size_t len = 0;
            (void)std::from_chars(in_.data() + at, in_.data() + nl, len);
            if (in_.size() - nl - 1 < len) break;
            ask(std::string_view(in_).substr(nl + 1, len));
            at = nl + 1 + len;
        }
        in_.erase(0, at);
        return true;
    }

    void ask(std::string_view m) {
        auto t = std::make_unique<Transfer>();
        std::string url, method = "GET";
        bool typed = false;
        while (!m.empty()) {
            const std::size_t nl = std::min(m.find('\n'), m.size());
            const std::string_view line = m.substr(0, nl);
            m.remove_prefix(std::min(nl + 1, m.size()));
            if (line.empty()) break;
            const std::size_t gap = std::min(line.find(' '), line.size());
            const std::string_view key = line.substr(0, gap);
            const std::string value(line.substr(std::min(gap + 1, line.size())));
            if (key == "id") t->id = std::strtol(value.c_str(), nullptr, 10);
            else if (key == "url") url = value;
            else if (key == "method") method = value;
            else if (key == "stream") t->stream = true;
            else if (key == "cancel") return cancel(std::strtol(value.c_str(), nullptr, 10));
            else if (key == "header") {
                typed = typed || value.starts_with("content-type");
                // (libcurl reads "NAME;" as a header that is there and empty)
                t->headers = curl.append(t->headers, value.ends_with(": ") ? (value.substr(0, value.size() - 2) + ";").c_str() : value.c_str());
            }
        }
        t->sent = m;
        t->headers = curl.append(t->headers, "Expect:");
        Easy* e = t->easy = curl.make();
        const auto set = [e](int o, auto v) { (void)curl.set(e, o, v); };
        set(opt::url, url.c_str());
        set(opt::protocols, static_cast<long>(opt::http_and_https));
        set(opt::no_signal, 1L);
        set(opt::accept_encoding, "");       // all it can undo
        set(opt::pipe_wait, 1L);             // rather a place on a connection that is being made than another one
        set(opt::tcp_keepalive, 1L);
        set(opt::dns_cache_timeout, 300L);
        set(opt::buffer_size, 262144L);
        set(opt::connect_timeout, 15L);
        set(opt::low_speed_limit, 1L);       // a minute without a byte is the end of it
        set(opt::low_speed_time, 60L);
        set(opt::error_buffer, t->why.data());
        set(opt::write_function, &take_body);
        set(opt::write_data, static_cast<void*>(t.get()));
        set(opt::header_function, &take_header);
        set(opt::header_data, static_cast<void*>(t.get()));
        set(opt::private_, static_cast<void*>(t.get()));
        if (method == "HEAD") set(opt::no_body, 1L);
        else if (!t->sent.empty() || method == "POST" || method == "PUT" || method == "PATCH") {
            set(opt::post, 1L);
            set(opt::post_fields, t->sent.data());
            set(opt::post_size_large, static_cast<std::int64_t>(t->sent.size()));
            if (!typed) t->headers = curl.append(t->headers, "content-type: application/x-www-form-urlencoded");
            set(opt::custom_request, method.c_str());
        } else if (method != "GET") set(opt::custom_request, method.c_str());
        set(opt::headers, t->headers);
        (void)curl.add(multi_, e);
        going_.insert_or_assign(t->id, std::move(t));
    }

    void cancel(long id) {
        const auto it = going_.find(id);
        if (it == going_.end()) return;
        (void)curl.remove(multi_, it->second->easy);
        going_.erase(it);
    }

    /// What has come of a body that is read as it comes.
    void hand_on(Transfer& t) {
        if (!t.stream || t.body.empty()) return;
        if (!t.told) out_.say('h', t.id, t.head);
        t.told = true;
        out_.say('d', t.id, t.body);
        t.body.clear();
    }

    void over(Easy* e, int code) {
        Transfer* t = nullptr;
        (void)curl.info(e, opt::info_private, &t);
        if (t == nullptr) return;
        if (!t->told) out_.say('h', t->id, t->head);
        if (!t->body.empty()) out_.say('d', t->id, t->body);
        out_.say('e', t->id, std::to_string(code) + " " + (code == 0 ? "" : t->why[0] != 0 ? t->why.data() : curl.why(code)));
        cancel(t->id);
    }

    Multi* multi_;
    std::map<long, std::unique_ptr<Transfer>> going_;
    std::string in_;
    Out out_;
};

} // namespace

int child() {
    if (!curl.open()) return 2;
    std::signal(SIGPIPE, SIG_IGN);
    for (const int fd : {STDIN_FILENO, STDOUT_FILENO}) (void)::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    const int rc = Net().run();
    std::_Exit(rc);   // (what is still going has nobody to go to)
}

#else

int child() { return 2; }

#endif

} // namespace eemacs::app::web_net
