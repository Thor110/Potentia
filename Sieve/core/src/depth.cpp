// Sieve — depth-v1 (sieve/depth.hpp): a picture's depth, cell by cell, trained in training-v3's
// integer arithmetic.

#include "sieve/depth.hpp"

#include <algorithm>
#include <stdexcept>

namespace sieve::depth {

namespace {

[[noreturn]] void bad(const std::string& why) { throw std::invalid_argument("depth-v1: " + why); }

// num / den (den > 0) with six places, rounded half away from zero, always signed.
std::string fixed6(int64_t num, int64_t den)
{
    const uint64_t a = uint64_t(num < 0 ? -num : num);
    const uint64_t v = (a * 2000000 + uint64_t(den)) / (2 * uint64_t(den));
    std::string frac = std::to_string(v % 1000000);
    return (num < 0 && v ? "-" : "+") + std::to_string(v / 1000000) + "." + std::string(6 - frac.size(), '0') + frac;
}

} // namespace

void Setup::check() const
{
    if (width < 1 || height < 1) bad("a picture of at least one cell");
    if (uint64_t(width) * height + 1 > 512) bad("at most 511 cells (the first byte and the cells fill 512 positions)");
    if (colours < 2 || colours > 255) bad("from 2 to 255 colours (each is a byte, and one more byte stands first)");
}

void make_example(const Setup& s, std::span<const uint32_t> picture, std::span<const uint32_t> depth,
                  std::vector<uint8_t>& input, std::vector<int16_t>& target)
{
    const uint32_t n = s.cells();
    if (picture.size() != n || (!depth.empty() && depth.size() != n)) bad("a picture of " + std::to_string(n) + " cells");
    input.assign(1, uint8_t(s.colours));
    target.assign(size_t(n) + 1, -1);
    for (uint32_t i = 0; i < n; ++i)
    {
        if (picture[i] >= s.colours) bad("a colour beyond the palette");
        input.push_back(uint8_t(picture[i]));
        if (depth.empty()) continue;
        if (depth[i] >= kDepths) bad("a depth beyond 15");
        target[i + 1] = int16_t(depth[i]);
    }
}

training::Score step(training::Trainer& trainer, const Setup& s, const std::vector<Pair>& pairs, diffusion::SplitMix& g,
                     uint32_t batch)
{
    s.check();
    if (pairs.empty()) bad("no pairs to train on");
    std::vector<std::vector<uint8_t>> inputs(batch);
    std::vector<std::vector<int16_t>> targets(batch);
    std::vector<training::Example> ex(batch);
    for (uint32_t j = 0; j < batch; ++j)
    {
        const Pair& p = pairs[size_t(g.next() % pairs.size())];
        make_example(s, p.picture, p.depth, inputs[j], targets[j]);
        ex[j] = training::Example{inputs[j], targets[j], false};
    }
    return trainer.step(ex);
}

std::vector<uint32_t> depth_of(const AiSpace& space, const AiSpace::Digits& digits, const Setup& s,
                               std::span<const uint32_t> picture)
{
    s.check();
    std::vector<uint8_t> input;
    std::vector<int16_t> target;
    make_example(s, picture, {}, input, target);
    const std::vector<int32_t> logits = training::model_logits(space, digits, training::Example{input, target, false});
    std::vector<uint32_t> out(s.cells());
    for (uint32_t i = 0; i < s.cells(); ++i)
    {
        const int32_t* z = &logits[size_t(i + 1) * 256];
        out[i] = uint32_t(std::max_element(z, z + kDepths) - z); // the first of the largest
    }
    return out;
}

std::string relief_obj(const Setup& s, std::span<const uint32_t> depth)
{
    s.check();
    if (depth.size() != s.cells()) bad("a depth of " + std::to_string(s.cells()) + " cells");
    const int64_t W = s.width, H = s.height, side = std::max(W, H);
    std::string v, f;
    std::vector<uint32_t> id(depth.size(), 0); // from 1; 0 is nothing there
    uint32_t n = 0;
    for (int64_t y = 0; y < H; ++y)
        for (int64_t x = 0; x < W; ++x)
        {
            const size_t i = size_t(y * W + x);
            if (depth[i] >= kDepths) bad("a depth beyond 15");
            if (!depth[i]) continue;
            id[i] = ++n;
            v += "v " + fixed6(2 * x + 1 - W, side) + " " + fixed6(H - 2 * y - 1, side) + " " + fixed6(2 * int64_t(depth[i]) - 16, 15) + "\n";
        }
    auto face = [&](uint32_t a, uint32_t b, uint32_t c) {
        if (a && b && c) f += "f " + std::to_string(a) + " " + std::to_string(b) + " " + std::to_string(c) + "\n";
    };
    for (int64_t y = 0; y + 1 < H; ++y)
        for (int64_t x = 0; x + 1 < W; ++x)
        {
            const size_t i = size_t(y * W + x);
            const uint32_t a = id[i], b = id[i + 1], c = id[i + size_t(W)], d = id[i + size_t(W) + 1];
            // Anticlockwise seen from the front. Cut from b to c, or from a to d where b or c is empty.
            if (b && c) face(a, c, b), face(b, c, d);
            else face(a, c, d), face(a, d, b);
        }
    return "# Sieve " + std::string(kDepthVersion) + ": the side facing the picture\n" + v + f;
}

} // namespace sieve::depth
