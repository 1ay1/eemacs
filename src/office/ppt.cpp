// eemacs::office — PowerPoint's slides from before 2007 (.ppt): records in
// records, written again at the end of the file each time it was saved.

#include "art.hpp"
#include "kinds.hpp"
#include "ole.hpp"
#include "xml.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace eemacs::office {

namespace {

// what the records are called where they are described
enum : std::uint32_t {
    kDocument = 1000, kSlide = 1006, kSlideAtom = 1007, kNotes = 1008, kNotesAtom = 1009, kSlidePersist = 1011, kSlideShown = 1017, kLinks = 1033, kDrawings = 1035, kDrawing = 1036,
    kPlace = 3011, kTextRef = 3998, kTextKind = 3999, kText = 4000, kTextLooks = 4001, kTextBytes = 4008, kName = 4026, kLinkId = 4051, kLink = 4055, kLinked = 4063, kSlides = 4080, kLinkUse = 4082, kLinkUseAtom = 4083,
    kEdit = 4085, kPlaces = 6002,
    kGroup = 0xF003, kShape = 0xF004, kWords = 0xF00D, kAnchor = 0xF00F, kAbout = 0xF011
};

struct Saying {   // the words of a shape, and how they look
    std::uint32_t kind = 4;   // 0 a title, 1 a list, 2 notes, 6 a title in the middle
    std::u16string words;
    Bytes looks;
    struct Link { std::size_t from, to; std::string where; };
    std::vector<Link> links;
    [[nodiscard]] bool title() const { return kind == 0 || kind == 6; }
    [[nodiscard]] bool listed() const { return kind == 1 || kind == 7 || kind == 8; }
};
struct Part { std::size_t size = 0; int level = 0; int bullet = -1; bool bold = false, italic = false, under = false; int lift = 0; };

/// How long parts of the words look: `paragraphs` first, letters after them.
struct Looks {
    std::vector<Part> paragraphs, letters;
    Looks(Bytes b, std::size_t size) {
        std::size_t at = 0;
        const auto two = [&] { const auto v = le16(b, at); at += 2; return v; };
        const auto four = [&] { const auto v = le32(b, at); at += 4; return v; };
        for (std::size_t n = 0; n <= size && at < b.size();) {
            Part p;
            p.size = four(), n += p.size;
            p.level = static_cast<int>(std::min(two(), 8u));
            const std::uint32_t has = four();
            if (has & 0xF) { const auto v = two(); if (has & 1) p.bullet = static_cast<int>(v & 1); }
            for (const std::uint32_t bit : {7u, 4u, 6u}) if (has >> bit & 1) at += 2;
            if (has & 0x20) at += 4;
            for (const std::uint32_t bit : {11u, 12u, 13u, 14u, 8u, 10u, 15u}) if (has >> bit & 1) at += 2;
            if (has & 0x100000) { const std::size_t tabs = two(); at += tabs * 4; }
            if (has & 0x10000) at += 2;
            if (has & 0xE0000) at += 2;
            if (has & 0x200000) at += 2;
            paragraphs.push_back(p);
            if (p.size == 0) break;
        }
        for (std::size_t n = 0; n <= size && at < b.size();) {
            Part p;
            p.size = four(), n += p.size;
            const std::uint32_t has = four();
            if (has & 0xFFFF) { const auto v = two(); p.bold = v & 1, p.italic = v & 2, p.under = v & 4; }
            for (const std::uint32_t bit : {16u, 21u, 22u, 23u, 17u}) if (has >> bit & 1) at += 2;
            if (has & 0x40000) at += 4;
            if (has & 0x80000) { const auto v = static_cast<std::int16_t>(two()); p.lift = (v > 0) - (v < 0); }
            letters.push_back(p);
            if (p.size == 0) break;
        }
    }
    [[nodiscard]] static Part at(const std::vector<Part>& all, std::size_t n) { for (const Part& p : all) if (n < p.size) return p; else n -= p.size; return {}; }
};

[[nodiscard]] std::string utf8(std::u16string_view s) {
    std::string two;
    for (const char16_t c : s) two += static_cast<char>(c & 255), two += static_cast<char>(c >> 8);
    return wide(bytes(two));
}

class Ppt {
  public:
    Ppt(Bytes file, Pictures& pictures) : pictures_(pictures) {
        const Ole o(file);
        if (o.has("EncryptedPackage") || o.has("EncryptedSummary")) throw Trouble(kLocked);
        // (saved for 95 and 97 both: the newer one is in a folder)
        const std::string in = o.has("PP97_DUALSTORAGE/PowerPoint Document") ? "PP97_DUALSTORAGE/" : "";
        held_ = o.read(in + "PowerPoint Document"), b_ = bytes(held_), kept_ = o.read(in + "Pictures");
        if (b_.empty()) throw Trouble(o.has("PP40") ? "This presentation is from before PowerPoint 97, which can't be read here." : "This presentation is damaged: its slides can't be found.");
        const std::string user = o.read(in + "Current User");
        if (le32(bytes(user), 12) == 0xF3D1C4DF) throw Trouble(kLocked);
        directory(le32(bytes(user), 16));
        if (document_.empty() && o.has("Text_Content")) { before_ = only_words(o.read("Text_Content")); return; }
        if (document_.empty()) everything();
        if (document_.empty()) throw Trouble("This presentation is damaged: its slides can't be found.");
        about();
    }

    [[nodiscard]] std::string shown() {
        if (!before_.empty()) return before_;
        std::string out;
        int n = 0;
        for (const Listed& s : slides_) {
            const Bytes in = at(s.place, kSlide);
            if (in.empty() && s.words.empty()) continue;
            if (++n > 5000) break;
            Slide now{&s, {}, Page(), {}};
            if (const auto d = within(in, kDrawing)) if (const auto all = within(d->in, 0xF002)) shapes(all->in, now);
            for (std::size_t i = 0; i < s.words.size(); ++i) if (!now.used.contains(i)) say(s.words[i], now);   // words no shape has: said too
            const auto how = within(in, kSlideShown);
            const auto said = notes_.find(s.id);
            out += slide_shown(n, now.title, now.page.take(), said == notes_.end() ? "" : said->second, how && at8(how->in, 10) & 4);
        }
        return out;
    }

  private:
    static constexpr const char* kLocked = "This presentation is locked with a password.";
    struct Listed { std::uint32_t place = 0, id = 0; std::vector<Saying> words; };
    struct Slide { const Listed* about; std::string title; Page page; std::set<std::size_t> used; };

    /// PowerPoint 95 put all the words beside the slides once more.
    [[nodiscard]] static std::string only_words(const std::string& kept) {
        Page page;
        const std::string all = xml::from_charset(kept, "windows-1252");
        for (std::size_t at = 0; at < all.size();) {
            const std::size_t end = std::min(all.find('\r', at), all.size());
            Words w;
            w.add(trimmed(all.substr(at, end - at)));
            if (!w.empty()) page.paragraph(w.take());
            at = end + 1;
        }
        return "> [!NOTE]\n> This presentation is from before PowerPoint 97: only its words can be shown.\n\n" + page.take();
    }

    // ── where things are ────────────────────────────────────────────────
    /// From the last time it was saved back to the first: what was written last counts.
    void directory(std::size_t edit) {
        for (int i = 0; i < 1000 && edit > 0; ++i) {
            const auto e = within(part(b_, edit, b_.size()), kEdit);
            if (!e || e->at != 0) break;
            if (e->in.size() >= 32) throw Trouble(kLocked);
            if (const auto d = within(part(b_, le32(e->in, 12), b_.size()), kPlaces); d && d->at == 0)
                for (std::size_t p = 0; p + 4 <= d->in.size();) {
                    const std::uint32_t first = le32(d->in, p) & 0xFFFFF, count = le32(d->in, p) >> 20;
                    p += 4;
                    for (std::uint32_t k = 0; k < count && p + 4 <= d->in.size(); ++k, p += 4) places_.emplace(first + k, le32(d->in, p));
                }
            if (document_.empty()) document_ = at(le32(e->in, 16), kDocument);
            const std::size_t before = le32(e->in, 8);
            if (before >= edit) break;
            edit = before;
        }
    }
    [[nodiscard]] Bytes at(std::uint32_t place, std::uint32_t is) const {
        const auto it = places_.find(place);
        if (it == places_.end() || it->second + std::size_t{8} > b_.size() || le16(b_, it->second + std::size_t{2}) != is) return {};
        return part(b_, it->second + std::size_t{8}, le32(b_, it->second + std::size_t{4}));
    }
    /// Without a directory: the last document, and the slides in the order they are in.
    void everything() {
        places_.clear();
        std::uint32_t n = 0;
        records(b_, [&](const Rec& r) {
            if (r.is == kDocument) document_ = r.in;
            if (r.is == kSlide) places_.emplace(++n, r.at), slides_.push_back({n, 0, {}});
        });
        if (!slides_.empty() && document_.empty()) document_ = b_.first(0), document_ = b_;
    }

    void about() {
        if (const auto d = within(document_, kDrawings)) gallery_ = Gallery(d->in, bytes(kept_));
        if (const auto all = within(document_, kLinks)) records(all->in, [&](const Rec& r) {
            if (r.is != kLink) return;
            const auto id = within(r.in, kLinkId);
            records(r.in, [&](const Rec& s) { if (id && s.is == kName && s.kind == 1) links_[le32(id->in, 0)] = wide(s.in); });
        });
        const bool found = !slides_.empty();
        std::vector<Listed> notes;
        records(document_, [&](const Rec& r) { if (r.is == kSlides && r.kind == 0 && !found) listed(r.in, slides_); else if (r.is == kSlides && r.kind == 2) listed(r.in, notes); });
        for (const Listed& n : notes) {
            const Bytes in = at(n.place, kNotes);
            const auto whose = within(in, kNotesAtom), d = within(in, kDrawing);
            if (!whose || !d) continue;
            Slide now{&n, {}, Page(), {}};
            only_notes_ = true;
            if (const auto all = within(d->in, 0xF002)) shapes(all->in, now);
            only_notes_ = false;
            if (!now.page.empty()) notes_.emplace(le32(whose->in, 0), now.page.take());
        }
    }
    void listed(Bytes b, std::vector<Listed>& to) {
        std::vector<Rec> run;
        const auto end = [&] { if (!to.empty()) sayings(run, to.back().words); run.clear(); };
        records(b, [&](const Rec& r) { if (r.is == kSlidePersist) { end(); to.push_back({le32(r.in, 0), le32(r.in, 12), {}}); } else run.push_back(r); });
        end();
    }

    // ── words ───────────────────────────────────────────────────────────
    void sayings(const std::vector<Rec>& run, std::vector<Saying>& to) const {
        std::string link;
        for (const Rec& r : run) {
            if (r.is == kTextKind) { to.emplace_back().kind = le32(r.in, 0); link.clear(); continue; }
            if (to.empty()) continue;
            Saying& s = to.back();
            if (r.is == kText) for (std::size_t i = 0; i + 1 < r.in.size(); i += 2) s.words += static_cast<char16_t>(le16(r.in, i));
            else if (r.is == kTextBytes) for (const auto c : r.in) s.words += static_cast<char16_t>(c);
            else if (r.is == kTextLooks) s.looks = r.in;
            else if (r.is == kLinkUse) { const auto a = within(r.in, kLinkUseAtom); const auto it = links_.find(a ? le32(a->in, 4) : 0); link = it == links_.end() ? "" : it->second; }
            else if (r.is == kLinked && !link.empty()) s.links.push_back({le32(r.in, 0), le32(r.in, 4), link});
        }
    }
    /// A line of it as Markdown.
    [[nodiscard]] static std::string line(const Saying& s, const Looks& looks, std::size_t from, std::size_t to) {
        Words w;
        for (std::size_t at = from; at < to;) {
            const Part p = Looks::at(looks.letters, at);
            Look k{.bold = p.bold && !s.title(), .italic = p.italic, .under = p.under, .lift = p.lift};
            for (const auto& l : s.links) if (at >= l.from && at < l.to) k.link = l.where, k.under = false;
            std::size_t end = at + 1;
            const auto same = [&](std::size_t i) { const Part q = Looks::at(looks.letters, i); return q.bold == p.bold && q.italic == p.italic && q.under == p.under && q.lift == p.lift && std::ranges::none_of(s.links, [&](const auto& l) { return l.from == i || l.to == i; }); };
            while (end < to && (looks.letters.size() + s.links.size() < 2 || same(end))) ++end;
            std::string t = utf8(std::u16string_view(s.words).substr(at, end - at));
            std::ranges::replace(t, '\v', s.title() ? ' ' : '\n');
            w.add(t, k);
            at = end;
        }
        return w.take();
    }
    void say(const Saying& s, Slide& to) const {
        if (s.words.size() > 200'000) return;
        const Looks looks(s.looks, s.words.size());
        const bool first = s.title() && to.title.empty();
        for (std::size_t at = 0; at < s.words.size();) {
            const std::size_t end = std::min(s.words.find(u'\r', at), s.words.size());
            const std::string md = line(s, looks, at, end);
            const Part p = Looks::at(looks.paragraphs, at);
            if (trimmed(md).empty()) {}
            else if (first) to.title += (to.title.empty() ? "" : " ") + trimmed(md);
            else if (p.bullet >= 0 ? p.bullet == 1 : s.listed()) to.page.item(p.level, "", md);
            else to.page.paragraph(md);
            at = end + 1;
        }
    }

    // ── shapes ──────────────────────────────────────────────────────────
    /// The words of a shape; those of titles and lists may be kept with the list of slides.
    void words_of(Bytes shape, Slide& to, std::vector<Saying>& out) const {
        const auto box = within(shape, kWords);
        if (!box) return;
        if (const auto about = within(shape, kAbout)) if (const auto p = within(about->in, kPlace)) if (const auto what = at8(p->in, 4); (what >= 7 && what <= 10) || (only_notes_ && what != 6 && what != 12)) return;   // the date, the page's number...
        std::vector<Rec> run;
        records(box->in, [&](const Rec& r) { run.push_back(r); });
        if (const auto ref = within(box->in, kTextRef)) { if (const auto n = le32(ref->in, 0); n < to.about->words.size() && to.used.insert(n).second) out.push_back(to.about->words[n]); }
        else sayings(run, out);
    }
    void shapes(Bytes b, Slide& to, int deep = 0) {
        records(b, [&](const Rec& r) {
            if (r.is == kGroup && deep < 20) { const auto first = within(r.in, kShape); if (!first || !(option(first->in, 0x39F) & 1) || !table(r.in, to)) shapes(r.in, to, deep + 1); }
            if (r.is != kShape) return;
            std::vector<Saying> said;
            words_of(r.in, to, said);
            for (const Saying& s : said) if (!only_notes_ || s.kind == 2) say(s, to);
            if (const auto n = option(r.in, 0x104); n && !only_notes_) {
                const std::string file = pictures_.keep(gallery_.picture(n));
                if (file.empty()) to.page.paragraph("*A picture of a kind that can't be shown here*"); else to.page.picture(file, "");
            }
        });
    }
    /// A table is shapes side by side.
    [[nodiscard]] bool table(Bytes group, Slide& to) {
        struct Cell { std::int32_t top, left; std::string words; };
        std::vector<Cell> cells;
        std::set<std::int32_t> tops, lefts;
        records(group, [&](const Rec& r) {
            const auto a = r.is == kShape ? within(r.in, kAnchor) : std::nullopt;
            if (!a || !within(r.in, kWords) || cells.size() > 5000) return;
            std::vector<Saying> said;
            words_of(r.in, to, said);
            Slide in{to.about, "-", Page(true), {}};
            for (const Saying& s : said) say(s, in);
            cells.push_back({static_cast<std::int32_t>(le32(a->in, 4)), static_cast<std::int32_t>(le32(a->in, 0)), in.page.take()});
            tops.insert(cells.back().top), lefts.insert(cells.back().left);
        });
        if (cells.size() < 2 || tops.size() * lefts.size() > 20'000) return false;
        Rows rows(tops.size(), std::vector<std::string>(lefts.size()));
        for (Cell& c : cells) rows[static_cast<std::size_t>(std::distance(tops.begin(), tops.find(c.top)))][static_cast<std::size_t>(std::distance(lefts.begin(), lefts.find(c.left)))] = std::move(c.words);
        to.page.table(std::move(rows));
        return true;
    }

    Pictures&   pictures_;
    std::string held_, kept_, before_;
    Bytes       b_, document_;
    Gallery     gallery_;
    std::map<std::uint32_t, std::uint32_t> places_;
    std::map<std::uint32_t, std::string>   links_, notes_;
    std::vector<Listed> slides_;
    bool        only_notes_ = false;
};

} // namespace

std::string ppt(Bytes b, Pictures& pictures) { return Ppt(b, pictures).shown(); }

} // namespace eemacs::office
