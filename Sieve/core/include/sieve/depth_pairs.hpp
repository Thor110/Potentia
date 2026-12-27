// Sieve — the depth models' training pairs: simple solids drawn from a seed, each as a picture and the
// depth of its near or its far side (IDEAS §19.310, §19.311). The same file, byte for byte, as
// tools/build_depth_pairs.py writes, so the AI Training Harness can record a depth run by itself. How a
// solid is chosen, turned, lit and drawn is set out in that program.
#pragma once

#include "sieve/depth.hpp"

#include <cstdint>
#include <vector>

namespace sieve::depth {

struct PairPlan
{
    enum class Kinds : uint8_t { Shown, KeptBack, All } kinds = Kinds::Shown;
    uint32_t count = 4000;
    uint64_t seed = 1;
    bool any_light = false, any_ground = false; // else lit from the upper left, on black
    bool far_side = false;                      // the depth of the side turned away
};
// Pictures of 10 by 10 cells of grey16, and their depths.
std::vector<Pair> draw_pairs(const PairPlan& plan);

} // namespace sieve::depth
