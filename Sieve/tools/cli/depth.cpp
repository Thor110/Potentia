// Sieve CLI — `sieve depth`: train a depth-v1 model on pairs of a picture and its depth, check a run
// again, score it on pairs it never saw, and read the depth of a picture (sieve/depth.hpp; IDEAS
// §19.310; SPECIFICATIONS §12.0u).
#include "cli/args.hpp"
#include "cli/depth_run.hpp"
#include "cli/image_io.hpp"
#include "cli/vault.hpp"
#include "sieve/depth.hpp"
#include "sieve/image.hpp"
#include "sieve/space.hpp"
#include "sieve/paths.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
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

// Says how a training goes at each checkpoint.
std::string train_saying(const DepthRun& run, unsigned threads, bool quiet)
{
    const auto t0 = std::chrono::steady_clock::now();
    training::Score since;
    return train_depth_run(run, threads, [&](uint64_t k, uint64_t n, const training::Score& s) {
        since.predictions += s.predictions, since.bits += s.bits;
        if (k % run.recipe.checkpoint_every && k != n) return;
        if (!quiet)
            std::cout << "step " << k << " of " << n << ": " << since.bits / double(std::max<uint64_t>(since.predictions, 1)) << " bits a cell, "
                      << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s" << std::endl;
        since = {};
    }).text;
}

ImageFormat format_of(const DepthRecipe& r, const std::string& palette)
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

void judge(const DepthModel& m, const std::vector<depth::Pair>& learnt, const std::vector<depth::Pair>& asked)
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
    const DepthModel m = load_depth_model(fs::path(from_u8(a.get("make"))));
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
        const DepthModel m = load_depth_model(dir);
        if (!a.has("pairs")) bad("sieve depth --judge RUN --pairs FILE: the pairs to judge it on");
        judge(m, load_depth_run(dir).pairs, parse_pairs(read_text(from_u8(a.get("pairs"))), m.recipe.setup));
        return 0;
    }
    if (a.has("record"))
    {
        const fs::path dir = from_u8(a.get("record"));
        if (dir.empty()) bad("--record DIR: the run's folder, to make");
        if (fs::exists(dir / "depth.ini")) bad(u8(dir) + " already holds a run: give a new folder (every version is kept)");
        if (!a.has("pairs")) bad("sieve depth --record DIR --pairs FILE: the pairs to train on (tools/build_depth_pairs.py makes some)");
        DepthRecipe r = DepthRecipe::usual();
        r.train.loss_scale_bits = a.get_u32("loss-scale-bits", 4);
        r.train.shape.layers = a.get_positive("ai-layers", 2), r.train.shape.width = a.get_positive("ai-width", 32);
        r.train.shape.heads = a.get_positive("ai-heads", 2), r.train.shape.bits = a.get_positive("ai-bits", 8);
        r.train.learning_rate = a.get("learning-rate", r.train.learning_rate), r.train.momentum = a.get("momentum", r.train.momentum);
        r.batch = a.get_positive("batch", 8), r.steps = a.get_positive("steps", 15000);
        r.checkpoint_every = a.get_positive("checkpoint-every", std::max<uint32_t>(1, r.steps / 10));
        r.seed = whole(a.get("seed", "1"), "--seed"), r.start_seed = whole(a.get("start-seed", "7"), "--start-seed");
        r.palette = a.get("palette", "grey16");
        r.setup.width = a.get_positive("width", 10), r.setup.height = a.get_positive("height", 10);
        r.setup.colours = palette_by_id(r.palette).size();
        const DepthRun run = record_depth_run(dir, r, read_text(from_u8(a.get("pairs"))));
        keep_depth_result(run, train_saying(run, threads, quiet));
        if (!quiet) std::cout << "trained: " << u8(dir / "result.txt") << "\n";
        return 0;
    }
    // Checking a run again.
    if (a.positional.empty()) bad("sieve depth --record DIR --pairs FILE | sieve depth DIR | sieve depth --make DIR --file PICTURE | sieve depth --judge DIR --pairs FILE");
    const fs::path dir = from_u8(a.positional[0]);
    const DepthRun run = load_depth_run(dir);
    const bool same = keep_depth_result(run, train_saying(run, threads, quiet));
    if (!run.result) std::cout << "trained: " << u8(dir / "result.txt") << "\n";
    else if (same) std::cout << "reproduced exactly: every checkpoint and the final model are the run's result.txt, byte for byte\n";
    else std::cout << "NOT reproduced: the result now is written beside it, " << u8(dir / "result-again.txt") << "\n";
    return same ? 0 : 1;
}

} // namespace sieve::cli
