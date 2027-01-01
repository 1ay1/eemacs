// eemacs::pictures — what the system's own libraries read. Each is opened when
// a picture first needs it; the few functions used are declared here, as they
// have been in every version whose name is asked for.

#include "parts.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <thread>
#include <vector>

#if __has_include(<dlfcn.h>)
#include <dlfcn.h>
#endif

namespace eemacs::pictures {

namespace {

/// A library by the first of its names that is there.
class Library {
  public:
    explicit Library([[maybe_unused]] std::initializer_list<const char*> names) {
#if __has_include(<dlfcn.h>)
        for (const char* n : names)
            if (at_ = ::dlopen(n, RTLD_NOW | RTLD_LOCAL); at_ != nullptr) return;
#endif
    }
    template <class F> void find([[maybe_unused]] F*& f, [[maybe_unused]] const char* name) const {
#if __has_include(<dlfcn.h>)
        if (at_ != nullptr) f = reinterpret_cast<F*>(::dlsym(at_, name));
#endif
    }

  private:
    void* at_ = nullptr;
};

/// Calls `f` on the way out.
template <class F> struct Finally {
    F f;
    explicit Finally(F g) : f(std::move(g)) {}
    ~Finally() { f(); }
    Finally(const Finally&) = delete;
    Finally& operator=(const Finally&) = delete;
};

[[nodiscard]] int threads() { return static_cast<int>(std::clamp(std::thread::hardware_concurrency(), 1u, 8u)); }

// ── libjpeg-turbo ───────────────────────────────────────────────────────

struct Turbo {
    struct Factor { int num, of; };
    void* (*make)() = nullptr;
    int (*header)(void*, const unsigned char*, unsigned long, int*, int*, int*, int*) = nullptr;
    int (*read)(void*, const unsigned char*, unsigned long, unsigned char*, int, int, int, int, int) = nullptr;
    Factor* (*factors)(int*) = nullptr;
    int (*free)(void*) = nullptr;

    static const Turbo& get() {
        static const Turbo t = [] {
            const Library l{"libturbojpeg.so.0", "libturbojpeg.0.dylib", "/opt/homebrew/lib/libturbojpeg.0.dylib", "/usr/local/lib/libturbojpeg.0.dylib"};
            Turbo f;
            l.find(f.make, "tjInitDecompress");
            l.find(f.header, "tjDecompressHeader3");
            l.find(f.read, "tjDecompress2");
            l.find(f.factors, "tjGetScalingFactors");
            l.find(f.free, "tjDestroy");
            return f;
        }();
        return t;
    }
    [[nodiscard]] bool ok() const { return make != nullptr && header != nullptr && read != nullptr && factors != nullptr && free != nullptr; }
};

// ── WebP ────────────────────────────────────────────────────────────────

struct Webp {
    int (*info)(const std::uint8_t*, std::size_t, int*, int*) = nullptr;
    std::uint8_t* (*read)(const std::uint8_t*, std::size_t, std::uint8_t*, std::size_t, int) = nullptr;
    // for one cut short
    void* (*begin)(int, std::uint8_t*, std::size_t, int) = nullptr;
    int (*more)(void*, const std::uint8_t*, std::size_t) = nullptr;
    void (*end)(void*) = nullptr;

    static const Webp& get() {
        static const Webp t = [] {
            const Library l{"libwebp.so.7", "libwebp.so.6", "libwebp.7.dylib", "/opt/homebrew/lib/libwebp.7.dylib", "/usr/local/lib/libwebp.7.dylib"};
            Webp f;
            l.find(f.info, "WebPGetInfo");
            l.find(f.read, "WebPDecodeRGBAInto");
            l.find(f.begin, "WebPINewRGB");
            l.find(f.more, "WebPIAppend");
            l.find(f.end, "WebPIDelete");
            return f;
        }();
        return t;
    }
    [[nodiscard]] bool ok() const { return info != nullptr && read != nullptr && begin != nullptr && more != nullptr && end != nullptr; }
};

struct WebpFilms {
    static constexpr int kAbi = 0x0107;   // it refuses another major version itself
    struct In { const std::uint8_t* at; std::size_t n; };
    struct Options { int colours, threads; std::array<std::uint32_t, 7> spare; };
    struct Info { std::uint32_t w, h, times, ground, frames; std::array<std::uint32_t, 4> spare; };
    int (*options)(Options*, int) = nullptr;
    void* (*make)(const In*, const Options*, int) = nullptr;
    int (*info)(const void*, Info*) = nullptr;
    int (*next)(void*, std::uint8_t**, int*) = nullptr;
    int (*more)(const void*) = nullptr;
    void (*again)(void*) = nullptr;
    void (*free)(void*) = nullptr;

    static const WebpFilms& get() {
        static const WebpFilms t = [] {
            const Library l{"libwebpdemux.so.2", "libwebpdemux.2.dylib", "/opt/homebrew/lib/libwebpdemux.2.dylib", "/usr/local/lib/libwebpdemux.2.dylib"};
            WebpFilms f;
            l.find(f.options, "WebPAnimDecoderOptionsInitInternal");
            l.find(f.make, "WebPAnimDecoderNewInternal");
            l.find(f.info, "WebPAnimDecoderGetInfo");
            l.find(f.next, "WebPAnimDecoderGetNext");
            l.find(f.more, "WebPAnimDecoderHasMoreFrames");
            l.find(f.again, "WebPAnimDecoderReset");
            l.find(f.free, "WebPAnimDecoderDelete");
            return f;
        }();
        return t;
    }
    [[nodiscard]] bool ok() const {
        return options != nullptr && make != nullptr && info != nullptr && next != nullptr && more != nullptr && again != nullptr && free != nullptr;
    }
};

class WebpFilm final : public Film {
  public:
    WebpFilm(Data b, void* d, const WebpFilms::Info& i) : data_(std::move(b)), d_(d), info_(i) {}
    ~WebpFilm() override { WebpFilms::get().free(d_); }
    WebpFilm(const WebpFilm&) = delete;
    WebpFilm& operator=(const WebpFilm&) = delete;
    [[nodiscard]] int w() const noexcept override { return static_cast<int>(info_.w); }
    [[nodiscard]] int h() const noexcept override { return static_cast<int>(info_.h); }
    [[nodiscard]] std::optional<Frame> next() override {
        const WebpFilms& lib = WebpFilms::get();
        if (lib.more(d_) == 0) {
            if (info_.times != 0 && played_ + 1 >= info_.times) return std::nullopt;
            ++played_;
            lib.again(d_);
            before_ = 0;
        }
        std::uint8_t* px = nullptr;
        int at = 0;
        if (lib.next(d_, &px, &at) == 0 || px == nullptr) return std::nullopt;
        const int ms = at - before_;
        before_ = at;
        const std::size_t n = static_cast<std::size_t>(info_.w) * info_.h * 4;
        return Frame{std::make_shared<const Picture>(Picture{w(), h(), {px, px + n}}), ms <= 10 ? 100 : std::max(ms, 20)};
    }

  private:
    Data data_;   // (the decoder reads from it)
    void* d_;
    WebpFilms::Info info_;
    std::uint32_t played_ = 0;
    int before_ = 0;
};

// ── HEIC, and AVIF ──────────────────────────────────────────────────────

struct Heif {
    struct Error { int code, more; const char* text; };
    void* (*make)() = nullptr;
    void (*free)(void*) = nullptr;
    Error (*read)(void*, const void*, std::size_t, const void*) = nullptr;
    Error (*first)(void*, void**) = nullptr;
    void (*free_first)(const void*) = nullptr;
    int (*w)(const void*) = nullptr;
    int (*h)(const void*) = nullptr;
    Error (*decode)(const void*, void**, int, int, const void*) = nullptr;
    void (*free_image)(const void*) = nullptr;
    const std::uint8_t* (*plane)(const void*, int, int*) = nullptr;
    int (*image_w)(const void*, int) = nullptr;
    int (*image_h)(const void*, int) = nullptr;

    static const Heif& get() {
        static const Heif t = [] {
            const Library l{"libheif.so.1", "libheif.1.dylib", "/opt/homebrew/lib/libheif.1.dylib", "/usr/local/lib/libheif.1.dylib"};
            Heif f;
            l.find(f.make, "heif_context_alloc");
            l.find(f.free, "heif_context_free");
            l.find(f.read, "heif_context_read_from_memory_without_copy");
            l.find(f.first, "heif_context_get_primary_image_handle");
            l.find(f.free_first, "heif_image_handle_release");
            l.find(f.w, "heif_image_handle_get_width");
            l.find(f.h, "heif_image_handle_get_height");
            l.find(f.decode, "heif_decode_image");
            l.find(f.free_image, "heif_image_release");
            l.find(f.plane, "heif_image_get_plane_readonly");
            l.find(f.image_w, "heif_image_get_width");
            l.find(f.image_h, "heif_image_get_height");
            return f;
        }();
        return t;
    }
    [[nodiscard]] bool ok() const {
        return make != nullptr && free != nullptr && read != nullptr && first != nullptr && free_first != nullptr && w != nullptr && h != nullptr &&
               decode != nullptr && free_image != nullptr && plane != nullptr && image_w != nullptr && image_h != nullptr;
    }
};

struct Avif {
    /// avifRGBImage as all of 1.x has it, and room for what may be added.
    struct Rgb {
        std::uint32_t w, h, depth;
        std::array<int, 7> how;   // format, up, down, no libyuv, no alpha, premultiplied, float
        int threads;
        std::uint8_t* pixels;
        std::uint32_t row;
        std::array<std::uint64_t, 16> spare;
    };
    const char* (*version)() = nullptr;
    std::uint32_t* (*make)() = nullptr;
    void (*free)(std::uint32_t*) = nullptr;
    std::uint32_t* (*image)() = nullptr;   // begins with its width and height
    void (*free_image)(std::uint32_t*) = nullptr;
    int (*read)(std::uint32_t*, std::uint32_t*, const std::uint8_t*, std::size_t) = nullptr;
    void (*defaults)(Rgb*, const std::uint32_t*) = nullptr;
    int (*rgb)(const std::uint32_t*, Rgb*) = nullptr;

    static const Avif& get() {
        static const Avif t = [] {
            const Library l{"libavif.so.16", "libavif.16.dylib", "/opt/homebrew/lib/libavif.16.dylib", "/usr/local/lib/libavif.16.dylib"};
            Avif f;
            l.find(f.version, "avifVersion");
            l.find(f.make, "avifDecoderCreate");
            l.find(f.free, "avifDecoderDestroy");
            l.find(f.image, "avifImageCreateEmpty");
            l.find(f.free_image, "avifImageDestroy");
            l.find(f.read, "avifDecoderReadMemory");
            l.find(f.defaults, "avifRGBImageSetDefaults");
            l.find(f.rgb, "avifImageYUVToRGB");
            return f;
        }();
        return t;
    }
    [[nodiscard]] bool ok() const {
        return version != nullptr && std::string_view(version()).starts_with("1.") && make != nullptr && free != nullptr && image != nullptr &&
               free_image != nullptr && read != nullptr && defaults != nullptr && rgb != nullptr;
    }
};

/// What a HEIC or AVIF says of its main picture.
struct Still { long long w = 0, h = 0; bool changed = false; };   // changed: to be cropped, turned or mirrored

[[nodiscard]] Still still_of(Bytes b) {
    Bytes meta{}, all{}, links{};
    std::uint32_t main = 0;
    boxes(b, [&](std::string_view name, Bytes in) { if (name == "meta" && in.size() > 4) meta = in.subspan(4); });
    boxes(meta, [&](std::string_view name, Bytes in) {
        if (name == "pitm") main = at8(in, 0) == 0 ? be16(in, 4) : be32(in, 4);
        if (name == "iprp") boxes(in, [&](std::string_view part, Bytes what) { if (part == "ipco") all = what; else if (part == "ipma") links = what; });
    });
    std::vector<std::pair<std::string_view, Bytes>> known;
    boxes(all, [&](std::string_view name, Bytes in) { known.emplace_back(name, in); });
    const bool wide = (at8(links, 3) & 1) != 0, long_id = at8(links, 0) != 0;
    std::size_t p = 8;
    for (std::uint32_t left = be32(links, 4); left > 0 && p < links.size(); --left) {
        const std::uint32_t id = long_id ? be32(links, p) : be16(links, p);
        p += long_id ? 4 : 2;
        const std::size_t n = at8(links, p++);
        const std::size_t from = p;
        p += n * (wide ? 2 : 1);
        if (id != main) continue;
        Still s;
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t k = wide ? be16(links, from + i * 2) & 0x7FFF : at8(links, from + i) & 0x7F;
            if (k == 0 || k > known.size()) continue;
            const auto& [name, in] = known[k - 1];
            if (name == "ispe") { s.w = be32(in, 4); s.h = be32(in, 8); }
            else if (name == "clap" && be32(in, 4) > 0 && be32(in, 12) > 0) {
                s.changed = true;
                s.w = be32(in, 0) / be32(in, 4);
                s.h = be32(in, 8) / be32(in, 12);
            } else if (name == "imir") s.changed = true;
            else if (name == "irot") {
                s.changed = true;
                if ((at8(in, 0) & 1) != 0) std::swap(s.w, s.h);
            }
        }
        return s;
    }
    return {};
}

// ── JPEG XL ─────────────────────────────────────────────────────────────

struct Jxl {
    struct Pixels { std::uint32_t channels; int type, order; std::size_t align; };
    static constexpr Pixels kRgba{4, 2, 0, 0};
    static constexpr int kInfo = 0x40, kWhole = 0x1000, kNeedsRoom = 5;
    void* (*make)(const void*) = nullptr;
    void (*free)(void*) = nullptr;
    int (*want)(void*, int) = nullptr;
    int (*input)(void*, const std::uint8_t*, std::size_t) = nullptr;
    void (*no_more)(void*) = nullptr;
    int (*step)(void*) = nullptr;
    int (*info)(const void*, std::uint32_t*) = nullptr;   // begins: in a container, width, height
    int (*room)(const void*, const Pixels*, std::size_t*) = nullptr;
    int (*output)(void*, const Pixels*, void*, std::size_t) = nullptr;
    int (*flush)(void*) = nullptr;
    int (*straight)(void*, int) = nullptr;
    int (*runner)(void*, void (*)(), void*) = nullptr;
    // libjxl_threads
    void (*run)() = nullptr;
    void* (*make_run)(const void*, std::size_t) = nullptr;
    void (*free_run)(void*) = nullptr;

    static const Jxl& get() {
        static const Jxl t = [] {
            const Library l{"libjxl.so", "libjxl.so.0.13", "libjxl.so.0.12", "libjxl.so.0.11", "libjxl.so.0.10", "libjxl.so.0.9", "libjxl.so.0.8", "libjxl.so.0.7",
                            "libjxl.dylib", "/opt/homebrew/lib/libjxl.dylib", "/usr/local/lib/libjxl.dylib"};
            Jxl f;
            l.find(f.make, "JxlDecoderCreate");
            l.find(f.free, "JxlDecoderDestroy");
            l.find(f.want, "JxlDecoderSubscribeEvents");
            l.find(f.input, "JxlDecoderSetInput");
            l.find(f.no_more, "JxlDecoderCloseInput");
            l.find(f.step, "JxlDecoderProcessInput");
            l.find(f.info, "JxlDecoderGetBasicInfo");
            l.find(f.room, "JxlDecoderImageOutBufferSize");
            l.find(f.output, "JxlDecoderSetImageOutBuffer");
            l.find(f.flush, "JxlDecoderFlushImage");
            l.find(f.straight, "JxlDecoderSetUnpremultiplyAlpha");
            l.find(f.runner, "JxlDecoderSetParallelRunner");
            const Library r{"libjxl_threads.so", "libjxl_threads.so.0.13", "libjxl_threads.so.0.12", "libjxl_threads.so.0.11", "libjxl_threads.so.0.10",
                            "libjxl_threads.so.0.9", "libjxl_threads.so.0.8", "libjxl_threads.so.0.7", "libjxl_threads.dylib",
                            "/opt/homebrew/lib/libjxl_threads.dylib", "/usr/local/lib/libjxl_threads.dylib"};
            r.find(f.run, "JxlThreadParallelRunner");
            r.find(f.make_run, "JxlThreadParallelRunnerCreate");
            r.find(f.free_run, "JxlThreadParallelRunnerDestroy");
            return f;
        }();
        return t;
    }
    [[nodiscard]] bool ok() const {
        return make != nullptr && free != nullptr && want != nullptr && input != nullptr && no_more != nullptr && step != nullptr && info != nullptr &&
               room != nullptr && output != nullptr && flush != nullptr;
    }
    [[nodiscard]] Size size_of(const void* d) const {
        std::array<std::uint32_t, 256> i{};
        return info(d, i.data()) == 0 ? sized(i[1], i[2]) : std::nullopt;
    }
};

// ── TIFF ────────────────────────────────────────────────────────────────

struct Tiff {
    using Move = std::int64_t (*)(void*, void*, std::int64_t);
    using Seek = std::uint64_t (*)(void*, std::uint64_t, int);
    using Close = int (*)(void*);
    using Length = std::uint64_t (*)(void*);
    using Map = int (*)(void*, void**, std::uint64_t*);
    using Unmap = void (*)(void*, void*, std::uint64_t);
    void* (*open)(const char*, const char*, void*, Move, Move, Seek, Close, Length, Map, Unmap) = nullptr;
    void* (*open_with)(const char*, const char*, void*, Move, Move, Seek, Close, Length, Map, Unmap, void*) = nullptr;
    void* (*options)() = nullptr;
    void (*free_options)(void*) = nullptr;
    void (*most)(void*, std::int64_t) = nullptr;
    void (*close)(void*) = nullptr;
    int (*field)(void*, std::uint32_t, ...) = nullptr;
    int (*read)(void*, std::uint32_t, std::uint32_t, std::uint32_t*, int, int) = nullptr;

    static const Tiff& get() {
        static const Tiff t = [] {
            const Library l{"libtiff.so.6", "libtiff.so.5", "libtiff.6.dylib", "/opt/homebrew/lib/libtiff.6.dylib", "/usr/local/lib/libtiff.6.dylib"};
            Tiff f;
            l.find(f.open, "TIFFClientOpen");
            l.find(f.open_with, "TIFFClientOpenExt");
            l.find(f.options, "TIFFOpenOptionsAlloc");
            l.find(f.free_options, "TIFFOpenOptionsFree");
            l.find(f.most, "TIFFOpenOptionsSetMaxSingleMemAlloc");
            l.find(f.close, "TIFFClose");
            l.find(f.field, "TIFFGetField");
            l.find(f.read, "TIFFReadRGBAImageOriented");
            for (const char* what : {"TIFFSetErrorHandler", "TIFFSetWarningHandler"}) {   // (they write to the terminal)
                void* (*quiet)(void*) = nullptr;
                l.find(quiet, what);
                if (quiet != nullptr) quiet(nullptr);
            }
            return f;
        }();
        return t;
    }
    [[nodiscard]] bool ok() const { return open != nullptr && close != nullptr && field != nullptr && read != nullptr; }

    struct File { Bytes b; std::uint64_t at = 0; };
    [[nodiscard]] void* begin(File& f) const {
        const Move take = [](void* h, void* to, std::int64_t n) -> std::int64_t {
            auto& in = *static_cast<File*>(h);
            if (n <= 0 || in.at >= in.b.size()) return 0;
            const std::size_t some = std::min(static_cast<std::size_t>(n), in.b.size() - static_cast<std::size_t>(in.at));
            std::memcpy(to, in.b.data() + in.at, some);
            in.at += some;
            return static_cast<std::int64_t>(some);
        };
        const Move give = [](void*, void*, std::int64_t) -> std::int64_t { return 0; };
        const Seek seek = [](void* h, std::uint64_t to, int from) {
            auto& in = *static_cast<File*>(h);
            return in.at = to + (from == 1 ? in.at : from == 2 ? in.b.size() : 0);
        };
        const Close end = [](void*) { return 0; };
        const Length length = [](void* h) -> std::uint64_t { return static_cast<File*>(h)->b.size(); };
        const Map map = [](void*, void**, std::uint64_t*) { return 0; };
        const Unmap unmap = [](void*, void*, std::uint64_t) {};
        if (open_with == nullptr || options == nullptr || free_options == nullptr || most == nullptr)
            return open("picture", "rm", &f, take, give, seek, end, length, map, unmap);
        void* const o = options();
        most(o, kMostPixels * 4);
        void* const t = open_with("picture", "rm", &f, take, give, seek, end, length, map, unmap, o);
        free_options(o);
        return t;
    }
    [[nodiscard]] Size size_of(void* t) const {
        std::uint32_t w = 0, h = 0;
        return field(t, 256, &w) == 1 && field(t, 257, &h) == 1 ? sized(w, h) : std::nullopt;
    }
};

} // namespace

Picture turbo_jpeg(Bytes b, int w, int h) {
    const Turbo& lib = Turbo::get();
    void* const d = lib.ok() ? lib.make() : nullptr;
    if (d == nullptr) return {};
    const Finally done([&] { lib.free(d); });
    int fw = 0, fh = 0, sub = 0, colours = 0;
    const auto n = static_cast<unsigned long>(b.size());
    if (lib.header(d, b.data(), n, &fw, &fh, &sub, &colours) != 0 || colours > 2 || !fits(fw, fh)) return {};   // (CMYK is ours)
    int count = 0, by = 1;
    const Turbo::Factor* const f = lib.factors(&count);
    for (int i = 0; f != nullptr && i < count && w > 0 && h > 0; ++i)   // (a half, a quarter, an eighth: the others are slower)
        if (f[i].num == 1 && f[i].of > by && f[i].of <= 8 && (fw + f[i].of - 1) / f[i].of >= w && (fh + f[i].of - 1) / f[i].of >= h) by = f[i].of;
    Picture p = blank((fw + by - 1) / by, (fh + by - 1) / by);
    constexpr int kRgba = 7, kAccurate = 4096, kFewScans = 32768;
    // one it finds anything wrong with is read by our own, which shows what there is
    return lib.read(d, b.data(), n, p.rgba.data(), p.w, 0, p.h, kRgba, kAccurate | kFewScans) == 0 ? p : Picture{};
}

Size webp_size(Bytes b) {
    if (!Webp::get().ok() || b.size() < 30) return std::nullopt;
    const std::string_view kind = text(b.subspan(12, 4));
    if (kind == "VP8X") return sized(1 + (le32(b, 24) & 0xFFFFFF), 1 + (le32(b, 27) & 0xFFFFFF));
    if (kind == "VP8L") return sized(1 + (le32(b, 21) & 0x3FFF), 1 + (le32(b, 21) >> 14 & 0x3FFF));
    if (kind == "VP8 ") return sized(le16(b, 26) & 0x3FFF, le16(b, 28) & 0x3FFF);
    return std::nullopt;
}

Picture webp(Bytes b) {
    const Webp& lib = Webp::get();
    const Size said = webp_size(b);
    if (!said) return {};
    if (text(b.subspan(12, 4)) == "VP8X" && (b[20] & 2) != 0) {   // it moves: its first
        const auto f = webp_film(std::make_shared<const std::vector<std::uint8_t>>(b.begin(), b.end()));
        const auto first = f ? f->next() : std::nullopt;
        return first ? *first->picture : Picture{};
    }
    int w = 0, h = 0;
    if (lib.info(b.data(), b.size(), &w, &h) == 0) return {};
    Picture p = blank(w, h);
    if (!p.ok() || lib.read(b.data(), b.size(), p.rgba.data(), p.rgba.size(), w * 4) != nullptr) return p;
    void* const part = lib.begin(1, p.rgba.data(), p.rgba.size(), w * 4);   // (1: RGBA)
    if (part == nullptr) return {};
    constexpr int kWaiting = 5;   // for more of the file
    const int state = lib.more(part, b.data(), b.size());
    lib.end(part);
    return state == 0 || state == kWaiting ? p : Picture{};
}

std::unique_ptr<Film> webp_film(Data b) {
    const WebpFilms& lib = WebpFilms::get();
    const Size size = webp_size(*b);
    if (!lib.ok() || !size || !may_move(size->first, size->second) || text(*b).substr(12, 4) != "VP8X" || ((*b)[20] & 2) == 0) return nullptr;
    WebpFilms::Options how{};
    const WebpFilms::In in{b->data(), b->size()};
    void* const d = lib.options(&how, WebpFilms::kAbi) != 0 ? lib.make(&in, &how, WebpFilms::kAbi) : nullptr;
    if (d == nullptr) return nullptr;
    WebpFilms::Info info{};
    if (lib.info(d, &info) == 0 || info.frames < 1 || !may_move(info.w, info.h)) {
        lib.free(d);
        return nullptr;
    }
    return std::make_unique<WebpFilm>(std::move(b), d, info);
}

Size heif_size(Bytes b) {
    const Still s = still_of(b);
    return Heif::get().ok() ? sized(s.w, s.h) : std::nullopt;
}

Picture heif(Bytes b) {
    const Heif& lib = Heif::get();
    const Still said = still_of(b);
    if (!lib.ok() || !fits(said.w, said.h)) return {};
    void* const c = lib.make();
    if (c == nullptr) return {};
    const Finally done([&] { lib.free(c); });
    void* first = nullptr;
    if (lib.read(c, b.data(), b.size(), nullptr).code != 0 || lib.first(c, &first).code != 0 || first == nullptr) return {};
    const Finally done_first([&] { lib.free_first(first); });
    if (!fits(lib.w(first), lib.h(first))) return {};
    constexpr int kRgb = 1, kRgba = 11, kTogether = 10;
    void* image = nullptr;
    if (lib.decode(first, &image, kRgb, kRgba, nullptr).code != 0 || image == nullptr) return {};
    const Finally done_image([&] { lib.free_image(image); });
    int stride = 0;
    const std::uint8_t* const px = lib.plane(image, kTogether, &stride);
    Picture p = blank(lib.image_w(image, kTogether), lib.image_h(image, kTogether));
    const auto row = static_cast<std::size_t>(p.w) * 4;
    if (px == nullptr || stride < 0 || static_cast<std::size_t>(stride) < row) return {};
    for (std::size_t y = 0; y < static_cast<std::size_t>(p.h); ++y) std::memcpy(&p.rgba[y * row], px + y * static_cast<std::size_t>(stride), row);
    return p;
}

Size avif_size(Bytes b) {
    const Still s = still_of(b);
    return Heif::get().ok() || Avif::get().ok() ? sized(s.w, s.h) : std::nullopt;
}

Picture avif(Bytes b) {
    const Avif& lib = Avif::get();
    const Still said = still_of(b);
    if (!fits(said.w, said.h)) return {};
    if (!lib.ok() || said.changed) return heif(b);   // (libavif leaves the turning to us, libheif doesn't)
    std::uint32_t* const d = lib.make();
    std::uint32_t* const image = lib.image();
    const Finally done([&] {
        if (d != nullptr) lib.free(d);
        if (image != nullptr) lib.free_image(image);
    });
    if (d == nullptr || image == nullptr) return {};
    // which codec, threads, ..., and eighth the most pixels, by which it is seen to be laid out so
    if (d[7] != 16384u * 16384u) return heif(b);
    d[1] = static_cast<std::uint32_t>(threads());
    d[7] = static_cast<std::uint32_t>(kMostPixels);
    if (lib.read(d, image, b.data(), b.size()) != 0) return heif(b);
    Picture p = blank(image[0], image[1]);
    if (!p.ok()) return {};
    Avif::Rgb to{};
    lib.defaults(&to, image);
    if (to.w != image[0] || to.h != image[1]) return heif(b);
    to.depth = 8;
    to.how[0] = 1;   // RGBA
    to.how[5] = 0;
    to.how[6] = 0;
    to.threads = threads();
    to.pixels = p.rgba.data();
    to.row = image[0] * 4;
    return lib.rgb(image, &to) == 0 ? p : heif(b);
}

Size jxl_size(Bytes b) {
    const Jxl& lib = Jxl::get();
    void* const d = lib.ok() ? lib.make(nullptr) : nullptr;
    if (d == nullptr) return std::nullopt;
    const Finally done([&] { lib.free(d); });
    if (lib.want(d, Jxl::kInfo) != 0 || lib.input(d, b.data(), b.size()) != 0 || lib.step(d) != Jxl::kInfo) return std::nullopt;
    return lib.size_of(d);
}

Picture jxl(Bytes b) {
    const Jxl& lib = Jxl::get();
    void* const d = lib.ok() ? lib.make(nullptr) : nullptr;
    if (d == nullptr) return {};
    void* const run = lib.runner != nullptr && lib.run != nullptr && lib.make_run != nullptr && lib.free_run != nullptr
                          ? lib.make_run(nullptr, static_cast<std::size_t>(threads())) : nullptr;
    const Finally done([&] {
        lib.free(d);
        if (run != nullptr) lib.free_run(run);
    });
    if (run != nullptr) static_cast<void>(lib.runner(d, lib.run, run));
    if (lib.straight != nullptr) static_cast<void>(lib.straight(d, 1));
    if (lib.want(d, Jxl::kInfo | Jxl::kWhole) != 0 || lib.input(d, b.data(), b.size()) != 0) return {};
    lib.no_more(d);
    Picture p;
    for (int i = 0; i < 16; ++i) {
        const int now = lib.step(d);
        if (now == Jxl::kWhole) return p;
        if (now == Jxl::kInfo) {
            const Size s = lib.size_of(d);
            if (!s) return {};
            p = blank(s->first, s->second);
        } else if (now == Jxl::kNeedsRoom) {
            std::size_t n = 0;
            if (lib.room(d, &Jxl::kRgba, &n) != 0 || n != p.rgba.size() || lib.output(d, &Jxl::kRgba, p.rgba.data(), n) != 0) return {};
        } else return p.ok() && lib.flush(d) == 0 ? p : Picture{};   // broken, or cut short
    }
    return {};
}

Size tiff_size(Bytes b) {
    const Tiff& lib = Tiff::get();
    Tiff::File f{b};
    void* const t = lib.ok() ? lib.begin(f) : nullptr;
    if (t == nullptr) return std::nullopt;
    const Finally done([&] { lib.close(t); });
    return lib.size_of(t);
}

Picture tiff(Bytes b, int way) {
    const Tiff& lib = Tiff::get();
    Tiff::File f{b};
    void* const t = lib.ok() ? lib.begin(f) : nullptr;
    if (t == nullptr) return {};
    const Finally done([&] { lib.close(t); });
    const Size s = lib.size_of(t);
    if (!s) return {};
    Picture p = blank(s->first, s->second);
    std::vector<std::uint32_t> px(p.rgba.size() / 4);
    if (lib.read(t, static_cast<std::uint32_t>(p.w), static_cast<std::uint32_t>(p.h), px.data(), way, 0) == 0) return {};
    for (std::size_t i = 0; i < px.size(); ++i) {   // (red lowest, and as much of it as is seen)
        const std::uint32_t a = px[i] >> 24;
        for (std::size_t c = 0; c < 3; ++c) {
            const std::uint32_t v = px[i] >> (8 * c) & 255;
            p.rgba[i * 4 + c] = static_cast<std::uint8_t>(a == 0 || a == 255 ? v : std::min(255u, (v * 255 + a / 2) / a));
        }
        p.rgba[i * 4 + 3] = static_cast<std::uint8_t>(a);
    }
    return p;
}

std::vector<std::uint8_t> squeezed(Bytes b) {
    struct Zlib {
        unsigned long (*bound)(unsigned long) = nullptr;
        int (*pack)(std::uint8_t*, unsigned long*, const std::uint8_t*, unsigned long, int) = nullptr;
    };
    static const Zlib z = [] {
        const Library l{"libz.so.1", "libz.so", "libz.1.dylib"};
        Zlib f;
        l.find(f.bound, "compressBound");
        l.find(f.pack, "compress2");
        return f;
    }();
    if (z.bound == nullptr || z.pack == nullptr || b.size() > 0x7FFF'FFFFu) return {};
    unsigned long n = z.bound(static_cast<unsigned long>(b.size()));
    std::vector<std::uint8_t> out(n);
    if (z.pack(out.data(), &n, b.data(), static_cast<unsigned long>(b.size()), 3) != 0) return {};
    out.resize(n);
    return out;
}

} // namespace eemacs::pictures
