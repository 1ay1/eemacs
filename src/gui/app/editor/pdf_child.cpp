// eemacs::app::pdf — the process that reads one PDF (pdf.hpp).

#include "editor/pdf.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>

#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <mayag/image/png.hpp>

extern char** environ;

namespace eemacs::app::pdf {

namespace {

constexpr int kMostPages = 20'000, kMostSide = 8000;

bool write_all(const void* data, std::size_t n) {
    const char* p = static_cast<const char*>(data);
    while (n > 0) {
        const ssize_t k = ::write(1, p, n);
        if (k <= 0) return false;
        p += k;
        n -= static_cast<std::size_t>(k);
    }
    return true;
}
void say(const std::string& head, const void* data, std::size_t n) {
    const std::string line = head + " " + std::to_string(n) + "\n";
    if (!write_all(line.data(), line.size()) || !write_all(data, n)) std::_Exit(0);   // (nobody listens any more)
}

class Bytes {
  public:
    void u32(std::size_t v) { put(static_cast<std::uint32_t>(v)); }
    void f32(double v) { put(static_cast<float>(v)); }
    void text(std::string_view s) { u32(s.size()); out.append(s); }
    std::string out;

  private:
    template <class T> void put(T v) {
        char b[sizeof v];
        std::memcpy(b, &v, sizeof v);
        out.append(b, sizeof v);
    }
};

struct Rect4 { double x1 = 0, y1 = 0, x2 = 0, y2 = 0; };
struct PageSize { double w = 0, h = 0; };
struct PageLink { Rect4 at{}; int page = -1; double y = 0; std::string to{}; };
struct Heading { int depth = 0, page = -1; double y = 0; bool open = false; std::string title{}; };
struct Mark { int index = 0, kind = 0; Rect4 at{}; unsigned ink = 0; std::string note{}, by{}; };   // kind: PopplerAnnotType's
struct Field { int id = 0, kind = 0; Rect4 at{}; bool on = false, fixed = false, lines = false, secret = false; std::string says{}; std::vector<std::string> choices{}; };   // kind: 1 a box, 2 one of several, 3 text, 4 a choice

/// What a request can carry that isn't a number comes as hexadecimal: no line ends, no spaces.
[[nodiscard]] std::string unhex(std::string_view s) {
    std::string out;
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0; };
    for (std::size_t i = 0; i + 1 < s.size(); i += 2) out += static_cast<char>(digit(s[i]) << 4 | digit(s[i + 1]));
    return out;
}

/// Dark pages: light and dark change places, a colour keeps its hue.
void darken(std::vector<std::uint8_t>& p) {
    for (std::size_t i = 0; i + 3 < p.size(); i += 4) {
        const int turn = 255 - std::max({p[i], p[i + 1], p[i + 2]}) - std::min({p[i], p[i + 1], p[i + 2]});
        for (std::size_t c = 0; c < 3; ++c) p[i + c] = static_cast<std::uint8_t>(26 + (p[i + c] + turn) * 214 / 255);   // (never quite black, nor glaring)
    }
}
/// `p`, w wide and h high, turned a quarter to the right `turns` times.
[[nodiscard]] std::vector<std::uint8_t> turned(const std::vector<std::uint8_t>& p, int w, int h, int turns) {
    std::vector<std::uint8_t> out(p.size());
    const int ow = turns % 2 ? h : w;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int nx = turns == 1 ? h - 1 - y : turns == 2 ? w - 1 - x : y, ny = turns == 1 ? x : turns == 2 ? h - 1 - y : w - 1 - x;
            std::memcpy(out.data() + (static_cast<std::size_t>(ny) * static_cast<std::size_t>(ow) + static_cast<std::size_t>(nx)) * 4, p.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4, 4);
        }
    return out;
}

[[nodiscard]] std::size_t letter(std::string_view s, std::size_t i) {   // the bytes of the character at `i`
    std::size_t n = 1;
    while (i + n < s.size() && (static_cast<unsigned char>(s[i + n]) & 0xC0) == 0x80) ++n;
    return n;
}

/// What reads the document.
class Source {
  public:
    virtual ~Source() = default;
    virtual std::vector<PageSize> sizes() = 0;
    virtual std::vector<std::uint8_t> draw(int page, int w, int h) = 0;   // RGBA; empty: it couldn't
    /// Its characters and a box for each; the links.
    virtual void words(int page, std::string& text, std::vector<Rect4>& boxes, std::vector<PageLink>& links) = 0;
    // what only the library can
    virtual std::vector<std::uint8_t> part(int, Rect4, int, int) { return {}; }   // `at` of the page, in points
    virtual std::vector<std::string> labels() { return {}; }                       // empty: they are 1, 2, 3
    virtual std::vector<Heading> outline() { return {}; }
    virtual std::vector<Mark> marks(int) { return {}; }
    virtual int add_mark(int, int, unsigned, const std::string&, const std::vector<Rect4>&) { return -1; }   // its place among the page's
    virtual bool drop_mark(int, int) { return false; }
    virtual bool note_mark(int, int, const std::string&) { return false; }
    virtual std::vector<Field> fields(int) { return {}; }
    virtual bool fill(int, int, const std::string&) { return false; }
    virtual std::string shut() { return "The poppler library is needed to change a PDF"; }   // why it can't be written; "": it can
    virtual std::string save() { return shut(); }                                  // "": it did
    virtual std::string about() { return {}; }                                     // lines of "Name\tvalue"
    virtual std::vector<std::string> attached() { return {}; }
    virtual std::string extract(int, const std::string&) { return "It can't be saved"; }
};

// ── Poppler's C library ─────────────────────────────────────────────────
//
// The few functions used, and the public structs they fill, as poppler-glib.so.8
// has had them since 2012.

class Library final : public Source {
    struct LinkMapping { Rect4 area; void* action; };
    struct List { void* data; List* next; List* prev; };
    struct Action { int type; char* title; void* value; };   // goto: a Dest; uri: its text
    struct Dest { int type; int page_num; double left, bottom, right, top, zoom; char* named_dest; unsigned change; };
    struct Error { std::uint32_t domain; int code; char* message; };
    struct Ink { std::uint16_t r, g, b; };
    struct Quad { double x1, y1, x2, y2, x3, y3, x4, y4; };
    static constexpr int kGoto = 2, kUri = 5, kNamed = 9;
    static constexpr int kEncrypted = 1, kLinkMark = 2, kPopup = 16, kWidget = 20;

    template <class F> bool take(F& f, const char* name) {
        for (void* so : so_)
            if (so != nullptr)
                if (void* p = ::dlsym(so, name)) { f = reinterpret_cast<F>(p); return true; }
        return false;
    }

  public:
    /// `why` "locked": it wants a password, or another one.
    static std::unique_ptr<Library> open(const char* file, const char* password, std::string& why) {
        auto l = std::unique_ptr<Library>(new Library);
        static constexpr std::array<std::array<const char*, 2>, 5> kNames{{{"libpoppler-glib.so.8", "libpoppler-glib.8.dylib"},
                                                                          {"libcairo.so.2", "libcairo.2.dylib"},
                                                                          {"libgobject-2.0.so.0", "libgobject-2.0.0.dylib"},
                                                                          {"libglib-2.0.so.0", "libglib-2.0.0.dylib"},
                                                                          {"libpoppler-glib.so", "libpoppler-glib.dylib"}}};
        for (std::size_t i = 0; i < kNames.size(); ++i) {
            if (i == 4 && l->so_[0] != nullptr) break;
            for (const char* n : kNames[i]) if ((l->so_[i] = ::dlopen(n, RTLD_NOW | RTLD_GLOBAL)) != nullptr) break;
        }
        const bool all = l->take(l->to_uri_, "g_filename_to_uri") && l->take(l->open_, "poppler_document_new_from_file") && l->take(l->count_, "poppler_document_get_n_pages") &&
                         l->take(l->page_, "poppler_document_get_page") && l->take(l->size_, "poppler_page_get_size") && l->take(l->render_, "poppler_page_render") &&
                         l->take(l->text_, "poppler_page_get_text") && l->take(l->layout_, "poppler_page_get_text_layout") && l->take(l->links_, "poppler_page_get_link_mapping") &&
                         l->take(l->links_free_, "poppler_page_free_link_mapping") && l->take(l->named_, "poppler_document_find_dest") && l->take(l->dest_free_, "poppler_dest_free") &&
                         l->take(l->unref_, "g_object_unref") && l->take(l->free_, "g_free") && l->take(l->surface_, "cairo_image_surface_create") && l->take(l->cairo_, "cairo_create") &&
                         l->take(l->scale_, "cairo_scale") && l->take(l->rgb_, "cairo_set_source_rgb") && l->take(l->paint_, "cairo_paint") && l->take(l->flush_, "cairo_surface_flush") &&
                         l->take(l->data_, "cairo_image_surface_get_data") && l->take(l->stride_, "cairo_image_surface_get_stride") && l->take(l->cairo_free_, "cairo_destroy") &&
                         l->take(l->surface_free_, "cairo_surface_destroy");
        if (!all) return nullptr;
        l->extras();
        l->file_ = file;
        if (password != nullptr) l->password_ = password;
        Error* e = nullptr;
        char* uri = l->to_uri_(file, nullptr, nullptr);
        l->doc_ = uri != nullptr ? l->open_(uri, password, &e) : nullptr;
        if (l->doc_ == nullptr) why = e != nullptr && e->code == kEncrypted ? "locked" : e != nullptr && e->message != nullptr ? e->message : "It can't be read";
        l->free_(uri);
        return l;
    }
    [[nodiscard]] bool ok() const { return doc_ != nullptr; }

    std::vector<PageSize> sizes() override {
        std::vector<PageSize> out(static_cast<std::size_t>(std::clamp(count_(doc_), 0, kMostPages)));
        labels_.clear();
        bool own = false;
        for (std::size_t i = 0; i < out.size(); ++i)
            if (void* p = page_(doc_, static_cast<int>(i))) {
                size_(p, &out[i].w, &out[i].h);
                labels_.push_back(label_ ? taken(label_(p)) : std::string());
                own |= !labels_.back().empty() && labels_.back() != std::to_string(i + 1);
                unref_(p);
            } else labels_.emplace_back();
        if (!own) labels_.clear();
        sizes_ = out;
        return out;
    }
    std::vector<std::string> labels() override { return labels_; }
    std::vector<std::uint8_t> draw(int page, int w, int h) override {
        const PageSize s = sizes_[static_cast<std::size_t>(page)];
        return part(page, {0, 0, s.w, s.h}, w, h);
    }
    std::vector<std::uint8_t> part(int page, Rect4 at, int w, int h) override {
        void* p = page_(doc_, page);
        if (p == nullptr) return {};
        void* surface = surface_(1, w, h);   // CAIRO_FORMAT_RGB24
        void* c = cairo_(surface);
        rgb_(c, 1, 1, 1);
        paint_(c);
        scale_(c, w / std::max(1.0, at.x2 - at.x1), h / std::max(1.0, at.y2 - at.y1));
        if (move_ && (at.x1 != 0 || at.y1 != 0)) move_(c, -at.x1, -at.y1);
        render_(p, c);
        flush_(surface);
        std::vector<std::uint8_t> out;
        const unsigned char* from = data_(surface);
        if (from != nullptr) {
            const auto stride = static_cast<std::size_t>(stride_(surface)), wide = static_cast<std::size_t>(w);
            out.resize(wide * static_cast<std::size_t>(h) * 4);
            for (std::size_t y = 0; y < static_cast<std::size_t>(h); ++y) {
                const unsigned char* row = from + y * stride;
                std::uint8_t* to = out.data() + y * wide * 4;
                for (std::size_t x = 0; x < wide; ++x) {
                    std::uint32_t v;
                    std::memcpy(&v, row + x * 4, 4);
                    to[x * 4] = static_cast<std::uint8_t>(v >> 16), to[x * 4 + 1] = static_cast<std::uint8_t>(v >> 8), to[x * 4 + 2] = static_cast<std::uint8_t>(v), to[x * 4 + 3] = 255;
                }
            }
        }
        cairo_free_(c);
        surface_free_(surface);
        unref_(p);
        return out;
    }
    void words(int page, std::string& text, std::vector<Rect4>& boxes, std::vector<PageLink>& links) override {
        void* p = page_(doc_, page);
        if (p == nullptr) return;
        if (char* t = text_(p)) { text = t; free_(t); }
        Rect4* r = nullptr;
        unsigned n = 0;
        if (layout_(p, &r, &n) != 0 && r != nullptr) { boxes.assign(r, r + n); free_(r); }
        const PageSize s = sizes_[static_cast<std::size_t>(page)];
        List* all = links_(p);
        for (List* l = all; l != nullptr && links.size() < 5000; l = l->next) {
            const auto* m = static_cast<const LinkMapping*>(l->data);
            const auto* a = static_cast<const Action*>(m->action);
            if (a == nullptr || a->value == nullptr) continue;
            PageLink k{.at = flipped(m->area, s)};
            if (a->type == kUri) k.to = static_cast<const char*>(a->value);
            else if (a->type == kGoto) {
                std::tie(k.page, k.y) = place(static_cast<const Dest*>(a->value));
                if (k.page < 0) continue;
            } else continue;
            links.push_back(std::move(k));
        }
        if (all != nullptr) links_free_(all);
        unref_(p);
    }

    std::vector<Heading> outline() override {
        std::vector<Heading> out;
        if (index_ && index_free_ && index_child_ && index_open_ && index_action_ && index_next_ && action_free_) headings(index_(doc_), 0, out);
        return out;
    }

    std::vector<Mark> marks(int page) override {
        std::vector<Mark> out;
        each_mark(page, [&](int i, const LinkMapping& m, void*) {
            const int kind = mark_kind_(m.action);
            if (kind == kLinkMark || kind == kPopup || kind == kWidget) return true;
            Mark k{.index = i, .kind = kind, .at = flipped(m.area, sizes_[static_cast<std::size_t>(page)])};
            k.note = taken(mark_note_(m.action));
            if (Ink* c = mark_ink_(m.action)) { k.ink = static_cast<unsigned>(c->r >> 8) << 16 | static_cast<unsigned>(c->g >> 8) << 8 | static_cast<unsigned>(c->b >> 8); free_(c); }
            else k.ink = 0xFFD400;
            if (mark_by_ && is_a_ && markup_type_ && is_a_(m.action, markup_type_()) != 0) k.by = taken(mark_by_(m.action));
            out.push_back(std::move(k));
            return out.size() < 2000;
        });
        return out;
    }
    int add_mark(int page, int kind, unsigned ink, const std::string& note, const std::vector<Rect4>& on) override {
        auto* make = kind == 9 ? highlight_ : kind == 10 ? underline_ : kind == 12 ? strike_ : nullptr;
        if (on.empty() || !add_ || !mark_set_ink_ || !mark_set_note_ || (kind == 1 ? !note_new_ : !make || !array_ || !array_add_ || !array_free_)) return -1;
        void* p = page_(doc_, page);
        if (p == nullptr) return -1;
        const PageSize s = sizes_[static_cast<std::size_t>(page)];
        Rect4 all = flipped(on[0], s);
        for (const auto& r : on) { const Rect4 f = flipped(r, s); all = {std::min(all.x1, f.x1), std::min(all.y1, f.y1), std::max(all.x2, f.x2), std::max(all.y2, f.y2)}; }
        void* mark = nullptr;
        if (kind == 1) mark = note_new_(doc_, &all);
        else {
            void* quads = array_(0, 0, sizeof(Quad));
            for (const auto& r : on) {
                const Rect4 f = flipped(r, s);
                const Quad q{f.x1, f.y2, f.x2, f.y2, f.x1, f.y1, f.x2, f.y1};
                array_add_(quads, &q, 1);
            }
            mark = make(doc_, &all, quads);
            array_free_(quads, 1);
        }
        int at = -1;
        if (mark != nullptr) {
            const Ink c{static_cast<std::uint16_t>((ink >> 16 & 255) * 257), static_cast<std::uint16_t>((ink >> 8 & 255) * 257), static_cast<std::uint16_t>((ink & 255) * 257)};
            mark_set_ink_(mark, &c);
            if (!note.empty()) mark_set_note_(mark, note.c_str());
            add_(p, mark);
            unref_(mark);
            each_mark(page, [&](int i, const LinkMapping&, void*) { at = i; return true; });   // (the last)
        }
        unref_(p);
        return at;
    }
    bool drop_mark(int page, int index) override {
        bool done = false;
        if (drop_) each_mark(page, [&](int i, const LinkMapping& m, void* p) { if (i == index) drop_(p, m.action), done = true; return !done; });
        return done;
    }
    bool note_mark(int page, int index, const std::string& note) override {
        bool done = false;
        if (mark_set_note_) each_mark(page, [&](int i, const LinkMapping& m, void*) { if (i == index) mark_set_note_(m.action, note.c_str()), done = true; return !done; });
        return done;
    }

    std::vector<Field> fields(int page) override {
        std::vector<Field> out;
        each_field(page, [&](const LinkMapping& m) {
            void* f = m.action;
            Field k{.id = field_id_(f), .kind = field_kind_(f), .at = flipped(m.area, sizes_[static_cast<std::size_t>(page)])};
            k.fixed = field_fixed_(f) != 0;
            if (k.kind == 1) {
                const int button = button_kind_(f);   // 0 push, 1 check, 2 radio
                if (button == 0) return true;
                k.kind = button, k.on = button_on_(f) != 0;
            } else if (k.kind == 2) k.kind = 3, k.says = taken(text_get_(f)), k.lines = text_kind_(f) == 1, k.secret = text_secret_(f) != 0;
            else if (k.kind == 3) {
                k.kind = 4;
                for (int i = 0, n = std::min(choice_count_(f), 2000); i < n; ++i) {
                    k.choices.push_back(taken(choice_item_(f, i)));
                    if (choice_on_(f, i) != 0) k.says = k.choices.back();
                }
            } else return true;   // (a signature)
            out.push_back(std::move(k));
            return out.size() < 2000;
        });
        return out;
    }
    bool fill(int page, int id, const std::string& to) override {
        bool done = false;
        each_field(page, [&](const LinkMapping& m) {
            void* f = m.action;
            if (field_id_(f) != id || field_fixed_(f) != 0) return true;
            const int kind = field_kind_(f);
            if (kind == 1) button_set_(f, to == "1" ? 1 : 0), done = true;
            else if (kind == 2) text_set_(f, to.c_str()), done = true;
            else if (kind == 3)
                for (int i = 0, n = choice_count_(f); i < n && !done; ++i)
                    if (taken(choice_item_(f, i)) == to) choice_none_(f), choice_pick_(f, i), done = true;
            return false;
        });
        return done;
    }

    std::string shut() override {
        if (!save_) return "This poppler can't write PDFs";
        char* real = ::realpath(file_.c_str(), nullptr);
        if (real == nullptr) return "The file is gone";
        const std::string to = real;
        std::free(real);
        if (::access(to.c_str(), W_OK) != 0) return "The file is read-only";
        return ::access(to.substr(0, to.rfind('/') + 1).c_str(), W_OK) != 0 ? "Its folder can't be written to" : "";
    }
    /// A new file beside it takes its place once it is whole: a full disk, a
    /// crash, and the old one is still there.
    std::string save() override {
        if (const std::string why = shut(); !why.empty()) return why;
        char* real = ::realpath(file_.c_str(), nullptr);
        if (real == nullptr) return "The file is gone";
        const std::string to = real;
        std::free(real);
        const std::string folder = to.substr(0, to.rfind('/') + 1), fresh = folder + ".eemacs-" + std::to_string(::getpid()) + ".pdf";
        Error* e = nullptr;
        char* uri = to_uri_(fresh.c_str(), nullptr, nullptr);
        bool good = uri != nullptr && save_(doc_, uri, &e) != 0;
        free_(uri);
        struct stat st{};
        if (const int fd = good ? ::open(fresh.c_str(), O_RDONLY | O_CLOEXEC) : -1; fd >= 0) {
            good = ::fsync(fd) == 0 && ::fstat(fd, &st) == 0 && ended(fd, st.st_size);
            if (::stat(to.c_str(), &st) == 0) (void)::fchmod(fd, st.st_mode & 07777);
            ::close(fd);
        } else good = false;
        if (good && pages_in(fresh) == count_(doc_) && ::rename(fresh.c_str(), to.c_str()) == 0) {
            // Read anew: what was filled in is drawn by poppler's own hand from now
            // on, and the next save would put that where a button's on and off were.
            char* now = to_uri_(to.c_str(), nullptr, nullptr);
            if (void* doc = now != nullptr ? open_(now, password_ ? password_->c_str() : nullptr, nullptr) : nullptr) unref_(std::exchange(doc_, doc));
            free_(now);
            return {};
        }
        ::unlink(fresh.c_str());
        return e != nullptr && e->message != nullptr ? e->message : "It couldn't be written. The disk may be full";
    }
    /// Poppler says it wrote a file even when the disk was full halfway. One that is
    /// whole ends by saying where its table is, and the table is there.
    static bool ended(int fd, off_t size) {
        std::array<char, 1024> buf{};
        const off_t from = std::max<off_t>(0, size - static_cast<off_t>(buf.size()));
        const ssize_t n = ::pread(fd, buf.data(), buf.size(), from);
        const std::string_view tail(buf.data(), n > 0 ? static_cast<std::size_t>(n) : 0);
        const auto says = tail.rfind("startxref");
        if (says == std::string_view::npos || tail.find("%%EOF", says) == std::string_view::npos) return false;
        const long long at = std::atoll(std::string(tail.substr(says + 9)).c_str());
        std::array<char, 32> there{};
        if (at <= 0 || at >= size || ::pread(fd, there.data(), there.size() - 1, static_cast<off_t>(at)) <= 0) return false;
        const std::string_view table(there.data());
        return table.starts_with("xref") || (table[0] >= '0' && table[0] <= '9' && table.contains(" obj"));
    }
    int pages_in(const std::string& file) {   // -1: it can't be read
        char* uri = to_uri_(file.c_str(), nullptr, nullptr);
        void* doc = uri != nullptr ? open_(uri, password_ ? password_->c_str() : nullptr, nullptr) : nullptr;
        free_(uri);
        const int n = doc != nullptr ? count_(doc) : -1;
        if (doc != nullptr) unref_(doc);
        return n;
    }

    std::string about() override {
        std::string out;
        const auto line = [&](const char* name, std::string v) {
            for (char& c : v) if (c == '\n' || c == '\t' || c == '\r') c = ' ';
            if (!v.empty()) out += std::string(name) + "\t" + v + "\n";
        };
        const auto ask = [&](const char* name, const char* f) { char* (*get)(void*) = nullptr; if (take(get, f)) line(name, taken(get(doc_))); };
        ask("Title", "poppler_document_get_title"), ask("Author", "poppler_document_get_author"), ask("Subject", "poppler_document_get_subject");
        ask("Keywords", "poppler_document_get_keywords"), ask("Made with", "poppler_document_get_creator"), ask("Written by", "poppler_document_get_producer");
        for (const auto& [name, f] : {std::pair{"Created", "poppler_document_get_creation_date"}, std::pair{"Changed", "poppler_document_get_modification_date"}}) {
            std::time_t (*get)(void*) = nullptr;
            const std::time_t t = take(get, f) ? get(doc_) : -1;
            char b[64];
            if (std::tm tm{}; t > 0 && ::localtime_r(&t, &tm) != nullptr && std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", &tm) > 0) line(name, b);
        }
        ask("Format", "poppler_document_get_pdf_version_string");
        line("Pages", std::to_string(sizes_.size()));
        if (!sizes_.empty()) {
            char b[96];
            std::snprintf(b, sizeof b, "%.0f × %.0f mm", sizes_[0].w * 25.4 / 72, sizes_[0].h * 25.4 / 72);
            line("Page size", b);
        }
        void* (*info)(void*) = nullptr; int (*scan)(void*, int, void**) = nullptr; const char* (*name)(void*) = nullptr; int (*next)(void*) = nullptr; void (*done)(void*) = nullptr;
        if (take(info, "poppler_font_info_new") && take(scan, "poppler_font_info_scan") && take(name, "poppler_fonts_iter_get_name") && take(next, "poppler_fonts_iter_next") && take(done, "poppler_fonts_iter_free")) {
            void* fi = info(doc_);
            void* it = nullptr;
            std::vector<std::string> fonts;
            if (scan(fi, 200, &it) != 0 && it != nullptr) {   // (its first pages: a long book's would take seconds)
                do if (const char* n = name(it); n != nullptr && std::ranges::find(fonts, n) == fonts.end()) fonts.emplace_back(n); while (next(it) != 0 && fonts.size() < 40);
                done(it);
            }
            unref_(fi);
            std::string all;
            for (const auto& f : fonts) all += (all.empty() ? "" : ", ") + f;
            line("Fonts", all);
        }
        return out;
    }
    std::vector<std::string> attached() override {
        std::vector<std::string> out;
        each_attached([&](int, void* a) { const char* n = attached_name_(a); out.emplace_back(n != nullptr ? n : "attachment"); });
        return out;
    }
    std::string extract(int index, const std::string& to) override {
        std::string why = "It can't be saved";
        each_attached([&](int i, void* a) {
            Error* e = nullptr;
            if (i == index) why = attached_save_(a, to.c_str(), &e) != 0 ? std::string() : e != nullptr && e->message != nullptr ? std::string(e->message) : why;
        });
        return why;
    }

  private:
    [[nodiscard]] std::string taken(char* s) const { std::string out = s != nullptr ? s : ""; free_(s); return out; }
    [[nodiscard]] static Rect4 flipped(const Rect4& r, PageSize s) { return {std::min(r.x1, r.x2), s.h - std::max(r.y1, r.y2), std::max(r.x1, r.x2), s.h - std::min(r.y1, r.y2)}; }   // (theirs go up from the bottom)
    [[nodiscard]] std::pair<int, double> place(const Dest* d) {
        Dest* found = d->type == kNamed && d->named_dest != nullptr ? named_(doc_, d->named_dest) : nullptr;
        if (found != nullptr) d = found;
        std::pair<int, double> out{d->page_num - 1, 0.0};
        if (out.first >= static_cast<int>(sizes_.size())) out.first = -1;
        if (out.first >= 0 && d->top > 0) out.second = std::max(0.0, sizes_[static_cast<std::size_t>(out.first)].h - d->top);
        if (found != nullptr) dest_free_(found);
        return out;
    }
    void headings(void* it, int depth, std::vector<Heading>& out) {
        if (it == nullptr) return;
        do {
            Heading h{.depth = depth, .open = index_open_(it) != 0};
            if (auto* a = static_cast<Action*>(index_action_(it))) {
                if (a->title != nullptr) h.title = a->title;
                if (a->type == kGoto && a->value != nullptr) std::tie(h.page, h.y) = place(static_cast<const Dest*>(a->value));
                action_free_(a);
            }
            out.push_back(std::move(h));
            if (depth < 24) headings(index_child_(it), depth + 1, out);
        } while (out.size() < 30'000 && index_next_(it) != 0);
        index_free_(it);
    }
    template <class F> void each_mark(int page, F f) {
        void* p = marks_ && marks_free_ && mark_kind_ && mark_note_ && mark_ink_ ? page_(doc_, page) : nullptr;
        if (p == nullptr) return;
        List* all = marks_(p);
        int i = 0;
        for (List* l = all; l != nullptr; l = l->next) if (!f(i++, *static_cast<const LinkMapping*>(l->data), p)) break;
        if (all != nullptr) marks_free_(all);
        unref_(p);
    }
    template <class F> void each_field(int page, F f) {
        void* p = forms_ ? page_(doc_, page) : nullptr;
        if (p == nullptr) return;
        List* all = fields_(p);
        for (List* l = all; l != nullptr; l = l->next) if (!f(*static_cast<const LinkMapping*>(l->data))) break;
        if (all != nullptr) fields_free_(all);
        unref_(p);
    }
    template <class F> void each_attached(F f) {
        if (!attached_ || !attached_name_ || !attached_save_) return;
        int i = 0;
        for (List* l = attached_(doc_); l != nullptr; l = l->next) f(i++, l->data), unref_(l->data);   // (the few cells of the list stay)
    }
    /// What an old Poppler may lack: without it that one thing isn't offered.
    void extras() {
        take(label_, "poppler_page_get_label"), take(move_, "cairo_translate");
        take(index_, "poppler_index_iter_new"), take(index_free_, "poppler_index_iter_free"), take(index_child_, "poppler_index_iter_get_child"), take(index_open_, "poppler_index_iter_is_open");
        take(index_action_, "poppler_index_iter_get_action"), take(index_next_, "poppler_index_iter_next"), take(action_free_, "poppler_action_free");
        take(marks_, "poppler_page_get_annot_mapping"), take(marks_free_, "poppler_page_free_annot_mapping"), take(mark_kind_, "poppler_annot_get_annot_type"), take(mark_note_, "poppler_annot_get_contents");
        take(mark_ink_, "poppler_annot_get_color"), take(mark_by_, "poppler_annot_markup_get_label"), take(markup_type_, "poppler_annot_markup_get_type"), take(is_a_, "g_type_check_instance_is_a");
        take(mark_set_ink_, "poppler_annot_set_color"), take(mark_set_note_, "poppler_annot_set_contents"), take(add_, "poppler_page_add_annot"), take(drop_, "poppler_page_remove_annot");
        take(note_new_, "poppler_annot_text_new"), take(highlight_, "poppler_annot_text_markup_new_highlight"), take(underline_, "poppler_annot_text_markup_new_underline"), take(strike_, "poppler_annot_text_markup_new_strikeout");
        take(array_, "g_array_new"), take(array_add_, "g_array_append_vals"), take(array_free_, "g_array_free"), take(save_, "poppler_document_save");
        take(attached_, "poppler_document_get_attachments"), take(attached_name_, "poppler_attachment_get_name"), take(attached_save_, "poppler_attachment_save");
        forms_ = take(fields_, "poppler_page_get_form_field_mapping") && take(fields_free_, "poppler_page_free_form_field_mapping") && take(field_id_, "poppler_form_field_get_id") &&
                 take(field_kind_, "poppler_form_field_get_field_type") && take(field_fixed_, "poppler_form_field_is_read_only") && take(button_kind_, "poppler_form_field_button_get_button_type") &&
                 take(button_on_, "poppler_form_field_button_get_state") && take(button_set_, "poppler_form_field_button_set_state") && take(text_kind_, "poppler_form_field_text_get_text_type") &&
                 take(text_get_, "poppler_form_field_text_get_text") && take(text_set_, "poppler_form_field_text_set_text") && take(text_secret_, "poppler_form_field_text_is_password") &&
                 take(choice_count_, "poppler_form_field_choice_get_n_items") && take(choice_item_, "poppler_form_field_choice_get_item") && take(choice_on_, "poppler_form_field_choice_is_item_selected") &&
                 take(choice_pick_, "poppler_form_field_choice_select_item") && take(choice_none_, "poppler_form_field_choice_unselect_all");
    }

    std::array<void*, 5>  so_{};
    void*                 doc_ = nullptr;
    std::string           file_;
    std::optional<std::string> password_;
    std::vector<PageSize> sizes_;
    std::vector<std::string> labels_;
    bool                  forms_ = false;
    char* (*label_)(void*) = nullptr;
    void (*move_)(void*, double, double) = nullptr;
    void* (*index_)(void*) = nullptr;
    void (*index_free_)(void*) = nullptr;
    void* (*index_child_)(void*) = nullptr;
    int (*index_open_)(void*) = nullptr;
    void* (*index_action_)(void*) = nullptr;
    int (*index_next_)(void*) = nullptr;
    void (*action_free_)(void*) = nullptr;
    List* (*marks_)(void*) = nullptr;
    void (*marks_free_)(List*) = nullptr;
    int (*mark_kind_)(void*) = nullptr;
    char* (*mark_note_)(void*) = nullptr;
    Ink* (*mark_ink_)(void*) = nullptr;
    char* (*mark_by_)(void*) = nullptr;
    std::size_t (*markup_type_)() = nullptr;
    int (*is_a_)(void*, std::size_t) = nullptr;
    void (*mark_set_ink_)(void*, const Ink*) = nullptr;
    void (*mark_set_note_)(void*, const char*) = nullptr;
    void (*add_)(void*, void*) = nullptr;
    void (*drop_)(void*, void*) = nullptr;
    void* (*note_new_)(void*, Rect4*) = nullptr;
    void* (*highlight_)(void*, Rect4*, void*) = nullptr;
    void* (*underline_)(void*, Rect4*, void*) = nullptr;
    void* (*strike_)(void*, Rect4*, void*) = nullptr;
    void* (*array_)(int, int, unsigned) = nullptr;
    void* (*array_add_)(void*, const void*, unsigned) = nullptr;
    char* (*array_free_)(void*, int) = nullptr;
    int (*save_)(void*, const char*, Error**) = nullptr;
    List* (*attached_)(void*) = nullptr;
    const char* (*attached_name_)(void*) = nullptr;
    int (*attached_save_)(void*, const char*, Error**) = nullptr;
    List* (*fields_)(void*) = nullptr;
    void (*fields_free_)(List*) = nullptr;
    int (*field_id_)(void*) = nullptr;
    int (*field_kind_)(void*) = nullptr;
    int (*field_fixed_)(void*) = nullptr;
    int (*button_kind_)(void*) = nullptr;
    int (*button_on_)(void*) = nullptr;
    void (*button_set_)(void*, int) = nullptr;
    int (*text_kind_)(void*) = nullptr;
    char* (*text_get_)(void*) = nullptr;
    void (*text_set_)(void*, const char*) = nullptr;
    int (*text_secret_)(void*) = nullptr;
    int (*choice_count_)(void*) = nullptr;
    char* (*choice_item_)(void*, int) = nullptr;
    int (*choice_on_)(void*, int) = nullptr;
    void (*choice_pick_)(void*, int) = nullptr;
    void (*choice_none_)(void*) = nullptr;
    char* (*to_uri_)(const char*, const char*, void*) = nullptr;
    void* (*open_)(const char*, const char*, void*) = nullptr;
    int (*count_)(void*) = nullptr;
    void* (*page_)(void*, int) = nullptr;
    void (*size_)(void*, double*, double*) = nullptr;
    void (*render_)(void*, void*) = nullptr;
    char* (*text_)(void*) = nullptr;
    int (*layout_)(void*, Rect4**, unsigned*) = nullptr;
    List* (*links_)(void*) = nullptr;
    void (*links_free_)(List*) = nullptr;
    Dest* (*named_)(void*, const char*) = nullptr;
    void (*dest_free_)(Dest*) = nullptr;
    void (*unref_)(void*) = nullptr;
    void (*free_)(void*) = nullptr;
    void* (*surface_)(int, int, int) = nullptr;
    void* (*cairo_)(void*) = nullptr;
    void (*scale_)(void*, double, double) = nullptr;
    void (*rgb_)(void*, double, double, double) = nullptr;
    void (*paint_)(void*) = nullptr;
    void (*flush_)(void*) = nullptr;
    unsigned char* (*data_)(void*) = nullptr;
    int (*stride_)(void*) = nullptr;
    void (*cairo_free_)(void*) = nullptr;
    void (*surface_free_)(void*) = nullptr;
};

// ── Poppler's programs ──────────────────────────────────────────────────

[[nodiscard]] std::optional<std::string> run(std::vector<std::string> args) {
    int out[2];
    if (::pipe(out) != 0) return std::nullopt;
    posix_spawn_file_actions_t fa;
    ::posix_spawn_file_actions_init(&fa);
    ::posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    ::posix_spawn_file_actions_adddup2(&fa, out[1], 1);
    ::posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    ::posix_spawn_file_actions_addclose(&fa, out[0]);
    if (out[1] != 1) ::posix_spawn_file_actions_addclose(&fa, out[1]);
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    const int rc = ::posix_spawnp(&pid, argv[0], &fa, nullptr, argv.data(), environ);
    ::posix_spawn_file_actions_destroy(&fa);
    ::close(out[1]);
    std::string s;
    if (rc == 0) {
        std::vector<char> b(1 << 16);
        for (ssize_t n; (n = ::read(out[0], b.data(), b.size())) > 0 && s.size() < 400'000'000;) s.append(b.data(), static_cast<std::size_t>(n));
    }
    ::close(out[0]);
    if (rc != 0) return std::nullopt;
    int status = 0;
    ::waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) return std::nullopt;
    return s;
}

class Programs final : public Source {
  public:
    explicit Programs(std::string file) : file_(std::move(file)) {}
    std::vector<PageSize> sizes() override {
        std::vector<PageSize> out;
        const auto s = run({"pdfinfo", "-f", "1", "-l", std::to_string(kMostPages), file_});
        for (std::size_t i = 0; s && i < s->size();) {   // "Page    3 size:  612 x 792 pts (letter)", "Page    3 rot:   90"
            const std::size_t e = std::min(s->find('\n', i), s->size());
            const std::string line = s->substr(i, e - i);
            i = e + 1;
            int n = 0;
            double w = 0, h = 0;
            if (std::sscanf(line.c_str(), "Page %d size: %lf x %lf", &n, &w, &h) == 3) out.push_back({w, h});
            else if (std::sscanf(line.c_str(), "Page %d rot: %lf", &n, &w) == 2 && !out.empty() && std::fmod(std::abs(w), 180) == 90) std::swap(out.back().w, out.back().h);
        }
        return out;
    }
    std::vector<std::uint8_t> draw(int page, int w, int h) override {
        const std::string n = std::to_string(page + 1);
        const auto s = run({"pdftoppm", "-cropbox", "-f", n, "-l", n, "-scale-to-x", std::to_string(w), "-scale-to-y", std::to_string(h), file_});
        int pw = 0, ph = 0, most = 0, at = 0;
        if (!s || std::sscanf(s->c_str(), "P6 %d %d %d%n", &pw, &ph, &most, &at) != 3 || pw != w || ph != h) return {};
        const std::size_t from = static_cast<std::size_t>(at) + 1, count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
        if (s->size() < from + count * 3) return {};
        std::vector<std::uint8_t> out(count * 4, 255);
        for (std::size_t i = 0; i < count; ++i) std::memcpy(out.data() + i * 4, s->data() + from + i * 3, 3);
        return out;
    }
    std::vector<std::uint8_t> part(int page, Rect4 at, int w, int h) override {   // cut from the whole page, drawn as large
        const auto all = sizes();
        if (static_cast<std::size_t>(page) >= all.size() || at.x2 <= at.x1) return {};
        const double k = w / (at.x2 - at.x1);
        const int pw = static_cast<int>(std::lround(all[static_cast<std::size_t>(page)].w * k)), ph = static_cast<int>(std::lround(all[static_cast<std::size_t>(page)].h * k));
        const auto p = pw <= kMostSide && ph <= kMostSide ? draw(page, pw, ph) : std::vector<std::uint8_t>{};
        if (p.empty()) return {};
        std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 255);
        const int x0 = static_cast<int>(std::lround(at.x1 * k)), y0 = static_cast<int>(std::lround(at.y1 * k));
        for (int y = std::max(0, -y0); y < h && y + y0 < ph; ++y)
            for (int x = std::max(0, -x0); x < w && x + x0 < pw; ++x)
                std::memcpy(out.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4, p.data() + (static_cast<std::size_t>(y + y0) * static_cast<std::size_t>(pw) + static_cast<std::size_t>(x + x0)) * 4, 4);
        return out;
    }
    void words(int page, std::string& text, std::vector<Rect4>& boxes, std::vector<PageLink>&) override {
        const std::string n = std::to_string(page + 1);
        const auto s = run({"pdftotext", "-bbox", "-cropbox", "-f", n, "-l", n, file_, "-"});
        double under = -1;
        for (std::size_t i = 0; s && (i = s->find("<word ", i)) != std::string::npos;) {
            Rect4 r;
            int at = 0;
            if (std::sscanf(s->c_str() + i, "<word xMin=\"%lf\" yMin=\"%lf\" xMax=\"%lf\" yMax=\"%lf\">%n", &r.x1, &r.y1, &r.x2, &r.y2, &at) != 4 || at == 0) { i += 6; continue; }
            i += static_cast<std::size_t>(at);
            const std::size_t e = std::min(s->find("</word>", i), s->size());
            std::string word;
            for (std::size_t k = i; k < e; ++k) {
                static constexpr std::pair<std::string_view, char> kNamed[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
                const auto* it = std::ranges::find_if(kNamed, [&](const auto& p) { return (*s).compare(k, p.first.size(), p.first) == 0; });
                if (it != std::end(kNamed)) word += it->second, k += it->first.size() - 1;
                else word += (*s)[k];
            }
            i = e;
            if (!text.empty()) {   // a space between words, a line end between lines: as large as what is between them
                text += r.y1 > under ? '\n' : ' ';
                boxes.push_back({r.x1, r.y1, r.x1, r.y2});
            }
            under = (r.y1 + r.y2) / 2;
            int letters = 0;
            for (std::size_t k = 0; k < word.size(); k += letter(word, k)) ++letters;
            const double each = (r.x2 - r.x1) / std::max(1, letters);
            for (int k = 0; k < letters; ++k) boxes.push_back({r.x1 + each * k, r.y1, r.x1 + each * (k + 1), r.y2});
            text += word;
        }
    }

  private:
    std::string file_;
};

/// What is asked, a line at a time; nullopt: nobody asks any more.
class Asked {
  public:
    std::optional<std::string> line() {
        std::size_t e;
        std::array<char, 4096> buf{};
        while ((e = in_.find('\n')) == std::string::npos) {
            const ssize_t n = ::read(0, buf.data(), buf.size());
            if (n <= 0) return std::nullopt;
            in_.append(buf.data(), static_cast<std::size_t>(n));
        }
        std::string out = in_.substr(0, e);
        in_.erase(0, e + 1);
        return out;
    }

  private:
    std::string in_;
};

void put(Bytes& b, const Rect4& r) { b.f32(r.x1), b.f32(r.y1), b.f32(r.x2), b.f32(r.y2); }

/// Answer one request. `page` counts from 0; a drawing's first number is
/// page * 8 + its look (turns * 2 + dark), and comes back with it.
void answer(Source& source, const std::string& line, int pages) {
    std::array<std::string_view, 8> a{};
    std::size_t n = 0;
    for (std::string_view rest = line; n < a.size() && !rest.empty();) {
        const std::size_t e = n + 1 == a.size() ? rest.size() : std::min(rest.find(' '), rest.size());
        a[n++] = rest.substr(0, e);
        rest.remove_prefix(std::min(e + 1, rest.size()));
    }
    const auto num = [&](std::size_t i) { return std::atoi(std::string(a[i]).c_str()); };
    const auto real = [&](std::size_t i) { return std::atof(std::string(a[i]).c_str()); };
    const auto there = [&](int page) { return page >= 0 && page < pages; };
    const auto fits = [](int w, int h) { return w >= 1 && h >= 1 && w <= kMostSide && h <= kMostSide; };
    const std::string_view what = a[0];
    Bytes b;
    if (what == "draw" || what == "thumb") {
        const int page = num(1) / 8, look = num(1) % 8, w = num(2), h = num(3), turns = look / 2;
        if (!there(page) || !fits(w, h)) return;
        auto p = turns % 2 ? source.draw(page, h, w) : source.draw(page, w, h);
        if (turns != 0 && !p.empty()) p = turned(p, turns % 2 ? h : w, turns % 2 ? w : h, turns);
        if (look % 2) darken(p);
        say((what == "draw" ? "drawn " : "thumb ") + std::to_string(num(1)) + " " + std::to_string(w) + " " + std::to_string(h), p.data(), p.size());
    } else if (what == "part") {   // part CODE W H X1 Y1 X2 Y2
        const int page = num(1) / 8, w = num(2), h = num(3);
        if (!there(page) || !fits(w, h)) return;
        std::array<double, 4> at{real(4), real(5), real(6), std::atof(std::string(a[7]).c_str())};
        auto p = source.part(page, {at[0], at[1], at[2], at[3]}, w, h);
        if (num(1) % 2) darken(p);
        say("part " + std::to_string(num(1)) + " " + std::to_string(w) + " " + std::to_string(h), p.data(), p.size());
    } else if (what == "clip") {   // clip CODE DPI X1 Y1 X2 Y2: that part for the clipboard, turned as the page is, never dark
        const int page = num(1) / 8, turns = num(1) % 8 / 2;
        const Rect4 at{real(3), real(4), real(5), real(6)};
        const int w = static_cast<int>(std::lround((at.x2 - at.x1) * num(2) / 72)), h = static_cast<int>(std::lround((at.y2 - at.y1) * num(2) / 72));
        if (!there(page)) return;
        auto p = fits(w, h) ? source.part(page, at, w, h) : std::vector<std::uint8_t>{};
        if (turns != 0 && !p.empty()) p = turned(p, w, h, turns);
        const auto png = p.empty() ? p : mayag::imageio::encode_png(p, turns % 2 ? h : w, turns % 2 ? w : h);
        say("clip " + std::to_string(num(1)) + " 0 0", png.data(), png.size());
    } else if (what == "words") {
        const int page = num(1);
        if (!there(page)) return;
        std::string text;
        std::vector<Rect4> boxes;
        std::vector<PageLink> links;
        source.words(page, text, boxes, links);
        b.text(text);
        b.u32(boxes.size());
        for (const auto& r : boxes) put(b, r);
        b.u32(links.size());
        for (const auto& l : links) put(b, l.at), b.u32(static_cast<std::size_t>(l.page + 1)), b.f32(l.y), b.text(l.to);
        say("words " + std::to_string(page) + " 0 0", b.out.data(), b.out.size());
    } else if (what == "outline") {
        const auto all = source.outline();
        b.u32(all.size());
        for (const auto& h : all) b.u32(static_cast<std::size_t>(h.depth)), b.u32(static_cast<std::size_t>(h.page + 1)), b.f32(h.y), b.u32(h.open), b.text(h.title);
        say("outline 0 0 0", b.out.data(), b.out.size());
    } else if (what == "marks") {   // marks FROM COUNT: what is written on those pages, and their forms
        const int from = num(1), to = std::min(pages, from + std::clamp(num(2), 1, 200));
        if (!there(from)) return;
        for (int page = from; page < to; ++page) {
            const auto marks = source.marks(page);
            const auto fields = source.fields(page);
            b.u32(marks.size());
            for (const auto& m : marks) b.u32(static_cast<std::size_t>(m.index)), b.u32(static_cast<std::size_t>(m.kind)), put(b, m.at), b.u32(m.ink), b.text(m.note), b.text(m.by);
            b.u32(fields.size());
            for (const auto& f : fields) {
                b.u32(static_cast<std::size_t>(f.id)), b.u32(static_cast<std::size_t>(f.kind)), put(b, f.at);
                b.u32(static_cast<std::size_t>(f.on) | static_cast<std::size_t>(f.fixed) << 1 | static_cast<std::size_t>(f.lines) << 2 | static_cast<std::size_t>(f.secret) << 3);
                b.text(f.says), b.u32(f.choices.size());
                for (const auto& c : f.choices) b.text(c);
            }
        }
        say("marks " + std::to_string(from) + " " + std::to_string(to - from) + " 0", b.out.data(), b.out.size());
    } else if (what == "mark" || what == "mark+" || what == "save" || what == "unmark" || what == "note" || what == "fill") {   // (mark+: one of several, a "save" follows)
        const int page = num(1);
        bool done = false;
        std::string why = source.shut();   // (first: what can't be saved isn't changed here either)
        if (!why.empty()) {
        } else if (what == "save") done = true;
        else if (there(page) && what.starts_with("mark")) {   // mark PAGE KIND INK TEXT x1,y1,x2,y2;...
            std::vector<Rect4> on;
            const std::string boxes(a[5]);
            for (const char* s = boxes.c_str(); *s != 0 && on.size() < 5000;) {
                Rect4 r;
                int used = 0;
                if (std::sscanf(s, "%lf,%lf,%lf,%lf;%n", &r.x1, &r.y1, &r.x2, &r.y2, &used) != 4 || used == 0) break;
                on.push_back(r), s += used;
            }
            done = source.add_mark(page, num(2), static_cast<unsigned>(num(3)), unhex(a[4].substr(std::min<std::size_t>(1, a[4].size()))), on) >= 0;
        } else if (there(page) && what == "unmark") done = source.drop_mark(page, num(2));
        else if (there(page) && what == "note") done = source.note_mark(page, num(2), unhex(a[3]));
        else if (there(page)) done = source.fill(page, num(2), unhex(a[3]));
        if (why.empty()) why = !done ? std::string("It can't be changed") : what == "mark+" ? std::string() : source.save();
        say("changed " + std::to_string(page) + " " + (done ? "1 0" : "0 0"), why.data(), why.size());
    } else if (what == "about") {
        std::string s = source.about();
        for (const auto& f : source.attached()) s += "\t" + f + "\n";   // (what is attached: a line with no name)
        say("about 0 0 0", s.data(), s.size());
    } else if (what == "extract") {
        const std::string why = source.extract(num(1), unhex(a[2]));
        say("extracted 0 0 0", why.data(), why.size());
    }
}

} // namespace

int child(const char* file) {
    std::string why;
    std::unique_ptr<Source> source;
    std::vector<PageSize> sizes;
    Asked asked;
    const char* no = std::getenv("EEMACS_PDF_PROGRAMS");   // (a test's: as where the library isn't)
    if (auto l = no != nullptr ? nullptr : Library::open(file, nullptr, why)) {
        for (int tries = 0; !l->ok() && why == "locked"; ++tries) {
            say("locked " + std::to_string(tries) + " 0 0", "", 0);
            auto line = asked.line();
            while (line && !line->starts_with("password ")) line = asked.line();
            if (!line) return 0;
            why.clear();
            l = Library::open(file, unhex(std::string_view(*line).substr(9)).c_str(), why);
        }
        if (l->ok()) sizes = l->sizes();
        source = std::move(l);
    } else {
        source = std::make_unique<Programs>(file);
        sizes = source->sizes();
        if (sizes.empty()) why = run({"pdfinfo", "-v"}) || ::access("/usr/bin/pdfinfo", X_OK) == 0 ? "It can't be read" : "missing";
    }
    if (sizes.empty()) {
        if (why.empty()) why = "It has no pages";
        say("sizes 0 0 0", why.data(), why.size());
        return 0;
    }
    {
        Bytes b;
        for (const auto& s : sizes) b.f32(s.w), b.f32(s.h);
        say("sizes " + std::to_string(sizes.size()) + " 0 0", b.out.data(), b.out.size());
    }
    if (const auto labels = source->labels(); !labels.empty()) {
        Bytes b;
        for (const auto& l : labels) b.text(l);
        say("labels " + std::to_string(labels.size()) + " 0 0", b.out.data(), b.out.size());
    }
    while (const auto line = asked.line()) answer(*source, *line, static_cast<int>(sizes.size()));
    return 0;
}

} // namespace eemacs::app::pdf
