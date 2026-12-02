#include "rng.h"

#include "calendar.h"
#include "cata_utility.h"
#include "units.h"
#include "utils/scoped_rng.h"
#include "weighted_list.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <utility>

namespace {
thread_local cata_default_random_engine* scoped_engine = nullptr;

// Two engine draws give a uniform base-N value over a range larger than 32 bits.
auto scoped_bounded(std::uint64_t count) -> std::uint64_t {
    constexpr auto base = static_cast<std::uint64_t>(
        cata_default_random_engine::max() - cata_default_random_engine::min() + 1);
    const auto limit = base * base - (base * base % count);
    std::uint64_t sample;
    do {
        const auto high = (*scoped_engine)() - cata_default_random_engine::min();
        const auto low = (*scoped_engine)() - cata_default_random_engine::min();
        sample = high * base + low;
    } while (sample >= limit);
    return sample % count;
}

auto scoped_fraction() -> double {
    constexpr auto count = std::uint64_t{1} << 53;
    return static_cast<double>(scoped_bounded(count)) / static_cast<double>(count);
}
} // namespace

unsigned int rng_bits() {
    if (scoped_engine) { return static_cast<unsigned int>(scoped_bounded(std::uint64_t{1} << 32)); }
    // Whole uint range.
    static std::uniform_int_distribution<unsigned int> rng_uint_dist;
    return rng_uint_dist(rng_get_engine());
}

int rng(int lo, int hi) {
    static std::uniform_int_distribution<int> rng_int_dist;
    if (lo > hi) { std::swap(lo, hi); }
    if (scoped_engine) {
        const auto width = static_cast<std::int64_t>(hi) - lo + 1;
        return static_cast<int>(lo + static_cast<std::int64_t>(scoped_bounded(width)));
    }
    return rng_int_dist(rng_get_engine(), std::uniform_int_distribution<>::param_type(lo, hi));
}

double rng_float(double lo, double hi) {
    static std::uniform_real_distribution<double> rng_real_dist;
    if (lo > hi) { std::swap(lo, hi); }
    if (scoped_engine) { return lo + (hi - lo) * scoped_fraction(); }
    return rng_real_dist(rng_get_engine(), std::uniform_real_distribution<>::param_type(lo, hi));
}

units::angle random_direction() { return rng_float(0_pi_radians, 2_pi_radians); }

double normal_roll(double mean, double stddev) {
    // A cached variate from another engine would couple independent streams.
    if (scoped_engine) {
        double x;
        double y;
        double radius;
        do {
            x = rng_float(-1.0, 1.0);
            y = rng_float(-1.0, 1.0);
            radius = x * x + y * y;
        } while (radius <= 0 || radius >= 1);
        return mean + stddev * x * std::sqrt(-2.0 * std::log(radius) / radius);
    }
    static std::normal_distribution<double> rng_normal_dist;
    return rng_normal_dist(rng_get_engine(), std::normal_distribution<>::param_type(mean, stddev));
}

double exponential_roll(double lambda) {
    static std::exponential_distribution<double> rng_exponential_dist;
    return rng_exponential_dist(
        rng_get_engine(), std::exponential_distribution<>::param_type(lambda));
}

double rng_exponential(double min, double mean) {
    const double adjusted_mean = mean - min;
    if (adjusted_mean <= 0.0) { return 0.0; }
    // lambda = 1 / mean
    return min + exponential_roll(1.0 / adjusted_mean);
}

bool one_in(int chance) { return (chance <= 1 || rng(0, chance - 1) == 0); }

bool one_turn_in(const time_duration& duration) { return one_in(to_turns<int>(duration)); }

bool x_in_y(double x, double y) { return rng_float(0.0, 1.0) <= x / y; }

bool check(units::probability p) { return rng(0, 1000000 - 1) < units::to_one_in_million(p); }

int dice(int number, int sides) {
    int ret = 0;
    for (int i = 0; i < number; i++) { ret += rng(1, sides); }
    return ret;
}

// probabilistically round a double to an int
// 1.3 has a 70% chance of rounding to 1, 30% chance to 2.
int roll_remainder(double value) {
    double integ;
    double frac = modf(value, &integ);
    if (value > 0.0 && value > integ && x_in_y(frac, 1.0)) {
        integ++;
    } else if (value < 0.0 && value < integ && x_in_y(-frac, 1.0)) {
        integ--;
    }

    return integ;
}

// http://www.cse.yorku.ca/~oz/hash.html
// for world seeding.
int djb2_hash(const unsigned char* input) {
    unsigned int hash = 5381;
    unsigned char c = *input++;
    while (c != '\0') {
        hash = ((hash << 5) + hash) + c; /* hash * 33 + c */
        c = *input++;
    }
    return hash;
}

double rng_normal(double lo, double hi) {
    if (lo > hi) { std::swap(lo, hi); }

    const double stddev = (hi - lo) / 4;
    if (stddev == 0.0) { return hi; }
    double val = normal_roll((hi + lo) / 2, stddev);
    return clamp(val, lo, hi);
}

// Main-thread global engine (default, time-seeded).
static cata_default_random_engine& main_rng_engine() {
    // NOLINTNEXTLINE(cata-determinism)
    static cata_default_random_engine eng(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    return eng;
}

// Per-worker-thread engine.  Inactive (flag=false) on the main thread.
// NOLINTNEXTLINE(cata-determinism)
static thread_local bool tl_is_worker = false;
// NOLINTNEXTLINE(cata-determinism)
static thread_local cata_default_random_engine tl_worker_engine;

scoped_rng::scoped_rng(unsigned int seed): engine(seed), previous(scoped_engine) {
    scoped_engine = &engine;
}

scoped_rng::~scoped_rng() { scoped_engine = previous; }

cata_default_random_engine& rng_get_engine() {
    if (scoped_engine) { return *scoped_engine; }
    if (tl_is_worker) { return tl_worker_engine; }
    return main_rng_engine();
}

void rng_set_engine_seed(unsigned int seed) {
    if (seed != 0) { main_rng_engine().seed(seed); }
}

void rng_set_worker_seed(unsigned int seed) {
    tl_is_worker = true;
    tl_worker_engine.seed(seed);
}

namespace weighted_list_detail {
unsigned int gen_rand_i() { return rng_bits(); }
} // namespace weighted_list_detail
