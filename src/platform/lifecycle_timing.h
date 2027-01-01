#pragma once

#if defined(CATA_BROWSER_LIFECYCLE)
#    include <emscripten.h>
#endif

namespace lifecycle_timing {

// The browser benchmark installs the trace before launching the game.
inline auto enabled() -> bool {
#if defined(CATA_BROWSER_LIFECYCLE)
    return EM_ASM_INT({ return Array.isArray(globalThis.cataclysmLifecycle); });
#else
    return false;
#endif
}

inline auto now() -> double {
#if defined(CATA_BROWSER_LIFECYCLE)
    return emscripten_get_now();
#else
    return 0;
#endif
}

#if defined(CATA_BROWSER_LIFECYCLE)
void publish(const char* name, double ms);
#endif

// Publish on the main thread. Workers can measure durations and return them to their callers.
inline auto record([[maybe_unused]] const char* name, [[maybe_unused]] double ms) -> void {
#if defined(CATA_BROWSER_LIFECYCLE)
    publish(name, ms);
#endif
}

class scope {
    const char* name_;
    double started_;

public:
    explicit scope(const char* name)
        : name_(enabled() ? name : nullptr),
          started_(name_ ? now() : 0) {}
    scope(const scope&) = delete;
    auto operator=(const scope&) -> scope& = delete;
    ~scope() { finish(); }

    auto finish() -> void {
        if (name_) {
            record(name_, now() - started_);
            name_ = nullptr;
        }
    }
};

} // namespace lifecycle_timing
