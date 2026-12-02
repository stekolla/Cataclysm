#pragma once

#include "rng.h"

/// Temporarily redirect random draws on this thread to an independent engine.
class scoped_rng {
public:
    explicit scoped_rng(unsigned int seed);
    ~scoped_rng();

    scoped_rng(const scoped_rng&) = delete;
    auto operator=(const scoped_rng&) -> scoped_rng& = delete;

private:
    cata_default_random_engine engine;
    cata_default_random_engine* previous;
};
