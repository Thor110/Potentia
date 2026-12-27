// Sieve CLI — `sieve depth`: train a depth-v1 model on pairs of a picture and its depth, check a run
// again, score it on pairs it never saw, and read the depth of a picture (sieve/depth.hpp; IDEAS
// §19.310; SPECIFICATIONS §12.0u).
//
// A run is a folder:
//   depth.ini    the recipe
//   pairs.txt    the training pairs, one a line: the picture's cells, a space, the depth's cells,
//                each cell a digit in base 36, row after row
//   result.txt   what training gave: a checkpoint a line, then the final model's address
// so that anyone can train it again and get the same model, digit for digit.
#include "cli/args.hpp"
#include "cli/image_io.hpp"
#include "cli/train.hpp"
#include "cli/vault.hpp"
#include "sieve/depth.hpp"
#include "sieve/image.hpp"
#include "sieve/sha256.hpp"
#include "sieve/space.hpp"
#include "sieve/paths.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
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

struct Recipe
{
    training::Recipe train;
    depth::Setup setup;
    std::string palette = "grey16";
    uint32_t batch = 8, steps = 15000, checkpoint_every = 1500;
    uint64_t seed = 1, start_seed = 7;
    std::string pairs_sha256;

    void check() const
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

    std::string text() const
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

    static Recipe parse(const std::string& text)
    {
        Recipe r;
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
};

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

std::vector<depth::Pair> run_pairs(const fs::path& dir, const Recipe& r)
{
    const std::string t = without_cr(read_text(dir / "pairs.txt"));
    if (Sha256::hex(Sha256::hash(t)) != r.pairs_sha256) bad("pairs.txt is not the file the recipe names (its SHA-256 differs)");
    return parse_pairs(t, r.setup);
}

std::string digest(const AiSpace::Digits& d)
{
    return Sha256::hex(Sha256::hash(std::string_view(reinterpret_cast<const char*>(d.data()), d.size())));
}

// Trains the run, saying how it goes at each checkpoint, and returns result.txt.
std::string train_run(const Recipe& r, const std::vector<depth::Pair>& pairs, unsigned threads, bool quiet)
{
    const auto t0 = std::chrono::steady_clock::now();
    const AiSpace space(r.train.shape, "sieve");
    diffusion::SplitMix sg(r.start_seed);
    AiSpace::Digits start(space.weights());
    for (auto& d : start) d = uint8_t(sg.next() % (uint64_t(1) << r.train.shape.bits));
    training::Trainer tr(space, start, r.train, threads);
    diffusion::SplitMix g(r.seed);
    std::ostringstream res;
    res << "sieve-depth-result-v1\nversion " << depth::kDepthVersion << " " << training::kTrainingVersion3 << "\nsteps " << r.steps
        << "\ncheckpoint 0 0 0 " << digest(tr.digits()) << "\n";
    training::Score since;
    for (uint32_t k = 1; k <= r.steps; ++k)
    {
        const training::Score s = depth::step(tr, r.setup, pairs, g, r.batch);
        since.prob_sum += s.prob_sum, since.predictions += s.predictions, since.bits += s.bits;
        if (k % r.checkpoint_every && k != r.steps) continue;
        res << "checkpoint " << k << " " << since.prob_sum << " " << since.predictions << " " << digest(tr.digits()) << "\n";
        if (!quiet)
            std::cout << "step " << k << " of " << r.steps << ": " << since.bits / double(std::max<uint64_t>(since.predictions, 1))
                      << " bits a cell, " << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s" << std::endl;
        since = {};
    }
    res << "final " << space.hex_of(space.index_of(tr.digits(), AddressMode::Positional)) << "\n";
    return res.str();
}

struct Model
{
    Recipe recipe;
    AiSpace space;
    AiSpace::Digits digits;
    std::vector<uint32_t> depth_of(std::span<const uint32_t> p) const { return depth::depth_of(space, digits, recipe.setup, p); }
};

Model load_model(const fs::path& dir)
{
    const Recipe r = Recipe::parse(read_text(dir / "depth.ini"));
    std::istringstream in(read_text(dir / "result.txt"));
    std::string w, hex;
    while (in >> w)
        if (w == "final") in >> hex;
    if (hex.empty()) bad("the run has not been trained (no final model in result.txt)");
    AiSpace space(r.train.shape, "sieve");
    AiSpace::Digits d = space.digits_at(space.parse(hex), AddressMode::Positional);
    return {r, std::move(space), std::move(d)};
}

ImageFormat format_of(const Recipe& r, const std::string& palette)
{
    ImageFormat f;
    f.width = r.setup.width, f.height = r.setup.height, f.palette = &palette_by_id(palette);
    return f;
}

Space line_of(const ImageFormat& f) { return Space(f.symbols_id(), f.palette->size(), f.unit_length()); }

// How near a guess is, over the cells where the pair has something (its outline apart).
struct Tally
{
    uint64_t cells = 0, exact = 0, near = 0, off = 0, outline = 0, all = 0;
    void add(const std::vector<uint32_t>& want, const std::vector<uint32_t>& got)
    {
        for (size_t i = 0; i < want.size(); ++i)
        {
            ++all;
            outline += (want[i] != 0) == (got[i] != 0);
            if (!want[i]) continue;
            const uint32_t d = want[i] > got[i] ? want[i] - got[i] : got[i] - want[i];
            ++cells, exact += d == 0, near += d <= 1, off += d;
        }
    }
    void say(const char* name) const
    {
        const double n = double(std::max<uint64_t>(cells, 1));
        std::printf("  %-38s off by %5.2f steps, exact %5.1f%%, within one %5.1f%%, outline %6.2f%%\n", name, double(off) / n,
                    100.0 * double(exact) / n, 100.0 * double(near) / n, 100.0 * double(outline) / double(std::max<uint64_t>(all, 1)));
    }
};

void judge(const Model& m, const std::vector<depth::Pair>& learnt, const std::vector<depth::Pair>& asked)
{
    // What needs no model, from the training pairs: one depth everywhere (the middle one); each
    // cell's own colour's middle depth, its neighbours unseen; and the depth of the training picture
    // most like the one asked about.
    using Seen = std::array<uint64_t, depth::kDepths>;
    auto middle_of = [](const Seen& seen) {
        uint64_t total = 0, run = 0;
        for (const uint64_t n : seen) total += n;
        for (uint32_t d = 1; d < depth::kDepths; ++d)
            if ((run += seen[d]) * 2 >= total && total) return d;
        return uint32_t(0);
    };
    Seen all{};
    std::vector<Seen> of_colour(m.recipe.setup.colours);
    for (const auto& p : learnt)
        for (size_t i = 0; i < p.depth.size(); ++i)
            if (p.depth[i]) ++all[p.depth[i]], ++of_colour[p.picture[i]][p.depth[i]];
    const uint32_t middle = middle_of(all);
    // A picture it was trained on proves nothing, so it is left out.
    std::set<std::vector<uint32_t>> known;
    for (const auto& q : learnt) known.insert(q.picture);
    size_t left_out = 0;
    Tally model, flat, own, nearest;
    for (const auto& p : asked)
    {
        if (known.count(p.picture))
        {
            ++left_out;
            continue;
        }
        model.add(p.depth, m.depth_of(p.picture));
        std::vector<uint32_t> one(p.picture.size());
        for (size_t i = 0; i < one.size(); ++i) one[i] = p.picture[i] ? middle : 0;
        flat.add(p.depth, one);
        std::vector<uint32_t> each(p.picture.size());
        for (size_t i = 0; i < each.size(); ++i) each[i] = middle_of(of_colour[p.picture[i]]);
        own.add(p.depth, each);
        uint64_t best = ~uint64_t(0);
        const depth::Pair* like = nullptr;
        for (const auto& q : learnt)
        {
            uint64_t d = 0;
            for (size_t i = 0; i < one.size(); ++i)
            {
                const int64_t e = int64_t(p.picture[i]) - int64_t(q.picture[i]);
                d += uint64_t(e * e);
            }
            if (d < best) best = d, like = &q;
        }
        nearest.add(p.depth, like->depth);
    }
    std::cout << "judged " << asked.size() - left_out << " pairs (15 steps from farthest to nearest)";
    if (left_out) std::cout << ", and left out " << left_out << " whose picture it was trained on";
    std::cout << ":\n";
    if (left_out == asked.size()) return;
    model.say("the model");
    nearest.say("the most alike training picture's");
    own.say("each cell's own colour alone");
    flat.say("one depth everywhere");
}

void show(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, const depth::Setup& s)
{
    std::cout << "  picture" << std::string(s.width + 4 > 9 ? s.width - 5 : 1, ' ') << "depth (f nearest, 1 farthest)\n";
    for (uint32_t y = 0; y < s.height; ++y)
    {
        std::string l, r;
        for (uint32_t x = 0; x < s.width; ++x)
        {
            const uint32_t p = a[size_t(y) * s.width + x], d = b[size_t(y) * s.width + x];
            l += p ? kDigits[p] : '.', r += d ? kDigits[d] : '.';
        }
        std::cout << "  " << l << "    " << r << "\n";
    }
}

int read_depth(const Args& a)
{
    const Model m = load_model(fs::path(from_u8(a.get("make"))));
    const ImageFormat pf = format_of(m.recipe, m.recipe.palette), df = format_of(m.recipe, "grey16");
    std::vector<uint32_t> pic;
    if (a.has("file") == a.has("picture")) bad("sieve depth --make RUN needs one of --file PICTURE or --picture ADDRESS");
    if (a.has("file"))
    {
        const std::string bytes = read_text(from_u8(a.get("file")));
        const std::vector<uint8_t> raw(bytes.begin(), bytes.end());
        vault::check_bytes(raw, a.get("file")); // the vault: a withheld file is never read
        const std::vector<RgbaImage> frames = decode_image_frames(raw.data(), raw.size(), a.get("file"), nullptr, true);
        pic = canonicalise_frame(frames.at(0), pf);
    }
    else pic = line_of(pf).unit_at(a.get("picture"), AddressMode::Positional);
    const std::vector<uint32_t> d = m.depth_of(pic);
    std::cout << "picture  " << line_of(pf).address_of(pic, AddressMode::Positional) << "  (positional, " << pf.symbols_id() << ")\n"
              << "depth    " << line_of(df).address_of(d, AddressMode::Positional) << "  (positional, " << df.symbols_id() << ")\n";
    show(pic, d, m.recipe.setup);
    if (a.has("out"))
    {
        std::vector<Rgb> px;
        for (const uint32_t c : d) px.push_back(df.palette->colour(c));
        write_png(a.get("out"), df.width, df.height, px, a.get_positive("scale", 16));
        std::cout << "wrote " << a.get("out") << "\n";
    }
    if (a.has("obj"))
    {
        const std::string obj = depth::relief_obj(m.recipe.setup, d);
        vault::check_bytes(std::vector<uint8_t>(obj.begin(), obj.end()), "the relief"); // the vault
        write_text(from_u8(a.get("obj")), obj);
        std::cout << "wrote " << a.get("obj") << " (the side facing the picture)\n";
    }
    return 0;
}

} // namespace

int cmd_depth(const Args& a)
{
    const unsigned threads = a.has("threads") ? a.get_positive("threads", 1) : 0;
    const bool quiet = a.has("quiet");
    if (a.has("make")) return read_depth(a);
    if (a.has("judge"))
    {
        const fs::path dir = from_u8(a.get("judge"));
        const Model m = load_model(dir);
        if (!a.has("pairs")) bad("sieve depth --judge RUN --pairs FILE: the pairs to judge it on");
        judge(m, run_pairs(dir, m.recipe), parse_pairs(read_text(from_u8(a.get("pairs"))), m.recipe.setup));
        return 0;
    }
    if (a.has("record"))
    {
        const fs::path dir = from_u8(a.get("record"));
        if (dir.empty()) bad("--record DIR: the run's folder, to make");
        if (fs::exists(dir / "depth.ini")) bad(u8(dir) + " already holds a run: give a new folder (every version is kept)");
        if (!a.has("pairs")) bad("sieve depth --record DIR --pairs FILE: the pairs to train on (tools/build_depth_pairs.py makes some)");
        Recipe r;
        r.train.version = 3;
        r.train.loss_scale_bits = a.get_u32("loss-scale-bits", 4);
        r.train.shape.layers = a.get_positive("ai-layers", 2), r.train.shape.width = a.get_positive("ai-width", 32);
        r.train.shape.heads = a.get_positive("ai-heads", 2), r.train.shape.bits = a.get_positive("ai-bits", 8);
        r.train.learning_rate = a.get("learning-rate", "0.00005"), r.train.momentum = a.get("momentum", "0.9");
        r.batch = a.get_positive("batch", 8), r.steps = a.get_positive("steps", 15000);
        r.checkpoint_every = a.get_positive("checkpoint-every", std::max<uint32_t>(1, r.steps / 10));
        r.seed = whole(a.get("seed", "1"), "--seed"), r.start_seed = whole(a.get("start-seed", "7"), "--start-seed");
        r.palette = a.get("palette", "grey16");
        r.setup.width = a.get_positive("width", 10), r.setup.height = a.get_positive("height", 10);
        r.setup.colours = palette_by_id(r.palette).size();
        const std::string text = without_cr(read_text(from_u8(a.get("pairs"))));
        r.pairs_sha256 = Sha256::hex(Sha256::hash(text));
        r.check();
        const std::vector<depth::Pair> pairs = parse_pairs(text, r.setup);
        fs::create_directories(dir);
        write_text(dir / "depth.ini", r.text());
        write_text(dir / "pairs.txt", text);
        write_text(dir / "result.txt", train_run(r, pairs, threads, quiet));
        if (!quiet) std::cout << "trained: " << u8(dir / "result.txt") << "\n";
        return 0;
    }
    // Checking a run again.
    if (a.positional.empty()) bad("sieve depth --record DIR --pairs FILE | sieve depth DIR | sieve depth --make DIR --file PICTURE | sieve depth --judge DIR --pairs FILE");
    const fs::path dir = from_u8(a.positional[0]);
    const Recipe r = Recipe::parse(read_text(dir / "depth.ini"));
    const std::string res = train_run(r, run_pairs(dir, r), threads, quiet);
    if (!fs::exists(dir / "result.txt"))
    {
        write_text(dir / "result.txt", res);
        std::cout << "trained: " << u8(dir / "result.txt") << "\n";
        return 0;
    }
    if (without_cr(read_text(dir / "result.txt")) == res)
    {
        std::cout << "reproduced exactly: every checkpoint and the final model are the run's result.txt, byte for byte\n";
        return 0;
    }
    write_text(dir / "result-again.txt", res);
    std::cout << "NOT reproduced: the result now is written beside it, " << u8(dir / "result-again.txt") << "\n";
    return 1;
}

} // namespace sieve::cli
