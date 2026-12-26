// eemacs::elisp — init.el, run by the process's engine.

#include <eemacs/elisp/elisp.hpp>

#include <eemacs/core/config.hpp>
#include <eemacs/elisp/engine.hpp>

namespace eemacs::elisp {

namespace {

std::optional<core::InitResult> run_init(const std::filesystem::path& file) {
    Engine& e = engine();
    if (!e.ok()) return std::nullopt;   // no Emacs Lisp: the scan stands in
    auto r = e.run_init(file);
    if (!r.evaluated) return std::nullopt;
    return r;
}

} // namespace

void install() noexcept { core::set_init_runner(&run_init); }

} // namespace eemacs::elisp
