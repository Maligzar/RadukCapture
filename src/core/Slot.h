#pragma once
// ============================================================
// Slot.h -- architecture stage 1, A1.1a: a member built where the
// local it replaces was built
// ============================================================
//
// RunApp's locals become members of AppShell (src/AppShell.h,
// docs/ARCHITECTURE-PLAN.md 5.1), so a block can later move to a
// function that takes the shell. A plain member would be built when the
// shell is, at the top of RunApp, before the code that ran between the
// locals: the banner, the site, the camera check. That changes the order
// things happen in, which the plan forbids.
//
// A Slot<T> holds the storage only. RunApp builds the object with
// emplace() on the very line the local was declared, and binds a
// reference under the local's old name, so nothing below changes:
//
//     SessionLog& slog = s.slog.emplace();
//
// The shell's members are declared in the order the locals were, and a
// struct destroys its members in reverse order, so each object dies
// exactly where the local did. A slot never built (an early return
// before its line) is not destroyed.
//
// emplace() value-initializes (T()), where a bare local `T x;`
// default-initialized it: the same for every class with a constructor,
// and zero rather than indeterminate for a plain struct.
// ============================================================

#include <cassert>
#include <new>
#include <utility>

namespace raduk::core {

template <class T>
class Slot {
public:
    Slot() = default;
    Slot(const Slot&) = delete;
    Slot& operator=(const Slot&) = delete;
    ~Slot() { if (built_) get().~T(); }

    template <class... A>
    T& emplace(A&&... a) {
        assert(!built_ && "a slot is built once");
        ::new (static_cast<void*>(buf_)) T(std::forward<A>(a)...);
        built_ = true;
        return get();
    }

    bool built() const { return built_; }

    T& get() {
        assert(built_ && "read before its line in RunApp");
        return *std::launder(reinterpret_cast<T*>(buf_));
    }
    const T& get() const {
        assert(built_ && "read before its line in RunApp");
        return *std::launder(reinterpret_cast<const T*>(buf_));
    }
    T& operator*() { return get(); }
    T* operator->() { return &get(); }

private:
    alignas(T) unsigned char buf_[sizeof(T)];
    bool built_ = false;
};

}  // namespace raduk::core
