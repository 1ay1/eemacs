// eemacs::office — letters, calendars, address cards, certificates and torrents, as Markdown.

#include <eemacs/office/office.hpp>

#include "office_test.hpp"

#include <cstdio>
#include <functional>
#include <iterator>

namespace {

namespace fs = std::filesystem;
namespace office = eemacs::office;
using office_test::Folder;

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* what, int line) {
    ++g_checks;
    if (ok) return;
    ++g_failed;
    std::printf("line %d: %s\n", line, what);
}
#define CHECK(x) check((x), #x, __LINE__)

std::string g_shown;
bool has(std::string_view want) {
    if (g_shown.contains(want)) return true;
    std::printf("--- no \"%.*s\" in:\n%s---\n", static_cast<int>(want.size()), want.data(), g_shown.c_str());
    return false;
}
std::string trouble(const std::function<void()>& f) { try { f(); } catch (const std::exception& e) { return e.what(); } return {}; }

constexpr std::string_view kLetter =
    "From: =?utf-8?Q?J=C3=B8rn?= <j@a.org>\r\nTo: b@a.org,\r\n  c@a.org\r\nSubject: =?iso-8859-1?B?SGn2?= =?utf-8?Q?_you?=\r\nDate: Mon, 6 May 2024 10:05:00 +0200\r\n"
    "MIME-Version: 1.0\r\nContent-Type: multipart/mixed; boundary=\"x\"\r\n\r\nno one sees this\r\n--x\r\nContent-Type: multipart/alternative; boundary=y\r\n\r\n"
    "--y\r\nContent-Type: text/plain\r\n\r\nplain\r\n--y\r\nContent-Type: text/html; charset=utf-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n"
    "<style>p{}</style><p>Hello <b>caf=C3=A9</b></p><div style=3D\"display: none\">secret</div><img src=3D\"https://spy.example/1.gif\"><img src=3D\"cid:p1\">"
    "<table><tr><td><p>One</p></td></tr></table><a href=3D\"javascript:x()\">bad</a> <a href=3D\"https://a.org/\">good</a> <a href=3D\"eemacs:part-0\">trick</a>\r\n--y--\r\n"
    "--x\r\nContent-Type: image/png\r\nContent-ID: <p1>\r\nContent-Transfer-Encoding: base64\r\n\r\niVBORw0KGgo=\r\n"
    "--x\r\nContent-Type: application/x; name=\"../../e.txt\"\r\nContent-Disposition: attachment; filename*0*=utf-8''..%2F; filename*1*=n%C3%B6.txt\r\nContent-Transfer-Encoding: base64\r\n\r\nYWJj\r\n--x--\r\n";

void letters(const Folder& f) {
    const std::string cache = (f.at / "cache").string();
    fs::create_directories(cache);
    const auto one = f.file("a.eml", kLetter);
    g_shown = office::letter(one, 0, cache);
    CHECK(has("# Hiö you\n"));
    CHECK(has("**From**  Jørn \\<j@a.org><br>**To**  b@a.org, c@a.org<br>**Date**  2024-05-06 10:05 +0200"));
    CHECK(has("Hello **café**"));
    CHECK(!g_shown.contains("secret") && !g_shown.contains("spy.example") && !g_shown.contains("no one sees") && !g_shown.contains("plain"));
    CHECK(has("Pictures this letter would load from the web are left out"));
    CHECK(has("<img src=\"" + cache));
    CHECK(has("\nOne\n"));
    CHECK(!g_shown.contains("javascript") && has("[good](https://a.org/)") && !g_shown.contains("](eemacs:part-0)"));
    CHECK(has("- [nö.txt](eemacs:part-3) <sub>about 3 bytes</sub>"));
    const std::string to = (f.at / "parts").string(), part = office::letter_part(one, 0, 3, to);
    CHECK(part == to + "/nö.txt");
    std::ifstream in(part, std::ios::binary);
    CHECK((std::string(std::istreambuf_iterator<char>(in), {}) == "abc"));
    CHECK(!trouble([&] { (void)office::letter_part(one, 0, 9, to); }).empty());
    CHECK(trouble([&] { (void)office::letter(f.file("b.eml", "just words, no letter"), 0, cache); }) == "This file isn't a letter.");

    g_shown = office::letter(f.file("c.eml", "Subject: x\n\nHi,\n\n> said *it*\n>> before\n\na   b\nc   d\n\nsee https://a.org.\n"), 0, cache);
    CHECK(has("> said \\*it\\*") && has("> > before") && has("```\na   b\nc   d\n```") && has("see [https://a.org](https://a.org)."));
}

void boxes(const Folder& f) {
    const auto box = f.file("a.mbox", "From a@b Mon Jan  1 10:00:00 2024\nFrom: A | B <a@b>\nSubject: one\nDate: 1 Jan 24 10:00 +0000\n\nhello\n>From here on\nFrom now on all is well\n\n"
                                      "From c@d Tue Jan  2 10:00:00 2024\nSubject: two\n\nbye\n\nFrom e@f Tue Jan  2 10:00:00 2024\n\nno headers\n");
    g_shown = office::letters(box, 0);
    CHECK(g_shown.starts_with("3\n") && has("| 2024-01-01 10:00 | A \\| B | [one](eemacs:letter-0) |") && has("[two](eemacs:letter-1)") && has("[No subject](eemacs:letter-2)"));
    g_shown = office::letter(box, 0, "");
    CHECK(has("hello<br>From here on<br>From now on all is well"));
    g_shown = office::letter(box, 2, "");
    CHECK(has("no headers"));
    CHECK(office::letters(box, 2).contains("letter-2") && !office::letters(box, 2).contains("letter-1"));
    CHECK(!trouble([&] { (void)office::letter(box, 3, ""); }).empty());
    CHECK(!trouble([&] { (void)office::letters(f.file("b.mbox", "nothing of the kind\n"), 0); }).empty());
}

void calendars() {
    const auto cal = [](const std::string& in) { g_shown = office::text_document("a.ics", "BEGIN:VCALENDAR\r\nX-WR-CALNAME:Work\r\n" + in + "END:VCALENDAR\r\n"); };
    cal("BEGIN:VEVENT\r\nSUMMARY:Later\\, *much*\r\nDTSTART;TZID=\"Europe/Oslo\":20240502T100000\r\nDTEND;TZID=\"Europe/Oslo\":20240502T113000\r\nRRULE:FREQ=WEEKLY;INTERVAL=2;BYDAY=TU,TH;COUNT=1\r\n"
        "LOCATION:Roo\r\n m 1\r\nBEGIN:VALARM\r\nDESCRIPTION:not this\r\nEND:VALARM\r\nDESCRIPTION:First\\n\\nsee https://a.org\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nSUMMARY:Holiday\r\nDTSTART;VALUE=DATE:20240229\r\nDTEND;VALUE=DATE:20240301\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nSUMMARY:Trip\r\nDTSTART;VALUE=DATE:20240301\r\nDTEND;VALUE=DATE:20240304\r\nSTATUS:CANCELLED\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nDTSTART:20240601T080000Z\r\nDURATION:P1DT1H30M\r\nEND:VEVENT\r\nBEGIN:VTODO\r\nSUMMARY:Pay\r\nDUE:20240701\r\nEND:VTODO\r\n");
    CHECK(has("# Work\n") && has("*5 entries*") && g_shown.find("Holiday") < g_shown.find("Later") && !g_shown.contains("not this"));
    CHECK(has("**When**  29 February 2024\n") && has("**When**  1 March 2024 – 3 March 2024") && has("~~Trip~~ (cancelled)"));
    CHECK(has("Later, \\*much\\*") && has("**When**  2 May 2024, 10:00–11:30 (Europe/Oslo)") && has("Every 2 weeks on Tuesday, Thursday, 1 time<br>") && has("**Where**  Room 1"));
    CHECK(has("1 June 2024, 08:00 UTC<br>**Lasts**  1 day, 1 hour, 30 minutes") && has("☐ Pay") && has("**Due**  1 July 2024"));
    CHECK(has("First\n\nsee [https://a.org](https://a.org)"));
    CHECK(trouble([] { (void)office::text_document("a.ics", "hello\n"); }) == "This file isn't a calendar.");
}

void people() {
    const auto card = [](const std::string& in) { g_shown = office::text_document("a.vcf", in); };
    card("BEGIN:VCARD\nVERSION:3.0\nFN:Ann Lee\nORG:Shop;Front\nTEL;TYPE=CELL:+1 2\nEMAIL;TYPE=work:a@b.c\nADR;TYPE=HOME:;;Road 1;Town;;1234;Land\nBDAY:--0203\nNOTE:x\\ny\nEND:VCARD\n");
    CHECK(has("# Ann Lee\n") && has("**Works at**  Shop, Front") && has("+1 2 (mobile)") && has("[a@b.c](mailto:a@b.c) (work)") && has("Road 1, Town, 1234, Land (home)") && has("**Born**  3 February") && has("x<br>y"));
    card("BEGIN:VCARD\r\nVERSION:2.1\r\nN;ENCODING=QUOTED-PRINTABLE;CHARSET=UTF-8:Bj=C3=B6rk;=\r\nAnn\r\nEND:VCARD\r\nBEGIN:VCARD\r\nEND:VCARD\r\n");
    CHECK(has("*2 people*") && has("## Ann Björk") && has("## No name"));
}

/// One of DER's things: what it is, how long, and what is in it.
std::string der(int tag, const std::string& in) {
    std::string out(1, static_cast<char>(tag));
    if (in.size() < 128) out += static_cast<char>(in.size());
    else out += '\x82', out += static_cast<char>(in.size() >> 8), out += static_cast<char>(in.size() & 255);
    return out + in;
}
void certificates(const Folder& f) {
    const auto name = [](const std::string& who) { return der(0x30, der(0x31, der(0x30, der(6, "\x55\x04\x03") + der(12, who)))); };
    const auto made = [&](const std::string& until) {
        const std::string rsa = der(0x30, der(6, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x01") + der(5, "")), sign = der(0x30, der(6, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0b") + der(5, ""));
        const std::string key = der(0x30, rsa + der(3, std::string(1, '\0') + der(0x30, der(2, std::string(1, '\0') + std::string(256, '\xc1')) + der(2, "\x01\x01"))));
        const std::string in = der(0xa0, der(2, "\x02")) + der(2, "\x0a\x0b") + sign + name("The Giver") + der(0x30, der(0x17, "200101000000Z") + der(0x17, until)) + name("shop.example") + key;
        return der(0x30, der(0x30, in) + sign + der(3, std::string(9, '\0')));
    };
    g_shown = office::document(f.file("a.der", made("490101000000Z")), "");
    CHECK(has("# shop.example\n") && has("**Given by**  The Giver") && has("1 January 2020, 00:00 UTC") && has("1 January 2049") && has("RSA, 2048 bits") && has("`0A:0B`"));
    g_shown = office::document(f.file("b.cer", made("210101000000Z")), "");
    CHECK(has("[!WARNING]") && has("ended on 1 January 2021"));
    g_shown = office::text_document("a.pem", "-----BEGIN PRIVATE KEY-----\nAAAA\n-----END PRIVATE KEY-----\n");
    CHECK(has("A private key") && has("keep it to yourself"));
    CHECK(!trouble([&] { (void)office::document(f.file("c.crt", "nothing"), ""); }).empty());

    g_shown = office::document(f.file("a.torrent", "d8:announce14:http://t.org/a7:comment4:*hi*4:infod5:filesld6:lengthi3e4:pathl1:d1:aeed6:lengthi2000000e4:pathl1:beee4:name3:set12:piece lengthi16384e6:pieces0:ee"), "");
    CHECK(has("# set\n") && has("2.0 MB in 2 files") && has("| d/a | 3 bytes |") && has("| b | 2.0 MB |"));
    CHECK(!trouble([&] { (void)office::document(f.file("b.torrent", "d4:infod"), ""); }).empty());
}

} // namespace

int main() {
    const Folder f;
    letters(f);
    boxes(f);
    calendars();
    people();
    certificates(f);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
