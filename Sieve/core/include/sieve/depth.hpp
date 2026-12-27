// Sieve — depth-v1: a model of the AI line that reads a picture of the image line and gives, for each
// of its cells, how near the thing drawn there is (IDEAS §19.310). It is trained in training-v3's
// pinned integer arithmetic, so the same pairs in the same order give the same model on every
// machine, and the model is an address on the AI line, as a language or a picture model's is.
//
//   - A pair: a picture of W by H cells of B colours, and its depth, W by H cells of grey16
//     (0 .. 15): 0 where there is nothing, else 1 (farthest) to 15 (nearest). So a depth is a
//     picture of the image line too, brighter where it is nearer.
//   - Tokens: a cell's colour c is the byte c; the byte B says "give this picture's depth" and
//     stands first, so every cell's place is counted from it. So B + 1 <= 256 and W H + 1 <= 512.
//   - An example: the byte B, then the picture's cells; the targets are the depth's cells (none
//     for the first byte). Attention is not causal: every cell sees the whole picture.
//   - Training: one splitmix64 generator for the run, seeded with the recipe's seed; each example
//     draws its pair (next() mod N, of the N pairs).
//   - Reading a depth: one pass; each cell takes the depth given the most chance (the lowest on a
//     tie). No noise and no seed: a depth is a function of the model's address and the picture's.
#pragma once

#include "sieve/aispace.hpp"
#include "sieve/diffusion.hpp" // SplitMix
#include "sieve/training.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace sieve::depth {

inline constexpr const char* kDepthVersion = "depth-v1";
inline constexpr uint32_t kDepths = 16; // grey16's: 0 nothing, 1 farthest, 15 nearest

struct Setup
{
    uint32_t width = 10, height = 10, colours = 16;
    uint32_t cells() const { return width * height; }
    void check() const; // throws std::invalid_argument
};

struct Pair
{
    std::vector<uint32_t> picture, depth;
};

// The example's input bytes, and its targets where a depth is given (else none).
void make_example(const Setup& s, std::span<const uint32_t> picture, std::span<const uint32_t> depth,
                  std::vector<uint8_t>& input, std::vector<int16_t>& target);

// One training step: `batch` pairs drawn from g, forward and back, the weights moved.
training::Score step(training::Trainer& trainer, const Setup& s, const std::vector<Pair>& pairs, diffusion::SplitMix& g,
                     uint32_t batch);

// The depth the model gives a picture.
std::vector<uint32_t> depth_of(const AiSpace& space, const AiSpace::Digits& digits, const Setup& s,
                               std::span<const uint32_t> picture);

// A depth as a mesh, in canonical-looking .obj text: a point at the middle of every cell that is
// something, and a triangle or two wherever three or four neighbours are. x and y run over [-1, 1]
// (y up, the wider side filling it), z too, nearer larger. It is the side facing the picture alone:
// a picture does not say what is behind. Written in exact integers, so it is the same everywhere.
std::string relief_obj(const Setup& s, std::span<const uint32_t> depth);

} // namespace sieve::depth
