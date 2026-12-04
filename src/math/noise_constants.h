#pragma once

/**
 * Used to limit the random seed during noise calculation. A large value flattens the noise
 * generator to zero. Windows has a rand limit of 32768, other operating systems can have higher
 * limits.
 */
constexpr int SIMPLEX_NOISE_RANDOM_SEED_LIMIT = 32768;
