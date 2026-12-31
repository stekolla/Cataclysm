#pragma once
#if defined(__EMSCRIPTEN__)
#    include <emscripten.h>
#    include <emscripten/heap.h>
#    include <map>
#    include <string>
#endif

namespace regional_plan {
class phase_timer {
#if defined(__EMSCRIPTEN__)
    static inline thread_local std::map<std::string, double> totals;
    static inline thread_local bool enabled = false;
    double last = enabled ? emscripten_get_now() : 0;

public:
    void mark(const char* phase) {
        if (!enabled) { return; }
        const double now = emscripten_get_now();
        totals[phase] += now - last;
        last = now;
    }
    void discarded(int attempt, int areas, const char* reason) {
        if (!enabled) { return; }
        const auto elapsed = emscripten_get_now() - last;
        totals["discarded"] += elapsed;
        emscripten_log(
            EM_LOG_CONSOLE, "Regional retry attempt=%d areas=%d discardedMs=%.1f reason=%s",
            attempt, areas, elapsed, reason);
    }
    static void begin() {
        totals.clear();
        enabled = true;
    }
    static void report() {
        enabled = false;
        std::string summary;
        for (const auto& [phase, ms] : totals) {
            summary += " " + phase + "=" + std::to_string(static_cast<int>(ms));
        }
        emscripten_log(EM_LOG_CONSOLE, "World generation (ms)%s wasmHeapBytes=%zu", summary.c_str(),
                       emscripten_get_heap_size());
    }
#else
public:
    void mark(const char*) {}
    void discarded(int, int, const char*) {}
    static void begin() {}
    static void report() {}
#endif
};
} // namespace regional_plan
