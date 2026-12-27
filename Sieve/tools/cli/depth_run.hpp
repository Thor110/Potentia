// Sieve CLI — depth runs (depth-v1, sieve/depth.hpp; SPECIFICATIONS §12.0u): the run folder, training
// it on the record, and its model. Shared by `sieve depth`, `sieve solid` and the hallway's AI
// Training Harness.
//
// A run is a folder:
//   depth.ini    the recipe
//   pairs.txt    the training pairs, one a line: the picture's cells, a space, the depth's cells,
//                each cell a digit in base 36, row after row
//   result.txt   what training gave: a checkpoint a line, then the final model's address
// so that anyone can train it again and get the same model, digit for digit.
#pragma once

#include "sieve/aispace.hpp"
#include "sieve/depth.hpp"
#include "sieve/training.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace sieve::cli {

// The recipe: depth.ini.
struct DepthRecipe
{
    training::Recipe train;
    depth::Setup setup;
    std::string palette = "grey16";
    uint32_t batch = 8, steps = 15000, checkpoint_every = 1500;
    uint64_t seed = 1, start_seed = 7;
    std::string pairs_sha256;

    // The shipped runs' settings: 2 layers of width 32, 2 heads, 8 bits, learning rate 0.00005.
    static DepthRecipe usual();
    void check() const; // throws std::invalid_argument
    std::string text() const;
    static DepthRecipe parse(const std::string& text);
};

struct DepthRun
{
    std::filesystem::path path;
    std::string name;
    DepthRecipe recipe;
    std::vector<depth::Pair> pairs;
    std::optional<std::string> result; // result.txt, when trained
};

// Whether a folder is a depth run (it holds depth.ini).
bool is_depth_run(const std::filesystem::path& dir);
// Reads a run, checking its pairs against the recipe's SHA-256. Throws if it is not one.
DepthRun load_depth_run(const std::filesystem::path& dir);
// Writes a new run's depth.ini and pairs.txt (the recipe's pairs_sha256 set from them); a folder that
// holds a run already is refused.
DepthRun record_depth_run(const std::filesystem::path& dir, DepthRecipe recipe, const std::string& pairs_text);

std::string pairs_text(const std::vector<depth::Pair>& pairs);
std::vector<depth::Pair> parse_pairs(const std::string& text, const depth::Setup& s);

struct DepthOutcome
{
    std::string text;       // result.txt
    AiSpace::Digits digits; // the model it became
    bool cancelled = false;
    uint64_t stopped_at = 0;
};
// Trains the run. `progress(step, steps, that step's score)` after each step; `cancel` stops it (nothing
// is written: a depth run starts again from the beginning).
DepthOutcome train_depth_run(const DepthRun& run, unsigned threads,
                             const std::function<void(uint64_t, uint64_t, const training::Score&)>& progress = {},
                             const std::atomic<bool>* cancel = nullptr);
// Keeps an outcome in the run's folder: result.txt where there is none, else, where it differs,
// result-again.txt beside it. True where result.txt is now what training gave.
bool keep_depth_result(const DepthRun& run, const std::string& text);

// A trained run's final model, ready to read depths with. Throws where the run has none.
struct DepthModel
{
    DepthRecipe recipe;
    AiSpace space;
    AiSpace::Digits digits;
    std::vector<uint32_t> depth_of(std::span<const uint32_t> picture) const { return depth::depth_of(space, digits, recipe.setup, picture); }
};
DepthModel load_depth_model(const std::filesystem::path& dir);

} // namespace sieve::cli
