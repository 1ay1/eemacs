#include "editor/player_panel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <utility>

#include <eemacs/core/mouse.hpp>

#include "editor/backend.hpp"

namespace eemacs::app {

namespace {

using eemacs::gui::MediaState;
using eemacs::media::Now;
using eemacs::media::Track;
using Row = MediaState::Row;
using Kind = Row::Kind;
using Rows = std::vector<PanelRow>;

constexpr std::string_view kEven = "lavfi=[dynaudnorm=f=250:g=15:p=0.9]", kBass = "lavfi=[bass=g=6]", kVoices = "lavfi=[highpass=f=90,equalizer=f=2800:t=q:w=0.9:g=5]";
constexpr std::string_view kNoBox = "#AF000000";
struct Ink { std::uint32_t rgb; std::string_view value; };
constexpr std::array<Ink, 5> kInks{{{0xFFFFFF, "#FFFFFFFF"}, {0xFFE45C, "#FFFFE45C"}, {0x9AD8FF, "#FF9AD8FF"}, {0xA6E3A1, "#FFA6E3A1"}, {0xC8C8C8, "#FFC8C8C8"}}};

[[nodiscard]] std::string said(const char* form, double v) {
    std::array<char, 40> b{};
    std::snprintf(b.data(), b.size(), form, v);
    return b.data();
}

class Making {
  public:
    explicit Making(const PanelOf& of) : of_(of), now_(of.player.now()) {}

    [[nodiscard]] Rows rows() {
        switch (of_.state.panel) {
            case MediaState::Panel::words: words(); break;
            case MediaState::Panel::sound: sound(); break;
            case MediaState::Panel::film: film(); break;
            case MediaState::Panel::play: play(); break;
            default: break;
        }
        return std::move(rows_);
    }

  private:
    [[nodiscard]] std::string chosen(const std::string& name, std::string_view otherwise) const {
        const auto it = of_.chosen.find(name);
        return it == of_.chosen.end() ? std::string(otherwise) : it->second;
    }
    [[nodiscard]] double number(const std::string& name, double otherwise) const {
        const auto it = of_.chosen.find(name);
        return it == of_.chosen.end() ? otherwise : std::strtod(it->second.c_str(), nullptr);
    }
    /// Set for this film; `always`: for those after it too, unless it is as mpv has it by itself.
    [[nodiscard]] auto setter(std::string name, std::string_view by_itself, bool always) const {
        return [of = of_, name = std::move(name), by_itself = std::string(by_itself), always](const std::string& v) {
            of.player.set(name, v);
            of.chosen[name] = v;
            if (always) eemacs::media::keep_choice(name, v == by_itself ? "" : v);
        };
    }
    void heading(std::string label) { rows_.push_back({{.kind = Kind::heading, .label = std::move(label)}, [](int) { return Cmd{}; }}); }
    void act(std::string label, std::string value, std::function<Cmd(int)> does, bool can = true) {
        rows_.push_back({{.kind = Kind::act, .label = std::move(label), .value = std::move(value), .can = can}, std::move(does)});
    }
    void choice(std::string label, bool on, std::function<void()> does) {
        rows_.push_back({{.kind = Kind::choice, .label = std::move(label), .on = on}, [does = std::move(does)](int) { does(); return Cmd{}; }});
    }
    void flag(std::string label, bool on, std::function<void(bool)> does) {
        rows_.push_back({{.kind = Kind::flag, .label = std::move(label), .on = on}, [does = std::move(does), on](int) { does(!on); return Cmd{}; }});
    }
    /// A number with less and more beside it.
    void step(std::string label, std::string value, double at, double by, double least, double most, double by_itself, std::function<void(double)> set, std::string less = "Less", std::string more = "More", bool can = true) {
        rows_.push_back({{.kind = Kind::step, .label = std::move(label), .value = std::move(value), .less = std::move(less), .more = std::move(more), .on = std::abs(at - by_itself) > 1e-6, .can = can},
                         [=](int op) {
                             if (op == 1 || op == 2) set(std::clamp(std::round((at + (op == 1 ? -by : by)) / by) * by, least, most));
                             else if (op == 3) set(by_itself);
                             return Cmd{};
                         }});
    }
    /// One of a few, in a ring.
    void ring(std::string label, const std::vector<std::pair<std::string, std::string>>& of, std::size_t at, std::function<void(const std::string&)> set, bool can = true) {
        rows_.push_back({{.kind = Kind::step, .label = std::move(label), .value = of[at].first, .less = "The One Before", .more = "The Next One", .on = at != 0, .can = can},
                         [=](int op) {
                             set(of[op == 3 ? 0 : (at + (op == 1 ? of.size() - 1 : 1)) % of.size()].second);
                             return Cmd{};
                         }});
    }

    void words() {
        auto& p = of_.player;
        const Track* now = now_->chosen(Track::Kind::words);
        std::vector<const Track*> all;
        for (const auto& t : now_->tracks) if (t.kind == Track::Kind::words) all.push_back(&t);
        // (the second is chosen too, as mpv has it: the first is the one that isn't it)
        const Track* first = nullptr;
        for (const auto* t : all) if (t->chosen && t->id != now_->second) first = t;
        choice("None", first == nullptr, [of = of_, &p] {
            p.choose(Track::Kind::words, 0);
            eemacs::media::keep_choice("sid", "no");
        });
        for (const auto* t : all)
            choice(t->name() + (t->beside ? "  (its own file)" : ""), t == first, [&p, id = t->id, lang = t->language] {
                p.choose(Track::Kind::words, id);
                eemacs::media::keep_choice("sid", "");
                if (!lang.empty()) eemacs::media::keep_choice("slang", lang);
            });
        act("Add a File\u2026", "or drop one here", [id = of_.id](int) { g_engine->post("(eemacs-media-add-subtitles " + id + ")"); return Cmd{}; });
        if (all.empty()) return;
        const bool any = now != nullptr;
        if (all.size() > 1) {
            std::vector<std::pair<std::string, std::string>> others{{"None", "no"}};
            std::size_t at = 0;
            for (const auto* t : all)
                if (t != first) {
                    if (t->id == now_->second) at = others.size();
                    others.emplace_back(t->name(), std::to_string(t->id));
                }
            ring("A Second One, on Top", others, at, [&p](const std::string& v) { p.set("secondary-sid", v); });
        }
        heading("When");
        step("Timing", said("%+.1f s", now_->words_late), now_->words_late, 0.1, -600, 600, 0, [&p](double v) { p.set("sub-delay", std::to_string(v)); }, "Earlier  (Z)", "Later  (X)", any);
        rows_.push_back({{.kind = Kind::step, .label = "Go by Lines", .value = "Again", .less = "To the Line Before", .more = "To the Next Line", .can = any}, [&p](int op) {
                             p.tell({"sub-seek", op == 1 ? "-1" : op == 2 ? "1" : "0"});
                             return Cmd{};
                         }});
        // (on a disc they are pictures: there are no words to find in them, nor letters to colour)
        const bool drawn = first != nullptr && std::ranges::any_of(std::initializer_list<std::string_view>{"pgs", "dvd", "dvb", "xsub"}, [&](auto c) { return first->codec.contains(c); });
        if (first != nullptr && first->stream >= 0 && !drawn)
            act("Find a Line\u2026", "", [of = of_, stream = first->stream, file = first->beside ? first->file : of_.state.file](int) {
                g_engine->post("(eemacs-media-find-line " + of.id + " " + eemacs::core::mouse::lisp_str(file) + " " + std::to_string(stream) + ")");
                return Cmd{};
            });
        heading("How They Look");
        const double size = number("sub-scale", 1), height = 100 - number("sub-pos", 100);
        step("Size", said("%.0f%%", size * 100), size, 0.1, 0.3, 4, 1, [set = setter("sub-scale", "1.000000", true)](double v) { set(std::to_string(v)); }, "Smaller", "Larger");
        // (the program moves them itself: they step over the bar too)
        step("Height", said("%.0f%%", height), height, 5, 0, 95, 0, [of = of_](double v) {
            of.chosen["sub-pos"] = std::to_string(100 - v);
            eemacs::media::keep_choice("sub-pos", v == 0 ? "" : std::to_string(100 - v));
        }, "Lower", "Higher");
        if (drawn) return;
        Row inks{.kind = Kind::inks, .label = "Colour"};
        const std::string ink = chosen("sub-color", kInks[0].value);
        for (std::size_t i = 0; i < kInks.size(); ++i) {
            inks.inks.push_back(kInks[i].rgb);
            if (ink == kInks[i].value) inks.ink = static_cast<int>(i);
        }
        rows_.push_back({std::move(inks), [set = setter("sub-color", kInks[0].value, true)](int op) {
                             if (op >= 8 && op < 8 + static_cast<int>(kInks.size())) set(std::string(kInks[static_cast<std::size_t>(op - 8)].value));
                             return Cmd{};
                         }});
        flag("On a Dark Box", chosen("sub-border-style", "") == "background-box", [style = setter("sub-border-style", "outline-and-shadow", true), back = setter("sub-back-color", kNoBox, true)](bool on) {
            style(on ? "background-box" : "outline-and-shadow"), back(std::string(on ? "#B0000000" : kNoBox));
        });
        flag("Bold", chosen("sub-bold", "") == "yes", [set = setter("sub-bold", "no", true)](bool on) { set(on ? "yes" : "no"); });
        flag("This Look for All Kinds", chosen("sub-ass-override", "") == "force", [set = setter("sub-ass-override", "scale", true)](bool on) { set(on ? "force" : "scale"); });
    }

    void sound() {
        auto& p = of_.player;
        for (const auto& t : now_->tracks)
            if (t.kind == Track::Kind::sound)
                choice(t.name(), t.chosen, [&p, id = t.id, lang = t.language] {
                    p.choose(Track::Kind::sound, id);
                    if (!lang.empty()) eemacs::media::keep_choice("alang", lang);
                });
        step("Volume", said("%.0f%%", now_->volume), now_->volume, 5, 0, 130, 100, [&p](double v) { p.volume(v); }, "Quieter", "Louder");
        if (now_->film()) step("Timing", said("%+.2f s", now_->sound_late), now_->sound_late, 0.05, -100, 100, 0, [&p](double v) { p.set("audio-delay", std::to_string(v)); }, "Earlier", "Later");
        const std::string af = chosen("af", "");
        const bool even = af.contains("dynaudnorm");
        const std::size_t tone = af.contains("bass=") ? 1 : af.contains("equalizer") ? 2 : 0;
        const auto filter = [set = setter("af", "", true)](bool level, std::size_t t) {
            std::string v = t == 1 ? std::string(kBass) : t == 2 ? std::string(kVoices) : "";
            if (level) v += (v.empty() ? "" : ",") + std::string(kEven);
            set(v);
        };
        flag("Even Loudness", even, [filter, tone](bool on) { filter(on, tone); });
        ring("Tone", {{"As It Is", "0"}, {"More Bass", "1"}, {"Clear Voices", "2"}}, tone, [filter, even](const std::string& v) { filter(even, static_cast<std::size_t>(v[0] - '0')); });
        if (now_->outs.size() > 1) {
            heading("Where It Sounds");
            const std::string out = chosen("audio-device", "auto");
            for (const auto& [name, says] : now_->outs) choice(name == "auto" ? "Where the System Sends It" : says, name == out, [set = setter("audio-device", "auto", false), name] { set(name); });
        }
    }

    void film() {
        auto& p = of_.player;
        flag("Fill the Pane", of_.state.fill, [&s = of_.state](bool on) { s.fill = on; });
        const std::vector<std::pair<std::string, std::string>> shapes{{"As It Is", "-1"}, {"16:9", "1.7778"}, {"4:3", "1.3333"}, {"2.35:1", "2.35"}, {"1:1", "1"}};
        const std::string shape = chosen("video-aspect-override", "-1");
        std::size_t at = 0;
        for (std::size_t i = 0; i < shapes.size(); ++i) if (shapes[i].second == shape) at = i;
        ring("Shape", shapes, at, [of = of_](const std::string& v) {
            of.chosen["video-aspect-override"] = v;
            of.player.set("video-aspect-override", v);
            if (v == "-1") of.player.set("video-aspect-override", "-2");   // (what newer ones call it)
        });
        ring("Turned", {{"Not", "0"}, {"Right", "90"}, {"Upside Down", "180"}, {"Left", "270"}}, static_cast<std::size_t>(now_->turned / 90 % 4), [&p](const std::string& v) { p.turn(std::atoi(v.c_str())); });
        for (const auto& [label, name] : std::initializer_list<std::pair<const char*, const char*>>{{"Brightness", "brightness"}, {"Contrast", "contrast"}, {"Colour", "saturation"}, {"Dark Parts", "gamma"}}) {
            const double v = number(name, 0);
            step(label, said("%+.0f", v), v, 5, -100, 100, 0, [of = of_, name = std::string(name)](double to) {
                of.chosen[name] = std::to_string(static_cast<int>(to));
                // (a filter of its own: mpv's own dials are for pictures it puts on the screen itself)
                const auto dial = [&](const char* n) { const auto it = of.chosen.find(n); return it == of.chosen.end() ? 0.0 : std::strtod(it->second.c_str(), nullptr) / 100; };
                const double b = dial("brightness"), c = dial("contrast"), s = dial("saturation"), g = dial("gamma");
                std::array<char, 160> f{};
                std::snprintf(f.data(), f.size(), "lavfi=[eq=brightness=%.3f:contrast=%.3f:saturation=%.3f:gamma=%.3f]", b * 0.5, 1 + c, 1 + s * (s > 0 ? 2 : 1), std::pow(4.0, g));
                of.player.set("vf", b == 0 && c == 0 && s == 0 && g == 0 ? "" : f.data());
            });
        }
        flag("Smooth Out TV Lines", chosen("deinterlace", "no") == "yes", [set = setter("deinterlace", "no", false)](bool on) { set(on ? "yes" : "no"); });
        act("Save This Picture", "S", [id = of_.id](int) { g_engine->post("(eemacs-media " + id + " 'picture)"); return Cmd{}; });
    }

    void play() {
        auto& p = of_.player;
        step("Speed", said("%g\u00d7", now_->speed), now_->speed, 0.05, 0.1, 8, 1, [&p](double v) { p.speed(v); }, "Slower  ([)", "Faster  (])");
        if (now_->film()) rows_.push_back({{.kind = Kind::step, .label = "Frame by Frame", .less = "One Back  (,)", .more = "One On  (.)"}, [&p](int op) { if (op == 1 || op == 2) p.step(op == 1 ? -1 : 1); return Cmd{}; }});
        flag("Over and Over", now_->again, [&p](bool on) { p.again(on); });
        act(now_->from < 0 ? "Repeat a Part: from Here" : now_->to < 0 ? "Repeat a Part: to Here" : "Stop Repeating the Part", "B", [id = of_.id](int) { g_engine->post("(eemacs-media " + id + " 'part)"); return Cmd{}; });
        act("Go to a Time\u2026", "G", [id = of_.id](int) { g_engine->post("(eemacs-media-go " + id + ")"); return Cmd{}; });
        const std::vector<std::pair<std::string, std::string>> when{{"Never", "0"}, {"15 min", "15"}, {"30 min", "30"}, {"1 hour", "60"}, {"2 hours", "120"}, {"When It Ends", "-1"}};
        std::size_t at = 0;
        for (std::size_t i = 0; i < when.size(); ++i) if (std::atoi(when[i].second.c_str()) == of_.stops_in) at = i;
        rows_.push_back({{.kind = Kind::step, .label = "Stop by Itself", .value = when[at].first, .less = "Sooner", .more = "Later", .on = at != 0}, [when, at, of = of_](int op) {
                             of.stops_in = std::atoi(when[op == 3 ? 0 : (at + (op == 1 ? when.size() - 1 : 1)) % when.size()].second.c_str());
                             return of.stop_timer();
                         }});
        if (now_->chapters.empty()) return;
        heading("Chapters");
        for (std::size_t i = 0; i < now_->chapters.size(); ++i) {
            const auto& c = now_->chapters[i];
            const double end = i + 1 < now_->chapters.size() ? now_->chapters[i + 1].at : 1e18;
            choice(eemacs::media::clock(c.at, now_->length) + "   " + (c.title.empty() ? "Chapter " + std::to_string(i + 1) : c.title), now_->at + 0.01 >= c.at && now_->at + 0.01 < end, [&p, to = c.at] { p.go(to, true); });
        }
    }

    PanelOf                    of_;
    std::shared_ptr<const Now> now_;
    Rows                       rows_;
};

} // namespace

std::vector<PanelRow> panel_rows(const PanelOf& of) { return Making(of).rows(); }

} // namespace eemacs::app
