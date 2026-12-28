// eemacs::elisp — core::remote for Lisp: what eemacs-remote.el's file-name
// handler is made of. A call that waits for the server ends at C-g.

#include "remote_lisp.hpp"

#include <algorithm>
#include <cerrno>
#include <map>
#include <mutex>
#include <utility>

#include <eemacs/core/remote.hpp>
#include <elispp/defun.hpp>

#include "core/value.hpp"
#include "gc/heap.hpp"
#include "runtime/runtime.hpp"

namespace eemacs::elisp {

namespace remote = core::remote;

namespace {

using el::Value;

[[nodiscard]] std::string str(Value v) { return el::stringp(v) ? std::string(el::xstring(v)->sv()) : std::string(); }
[[nodiscard]] std::int64_t num(Value v, std::int64_t fallback = 0) { return el::fixnump(v) ? el::xfixnum(v) : fallback; }
[[nodiscard]] Value text(std::string_view s) { return el::make_string_auto(std::string(s)); }

[[nodiscard]] bool give_up() { return el::quit_pending.load() && el::nilp(el::find_symbol_value(el::intern("inhibit-quit"))); }

/// Nothing if it went well, else the Lisp error it is.
void need(const remote::Reply& r, const char* doing, std::string_view file) {
    if (r.ok) return;
    if (r.stopped) {
        el::maybe_quit();
        el::xsignal0(el::intern("quit"));
    }
    const char* sym = r.lost ? "remote-file-error"
                    : r.error == ENOENT ? "file-missing"
                    : r.error == EEXIST ? "file-already-exists"
                    : r.error == EACCES || r.error == EPERM ? "permission-denied"
                                                            : "file-error";
    std::string why = r.why;
    if (r.lost) why = why == "not connected" ? "Not connected to the server" : "The connection to the server was lost";
    el::xsignal3(el::intern(sym), text(doing), text(why), text(file));
}

/// (HIGH LOW USEC PSEC), as `file-attributes' gives a local file's: two times may be compared by `equal'.
[[nodiscard]] Value time_of(std::int64_t ns) {
    std::int64_t s = ns / 1000000000, n = ns % 1000000000;
    if (n < 0) n += 1000000000, --s;
    Value out = Qnil;
    for (const std::int64_t v : {n % 1000 * 1000, n / 1000, s & 0xFFFF, s >> 16}) out = el::cons(el::make_fixnum(v), out);
    return out;
}

/// "drwxr-xr-x"
[[nodiscard]] std::string mode_words(std::uint32_t m) {
    std::string s = "?rwxrwxrwx";
    switch (m & 0170000) {
    case 0040000: s[0] = 'd'; break;
    case 0100000: s[0] = '-'; break;
    case 0120000: s[0] = 'l'; break;
    case 0020000: s[0] = 'c'; break;
    case 0060000: s[0] = 'b'; break;
    case 0010000: s[0] = 'p'; break;
    case 0140000: s[0] = 's'; break;
    default: break;
    }
    for (std::uint32_t i = 0; i < 9; ++i)
        if (!(m >> (8 - i) & 1)) s[i + 1] = '-';
    if (m & 04000) s[3] = s[3] == 'x' ? 's' : 'S';
    if (m & 02000) s[6] = s[6] == 'x' ? 's' : 'S';
    if (m & 01000) s[9] = s[9] == 'x' ? 't' : 'T';
    return s;
}

/// As `file-attributes' gives them.
[[nodiscard]] Value attributes(const remote::Record& r, bool names) {
    if (!r.there()) return Qnil;
    const Value v[] = {r.link() ? text(r.target) : (r.mode & 0170000) == 0040000 ? Qt : Qnil,
                       el::make_fixnum(r.links),
                       names ? text(r.user) : el::make_fixnum(r.uid),
                       names ? text(r.group) : el::make_fixnum(r.gid),
                       time_of(r.accessed), time_of(r.modified), time_of(r.changed),
                       el::make_integer(r.size), text(mode_words(r.mode)), Qt,
                       el::make_integer(static_cast<std::int64_t>(r.inode)), el::make_integer(static_cast<std::int64_t>(r.device))};
    Value out = Qnil;
    for (std::size_t i = std::size(v); i-- > 0;) out = el::cons(v[i], out);
    return out;
}

/// No collection while a list is built.
struct Still {
    bool was = std::exchange(el::gc_inhibit, true);
    ~Still() { el::gc_inhibit = was; }
};

[[nodiscard]] std::vector<std::string> strings(Value l) {
    std::vector<std::string> out;
    for (; el::consp(l); l = el::XCDR(l)) {
        const Value v = el::XCAR(l);
        out.push_back(el::fixnump(v) ? std::to_string(el::xfixnum(v)) : str(v));
    }
    return out;
}

[[nodiscard]] Value list_of(const std::vector<std::string>& v) {
    const Still still;
    Value out = Qnil;
    for (std::size_t i = v.size(); i-- > 0;) out = el::cons(el::make_string(v[i], false), out);
    return out;
}

} // namespace

void install_remote_primitives(std::function<void(std::string)> post) {
    // answers on their way to Lisp, by the number they were asked under
    struct Answers { std::mutex mu; std::map<std::int64_t, remote::Reply> here; std::int64_t next = 0; };
    static auto& answers = *new Answers();   // (a link's thread may outlive main)
    static std::function<void(std::string)> to_lisp;
    to_lisp = post;
    // (HOST REQUEST) → N: ask and don't wait; `eemacs-remote--answered' is called with N
    DEFUN("eemacs--remote-post", (Value host, Value request) -> Value {
        std::int64_t n;
        {
            std::lock_guard lk(answers.mu);
            n = ++answers.next;
        }
        remote::post(str(host), strings(request), [n](remote::Reply r) {
            {
                std::lock_guard lk(answers.mu);
                answers.here[n] = std::move(r);
            }
            to_lisp("(eemacs-remote--answered " + std::to_string(n) + ")");
        });
        return el::make_fixnum(n);
    });
    // (N) → the fields of the answer to N, or nil: it could not
    DEFUN("eemacs--remote-answer", (Value n) -> Value {
        remote::Reply r;
        {
            std::lock_guard lk(answers.mu);
            if (const auto it = answers.here.find(num(n)); it != answers.here.end()) r = std::move(it->second), answers.here.erase(it);
        }
        return r.ok ? list_of(r.fields) : Qnil;
    });
    // (HOST) → ("NAME=VALUE"...), nil until it has said
    DEFUN("eemacs--remote-env", (Value host) -> Value { return list_of(remote::environment(str(host))); });
    // (HOST NAME) → where the program is, nil: nowhere; `unknown' until the host has said
    DEFUN("eemacs--remote-program", (Value host, Value name) -> Value {
        const auto p = remote::program(str(host), str(name));
        return !p ? el::intern("unknown") : p->empty() ? Qnil : text(*p);
    });
    remote::on_state([post = std::move(post)](const std::string& host, remote::State s) {
        std::string name;
        for (const char c : host) {
            if (c == '"' || c == '\\') name += '\\';
            name += c;
        }
        post("(eemacs-remote--state-changed \"" + name + "\" '" + (s == remote::State::up ? "up" : "lost") + ")");
    });
    // (HOST SSH): start the helper through SSH, a command that runs its last argument there; t, or why not
    DEFUN("eemacs--remote-attach", (Value host, Value ssh) -> Value {
        std::string why;
        return remote::attach(str(host), strings(ssh), why) ? Qt : text(why);
    });
    DEFUN("eemacs--remote-detach", (Value host) -> Value { remote::detach(str(host)); return Qnil; });
    // (HOST) → `connecting', `up', `lost' or nil
    DEFUN("eemacs--remote-state", (Value host) -> Value {
        switch (remote::state(str(host))) {
        case remote::State::connecting: return el::intern("connecting");
        case remote::State::up: return el::intern("up");
        case remote::State::lost: return el::intern("lost");
        case remote::State::none: break;
        }
        return Qnil;
    });
    DEFUN("eemacs--remote-why", (Value host) -> Value { return text(remote::why_lost(str(host))); });
    // (HOST) → (HOME USER NODE SYSTEM MACHINE SHELL UID LATENCY-MS)
    DEFUN("eemacs--remote-info", (Value host) -> Value {
        const auto i = remote::info(str(host));
        if (!i) return Qnil;
        const Still still;
        const Value v[] = {text(i->home), text(i->user), text(i->node), text(i->system), text(i->machine), text(i->shell),
                           el::make_fixnum(i->uid), el::make_float(i->latency_ms)};
        Value out = Qnil;
        for (std::size_t k = std::size(v); k-- > 0;) out = el::cons(v[k], out);
        return out;
    });
    // (HOST PATH ID-FORMAT) → as `file-attributes'
    DEFUN("eemacs--remote-attributes", (Value host, Value path, Value format) -> Value {
        remote::Reply trouble;
        const auto r = remote::stat(str(host), str(path), give_up, &trouble);
        if (!r.there()) need(trouble, "Getting attributes", str(path));
        const Still still;
        return attributes(r, format == el::intern("string"));
    });
    // (HOST PATH WHAT): is it there (`e'), a folder (`d'), a file (`f'), may it be read (`r'), written (`w'), run (`x')?
    // `l': a link's target; `m': its mode; `t': when it was changed; `s': its size
    DEFUN("eemacs--remote-test", (Value host, Value path, Value what) -> Value {
        const std::string h = str(host), p = str(path);
        const auto w = static_cast<char>(num(what));
        remote::Reply trouble;
        const auto r = remote::stat(h, p, give_up, &trouble);
        if (!r.there()) {
            need(trouble, "Looking for", p);
            return Qnil;
        }
        switch (w) {
        case 'e': return r.exists() ? Qt : Qnil;
        case 'd': return r.dir() ? Qt : Qnil;
        case 'f': return r.regular() ? Qt : Qnil;
        case 'l': return r.link() ? text(r.target) : Qnil;
        case 'm': return r.exists() ? el::make_fixnum(r.follow & 07777) : Qnil;
        case 't': return time_of(r.modified);
        case 's': return el::make_integer(r.size);
        default: return remote::may(h, p, w, give_up) ? Qt : Qnil;
        }
    });
    // (HOST PATH FORMAT) → ((NAME DIR-P . ATTRIBUTES)...), without . and ..; ATTRIBUTES only with a FORMAT (`integer', `string')
    DEFUN("eemacs--remote-list", (Value host, Value path, Value format) -> Value {
        remote::Reply trouble;
        const auto all = remote::list(str(host), str(path), give_up, &trouble);
        if (!all) need(trouble, "Opening directory", str(path));
        const Still still;
        Value out = Qnil;
        for (std::size_t i = all ? all->size() : 0; i-- > 0;) {
            const auto& e = (*all)[i];
            const Value a = el::nilp(format) ? Qnil : attributes(e.record, format == el::intern("string"));
            out = el::cons(el::cons(text(e.name), el::cons(e.dir ? Qt : Qnil, a)), out);
        }
        return out;
    });
    // (HOST DOING FILE WHAT ARGS...) → the answer's fields, bytes; an error says DOING FILE
    DEFUN("eemacs--remote-ask", (Value host, Value doing, Value file, Value request) -> Value {
        const auto r = remote::ask(str(host), strings(request), give_up);
        need(r, str(doing).c_str(), str(file));
        return list_of(r.fields);
    });
    DEFUN("eemacs--remote-get", (Value host, Value path, Value local) -> Value {
        need(remote::get(str(host), str(path), str(local), give_up), "Opening input file", str(path));
        return Qt;
    });
    // (HOST LOCAL PATH HOW MODE)
    DEFUN("eemacs--remote-put", (Value host, Value local, Value path, Value how, Value mode) -> Value {
        need(remote::put(str(host), str(local), str(path), str(how), static_cast<int>(num(mode)), give_up), "Opening output file", str(path));
        return Qt;
    });
    // (HOST DIR ARGV INPUT ENV) → (CODE OUTPUT ERRORS)
    DEFUN("eemacs--remote-run", (Value host, Value dir, Value argv, Value input, Value env) -> Value {
        const auto args = strings(argv);
        const auto r = remote::run(str(host), str(dir), args, str(input), strings(env), give_up);
        need(r, "Searching for program", args.empty() ? "" : args.front());
        return list_of(r.fields);
    });
    DEFUN("eemacs--remote-prefetch", (Value host, Value path) -> Value { remote::prefetch(str(host), str(path)); return Qnil; });
    DEFUN("eemacs--remote-forget", (Value host, Value path) -> Value { remote::forget(str(host), str(path)); return Qnil; });
    // (HOST): ask how far it is (the next `eemacs--remote-info' says)
    DEFUN("eemacs--remote-ping", (Value host) -> Value { remote::post(str(host), {"ping"}); return Qnil; });
}

} // namespace eemacs::elisp
