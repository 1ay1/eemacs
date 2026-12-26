#pragma once
// eemacs::core — small vocabulary types the standard library is getting but
// not every one ships yet (libc++ lacks C++26's inplace_vector and
// function_ref). Shaped like the standard ones, so swapping them for
// std:: later is a rename.

#include <array>
#include <cassert>
#include <cstddef>
#include <functional>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace eemacs::core {

/// A vector with a fixed capacity N, stored inline (std::inplace_vector).
template <class T, std::size_t N>
class inplace_vector {
  public:
    using value_type = T;
    using size_type = std::size_t;
    using iterator = T*;
    using const_iterator = const T*;

    constexpr inplace_vector() noexcept = default;
    constexpr inplace_vector(std::initializer_list<T> xs) {
        for (const T& x : xs) push_back(x);
    }
    constexpr inplace_vector(const inplace_vector& o) {
        for (const T& x : o) push_back(x);
    }
    constexpr inplace_vector(inplace_vector&& o) noexcept(std::is_nothrow_move_constructible_v<T>) {
        for (T& x : o) push_back(std::move(x));
    }
    constexpr inplace_vector& operator=(const inplace_vector& o) {
        if (this != &o) { clear(); for (const T& x : o) push_back(x); }
        return *this;
    }
    constexpr inplace_vector& operator=(inplace_vector&& o) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (this != &o) { clear(); for (T& x : o) push_back(std::move(x)); }
        return *this;
    }
    constexpr ~inplace_vector() { clear(); }

    template <class... A>
    constexpr T& emplace_back(A&&... a) {
        assert(size_ < N && "inplace_vector: over capacity");
        T* p = std::construct_at(data() + size_, std::forward<A>(a)...);
        ++size_;
        return *p;
    }
    constexpr T& push_back(const T& x) { return emplace_back(x); }
    constexpr T& push_back(T&& x) { return emplace_back(std::move(x)); }
    constexpr void pop_back() { std::destroy_at(data() + --size_); }
    constexpr void clear() noexcept {
        while (size_ > 0) pop_back();
    }

    [[nodiscard]] constexpr size_type size() const noexcept { return size_; }
    [[nodiscard]] static constexpr size_type capacity() noexcept { return N; }
    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }
    [[nodiscard]] constexpr T* data() noexcept { return std::launder(reinterpret_cast<T*>(storage_.data())); }
    [[nodiscard]] constexpr const T* data() const noexcept {
        return std::launder(reinterpret_cast<const T*>(storage_.data()));
    }
    [[nodiscard]] constexpr T& operator[](size_type i) noexcept { return data()[i]; }
    [[nodiscard]] constexpr const T& operator[](size_type i) const noexcept { return data()[i]; }
    [[nodiscard]] constexpr T& front() noexcept { return data()[0]; }
    [[nodiscard]] constexpr T& back() noexcept { return data()[size_ - 1]; }
    [[nodiscard]] constexpr iterator begin() noexcept { return data(); }
    [[nodiscard]] constexpr iterator end() noexcept { return data() + size_; }
    [[nodiscard]] constexpr const_iterator begin() const noexcept { return data(); }
    [[nodiscard]] constexpr const_iterator end() const noexcept { return data() + size_; }

  private:
    alignas(T) std::array<std::byte, sizeof(T) * N> storage_{};
    size_type size_ = 0;
};

template <class Sig>
class function_ref;

/// A non-owning reference to a callable (std::function_ref): two pointers,
/// no allocation. The callable must outlive the reference.
template <class R, class... A>
class function_ref<R(A...) const> {
  public:
    /// A plain function: held by pointer (no object to point at).
    constexpr function_ref(R (*f)(A...)) noexcept   // NOLINT: implicit, as std::function_ref
        : fn_(f), call_([](const function_ref* self, A... a) -> R { return self->fn_(std::forward<A>(a)...); }) {}

    template <class F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, function_ref> && !std::is_function_v<std::remove_pointer_t<std::decay_t<F>>> &&
                 std::is_invocable_r_v<R, const F&, A...>)
    constexpr function_ref(const F& f) noexcept   // NOLINT: implicit, as std::function_ref
        : obj_(static_cast<const void*>(std::addressof(f))),
          call_([](const function_ref* self, A... a) -> R {
              return std::invoke(*static_cast<const F*>(self->obj_), std::forward<A>(a)...);
          }) {}

    constexpr R operator()(A... a) const { return call_(this, std::forward<A>(a)...); }

  private:
    union {
        const void* obj_;
        R (*fn_)(A...);
    };
    R (*call_)(const function_ref*, A...);
};

}  // namespace eemacs::core
