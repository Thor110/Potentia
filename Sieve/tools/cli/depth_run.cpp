// Sieve CLI — depth runs (tools/cli/depth_run.hpp).
#include "cli/depth_run.hpp"

#include "cli/args.hpp"
#include "cli/train.hpp"
#include "sieve/image.hpp"
#include "sieve/paths.hpp"
#include "sieve/sha256.hpp"

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace sieve::cli {

namespace {

[[noreturn]] void bad(const std::string& why) { throw std::invalid_argument(why); }

std::string read_text(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    if (!in) bad("cannot read " + u8(p));
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

std::string without_cr(std::string t)
{
    t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());
    return t;
}

void write_text(const fs::path& p, const std::string& t)
{
    std::ofstream out(p, std::ios::binary);
    if (!out || !out.write(t.data(), std::streamsize(t.size()))) bad("cannot write " + u8(p));
}

const char kDigits[] = "0123456789abcdefghijklmnopqrstuvwxyz";

uint64_t whole(const std::string& v, const std::string& what)
{
    if (v.empty() || v.size() > 19 || v.find_first_not_of("0123456789") != std::string::npos) bad(what + " must be a whole number");
    return std::stoull(v);
}

uint32_t whole32(const std::string& v, const std::string& what)
{
    const uint64_t n = whole(v, what);
    if (n > 0xFFFFFFFFull) bad(what + " is too large");
    return uint32_t(n);
}

std::string digest(const AiSpace::Digits& d)
{
    return Sha256::hex(Sha256::hash(std::string_view(reinterpret_cast<const char*>(d.data()), d.size())));
}

} // namespace

DepthRecipe DepthRecipe::usual()
{
    DepthRecipe r;
    r.train.version = 3;
    r.train.loss_scale_bits = 4;
    r.train.shape.layers = 2, r.train.shape.width = 32, r.train.shape.heads = 2, r.train.shape.bits = 8;
    r.train.learning_rate = "0.00005", r.train.momentum = "0.9";
    r.setup.colours = palette_by_id(r.palette).size();
    return r;
}

void DepthRecipe::check() const
{
    if (train.version != 3) bad("depth.ini: version is 3 (depth-v1 trains by training-v3)");
    train.shape.check();
    setup.check();
    if (setup.colours > 36) bad("a depth run's pictures are of at most 36 colours (mono, ega16 or grey16)");
    if (batch < 1 || batch > 32) bad("from 1 to 32 pairs a step");
    if (steps < 1) bad("at least one step");
    if (checkpoint_every < 1) bad("a checkpoint at least every step");
    training::Recipe t = train;
    t.batch = batch;
    t.check();
}

std::string DepthRecipe::text() const
{
    std::ostringstream t;
    t << "; sieve depth run: " << depth::kDepthVersion << " on " << training::kTrainingVersion3 << "\n"
      << "version = " << train.version << "\nloss_scale_bits = " << train.loss_scale_bits << "\n"
      << "layers = " << train.shape.layers << "\nwidth = " << train.shape.width << "\nheads = " << train.shape.heads
      << "\nbits = " << train.shape.bits << "\n"
      << "picture = " << setup.width << "x" << setup.height << "\npalette = " << palette << "\n"
      << "learning_rate = " << train.learning_rate << "\nmomentum = " << train.momentum << "\n"
      << "batch = " << batch << "\nsteps = " << steps << "\ncheckpoint_every = " << checkpoint_every << "\n"
      << "seed = " << seed << "\nstart_seed = " << start_seed << "\npairs_sha256 = " << pairs_sha256 << "\n";
    return t.str();
}

DepthRecipe DepthRecipe::parse(const std::string& text)
{
    DepthRecipe r;
    std::istringstream in(without_cr(text));
    std::string line;
    std::map<std::string, std::string> kv;
    auto trim = [](std::string s) {
        while (!s.empty() && s.back() == ' ') s.pop_back();
        while (!s.empty() && s.front() == ' ') s.erase(s.begin());
        return s;
    };
    while (std::getline(in, line))
    {
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) bad("depth.ini: a line without '='");
        if (!kv.emplace(trim(line.substr(0, eq)), trim(line.substr(eq + 1))).second) bad("depth.ini: a key given twice");
    }
    auto take = [&](const char* k) {
        const auto it = kv.find(k);
        if (it == kv.end()) bad(std::string("depth.ini: no ") + k);
        const std::string v = it->second;
        kv.erase(it);
        return v;
    };
    auto num = [&](const char* k) { return whole32(take(k), std::string("depth.ini: ") + k); };
    r.train.version = int(num("version"));
    r.train.loss_scale_bits = num("loss_scale_bits");
    r.train.shape.layers = num("layers"), r.train.shape.width = num("width");
    r.train.shape.heads = num("heads"), r.train.shape.bits = num("bits");
    const std::string p = take("picture");
    const size_t x = p.find('x');
    if (x == std::string::npos) bad("depth.ini: picture is WxH");
    r.setup.width = whole32(p.substr(0, x), "depth.ini: picture"), r.setup.height = whole32(p.substr(x + 1), "depth.ini: picture");
    r.palette = take("palette");
    r.setup.colours = palette_by_id(r.palette).size();
    r.train.learning_rate = take("learning_rate"), r.train.momentum = take("momentum");
    r.batch = num("batch"), r.steps = num("steps"), r.checkpoint_every = num("checkpoint_every");
    r.seed = whole(take("seed"), "depth.ini: seed"), r.start_seed = whole(take("start_seed"), "depth.ini: start_seed");
    r.pairs_sha256 = take("pairs_sha256");
    if (!kv.empty()) bad("depth.ini: unknown key " + kv.begin()->first);
    r.check();
    return r;
}

std::vector<depth::Pair> parse_pairs(const std::string& text, const depth::Setup& s)
{
    std::vector<depth::Pair> out;
    std::istringstream in(without_cr(text));
    std::string line;
    size_t at = 0;
    while (std::getline(in, line))
    {
        ++at;
        if (line.empty()) continue;
        const std::string where = "the pairs, line " + std::to_string(at) + ": ";
        if (line.size() != 2 * size_t(s.cells()) + 1 || line[s.cells()] != ' ')
            bad(where + "a picture of " + std::to_string(s.cells()) + " cells, a space, and a depth of as many");
        auto cells = [&](size_t from, uint32_t base) {
            std::vector<uint32_t> u;
            for (size_t i = from; i < from + s.cells(); ++i)
            {
                const char* d = std::char_traits<char>::find(kDigits, base, line[i]);
                if (!d) bad(where + "a cell beyond the palette");
                u.push_back(uint32_t(d - kDigits));
            }
            return u;
        };
        depth::Pair p;
        p.picture = cells(0, s.colours);
        p.depth = cells(size_t(s.cells()) + 1, depth::kDepths);
        out.push_back(std::move(p));
    }
    if (out.empty()) bad("no pairs in the file");
    return out;
}

std::string pairs_text(const std::vector<depth::Pair>& pairs)
{
    std::string t;
    for (const depth::Pair& p : pairs)
    {
        for (const uint32_t c : p.picture) t += kDigits[c];
        t += ' ';
        for (const uint32_t c : p.depth) t += kDigits[c];
        t += '\n';
    }
    return t;
}

bool is_depth_run(const fs::path& dir)
{
    std::error_code ec;
    return fs::is_regular_file(dir / "depth.ini", ec);
}

DepthRun load_depth_run(const fs::path& dir)
{
    DepthRun run;
    run.path = dir, run.name = u8(dir.filename());
    run.recipe = DepthRecipe::parse(read_text(dir / "depth.ini"));
    const std::string t = without_cr(read_text(dir / "pairs.txt"));
    if (Sha256::hex(Sha256::hash(t)) != run.recipe.pairs_sha256) bad("pairs.txt is not the file the recipe names (its SHA-256 differs)");
    run.pairs = parse_pairs(t, run.recipe.setup);
    if (fs::exists(dir / "result.txt")) run.result = without_cr(read_text(dir / "result.txt"));
    return run;
}

DepthRun record_depth_run(const fs::path& dir, DepthRecipe recipe, const std::string& pairs)
{
    if (is_depth_run(dir)) bad(u8(dir) + " already holds a run: give a new folder (every version is kept)");
    const std::string text = without_cr(pairs);
    recipe.pairs_sha256 = Sha256::hex(Sha256::hash(text));
    recipe.check();
    DepthRun run;
    run.path = dir, run.name = u8(dir.filename()), run.recipe = recipe;
    run.pairs = parse_pairs(text, recipe.setup);
    fs::create_directories(dir);
    write_text(dir / "depth.ini", recipe.text());
    write_text(dir / "pairs.txt", text);
    return run;
}

DepthOutcome train_depth_run(const DepthRun& run, unsigned threads, const std::function<void(uint64_t, uint64_t, const training::Score&)>& progress,
                             const std::atomic<bool>* cancel)
{
    const DepthRecipe& r = run.recipe;
    const AiSpace space(r.train.shape, "sieve");
    diffusion::SplitMix sg(r.start_seed);
    AiSpace::Digits start(space.weights());
    for (auto& d : start) d = uint8_t(sg.next() % (uint64_t(1) << r.train.shape.bits));
    training::Trainer tr(space, start, r.train, threads);
    diffusion::SplitMix g(r.seed);
    DepthOutcome out;
    std::ostringstream res;
    res << "sieve-depth-result-v1\nversion " << depth::kDepthVersion << " " << training::kTrainingVersion3 << "\nsteps " << r.steps
        << "\ncheckpoint 0 0 0 " << digest(tr.digits()) << "\n";
    training::Score since;
    for (uint32_t k = 1; k <= r.steps; ++k)
    {
        if (cancel && *cancel)
        {
            out.cancelled = true, out.stopped_at = k - 1;
            return out;
        }
        const training::Score s = depth::step(tr, r.setup, run.pairs, g, r.batch);
        since.prob_sum += s.prob_sum, since.predictions += s.predictions, since.bits += s.bits;
        if (progress) progress(k, r.steps, s);
        if (k % r.checkpoint_every && k != r.steps) continue;
        res << "checkpoint " << k << " " << since.prob_sum << " " << since.predictions << " " << digest(tr.digits()) << "\n";
        since = {};
    }
    res << "final " << space.hex_of(space.index_of(tr.digits(), AddressMode::Positional)) << "\n";
    out.text = res.str();
    out.digits = tr.digits();
    return out;
}

bool keep_depth_result(const DepthRun& run, const std::string& text)
{
    if (!fs::exists(run.path / "result.txt"))
    {
        write_text(run.path / "result.txt", text);
        return true;
    }
    if (without_cr(read_text(run.path / "result.txt")) == text) return true;
    write_text(run.path / "result-again.txt", text);
    return false;
}

DepthModel load_depth_model(const fs::path& dir)
{
    const DepthRecipe r = DepthRecipe::parse(read_text(dir / "depth.ini"));
    std::istringstream in(fs::exists(dir / "result.txt") ? read_text(dir / "result.txt") : std::string());
    std::string w, hex;
    while (in >> w)
        if (w == "final") in >> hex;
    if (hex.empty()) bad("the run has not been trained (no final model in result.txt)");
    AiSpace space(r.train.shape, "sieve");
    AiSpace::Digits d = space.digits_at(space.parse(hex), AddressMode::Positional);
    return {r, std::move(space), std::move(d)};
}

} // namespace sieve::cli
