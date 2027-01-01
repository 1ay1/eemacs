#pragma once
// eemacs::office — a library of the system's, opened when it is first needed.

#include <initializer_list>

#if __has_include(<dlfcn.h>)
#include <dlfcn.h>
#endif

namespace eemacs::office {

/// A library by the first of its names that is there. It stays open.
class Library {
  public:
    explicit Library([[maybe_unused]] std::initializer_list<const char*> names) {
#if __has_include(<dlfcn.h>)
        for (const char* n : names)
            if (at_ = ::dlopen(n, RTLD_NOW | RTLD_LOCAL); at_ != nullptr) return;
#endif
    }
    /// False when it has no such function.
    template <class F> bool find([[maybe_unused]] F*& f, [[maybe_unused]] const char* name) const {
#if __has_include(<dlfcn.h>)
        if (at_ != nullptr) f = reinterpret_cast<F*>(::dlsym(at_, name));
#endif
        return f != nullptr;
    }

  private:
    void* at_ = nullptr;
};

} // namespace eemacs::office
