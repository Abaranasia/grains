// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

// Helpers shared by the output filter tests (test_output_filter.cpp, test_engine_filter.cpp).

#include <grains/OutputFilter.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

namespace grains_test {

inline bool bitEqual(float a, float b)
{
    return std::memcmp(&a, &b, sizeof a) == 0;
}

inline bool bitEqual(const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!bitEqual(a[i], b[i])) return false;
    return true;
}

// The crossfade length in samples at `sampleRate`, from the filter's own ramp time.
inline int rampLen(double sampleRate)
{
    return static_cast<int>(std::lround(grains::OutputFilter::kRampSeconds * sampleRate));
}

} // namespace grains_test
