// eemacs::elisp — init.el, run in elispp.

#include <eemacs/elisp/elisp.hpp>

#include <eemacs/core/config.hpp>

#include <elispp/elispp.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace eemacs::elisp {

namespace {

// the driver: watches the settings' variables while init.el runs
constexpr char k_driver[] = {
#embed "../lisp/eemacs-init.el"
    , 0};

/// Everything Lisp says goes here, never to the terminal: the TUI owns it.
struct QuietHost : elispp::Host {
    std::vector<std::string>* messages = nullptr;
    void message(std::string_view text) override {
        if (messages && !text.empty()) messages->emplace_back(text);
    }
    void clear_message() override {}
    std::optional<elispp::Value> read_event(double) override { return std::nullopt; }
};

/// "(quote (a b c))"
[[nodiscard]] std::string quoted_list(const std::vector<std::string>& syms) {
    std::string s = "(quote (";
    for (const auto& x : syms) s += x + " ";
    s += "))";
    return s;
}

/// "\"/path\"" — a Lisp string literal.
[[nodiscard]] std::string lisp_string(std::string_view v) {
    std::string s = "\"";
    for (const char c : v) {
        if (c == '"' || c == '\\') s += '\\';
        s += c;
    }
    return s + "\"";
}

/// The driver's records back into an InitResult (see eemacs-run-init).
void parse_records(std::string_view out, core::InitResult& r) {
    while (!out.empty()) {
        const auto nl = out.find('\n');
        const std::string_view line = out.substr(0, nl);
        out = nl == std::string_view::npos ? std::string_view{} : out.substr(nl + 1);
        const bool failure = !line.empty() && line.front() == '\x1e';
        const std::string_view rec = failure ? line.substr(1) : line;
        const auto a = rec.find('\x1f');
        if (a == std::string_view::npos) continue;
        if (failure) {
            r.error = core::InitError{std::stoi(std::string(rec.substr(0, a))), std::string(rec.substr(a + 1))};
            continue;
        }
        const auto b = rec.find('\x1f', a + 1);
        if (b == std::string_view::npos) continue;
        r.sets.insert_or_assign(std::string(rec.substr(0, a)),
                                core::InitSetting{std::string(rec.substr(b + 1)),
                                                  std::stoi(std::string(rec.substr(a + 1, b - a - 1)))});
    }
}

std::optional<core::InitResult> run_init(const std::filesystem::path& file) {
    core::InitResult r;
    QuietHost host;
    host.messages = &r.messages;
    elispp::Options opt;
    opt.lisp_stack_bytes = std::size_t(256) << 20;
    elispp::Runtime rt(opt, &host);
    bool ok = false;
    rt.run([&] {
        try {
            rt.bootstrap();
            // without Emacs's own Lisp there's no use-package, no advice: scan
            if (rt.eval_to_string("(and (fboundp 'advice-add) (fboundp 'add-variable-watcher))") != "t") return 0;
            rt.eval(k_driver);
            const auto out = rt.princ(rt.eval("(eemacs-run-init " + lisp_string(file.string()) + " " +
                                              quoted_list(core::init_symbols()) + ")"));
            parse_records(out, r);
            r.evaluated = true;
            ok = true;
        } catch (...) {
            // a fault in the driver or the engine, not in init.el (the driver
            // catches those): fall back to the scan rather than lose settings
        }
        return 0;
    });
    if (!ok) return std::nullopt;
    return r;
}

} // namespace

void install() noexcept { core::set_init_runner(&run_init); }

} // namespace eemacs::elisp
