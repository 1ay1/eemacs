#include "art.hpp"

namespace eemacs::office {

namespace {

/// A bitmap without the first lines of its file.
[[nodiscard]] std::string bitmap(Bytes b) {
    const std::uint32_t head = le32(b, 0), bits = le16(b, head == 12 ? 10 : 14);
    if (head < 12 || head > 200 || b.size() < head) return {};
    std::uint32_t colours = head == 12 ? 0 : le32(b, 32);
    if (colours == 0 && bits <= 8) colours = 1u << bits;
    if (colours > 256) return {};
    const std::uint32_t from = 14 + head + colours * (head == 12 ? 3 : 4) + (head == 40 && le32(b, 16) == 3 ? 12 : 0);
    std::string out = "BM";
    for (const std::uint32_t n : {static_cast<std::uint32_t>(b.size() + 14), 0u, from}) for (int i = 0; i < 4; ++i) out += static_cast<char>(n >> (8 * i) & 255);
    return out.append(text(b));
}

[[nodiscard]] std::string picture_of(const Rec& r) {
    const Bytes in = part(r.in, r.kind & 1 ? 33 : 17, r.in.size());   // (it is signed once or twice before)
    switch (r.is) {
    case 0xF01D: case 0xF01E: case 0xF029: case 0xF02A: return std::string(text(in));
    case 0xF01F: return bitmap(in);
    default: return {};   // Windows' and the Mac's own drawings
    }
}

} // namespace

std::optional<Rec> within(Bytes b, std::uint32_t is) {
    std::optional<Rec> out;
    records(b, [&](const Rec& r) { if (!out && r.is == is) out = r; });
    return out;
}

std::uint32_t option(Bytes shape, std::uint32_t what) {
    std::uint32_t out = 0;
    records(shape, [&](const Rec& r) {
        if (r.is != 0xF00B && r.is != 0xF122) return;
        for (std::size_t i = 0; i < r.kind && i * 6 + 6 <= r.in.size(); ++i) if ((le16(r.in, i * 6) & 0x3FFF) == what) out = le32(r.in, i * 6 + 2);
    });
    return out;
}

std::string picture_in(Bytes b, int deep) {
    std::string out;
    records(b, [&](const Rec& r) {
        if (!out.empty() || deep > 8) return;
        if (r.is == 0xF007) out = picture_in(part(r.in, 36 + at8(r.in, 33), r.in.size()), deep + 1);
        else if (r.is >= 0xF018 && r.is <= 0xF117) out = picture_of(r);
        else if (r.holds) out = picture_in(r.in, deep + 1);
    });
    return out;
}

Gallery::Gallery(Bytes about, Bytes kept) : kept_(kept) {
    if (const auto all = within(about, 0xF000)) if (const auto list = within(all->in, 0xF001)) records(list->in, [&](const Rec& r) { if (r.is == 0xF007) list_.push_back(r.in); });
}

std::string Gallery::picture(std::uint32_t n) const {
    if (n == 0 || n > list_.size()) return {};
    const Bytes e = list_[n - 1];
    if (e.size() > 44) if (std::string s = picture_in(part(e, 36 + at8(e, 33), e.size())); !s.empty()) return s;
    const Bytes there = part(kept_, le32(e, 28), kept_.size());
    return le32(e, 28) == 0xFFFFFFFF ? std::string() : picture_in(part(there, 0, 8 + std::size_t{le32(there, 4)}));
}

} // namespace eemacs::office
