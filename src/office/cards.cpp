// eemacs::office — calendars (.ics) and address cards (.vcf): both are lines of NAME;WITH=x:VALUE.

#include "kinds.hpp"
#include "markup.hpp"
#include "xml.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <tuple>
#include <utility>

namespace eemacs::office {

namespace {

struct Entry {
    std::string name, group, value;                // name in small letters, value as it is written
    std::map<std::string, std::string> with;
    [[nodiscard]] std::string at(const char* k) const { const auto it = with.find(k); return it == with.end() ? std::string() : it->second; }
};

/// "a\, b\nc" is "a, b" and "c"; cut at each free `cut`.
[[nodiscard]] Lines pieces(std::string_view s, char cut) {
    Lines out(1);
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) { ++i; out.back() += s[i] == 'n' || s[i] == 'N' ? '\n' : s[i]; }
        else if (s[i] == cut && cut != 0) out.emplace_back();
        else out.back() += s[i];
    }
    return out;
}
[[nodiscard]] std::string whole(std::string_view s) { return pieces(s, 0)[0]; }

[[nodiscard]] std::vector<Entry> entries(std::string_view text) {
    Lines all;
    bool soft = false;   // vCard 2.1: a line that ends in = goes on
    for (std::string_view s = text; !s.empty();) {
        const auto e = std::min(s.find('\n'), s.size());
        std::string_view l = s.substr(0, e);
        s.remove_prefix(std::min(e + 1, s.size()));
        while (l.ends_with('\r')) l.remove_suffix(1);
        if (soft && !all.empty()) { all.back().pop_back(); all.back() += l; }
        else if (!l.empty() && (l[0] == ' ' || l[0] == '\t') && !all.empty()) { all.back() += l.substr(1); continue; }
        else if (!l.empty()) all.emplace_back(l);
        else continue;
        soft = l.ends_with('=') && lower(all.back().substr(0, 200)).contains("quoted-printable");
    }
    std::vector<Entry> out;
    for (const std::string& l : all) {
        Entry n;
        std::size_t i = std::min(l.find_first_of(";:"), l.size());
        n.name = lower(trimmed(std::string_view(l).substr(0, i)));
        if (const auto dot = n.name.find('.'); dot != n.name.npos) n.group = n.name.substr(0, dot), n.name.erase(0, dot + 1);
        while (i < l.size() && l[i] == ';') {
            std::string k, v;
            for (++i; i < l.size() && !std::string_view("=;:").contains(l[i]); ++i) k += l[i];
            if (i < l.size() && l[i] == '=') for (bool in = false; ++i < l.size() && (in || (l[i] != ';' && l[i] != ':'));) { if (l[i] == '"') in = !in; else v += l[i]; }
            else v = k, k = lower(k) == "quoted-printable" || lower(k) == "base64" ? "encoding" : "type";
            std::string& to = n.with[lower(trimmed(k))];
            to += (to.empty() ? "" : ",") + v;
        }
        n.value = i < l.size() ? l.substr(i + 1) : "";
        if (lower(n.at("encoding")) == "quoted-printable") n.value = quoted_printable(n.value);
        if (const std::string c = n.at("charset"); !c.empty()) n.value = xml::from_charset(n.value, c);
        out.push_back(std::move(n));
    }
    return out;
}

struct Time { int y = 0, m = 0, d = 0, h = -1, min = 0; bool world = false; std::string zone; auto key() const { return std::tuple(y, m, d, h, min); } };
/// "20240501T100000Z", "2024-05-01", "--0203".
[[nodiscard]] Time time_of(const Entry& e) {
    Time t;
    std::string digits;
    const auto cut = e.value.find('T');
    for (const char c : e.value.substr(0, cut)) if (std::isdigit(static_cast<unsigned char>(c))) digits += c;
    if (e.value.starts_with("--")) digits = "0000" + digits;
    if (digits.size() < 8) return t;
    const auto n = [](const std::string& s, std::size_t a, std::size_t k) { return a + k <= s.size() ? std::atoi(s.substr(a, k).c_str()) : 0; };
    t.y = n(digits, 0, 4), t.m = n(digits, 4, 2), t.d = n(digits, 6, 2);
    if (cut == e.value.npos) return t;
    digits.clear();
    for (const char c : e.value.substr(cut + 1, 8)) { if (std::isdigit(static_cast<unsigned char>(c))) digits += c; else if (c != ':') break; }
    t.h = std::min(n(digits, 0, 2), 24), t.min = std::min(n(digits, 2, 2), 59);
    t.world = e.value.ends_with('Z'), t.zone = e.at("tzid");
    return t;
}
/// The day before.
void day_before(int& y, int& m, int& d) {
    using namespace std::chrono;
    const year_month_day at{sys_days(year(y) / m / 1) + days(d - 2)};
    y = static_cast<int>(at.year()), m = static_cast<int>(static_cast<unsigned>(at.month())), d = static_cast<int>(static_cast<unsigned>(at.day()));
}
/// "P1DT2H30M" as "1 day, 2 hours, 30 minutes".
[[nodiscard]] std::string lasts(std::string_view s) {
    std::string out;
    long n = 0;
    bool clock = false;
    for (const char c : s) {
        if (std::isdigit(static_cast<unsigned char>(c))) { n = std::min(n * 10 + (c - '0'), 1'000'000L); continue; }
        const char* unit = c == 'W' ? "week" : c == 'D' ? "day" : c == 'H' ? "hour" : c == 'M' && clock ? "minute" : c == 'S' ? "second" : nullptr;
        if (unit && n > 0) out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + unit + (n == 1 ? "" : "s");
        clock = clock || c == 'T', n = 0;
    }
    return out;
}
[[nodiscard]] std::string clock_of(const Time& t) { char s[16]; std::snprintf(s, sizeof s, "%02d:%02d", t.h, t.min); return s; }
[[nodiscard]] std::string zone_of(const Time& t) { return t.world ? " UTC" : t.zone.empty() ? "" : " (" + t.zone + ")"; }
[[nodiscard]] std::string when(const Time& t) { return day_said(t.y, t.m, t.d) + (t.h < 0 ? "" : ", " + clock_of(t) + zone_of(t)); }
[[nodiscard]] std::string span(const Time& a, Time b) {
    if (b.y != 0 && b.h < 0) day_before(b.y, b.m, b.d);   // a day it ends before
    if (b.y == 0 || b.key() <= a.key()) return when(a);
    if (a.h >= 0 && std::tuple(a.y, a.m, a.d) == std::tuple(b.y, b.m, b.d)) return day_said(a.y, a.m, a.d) + ", " + clock_of(a) + "–" + clock_of(b) + zone_of(a);
    return day_said(a.y, a.m, a.d) + (a.h < 0 ? "" : ", " + clock_of(a)) + " – " + when(b);
}
/// "FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,WE" in words.
[[nodiscard]] std::string repeats(const std::string& rule) {
    std::map<std::string, std::string> r;
    for (const auto& p : pieces(rule, ';')) if (const auto e = p.find('='); e != p.npos) r[lower(p.substr(0, e))] = p.substr(e + 1);
    static const std::map<std::string, std::string> kEach{{"DAILY", "day"}, {"WEEKLY", "week"}, {"MONTHLY", "month"}, {"YEARLY", "year"}, {"HOURLY", "hour"}, {"MINUTELY", "minute"}, {"SECONDLY", "second"}};
    static const std::map<std::string, std::string> kDays{{"MO", "Monday"}, {"TU", "Tuesday"}, {"WE", "Wednesday"}, {"TH", "Thursday"}, {"FR", "Friday"}, {"SA", "Saturday"}, {"SU", "Sunday"}};
    const auto each = kEach.find(r["freq"]);
    if (each == kEach.end()) return "yes";
    const int n = std::atoi(r["interval"].c_str());
    std::string out = "Every " + (n > 1 ? std::to_string(n) + " " + each->second + "s" : each->second), on;
    for (const auto& d : pieces(r["byday"], ',')) {
        if (d.size() < 2) continue;
        const auto day = kDays.find(d.substr(d.size() - 2));
        if (day == kDays.end()) continue;
        const int nth = std::atoi(d.c_str());
        static constexpr const char* kNth[] = {"", "first ", "second ", "third ", "fourth ", "fifth "};
        on += (on.empty() ? " on " : ", ") + (nth == -1 ? std::string("the last ") : nth > 0 && nth < 6 ? std::string("the ") + kNth[nth] : std::string()) + day->second;
    }
    out += on;
    if (!r["bymonthday"].empty()) out += " on day " + r["bymonthday"];
    if (const int times = std::atoi(r["count"].c_str()); times > 0) out += ", " + std::to_string(times) + (times == 1 ? " time" : " times");
    if (!r["until"].empty()) { Entry e; e.value = r["until"]; if (const Time t = time_of(e); t.y != 0) out += ", until " + day_said(t.y, t.m, t.d); }
    return out;
}

/// Lines of "**Name**  words", one under the other.
struct About {
    Words w;
    void line(const std::string& name, const std::string& value, const std::string& link = {}, const std::string& note = {}) {
        const std::string v = trimmed(value);
        if (v.empty()) return;
        if (!w.empty()) w.add("\n");
        w.add(name, Look{.bold = true});
        w.add("  ");
        Look to;
        to.link = link;
        w.add(v, to);
        if (!note.empty()) w.add(" (" + note + ")");
    }
};
/// Somebody's words, whose lines stay lines and whose addresses are links.
void words_of(const std::string& s, Page& page) {
    for (std::size_t a = 0; a < s.size();) {
        const auto e = std::min(s.find("\n\n", a), s.size());
        Words w;
        const std::string_view t = std::string_view(s).substr(a, e - a);
        for (std::size_t i = 0, from = 0; i <= t.size();) {
            const auto n = i < t.size() && (i == 0 || !std::isalnum(static_cast<unsigned char>(t[i - 1]))) ? web_address(t.substr(i)) : 0;
            if (n == 0 && i < t.size()) { ++i; continue; }
            w.add(t.substr(from, i - from));
            if (i == t.size()) break;
            Look to;
            to.link = t.substr(i, n);
            w.add(to.link, to);
            from = i += n;
        }
        page.paragraph(w.take());
        a = e + 2;
    }
}
[[nodiscard]] std::string person(const Entry& e) {
    std::string mail = e.value;
    if (lower(mail.substr(0, 7)) == "mailto:") mail.erase(0, 7);
    const std::string name = e.at("cn");
    return name.empty() || name == mail ? mail : name + " <" + mail + ">";
}

} // namespace

std::string calendar(std::string_view text, Pictures&) {
    struct Event { std::string kind; std::vector<const Entry*> in; Time start; };
    const std::vector<Entry> all = entries(text);
    std::vector<Event> events;
    std::vector<std::string> open;
    std::string name;
    for (const Entry& e : all) {
        if (e.name == "begin") { open.push_back(lower(trimmed(e.value))); if (open.back() == "vevent" || open.back() == "vtodo" || open.back() == "vjournal") events.push_back({open.back(), {}, {}}); }
        else if (e.name == "end") { if (!open.empty()) open.pop_back(); }
        else if (open.empty()) continue;
        else if (open.back() == "vcalendar") { if (e.name == "x-wr-calname") name = whole(e.value); }
        else if (!events.empty() && open.back() == events.back().kind) { events.back().in.push_back(&e); if (e.name == "dtstart" || (e.name == "due" && events.back().start.y == 0)) events.back().start = time_of(e); }
    }
    if (all.empty() || all[0].name != "begin") throw Trouble("This file isn't a calendar.");
    std::ranges::stable_sort(events, {}, [](const Event& e) { return e.start.key(); });
    Page page;
    page.heading(1, name.empty() ? "Calendar" : escaped(name));
    if (events.empty()) { page.paragraph("*There is nothing in this calendar.*"); return page.take(); }
    const std::size_t most = 5000;
    page.paragraph("*" + std::to_string(events.size()) + (events.size() == 1 ? " entry" : " entries") + (events.size() > most ? ", the first 5000 of which are shown" : "") + "*");
    if (events.size() > most) events.resize(most);
    for (const Event& e : events) {
        const auto of = [&](std::string_view n) -> const Entry* { for (const Entry* k : e.in) if (k->name == n) return k; return nullptr; };
        const auto said = [&](std::string_view n) { const Entry* k = of(n); return k ? whole(k->value) : std::string(); };
        const std::string status = lower(said("status")), what = said("summary");
        page.heading(2, (e.kind == "vtodo" ? status == "completed" || of("completed") ? "☑ " : "☐ " : "") + (status == "cancelled" ? "~~" : std::string()) + escaped(what.empty() ? "No name" : what) + (status == "cancelled" ? "~~ (cancelled)" : ""));
        About a;
        if (const Entry* s = of("dtstart")) { const Entry* to = of("dtend"); a.line("When", span(time_of(*s), to ? time_of(*to) : Time{})); if (const Entry* d = of("duration"); d && !to) a.line("Lasts", lasts(d->value)); }
        if (const Entry* d = of("due")) a.line("Due", when(time_of(*d)));
        if (const Entry* d = of("completed")) a.line("Done", when(time_of(*d)));
        if (const std::string r = said("rrule"); !r.empty()) a.line("Repeats", repeats(r));
        a.line("Where", said("location"));
        if (const Entry* o = of("organizer")) a.line("From", person(*o));
        std::string with;
        int more = 0;
        for (const Entry* k : e.in) if (k->name == "attendee") { if (with.size() > 2000) { ++more; continue; } with += (with.empty() ? "" : ", ") + person(*k); }
        a.line("With", with + (more > 0 ? " and " + std::to_string(more) + " more" : ""));
        if (const std::string u = said("url"); web_address(u) > 0) a.line("Link", u, u);
        page.paragraph(a.w.take());
        words_of(said("description"), page);
        words_of(said("comment"), page);
    }
    return page.take();
}

std::string cards(std::string_view text, Pictures& pictures) {
    const std::vector<Entry> all = entries(text);
    if (all.empty() || all[0].name != "begin") throw Trouble("This file isn't an address card.");
    struct Card { std::string name; std::vector<const Entry*> in; };
    std::vector<Card> cards;
    bool open = false;
    for (const Entry& e : all) {
        if (e.name == "begin") { cards.emplace_back(), open = true; continue; }
        if (e.name == "end") { open = false; continue; }
        if (!open) continue;
        cards.back().in.push_back(&e);
        if (e.name == "fn" && cards.back().name.empty()) cards.back().name = whole(e.value);
    }
    for (Card& c : cards) for (const Entry* e : c.in) {
        if (!trimmed(c.name).empty()) break;
        if (e->name == "n") { const Lines n = pieces(e->value, ';'); for (const std::size_t i : {3u, 1u, 2u, 0u, 4u}) if (i < n.size() && !n[i].empty()) c.name += (c.name.empty() ? "" : " ") + n[i]; }
        else if (e->name == "org" || e->name == "email") c.name = pieces(e->value, ';')[0];
    }
    Page page;
    if (cards.size() > 1) page.paragraph("*" + std::to_string(cards.size()) + " people" + (cards.size() > 5000 ? ", the first 5000 of whom are shown" : "") + "*");
    if (cards.size() > 5000) cards.resize(5000);
    for (const Card& c : cards) {
        page.heading(cards.size() > 1 ? 2 : 1, trimmed(c.name).empty() ? "No name" : escaped(c.name));
        std::map<std::string, std::string> labels;
        for (const Entry* e : c.in) if (e->name == "x-ablabel") { std::string l = whole(e->value); if (l.starts_with("_$!<")) l = l.substr(4, l.find(">!$_") - 4); labels[e->group] = l; }
        About a;
        std::string note;
        for (const Entry* e : c.in) {
            std::string kind = e->group.empty() || !labels.contains(e->group) ? "" : labels[e->group];
            if (kind.empty()) for (const auto& t : pieces(e->at("type"), ',')) {
                const std::string l = lower(t);
                if (l == "home" || l == "work" || l == "fax" || l == "pager" || l == "school") kind += (kind.empty() ? "" : ", ") + l;
                else if (l == "cell" || l == "iphone") kind += (kind.empty() ? "" : ", ") + std::string("mobile");
            }
            const std::string v = whole(e->value);
            if (e->name == "photo" || e->name == "logo") {
                std::string_view b = e->value;
                if (b.starts_with("data:")) b.remove_prefix(std::min(b.find(',') + 1, b.size()));
                else if (web_address(b) > 0) continue;
                if (const std::string file = pictures.keep(base64(b)); !file.empty()) page.picture(file, c.name, 120);
            } else if (e->name == "org") { std::string o; for (const auto& p : pieces(e->value, ';')) if (!p.empty()) o += (o.empty() ? "" : ", ") + p; a.line("Works at", o); }
            else if (e->name == "title" || e->name == "role") a.line("Does", v);
            else if (e->name == "nickname") a.line("Called", v);
            else if (e->name == "tel") { std::string n = v; if (n.starts_with("tel:")) n.erase(0, 4); if (const auto x = n.find(";ext="); x != n.npos) n.replace(x, 5, " ext. "); a.line("Phone", n, {}, kind); }
            else if (e->name == "email") a.line("Email", v, v.contains('@') ? "mailto:" + v : "", kind);
            else if (e->name == "impp") a.line("Chat", v, {}, kind);
            else if (e->name == "url") a.line("Web", v, web_address(v) > 0 ? v : "", kind);
            else if (e->name == "adr") {
                const Lines p = pieces(e->value, ';');
                std::string at;
                for (const std::string& one : p) { std::string l = trimmed(one); std::ranges::replace(l, '\n', ' '); if (!l.empty()) at += (at.empty() ? "" : ", ") + l; }
                a.line("Address", at, {}, kind);
            } else if (e->name == "bday" || e->name == "anniversary") { const Time t = time_of(*e); a.line(e->name == "bday" ? "Born" : "Anniversary", t.m == 0 ? v : day_said(t.y, t.m, t.d)); }
            else if (e->name == "categories") a.line("Groups", v);
            else if (e->name == "note") note += (note.empty() ? "" : "\n\n") + v;
        }
        page.paragraph(a.w.take());
        words_of(note, page);
    }
    return page.take();
}

} // namespace eemacs::office
