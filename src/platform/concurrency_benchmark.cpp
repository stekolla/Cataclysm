// Entry points for the isolated browser comparison. The player does not link this module.
#include "concurrency_workloads.h"

#ifdef CATA_POOL_BENCHMARK
#    include "thread_pool.h"

#    include <atomic>
#endif

#include <algorithm>
#include <cstdint>
#include <emscripten.h>
#include <memory>
#include <span>
#include <vector>

namespace {
using namespace concurrency;
using word = std::uint32_t;
workload kind;
std::vector<word> inputs;
std::vector<word> outputs;
std::size_t input_size;
std::size_t output_size;
int jobs;
#ifdef CATA_POOL_BENCHMARK
std::unique_ptr<cata_thread_pool> pool;
std::atomic<int> active{};
std::atomic<int> peak{};
#endif
} // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE int initialize_pool(unsigned workers) {
#ifdef CATA_POOL_BENCHMARK
    if (workers > 4 || pool) { return -1; }
    pool = std::make_unique<cata_thread_pool>(workers);
    return pool->num_workers();
#else
    return workers == 0 ? 0 : -1;
#endif
}

EMSCRIPTEN_KEEPALIVE int prepare_batch(unsigned workload_id, int count) {
    if (workload_id > 3 || count < 1 || count > 25) { return 0; }
    kind = static_cast<workload>(workload_id);
    jobs = count;
    input_size = workload_input_words(kind);
    output_size = workload_output_words(kind);
    inputs.resize(jobs * input_size);
    outputs.resize(jobs * output_size);
    return 1;
}

EMSCRIPTEN_KEEPALIVE auto input_words() -> unsigned { return input_size; }
EMSCRIPTEN_KEEPALIVE auto output_words() -> unsigned { return output_size; }
EMSCRIPTEN_KEEPALIVE auto input_data() -> word* { return inputs.data(); }
EMSCRIPTEN_KEEPALIVE auto output_data() -> word* { return outputs.data(); }

EMSCRIPTEN_KEEPALIVE int concurrent_jobs() {
#ifdef CATA_POOL_BENCHMARK
    if (pool && pool->num_workers()) { return peak.load(); }
#endif
    return 1;
}

EMSCRIPTEN_KEEPALIVE int run_batch(word seed, int first, bool reverse) {
    if (!jobs || first < 0 || first > 25 - jobs) { return 0; }
    const auto run = [=](int i) {
        return run_workload(
            kind, std::span<const word>(inputs).subspan(i * input_size, input_size),
            std::span<word>(outputs).subspan(i * output_size, output_size), seed, first + i);
    };
#ifdef CATA_POOL_BENCHMARK
    if (pool && pool->num_workers()) {
        peak = 0;
        const auto measured = [&](int index) {
            const int current = ++active;
            int previous = peak.load();
            while (current > previous && !peak.compare_exchange_weak(previous, current)) {}
            const bool ok = run(index);
            --active;
            return ok;
        };
        std::vector<std::future<bool>> results;
        for (int i = 0; i < jobs; ++i) {
            results.push_back(pool->submit_returning(measured, reverse ? jobs - 1 - i : i));
        }
        bool ok = true;
        for (auto& result : results) { ok &= result.get(); }
        return ok;
    }
#endif
    for (int i = 0; i < jobs; ++i) {
        if (!run(reverse ? jobs - 1 - i : i)) { return 0; }
    }
    return 1;
}
}
