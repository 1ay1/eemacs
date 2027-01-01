#include "kinds.hpp"
#include "ole.hpp"
#include "xml.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <map>
#include <new>
#include <string_view>

#include <sys/resource.h>

namespace eemacs::office {

namespace {

[[nodiscard]] std::string ending(const std::string& file) {
    const auto name = file.substr(file.rfind('/') == file.npos ? 0 : file.rfind('/') + 1);
    const auto dot = name.rfind('.');
    return dot == name.npos ? std::string() : lower(name.substr(dot + 1));
}

/// A ZIP is what is in it, whatever the file is called.
[[nodiscard]] std::string zipped(const Zip& z, Pictures& pictures) {
    const std::string type = z.read("mimetype");
    if (type.contains("opendocument.text")) return odt(z, pictures);
    if (type.contains("opendocument.presentation")) return odp(z, pictures);
    if (type.contains("epub") || z.has("META-INF/container.xml")) return epub(z, pictures);
    if (z.has("word/document.xml") || (z.has("[Content_Types].xml") && z.read("[Content_Types].xml").contains("wordprocessingml"))) return docx(z, pictures);
    if (z.has("ppt/presentation.xml") || (z.has("[Content_Types].xml") && z.read("[Content_Types].xml").contains("presentationml"))) return pptx(z, pictures);
    if (z.has("content.xml")) return odt(z, pictures);
    // a book in a ZIP: name.fb2.zip
    if (z.entries().size() == 1 && lower(z.entries()[0].name).ends_with(".fb2")) return fb2(z.read(z.entries()[0]), pictures);
    throw Trouble("This file isn't a document of a kind that can be shown.");
}

/// Office's files from before 2007 are what is in them, too.
[[nodiscard]] std::string old_office(Bytes b, Pictures& pictures) {
    const Ole o(b);
    if (o.has("PowerPoint Document") || o.has("PP40")) return ppt(b, pictures);
    if (o.has("WordDocument")) return doc(b, pictures);
    if (o.has("EncryptedPackage")) throw Trouble("This document is locked with a password.");
    throw Trouble("This file is damaged, or it isn't a document of a kind that can be shown.");
}

} // namespace

std::string text_document(const std::string& name, std::string_view text, const std::string& cache) {
    using Reader = std::string (*)(std::string_view, Pictures&);
    static constexpr Reader kOrg = [](std::string_view t, Pictures&) { return org(t); }, kRst = [](std::string_view t, Pictures&) { return rst(t); }, kKeys = [](std::string_view t, Pictures&) { return certificates(bytes(t)); };
    static const std::map<std::string, Reader, std::less<>> kReaders{{"org", kOrg}, {"rst", kRst}, {"rest", kRst}, {"ics", calendar}, {"ical", calendar}, {"ifb", calendar}, {"vcs", calendar}, {"vcf", cards}, {"vcard", cards}, {"pem", kKeys}};
    const auto it = kReaders.find(ending(name));
    if (it == kReaders.end()) return {};
    if (text.size() > 64u << 20) throw Trouble("This file is too long to be shown as a page.");
    if (trimmed(text.substr(0, 4096)).empty() && text.size() < 4096) return "*This file is empty.*\n";
    Pictures pictures(cache);
    const std::string out = it->second(xml::utf8(std::string(text), false), pictures);
    return out.empty() ? "*This file is empty.*\n" : out;
}

std::string document(const std::string& file, const std::string& cache) {
    const File f(file);
    const Bytes b = f.all();
    Pictures pictures(cache);
    if (b.empty()) return "*This file is empty.*\n";
    const std::string_view t = text(b);
    std::string out = text_document(file, t, cache);
    if (!out.empty()) return out;
    if (const std::string is = ending(file); is == "torrent") return torrent(b);
    else if (is == "crt" || is == "cer" || is == "der" || is == "csr" || is == "p10" || is == "p7b" || is == "p7c" || is == "spc") return certificates(b);
    if (Ole::is(b)) out = old_office(b, pictures);   // (first: there may be a ZIP in it)
    else if (const Zip z(b); !z.entries().empty()) out = zipped(z, pictures);
    else if (const Source s{file, b, pictures}; ending(file) == "fodt") out = flat_odt(s);
    else if (ending(file) == "fb2") out = fb2(t, pictures);
    else if (t.starts_with("{\\rtf")) out = rtf(t, pictures);
    else if (t.starts_with("PK\x03\x04")) throw Trouble("This file is damaged: it ends early, or its parts can't be found.");
    else if (const auto first = le16(b, 0); first == 0xA5DB || first == 0xA5DC) out = doc(b, pictures);   // Word 2 and 6 without a container
    else if (const std::string head = lower(t.substr(0, 4096)); head.contains("<w:worddocument")) out = word_xml(t, pictures);
    else if (head.contains("<html") && ending(file).starts_with("do")) out = web_letter(xml::utf8(std::string(t)), [](const std::string& a) { return a; }, [](const std::string&) { return std::string(); });   // what many programs call a .doc
    else throw Trouble("This file isn't a document of the kind its name says.");
    return out.empty() ? "*This document is empty.*\n" : out;
}

namespace {

/// What is typed in a file named `name`, saved or not, as a page.
[[nodiscard]] std::string typed(const std::string& name, const std::string& cache) {
    std::string t, out;
    for (char part[65536];;) { const auto n = std::fread(part, 1, sizeof part, stdin); if (n == 0) break; t.append(part, n); }
    if (out = text_document(name, t, cache); out.empty()) throw Trouble("This isn't a kind of text that can be shown as a page.");
    return out;
}

/// What this program can be started for, how many words follow it, and the seconds it may take.
struct Mode { std::string_view what; int args; rlim_t seconds; std::string (*run)(char** args); };
constexpr Mode kModes[] = {
    {"--document", 2, 60, [](char** a) { return document(a[0], a[1]); }},
    {"--text", 1, 60, [](char** a) { return typed(a[0], ""); }},
    {"--text", 2, 60, [](char** a) { return typed(a[0], a[1]); }},   // and its pictures go there
    {"--letters", 2, 60, [](char** a) { return letters(a[0], std::atol(a[1])); }},
    {"--letter", 3, 60, [](char** a) { return letter(a[0], std::atol(a[1]), a[2]); }},
    {"--letter-part", 4, 120, [](char** a) { return letter_part(a[0], std::atol(a[1]), std::atoi(a[2]), a[3]); }},
    {"--sheet", 2, 60, [](char** a) { return sheet(a[0], std::atoi(a[1])); }},
    {"--sheets", 1, 60, [](char** a) { std::string out; for (std::string name : sheets(a[0])) { std::ranges::replace(name, '\n', ' '); out += name + "\n"; } return out; }},
    {"--archive", 1, 120, [](char** a) { return archive(a[0]); }},
    {"--extract", 3, 1800, [](char** a) { return extract(a[0], a[1], a[2]); }},
    {"--bytes", 3, 60, [](char** a) { return bytes_shown(a[0], std::strtoull(a[1], nullptr, 10), std::strtoull(a[2], nullptr, 10)); }},
    {"--find-bytes", 5, 600, [](char** a) { return bytes_found(a[0], a[1], std::string_view(a[2]) == "hex", std::strtoull(a[3], nullptr, 10), std::string_view(a[4]) == "back"); }},
    {"--tables", 1, 60, [](char** a) { return tables(a[0]); }},
    {"--table-rows", 5, 60, [](char** a) { return table_rows(a[0], std::atoi(a[1]), std::atol(a[2]), std::atoi(a[3]), a[4]); }},
};

} // namespace

std::optional<int> child(int argc, char** argv) {
    const std::string_view what = argc > 1 ? argv[1] : "";
    const auto mode = std::ranges::find_if(kModes, [&](const Mode& m) { return m.what == what && argc == m.args + 2; });
    if (mode == std::end(kModes)) return std::nullopt;
    // a file made to use up the machine ends this process and nothing else
    const auto limit = [](auto what, rlim_t most) { rlimit l{}; if (::getrlimit(what, &l) == 0) { l.rlim_cur = std::min<rlim_t>(l.rlim_max, most); ::setrlimit(what, &l); } };
    limit(RLIMIT_CPU, mode->seconds);
    limit(RLIMIT_CORE, 0);
#if defined(__linux__) && !defined(__SANITIZE_ADDRESS__)
    limit(RLIMIT_AS, rlim_t{6} << 30);
#endif
    try {
        const std::string out = mode->run(argv + 2);
        std::fwrite(out.data(), 1, out.size(), stdout);
        return std::fflush(stdout) == 0 ? 0 : 1;
    } catch (const Trouble& e) { std::fprintf(stderr, "%s\n", e.what()); }
    catch (const std::bad_alloc&) { std::fprintf(stderr, "This file takes more memory than it may.\n"); }
    catch (const std::exception&) { std::fprintf(stderr, "This file is damaged.\n"); }
    return 1;
}

} // namespace eemacs::office
