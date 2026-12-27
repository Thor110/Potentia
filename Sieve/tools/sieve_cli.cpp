// Sieve — command-line interface to the core.
//
//   sieve info   [--line LINE] [line options] [--key K]
//   (--line tracks|movies: info, warp, read and filters, with the cover's and title's options too)
//   sieve warp   [--line LINE] [line options] [--key K] [--mode MODE] [--short] (TEXT... | --file PATH)
//   sieve read   [--line LINE] [line options] [--key K] --mode MODE [--out PATH] [--scale S] ADDRESS
//   sieve browse [--line LINE] [line options] [--key K] [--count N] [--short]
//   sieve read   ... ADDRESS --around N      (the N units either side)
//   sieve dicts  [--hash FILE]
//   sieve alphabets [--spec SPEC]
//   sieve mesh   [--vertices V] [--faces F] [--coords C] [--warp FILE [--canonical] | --read ADDR | --browse N]
//   sieve version
//   sieve models
//   sieve filters [--line LINE] [line options] [--filters INI]
//   sieve check   [--line LINE] [line options] [--filters INI] (TEXT... | --file PATH)
//   sieve train   --out FILE [--corpus MANIFEST] [--texts DIR] [--alphabet A] [--order K] [--min-count M]
//   sieve measure [--model ID|PATH] [--length L] [FILE... | --corpus MANIFEST --texts DIR [--role test|train|all]]
//   sieve sift  [--dict ID|PATH] [--lengths SPEC] [--brute-max N] [--pruned-max N] [--threads T] [--csv PATH]
//
// Run "sieve help", "sieve help <command>" or "sieve help lines" for explanations and examples.

#include "cli/delta.hpp"
#include "cli/voice.hpp"
#include "sieve/paths.hpp"
#include "cli/args.hpp"
#include "cli/book.hpp"
#include "cli/compare.hpp"
#include "cli/compress.hpp"
#include "cli/dictionaries.hpp"
#include "cli/help.hpp"
#include "cli/raid_socket.hpp"
#include "cli/sieve_cache.hpp"
#include "cli/image_io.hpp"
#include "cli/filter_config.hpp"
#include "cli/lines.hpp"
#include "cli/case_names.hpp"
#include "cli/locate.hpp"
#include "cli/map_sieve.hpp"
#include "cli/site.hpp"
#include "cli/web_host.hpp"
#include "cli/media_decode.hpp"
#include "cli/vault.hpp"
#include "cli/vault_decode.hpp"
#include "cli/pack.hpp"
#include "cli/plugins.hpp"
#include "cli/tailor.hpp"
#include "cli/rope.hpp"
#include "cli/tensors.hpp"
#include "cli/chat.hpp"
#include "cli/ai.hpp"
#include "cli/items.hpp"
#include "cli/train.hpp"
#include "cli/weigh.hpp"
#include "cli/timings.hpp"
#include "sieve/mix.hpp"
#include "sieve/dfa.hpp"
#include "sieve/plugin.hpp"
#include "sieve/chunks.hpp"
#include "cli/map.hpp"
#include "cli/model_catalogue.hpp"
#include "cli/models.hpp"

#include "sieve/booksieve.hpp"
#include "sieve/composition.hpp"
#include "sieve/audio.hpp"
#include "sieve/compact.hpp"
#include "sieve/filekind.hpp"
#include "sieve/corridor.hpp"
#include "sieve/guided.hpp"
#include "sieve/image.hpp"
#include "sieve/modelspace.hpp"
#include "sieve/importers.hpp"
#include "sieve/dimensions.hpp"
#include "sieve/raid.hpp"
#include "sieve/raid_net.hpp"
#include "sieve/raid_piece.hpp"
#include "sieve/fractal.hpp"
#include "sieve/fractal_space.hpp"
#include "sieve/catalogue.hpp"
#include "sieve/format_stats.hpp"
#include "sieve/character.hpp"
#include "sieve/worldspace.hpp"
#include "sieve/aispace.hpp"
#include "sieve/binaryspace.hpp"
#include "sieve/bookspace.hpp"
#include "sieve/cipher.hpp"
#include "sieve/diffusion.hpp"
#include "sieve/depth.hpp"
#include "sieve/views.hpp"
#include "sieve/digit_histogram.hpp"
#include "sieve/notes3.hpp"
#include "sieve/rope_wave.hpp"
#include "sieve/actions.hpp"
#include "sieve/save.hpp"
#include "sieve/sound.hpp"
#include "sieve/training.hpp"
#include "sieve/sha256.hpp"
#include "sieve/sieve.hpp"
#include "sieve/utf8.hpp"
#include "sieve/text.hpp"
#include "sieve/whole_file.hpp"

#include <algorithm>
#include <chrono>
#include "sieve/stop.hpp"
#include <optional>
#include <mutex>
#include <unordered_map>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h> // CommandLineToArgvW
#endif


using namespace sieve;
using namespace sieve::cli;

namespace {

namespace fs = std::filesystem;

// ---------------------------------------------------------------- shared output

std::string show_address(const std::string& hex, bool abbreviate)
{
    if (!abbreviate || hex.size() <= 28) return hex;
    return hex.substr(0, 12) + "..." + hex.substr(hex.size() - 12) + " (" + std::to_string(hex.size()) + " digits)";
}

void print_indented(const std::string& text, const std::string& indent)
{
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) std::cout << indent << line << "\n";
}

void print_header(const Line& line)
{
    std::cout << "line         " << to_string(line.kind) << "\n"
              << "space        " << line.space.id() << "\n";
}

FilterConfig load_filter_config(const Args& a)
{
    // A file named with --filters must exist (a typo would otherwise mean "nothing ticked").
    if (a.has("filters") && !fs::exists(sieve::from_u8(a.get("filters"))))
        throw std::invalid_argument("no filter settings file at " + a.get("filters"));
    return FilterConfig::load(a.has("filters") ? sieve::from_u8(a.get("filters")) : FilterConfig::default_path());
}

std::string filters_path(const Args& a) { return a.has("filters") ? a.get("filters") : sieve::u8(FilterConfig::default_path()); }

// ---------------------------------------------------------------- info

int cmd_info(const Args& a)
{
    const Line line = make_line(a);
    const Space& sp = line.space;
    print_header(line);
    std::cout << "unit         " << line.describe_symbols() << "\n"
              << "units        ~10^" << std::floor(sp.size().log10_approx() * 100) / 100 << "\n"
              << "address      " << sp.address_bits() << " bits, " << sp.hex_width() << " hex digits\n";
    if (sp.size().log10_approx() < 60) std::cout << "exact        " << sp.size().to_decimal() << "\n";
    {
        const LineLoop loop(sp.size());
        std::cout << "hallway      one loop is " << (loop.tiles().log10_approx() < 30 ? loop.tiles().to_decimal() : "~10^" + std::to_string(int(loop.tiles().log10_approx())))
                  << " tiles of " << sieve::books_per_tile() << " books; "
                  << (loop.fills_whole_tiles() ? std::string("fills whole tiles exactly")
                                               : "its last tile has " + std::to_string(loop.padding()) +
                                                     " empty slots (a size that is a power of two, at least 128, would have none)")
                  << "\n";
    }
    if (line.guided)
        std::cout << "guided       model " << line.model_id << " (order " << line.guided->model().order() << ", "
                  << line.guided->model().context_count() << " contexts): addresses cost about as many bits as the\n"
                  << "             unit carries information; the line has 2^" << line.guided->scale_bits() << " points\n";
    return 0;
}

// Which orderings a command shows. "all" (or the older "both"): positional, scrambled and, for
// a line with a model, guided.
struct Modes
{
    bool positional = false, scrambled = false, guided = false;
};

const GuidedLine& need_guided(const Line& line)
{
    if (!line.guided)
    {
        if (line.kind != LineKind::Text) throw std::invalid_argument("guided ordering is only available on the text line so far");
        throw std::invalid_argument("no model for alphabet " + line.alphabet->id() +
                                    " (see: sieve models; build one with sieve train, or pass --model FILE)");
    }
    return *line.guided;
}

Modes parse_modes(const Line& line, const std::string& mode)
{
    Modes m;
    if (mode == "all" || mode == "both") { m.positional = m.scrambled = true; m.guided = line.guided != nullptr; }
    else if (mode == "guided") { need_guided(line); m.guided = true; }
    else if (address_mode_from_string(mode) == AddressMode::Positional) m.positional = true;
    else m.scrambled = true;
    return m;
}

std::string percent(double f)
{
    char pct[32];
    std::snprintf(pct, sizeof pct, "%.10f%%", f * 100.0);
    return pct;
}

std::string fixed(double v, int decimals)
{
    char b[48];
    std::snprintf(b, sizeof b, "%.*f", decimals, v);
    return b;
}

// Uniformly random point on a guided line (S random bits).
BigUint random_point(const GuidedLine& g, std::mt19937_64& rng)
{
    BigUint p;
    const size_t words = (g.scale_bits() + 31) / 32;
    for (size_t i = 0; i < words; ++i)
    {
        p <<= 32;
        p.add_small(static_cast<uint32_t>(rng()));
    }
    p >>= words * 32 - g.scale_bits();
    return p;
}

// --compact: the line's survivors under the ticked filter stack (--filters), in every ordering.
struct Compact
{
    FilterStack stack;
    std::unique_ptr<CompactLine> line;
};
std::unique_ptr<Compact> make_compact(const Line& line, const Args& a)
{
    auto c = std::make_unique<Compact>();
    c->stack = build_stack(line, load_filter_config(a).of(line.kind));
    if (c->stack.empty()) throw std::invalid_argument("--compact needs ticked filters (see: sieve filters)");
    if (!c->stack.ranker()) throw std::invalid_argument("this stack cannot rank its survivors: " + c->stack.compact_blocker());
    c->line = std::make_unique<CompactLine>(*c->stack.ranker(), line.space.key(), c->stack.id(), line.guided ? line.guided->model_ptr() : nullptr);
    std::cerr << "compact: " << c->line->count().to_decimal() << " survivors of " << c->stack.provenance() << "\n";
    return c;
}

// A uniformly random number below n (64 extra random bits make the bias negligible).
BigUint random_below(const BigUint& n, std::mt19937_64& rng)
{
    BigUint v;
    for (size_t b = 0; b < n.bit_length() + 64; b += 32)
    {
        v <<= 32;
        v.add_small(static_cast<uint32_t>(rng()));
    }
    return BigUint::mod(v, n);
}

// ---------------------------------------------------------------- tracks and movies

// A track or movie (composition-v1, sieve/composition.hpp): a cover of the image line, a title in
// the text alphabet, and N units of the audio or video line, as the hallway builds them, from the
// hallway's own option names, so the same options give the same addresses in both.
struct Composed
{
    std::string kind;     // "tracks" or "movies"
    Line unit, joined, cover;
    std::optional<Space> title;
    uint32_t strands = 1;
    std::unique_ptr<CompositionSpace> space;
    Args unit_shape, cover_shape, title_shape; // each part's line options, as a record writes them
};

bool is_composed_line(const Args& a)
{
    const std::string l = a.get("line", "text");
    return l == "tracks" || l == "movies";
}

Composed make_composed(const Args& a)
{
    const std::string kind = a.get("line");
    const bool tracks = kind == "tracks";
    const std::string key = a.get("key", "sieve");
    const uint32_t n = tracks ? a.get_positive("track-units", 4) : a.get_positive("movie-units", 4);
    Args u = a;
    u.opts["line"] = tracks ? "audio" : "video";
    Line unit = make_line(u);
    Line joined = joined_line(unit, n);
    Args cv;
    cv.opts = {{"line", "image"}, {"key", key}, {"width", a.get("image-width", "10")}, {"height", a.get("image-height", "10")},
               {"palette", a.get("image-palette", "mono")}};
    Line cover = make_line(cv);
    std::optional<Space> title;
    if (const uint32_t length = a.get_u32("title-length", 32); length > 0) title = Space(alphabet_of(a.get("alphabet", "lower27")), length, key);
    auto space = std::make_unique<CompositionSpace>(kind, cover.space, title, unit.space, n);
    const uint32_t strands = strands_of(unit);
    Args ts;
    ts.opts = {{"line", "text"}, {"alphabet", a.get("alphabet", "lower27")}, {"length", std::to_string(title ? title->unit_length() : 1)},
               {"canon", a.get("canon", "v2")}, {"key", key}, {"model", "none"}};
    u.opts["model"] = "none";
    cv.opts["model"] = "none";
    return Composed{kind, std::move(unit), std::move(joined), std::move(cover), std::move(title), strands, std::move(space), u, cv, ts};
}

// A track or movie as a record (cli/book.hpp: composition_record).
Book composed_record(const Composed& c, const CompositionSpace::Parts& p, const std::string& mode)
{
    const std::optional<Line> title = c.title ? std::optional<Line>(make_line(c.title_shape)) : std::nullopt;
    return composition_record(c.cover, title ? &*title : nullptr, c.unit, p, mode);
}

void write_record(const Book& b, const std::string& path)
{
    std::ofstream out(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
    out << serialise_book(b);
    if (!out) throw std::runtime_error("cannot write " + path);
}

// Its filters ([tracks] or [movies] in the settings), and the sieve over them.
struct ComposedFilters
{
    CompositionStacks stacks;
    std::unique_ptr<CompositionSieve> sieve;
};
std::unique_ptr<ComposedFilters> composed_filters(const Composed& c, const Args& a)
{
    const FilterConfig cfg = load_filter_config(a);
    std::optional<FilterLine> title;
    if (c.title)
    {
        title = FilterLine{"text", c.title->symbols_id(), c.title->base(), c.title->unit_length(), &alphabet_of(a.get("alphabet", "lower27")), 0, 0, 0};
    }
    auto f = std::make_unique<ComposedFilters>();
    f->stacks = build_composition_stacks(c.cover, title, c.unit, c.space->units(), c.kind == "tracks" ? cfg.tracks : cfg.movies);
    f->sieve = std::make_unique<CompositionSieve>(*c.space, f->stacks.cover, f->stacks.title, f->stacks.units, &f->stacks.joined, c.strands);
    return f;
}

std::unique_ptr<ComposedFilters> composed_compact(const Composed& c, const Args& a)
{
    auto f = composed_filters(c, a);
    if (f->sieve->empty()) throw std::invalid_argument("--compact needs ticked filters (see: sieve filters --line " + c.kind + ")");
    if (!f->sieve->can_rank()) throw std::invalid_argument("these filters cannot rank their survivors: " + f->sieve->blocker());
    if (f->sieve->count().is_zero()) throw std::invalid_argument("nothing survives these filters");
    std::cerr << "compact: " << f->sieve->count().to_decimal() << " survivors\n";
    return f;
}

void print_composed_header(const Composed& c)
{
    std::cout << "line         " << c.kind << "  (" << c.space->id() << ")\n"
              << "cover        " << c.cover.describe_symbols() << "\n"
              << "title        " << (c.title ? std::to_string(c.title->unit_length()) + " characters of " + c.title->symbols_id() : std::string("none")) << "\n"
              << "units        " << c.space->units() << " x " << c.unit.describe_symbols() << "\n";
}

void print_composed(const Composed& c, const CompositionSpace::Parts& p)
{
    if (c.title) std::cout << "title  \"" << utf8_encode(c.title->text_of(p.title)) << "\"\n";
    std::cout << "cover\n";
    print_indented(preview(c.cover, p.cover), "  ");
    std::cout << "units, joined\n";
    print_indented(preview(c.joined, join_units(p.units, c.strands)), "  ");
}

int cmd_info_composed(const Args& a)
{
    const Composed c = make_composed(a);
    print_composed_header(c);
    std::cout << c.kind << std::string(13 - std::min<size_t>(13, c.kind.size()), ' ') << "~10^" << std::floor(c.space->size().log10_approx() * 100) / 100 << "\n"
              << "address      " << c.space->size().bit_length() << " bits, " << c.space->hex_width() << " hex digits\n";
    if (c.space->size().log10_approx() < 60) std::cout << "exact        " << c.space->size().to_decimal() << "\n";
    return 0;
}

// Warped in as the hallway's T does: the input read as units of the joined line, each split into
// the units, with a blank cover and a blank title.
int cmd_warp_composed(const Args& a)
{
    const Composed c = make_composed(a);
    const std::string mode = a.get("mode", "all");
    if (mode == "guided") throw std::invalid_argument("tracks and movies have no guided ordering");
    const bool all = mode == "all" || mode == "both";
    const bool positional = all || address_mode_from_string(mode) == AddressMode::Positional, scrambled = all || !positional;
    const bool abbreviate = a.has("short");
    const WarpInput w = read_warp_input(c.joined, a);
    const auto compact = a.has("compact") ? composed_compact(c, a) : nullptr;
    print_composed_header(c);
    std::cout << "canon        " << w.report.front() << "\n";
    for (size_t i = 1; i < w.report.size(); ++i) std::cout << w.report[i] << "\n";
    for (size_t i = 0; i < w.units.size(); ++i)
    {
        CompositionSpace::Parts p;
        p.cover.assign(c.cover.space.unit_length(), 0);
        if (c.title) p.title.assign(c.title->unit_length(), 0);
        p.units = split_units(w.units[i], c.strands, c.space->units());
        std::cout << "\n" << c.kind.substr(0, c.kind.size() - 1) << " " << i + 1 << "/" << w.units.size() << "\n";
        print_indented(preview(c.joined, w.units[i]), "  ");
        for (AddressMode m : {AddressMode::Positional, AddressMode::Scrambled})
        {
            if (!(m == AddressMode::Positional ? positional : scrambled)) continue;
            std::cout << "  " << to_string(m) << (m == AddressMode::Positional ? "  " : "   ") << show_address(c.space->hex_of(c.space->index_of(p, m)), abbreviate)
                      << "\n";
        }
        if (compact)
        {
            const CompositionSieve& sv = *compact->sieve;
            if (const std::string f = sv.first_failure(p); !f.empty())
            {
                std::cout << "  compact     not a survivor: fails " << f << "\n";
                continue;
            }
            std::cout << "  compact     survivor number " << sv.rank(p).to_decimal() << " of " << sv.count().to_decimal() << "\n";
            if (positional) std::cout << "    positional  " << show_address(sv.hex_of(sv.index_of(p, AddressMode::Positional)), abbreviate) << "\n";
            if (scrambled) std::cout << "    scrambled   " << show_address(sv.hex_of(sv.index_of(p, AddressMode::Scrambled)), abbreviate) << "\n";
        }
    }
    return 0;
}

int cmd_read_composed(const Args& a)
{
    const Composed c = make_composed(a);
    if (!a.has("mode")) throw std::invalid_argument("missing --mode positional|scrambled");
    if (a.get("mode") == "guided") throw std::invalid_argument("tracks and movies have no guided ordering");
    const AddressMode m = address_mode_from_string(a.get("mode"));
    if (a.positional.size() != 1) throw std::invalid_argument("give exactly one ADDRESS");
    CompositionSpace::Parts p;
    if (a.has("compact"))
    {
        const auto f = composed_compact(c, a);
        const BigUint index = f->sieve->parse(a.positional[0]);
        p = f->sieve->parts_at(index, m);
        std::cerr << "survivor number " << f->sieve->rank(p).to_decimal() << " of " << f->sieve->count().to_decimal() << "\n";
    }
    else p = c.space->parts_at(c.space->parse(a.positional[0]), m);
    print_composed(c, p);
    const uint32_t scale = a.get_positive("scale", 16), fps = a.get_positive("fps", kDefaultExportFps);
    if (a.has("out"))
    {
        save_unit(c.joined, join_units(p.units, c.strands), a.get("out"), scale, fps);
        std::cerr << "saved " << a.get("out") << "\n";
    }
    if (a.has("cover-out"))
    {
        save_unit(c.cover, p.cover, a.get("cover-out"), scale, fps);
        std::cerr << "saved " << a.get("cover-out") << "\n";
    }
    if (a.has("record"))
    {
        // The item as a record, every part written in this ordering (--mode).
        const Book b = composed_record(c, p, to_string(m));
        write_record(b, a.get("record"));
        std::cerr << "saved " << a.get("record") << " (" << c.kind << " record " << b.id.substr(0, 16) << "...)\n";
    }
    return 0;
}

// bind --line tracks|movies: a record of a track or movie from what it is made of: --file (the
// units, read as the line reads them, as many as it fills up to N), --title TEXT and --cover
// PICTURE, each optional but the units; what is not given is blank.
int cmd_bind_composed(const Args& a)
{
    if (!a.has("out")) throw std::invalid_argument("missing --out FILE");
    if (!a.has("file")) throw std::invalid_argument("give --file with the " + std::string(a.get("line") == "tracks" ? "melody or sound" : "video") + " the units are made from");
    const Composed c = make_composed(a);
    const std::string mode = a.get("mode", "scrambled");
    if (mode != "positional" && mode != "scrambled") throw std::invalid_argument("--mode is positional or scrambled for " + c.kind);
    CompositionSpace::Parts p;
    p.cover.assign(c.cover.space.unit_length(), 0);
    if (c.title) p.title.assign(c.title->unit_length(), 0);
    {
        Args in;
        in.opts["file"] = a.get("file");
        const WarpInput w = read_warp_input(c.unit, in);
        std::cerr << "units\n  " << w.report.front() << "\n";
        if (w.units.size() > c.space->units())
            throw std::invalid_argument("that makes " + std::to_string(w.units.size()) + " units, more than a " + c.kind.substr(0, c.kind.size() - 1) +
                                        " holds (" + std::to_string(c.space->units()) + ")");
        p.units = w.units;
        p.units.resize(c.space->units(), Space::Digits(c.unit.space.unit_length(), 0));
    }
    if (a.has("title"))
    {
        if (!c.title) throw std::invalid_argument("--title with --title-length 0: this line has no titles");
        Args in;
        in.positional = {a.get("title")};
        const WarpInput w = read_warp_input(make_line(c.title_shape), in);
        std::cerr << "title\n  " << w.report.front() << "\n";
        p.title = w.units.front();
    }
    if (a.has("cover"))
    {
        Args in;
        in.opts["file"] = a.get("cover");
        const WarpInput w = read_warp_input(c.cover, in);
        std::cerr << "cover\n  " << w.report.front() << "\n";
        p.cover = w.units.front();
    }
    const Book b = composed_record(c, p, mode);
    write_record(b, a.get("out"));
    std::cout << c.kind.substr(0, c.kind.size() - 1) << std::string(14 - std::min<size_t>(14, c.kind.size()), ' ') << b.id << "\n"
              << "address      " << c.space->hex_of(c.space->index_of(p, address_mode_from_string(mode))) << "  (" << mode << ")\n"
              << "record       " << serialise_book(b).size() << " bytes -> " << a.get("out") << "\n";
    return 0;
}

int cmd_filters_composed(const Args& a)
{
    const Composed c = make_composed(a);
    const FilterConfig cfg = load_filter_config(a);
    const CompositionFilters& cf = c.kind == "tracks" ? cfg.tracks : cfg.movies;
    print_composed_header(c);
    std::cout << "settings     " << filters_path(a) << "\n"
              << "mode         " << to_string(cf.mode) << "\n";
    const std::string base = c.kind == "tracks" ? "audio" : "video";
    const std::string heads[4] = {"COVER: a picture of the image line", "TITLE: a title", "UNITS: each unit of the " + base + " line, judged on its own",
                                  "JOINED: the units joined into one, judged as one"};
    const FilterLine lines[4] = {filter_line(c.cover),
                                 c.title ? FilterLine{"text", c.title->symbols_id(), c.title->base(), c.title->unit_length(), &alphabet_of(a.get("alphabet", "lower27")), 0, 0, 0}
                                         : FilterLine{},
                                 filter_line(c.unit), joined_filter_line(filter_line(c.unit), c.space->units())};
    for (int i = 0; i < 4; ++i)
    {
        if (i == 1 && !c.title) continue;
        std::cout << "\n" << heads[i] << " (" << lines[i].length << " symbols)\n";
        for (const FilterSpec* f : filters_for(lines[i])) std::cout << "  " << (cf.parts[i].is_enabled(f->name()) ? "[x] " : "[ ] ") << f->name() << "\n";
    }
    const auto f = composed_filters(c, a);
    std::cout << "\n";
    const char* names[4] = {"cover", "title", "units", "joined"};
    const FilterStack* parts[4] = {&f->stacks.cover, &f->stacks.title, &f->stacks.units, &f->stacks.joined};
    for (int i = 0; i < 4; ++i)
        std::cout << names[i] << std::string(13 - std::min<size_t>(13, std::string(names[i]).size()), ' ')
                  << (parts[i]->empty() ? std::string("(none ticked)") : parts[i]->id().substr(0, 16) + "...  " + parts[i]->provenance()) << "\n";
    if (f->sieve->empty()) return 0;
    if (f->sieve->can_rank()) std::cout << "survivors    " << f->sieve->count().to_decimal() << " " << c.kind << " (exact; compact mode available)\n";
    else std::cout << "compact      unavailable: " << f->sieve->blocker() << "\n";
    return 0;
}

// ---------------------------------------------------------------- warp

int cmd_warp(const Args& a)
{
    const Line line = make_line(a);
    const Modes modes = parse_modes(line, a.get("mode", "all"));
    const bool abbreviate = a.has("short");

    const WarpInput w = read_warp_input(line, a);
    const auto compact = a.has("compact") ? make_compact(line, a) : nullptr;
    print_header(line);
    if (modes.guided) std::cout << "model        " << line.model_id << " (" << line.guided->model().sha256().substr(0, 16) << "...)\n";
    std::cout << "canon        " << w.report.front() << "\n";
    for (size_t i = 1; i < w.report.size(); ++i) std::cout << w.report[i] << "\n";

    const bool multiline = line.kind == LineKind::Image || line.kind == LineKind::Video;
    const double raw_bits = std::log2(double(line.space.base()));
    for (size_t i = 0; i < w.units.size(); ++i)
    {
        const auto& digits = w.units[i];
        std::cout << "\nunit " << i + 1 << "/" << w.units.size();
        if (multiline) { std::cout << "\n"; print_indented(preview(line, digits), "  "); }
        else std::cout << "  " << preview(line, digits) << "\n";
        for (AddressMode m : {AddressMode::Positional, AddressMode::Scrambled})
        {
            if (!(m == AddressMode::Positional ? modes.positional : modes.scrambled)) continue;
            const auto addr = line.space.address_digits(digits, m); // scramble once, reuse below
            std::cout << "  " << to_string(m) << (m == AddressMode::Positional ? "  " : "   ")
                      << show_address(line.space.hex_of(addr), abbreviate) << "\n"
                      << "  " << std::string(12, ' ') << "at " << percent(line.space.fraction_of(addr)) << " along the line\n";
        }
        if (modes.guided)
        {
            const GuidedLine& g = *line.guided;
            const auto c = g.code(digits);
            const double per = double(c.bits) / digits.size();
            std::cout << "  guided      " << show_address(c.hex, abbreviate) << "\n"
                      << "  " << std::string(12, ' ') << c.bits << " bits: " << fixed(per, 2) << " bits/symbol (raw "
                      << fixed(raw_bits, 2) << "), at " << percent(g.fraction(c.point)) << " along the guided line\n";
        }
        if (compact)
        {
            const CompactLine& cl = *compact->line;
            const int fail = compact->stack.first_failure(digits);
            if (fail >= 0)
            {
                std::cout << "  compact     not a survivor: fails " << compact->stack.filter_name(size_t(fail)) << "\n";
                continue;
            }
            const BigUint k = cl.index_of(digits, AddressMode::Positional);
            std::cout << "  compact     survivor number " << k.to_decimal() << " of " << cl.count().to_decimal() << "\n";
            if (modes.positional) std::cout << "    positional  " << show_address(cl.hex_of(k), abbreviate) << "\n";
            if (modes.scrambled) std::cout << "    scrambled   " << show_address(cl.hex_of(cl.index_of(digits, AddressMode::Scrambled)), abbreviate) << "\n";
            if (modes.guided && cl.guided())
            {
                const auto c = cl.guided()->code(digits);
                std::cout << "    guided      " << show_address(c.hex, abbreviate) << "  (" << c.bits << " bits: "
                          << fixed(double(c.bits) / digits.size(), 2) << " bits/symbol)\n";
            }
        }
    }
    return 0;
}

// ---------------------------------------------------------------- read

void print_shelf_row(const Line& line, int64_t off, const std::vector<uint32_t>& u, const std::string& addr)
{
    char label[24];
    std::snprintf(label, sizeof label, "%+lld", static_cast<long long>(off));
    if (line.kind == LineKind::Image || line.kind == LineKind::Video)
    {
        std::cout << (off == 0 ? "> " : "  ") << label << "  " << addr << "\n";
        print_indented(preview(line, u), "    ");
    }
    else
        std::cout << (off == 0 ? "> " : "  ") << std::string(6 - std::min<size_t>(6, std::strlen(label)), ' ') << label
                  << "  " << preview(line, u) << "  " << addr << "\n";
}

// --at TILE:SLOT : the book in that place of the shared corridor, as the hallway shows it.
int read_at(const Line& line, const Args& a, const std::string& mode)
{
    const std::string at = a.get("at");
    const size_t colon = at.find(':');
    if (colon == std::string::npos) throw std::invalid_argument("--at expects TILE:SLOT, for example 4626:0 or -1:127");
    const TileIndex tile = TileIndex::parse(at.substr(0, colon));
    const uint32_t slot = uint32_t(parse_whole(at.substr(colon + 1), "--at SLOT"));
    if (slot >= sieve::books_per_tile()) throw std::invalid_argument("SLOT must be 0.." + std::to_string(sieve::books_per_tile() - 1));
    const bool guided = mode == "guided";
    const auto compact = a.has("compact") ? make_compact(line, a) : nullptr;
    uint32_t zoom = 0;
    if (guided)
    {
        need_guided(line);
        if (!a.has("zoom")) throw std::invalid_argument("--mode guided --at needs --zoom D (books 2^-D apart), as shown in the hallway");
        zoom = a.get_positive("zoom", 20);
        if (zoom > line.guided->scale_bits())
            throw std::invalid_argument("--zoom is finer than the line (" + std::to_string(line.guided->scale_bits()) + " bits)");
    }
    const LineLoop loop(guided ? BigUint::pow(2, zoom) : compact ? compact->line->count() : line.space.size());
    const auto index = loop.unit_index(loop.loop_tile(tile), slot);
    if (!index)
    {
        std::cout << "(empty: padding at the end of a loop)\n";
        return 0;
    }
    std::vector<uint32_t> digits;
    if (guided)
    {
        const GuidedLine& g = compact ? *compact->line->guided() : *line.guided;
        BigUint point = *index;
        point <<= g.scale_bits() - zoom;
        digits = g.unit_at(point);
        std::cerr << "point " << g.hex_of(point, zoom) << "\n";
    }
    else if (compact)
    {
        digits = compact->line->unit_at(*index, address_mode_from_string(mode));
        std::cerr << "compact address " << compact->line->hex_of(*index) << "\n";
    }
    else
    {
        const auto address = index->to_digits(line.space.base(), line.space.unit_length());
        digits = line.space.unit_of_address(address, address_mode_from_string(mode));
        std::cerr << "address " << line.space.hex_of(address) << "\n";
    }
    if (line.kind == LineKind::Text) std::cout << (unit_withheld(line, digits) ? std::string("(withheld)") : utf8_encode(line.space.text_of(digits))) << "\n";
    else std::cout << preview(line, digits) << "\n";
    if (a.has("out"))
    {
        save_unit(line, digits, a.get("out"), a.get_positive("scale", 16), a.get_positive("fps", kDefaultExportFps));
        std::cerr << "saved " << a.get("out") << "\n";
    }
    return 0;
}

int cmd_read(const Args& a)
{
    const Line line = make_line(a);
    if (!a.has("mode")) throw std::invalid_argument("missing --mode positional|scrambled|guided");
    const std::string mode = a.get("mode");
    if (a.has("at")) return read_at(line, a, mode);
    if (a.has("survivor"))
    {
        // The K-th unit (from 0) that passes the line's filter stack, in address order.
        const FilterStack st = build_stack(line, load_filter_config(a).of(line.kind));
        if (st.empty()) throw std::invalid_argument("--survivor needs ticked filters (see: sieve filters)");
        if (!st.ranker()) throw std::invalid_argument("this stack cannot rank its survivors: " + st.compact_blocker());
        const BigUint k = BigUint::from_decimal(a.get("survivor"));
        if (k >= st.ranker()->count()) throw std::out_of_range("there are only " + st.ranker()->count().to_decimal() + " survivors");
        const auto digits = st.ranker()->unrank(k);
        std::cerr << "survivor " << k.to_decimal() << " of " << st.ranker()->count().to_decimal() << ", address "
                  << line.space.hex_of(line.space.address_digits(digits, address_mode_from_string(mode))) << "\n";
        if (line.kind == LineKind::Text) std::cout << (unit_withheld(line, digits) ? std::string("(withheld)") : utf8_encode(line.space.text_of(digits))) << "\n";
        else std::cout << preview(line, digits) << "\n";
        return 0;
    }
    // An address of a file-sized unit is far too long for a command line -- a 100 KB file on a
    // bytes256 line has a 200,000 digit address -- so it can be given in a file instead.
    std::string given;
    if (a.has("address-file"))
    {
        if (!a.positional.empty()) throw std::invalid_argument("give an ADDRESS or --address-file PATH, not both");
        // All whitespace goes, not just the trailing newline: an address of forty thousand digits
        // is the sort of thing an editor or a pipe through `fold` will have wrapped, and a line
        // break in the middle of it is not a different address.
        const std::string raw = read_whole_file(a.get("address-file"));
        given.reserve(raw.size());
        for (char c : raw)
            if (c != '\n' && c != '\r' && c != ' ' && c != '\t') given.push_back(c);
    }
    else
    {
        if (a.positional.size() != 1) throw std::invalid_argument("give exactly one ADDRESS (or --address-file PATH)");
        given = a.positional[0];
    }
    const auto compact = a.has("compact") ? make_compact(line, a) : nullptr;
    std::vector<uint32_t> digits;
    if (compact && mode != "guided")
    {
        // A compact address: the survivor number (positional) or its shuffle (scrambled).
        const CompactLine& cl = *compact->line;
        const AddressMode m = address_mode_from_string(mode);
        const BigUint index = cl.parse(given);
        digits = cl.unit_at(index, m);
        std::cerr << "survivor number " << (m == AddressMode::Positional ? index : cl.ranker().rank(digits)).to_decimal() << " of "
                  << cl.count().to_decimal() << "\n";
        if (a.has("around"))
        {
            const int64_t n = a.get_u32("around", 0);
            for (int64_t off = -n; off <= n; ++off)
            {
                // Neighbouring compact addresses, around the loop of survivors.
                BigUint i = index;
                if (off >= 0) i += BigUint(uint64_t(off));
                else
                {
                    i += cl.count();
                    i -= BigUint(uint64_t(-off));
                }
                i = BigUint::mod(i, cl.count());
                print_shelf_row(line, off, cl.unit_at(i, m), show_address(cl.hex_of(i), a.has("short")));
            }
        }
    }
    else if (mode == "guided")
    {
        const GuidedLine& g = compact ? *compact->line->guided() : need_guided(line);
        if (compact && !compact->line->guided()) need_guided(line);
        const BigUint point = g.point_of(given);
        digits = g.unit_at(point);
        const auto own = g.code(digits);
        if (!(own.point == point))
            std::cerr << "note: that point lies inside the arc of a unit whose own address is " << own.hex << " ("
                      << own.bits << " bits)\n";
        if (a.has("around"))
        {
            // Books spaced 2^-zoom apart along the guided line, as the hallway shows them.
            const uint32_t zoom = a.has("zoom") ? a.get_positive("zoom", 1) : uint32_t(std::max<size_t>(own.bits, 1)); // (at least 1, as --at)
            if (zoom > g.scale_bits()) throw std::invalid_argument("--zoom is finer than the line (" + std::to_string(g.scale_bits()) + " bits)");
            std::cerr << "books 2^-" << zoom << " apart: each shows its point, then the length of the address of the\n"
                         "unit found there (its information content, to within 2 bits)\n";
            // Book 0 is the given point, snapped down to the zoom grid, so every label is exact.
            BigUint base = point;
            base >>= g.scale_bits() - zoom;
            base <<= g.scale_bits() - zoom;
            const int64_t n = a.get_u32("around", 0);
            for (int64_t off = -n; off <= n; ++off)
            {
                const BigUint p = g.step(base, off, zoom);
                const auto u = g.unit_at(p);
                print_shelf_row(line, off, u, show_address(g.hex_of(p, zoom), a.has("short")) + "  (" + std::to_string(g.code(u).bits) + " bits)");
            }
        }
    }
    else
    {
        const AddressMode m = address_mode_from_string(mode);
        const auto address = line.space.parse_address(given);
        digits = line.space.unit_of_address(address, m);
        if (a.has("around"))
        {
            // The neighbouring shelves: what the hallway shows either side of this unit.
            const int64_t n = a.get_u32("around", 0);
            for (int64_t off = -n; off <= n; ++off)
            {
                // Step the address digits and unscramble once per shelf.
                const auto step = line.space.step_address(address, off);
                const auto u = off == 0 ? digits : line.space.unit_of_address(step, m);
                print_shelf_row(line, off, u, show_address(line.space.hex_of(step), a.has("short")));
            }
        }
    }
    if (!a.has("around"))
    {
        if (line.kind == LineKind::Text) std::cout << (unit_withheld(line, digits) ? std::string("(withheld)") : utf8_encode(line.space.text_of(digits))) << "\n";
        else std::cout << preview(line, digits) << "\n";
    }
    if (a.has("out"))
    {
        save_unit(line, digits, a.get("out"), a.get_positive("scale", 16), a.get_positive("fps", kDefaultExportFps));
        std::cerr << "saved " << a.get("out") << "\n";
    }
    return 0;
}

// ---------------------------------------------------------------- browse

int cmd_browse(const Args& a)
{
    const Line line = make_line(a);
    const Space& sp = line.space;
    const uint32_t count = a.get_positive("count", 5);
    const bool abbreviate = a.has("short");
    const std::string mode = a.get("mode", "scrambled");
    if (mode != "scrambled" && mode != "guided") throw std::invalid_argument("--mode must be scrambled or guided");
    std::random_device rd;
    std::mt19937_64 rng((uint64_t(rd()) << 32) ^ rd());
    if (a.has("seed")) rng.seed(a.get_u32("seed", 0));
    std::uniform_int_distribution<uint32_t> digit(0, sp.base() - 1);
    const bool multiline = line.kind == LineKind::Image || line.kind == LineKind::Video;
    const auto compact = a.has("compact") ? make_compact(line, a) : nullptr;
    if (mode == "guided")
        std::cerr << "random points on the guided line: text the model finds likely. It is fluent by\n"
                     "construction, which is evidence of nothing (SPECIFICATIONS 4.2).\n\n";
    for (uint32_t i = 0; i < count; ++i)
    {
        std::vector<uint32_t> unit;
        std::string label;
        if (compact && mode != "guided")
        {
            // A uniformly random compact address is a uniformly random survivor.
            const CompactLine& cl = *compact->line;
            const BigUint j = random_below(cl.count(), rng);
            unit = cl.unit_at(j, AddressMode::Scrambled);
            label = "  compact scrambled " + show_address(cl.hex_of(j), abbreviate) + "  (survivor number " +
                    cl.ranker().rank(unit).to_decimal() + ")";
        }
        else if (mode == "guided")
        {
            // A uniformly random point is a sample from the model (restricted to survivors with --compact).
            if (compact && !compact->line->guided()) need_guided(line);
            const GuidedLine& g = compact ? *compact->line->guided() : need_guided(line);
            unit = g.unit_at(random_point(g, rng));
            const auto c = g.code(unit);
            label = "  guided " + show_address(c.hex, abbreviate) + "  (" + std::to_string(c.bits) + " bits)";
        }
        else
        {
            // A uniformly random scrambled address is a uniformly random unit.
            std::vector<uint32_t> addr(sp.unit_length());
            for (auto& d : addr) d = digit(rng);
            label = "  scrambled " + show_address(sp.hex_of(addr), abbreviate);
            unit = sp.unit_of_address(std::move(addr), AddressMode::Scrambled);
        }
        if (i) std::cout << "\n";
        if (multiline) print_indented(preview(line, unit), "");
        else std::cout << preview(line, unit) << "\n";
        std::cout << label << "\n";
    }
    return 0;
}

// ---------------------------------------------------------------- sieve

// "1-12,16,100" -> {1..12, 16, 100}
std::vector<uint32_t> parse_lengths(const std::string& spec)
{
    std::vector<uint32_t> out;
    std::stringstream ss(spec);
    std::string part;
    while (std::getline(ss, part, ','))
    {
        const auto dash = part.find('-');
        // Lengths up to a million: far beyond what sift can count in any reasonable time.
        const uint64_t a = parse_whole(part.substr(0, dash), "--lengths", 1000000);
        const uint64_t b = dash == std::string::npos ? a : parse_whole(part.substr(dash + 1), "--lengths", 1000000);
        if (a < 1 || b < a) throw std::invalid_argument("bad length range '" + part + "'");
        for (uint64_t L = a; L <= b; ++L) out.push_back(uint32_t(L));
    }
    if (out.empty()) throw std::invalid_argument("no lengths given");
    return out;
}
std::string fmt_log(double v)
{
    if (std::isinf(v)) return "-inf";
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.4f", v);
    return buf;
}

int cmd_sieve(const Args& a)
{
    const ResolvedDictionary rd = resolve_dictionary(a.get("dict"));
    const std::string& dict_path = rd.path;
    const std::vector<uint32_t> lengths = parse_lengths(a.get("lengths", "1-12"));
    const uint32_t brute_max = a.get_u32("brute-max", 5), pruned_max = a.get_u32("pruned-max", 6);
    const unsigned threads = a.get_u32("threads", std::max(1u, std::thread::hardware_concurrency()));

    const Dictionary dict = Dictionary::load_file(dict_path);
    if (!rd.expected_sha256.empty() && dict.sha256() != rd.expected_sha256)
        throw std::runtime_error("dictionary '" + rd.id + "' does not match its registered SHA-256 (the file has changed).\n"
                                 "  expected " + rd.expected_sha256 + "\n  found    " + dict.sha256() +
                                 "\nRestore the original file, or register the new one under a new id.");
    std::cerr << "dictionary  " << rd.id << " (" << dict_path << ")\n            " << dict.word_count() << " words (" << dict.skipped_lines()
              << " lines skipped), sha256 " << dict.sha256() << "\n";

    std::ofstream csv_file;
    std::ostream* csv = &std::cout;
    if (a.has("csv"))
    {
        csv_file.open(a.get("csv"));
        if (!csv_file) throw std::runtime_error("cannot write '" + a.get("csv") + "'");
        csv = &csv_file;
    }
    *csv << "# sieve sift, alphabet lower27, dictionary " << rd.id << " sha256 " << dict.sha256() << "\n"
         << "length,log10_units,clean,window,words,log10_frac_clean,log10_frac_window,log10_frac_words,"
            "verified_by,pruned_window_states,log10_frac_prefix_tree_explored\n";

    bool all_ok = true;
    for (uint32_t L : lengths)
    {
        const auto t0 = std::chrono::steady_clock::now();
        const SieveCount exact = sieve_counted(L, dict);
        std::string verified = "counted";
        std::string states, explored;

        if (L <= brute_max)
        {
            const SieveCount b = sieve_brute(L, dict, threads);
            const bool ok = b.clean == exact.clean && b.window == exact.window && b.words == exact.words;
            verified += ok ? "+brute" : "+BRUTE_MISMATCH";
            all_ok &= ok;
        }
        if (L <= pruned_max)
        {
            bool ok = true;
            PrunedResult pw{};
            for (SieveFilter f : {SieveFilter::Window, SieveFilter::Words})
            {
                const PrunedResult p = sieve_pruned(L, f, dict, threads);
                const BigUint& want = f == SieveFilter::Window ? exact.window : exact.words;
                ok &= BigUint(p.survivors) == want;
                if (f == SieveFilter::Window) pw = p;
            }
            verified += ok ? "+pruned" : "+PRUNED_MISMATCH";
            all_ok &= ok;
            states = std::to_string(pw.states_explored);
            explored = fmt_log(std::log10(static_cast<double>(pw.states_explored)) - prefix_tree_nodes(L).log10_approx());
        }

        const double units = L * std::log10(27.0);
        *csv << L << "," << fmt_log(units) << "," << exact.clean.to_decimal() << "," << exact.window.to_decimal()
             << "," << exact.words.to_decimal() << "," << fmt_log(exact.clean.log10_approx() - units) << ","
             << fmt_log(exact.window.log10_approx() - units) << "," << fmt_log(exact.words.log10_approx() - units)
             << "," << verified << "," << states << "," << explored << "\n";
        csv->flush();
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::cerr << "L=" << L << " done in " << secs << "s (" << verified << ")\n";
    }
    if (!all_ok)
    {
        std::cerr << "ERROR: methods disagree — see verified_by column\n";
        return 2;
    }
    return 0;
}

// ---------------------------------------------------------------- version

int cmd_version()
{
    std::cout << "sieve " << SIEVE_VERSION << "  (specification 2.0)\n\n"
              << "Pinned rules - results record these, and changing any of them means a new version:\n"
              << "  address scramble        " << kScrambleVersion << " (" << kScrambleRounds << " rounds)\n"
              << "  text canonicalisation   " << to_string(kDefaultCanon) << " (default), canon-text-v1\n"
              << "  image canonicalisation  " << kImageCanonVersion2 << " (default, --fit levels), " << kImageCanonVersion << " (--fit average)\n"
              << "  note canonicalisation   " << kNotesCanonVersion << " (notes104), " << kNotes2CanonVersion << " (notes2), " << kNotes3CanonVersion
              << " (notes3)\n"
              << "  sound canonicalisation  " << kPcmCanonVersion << " (pcm)\n"
              << "  alphabets               ";
    for (const auto& id : alphabet_ids()) std::cout << id << " ";
    std::cout << "\n  palettes                ";
    for (const auto& id : palette_ids()) std::cout << id << " ";
    std::cout << "\n  note symbols            " << kNotesSymbolsId << ", notes2/LOW-HIGH/DURATIONS/VN (e.g. " << make_note_set(48, 84, kNoteDurationCodes, 1).id() << ")\n"
              << "  guided addresses        " << kGuidedVersion << " over " << kCharModelFormat << " (" << kSmoothing << ", total 2^"
              << kModelTotalBits << ")\n"
              << "  compact orderings       " << kShuffleVersion << " (scrambled), " << kSieveRestrictVersion << " (guided)\n"
              << "  filters                 ";
    for (const auto& f : filter_registry()) std::cout << f.name() << " ";
    std::cout << "\n  other lines             " << kCompositionVersion << " (tracks, movies), " << kBookSpaceVersion << " (books), " << kBinarySpaceVersion
              << " (binary)\n                          " << kModelSpaceVersion << " (models), " << kWorldSpaceVersion << " (worlds), " << kAiSpaceVersion << " (ai, "
              << kCanonicalModelVersion << ")\n"
              << "  instructions (.sieve)   " << kMatchWaysManifestVersion << " newest (installers, maps, sites, training runs); each made\n"
              << "                          only as new as what it holds needs (" << kBinaryManifestVersion << " at the least, " << kGraphManifestVersion << " for an old map)\n"
              << "  packing                 " << kRopeWaveAboveVersion << " (the tightened rope), " << kDigitHistogramVersion << ", " << kFileKindsVersion << "\n"
              << "  records                 " << kBookFormat2 << " (books), " << kMapVersion2 << " (maps, read)\n"
              << "  vault                   " << vault::kVersion << ", " << vault::kDecoders << ", " << cdc::kVersion << ", " << vault::kChunkMatch << ", "
              << vault::kPdqMatch << "\n"
              << "  training                " << training::kTrainingVersion2 << " (ai-train), " << diffusion::kDiffusionVersion << " (diffuse), " << depth::kDepthVersion << " (depth), " << views::kViewsVersion << " (solid), " << cipher::kCipherVersion << " (cipher)\n";
    try
    {
        const ModelRegistry mr = load_model_registry();
        if (const ModelEntry* m = mr.default_for("lower27"))
            std::cout << "  default model           " << m->id << " (sha256 " << m->sha256 << ")\n";
    }
    catch (const std::exception&)
    {
    }
    try
    {
        const Registry reg = load_registry();
        const auto& d = reg.default_entry();
        std::cout << "  default dictionary      " << d.id << " (sha256 " << d.sha256 << ")\n";
    }
    catch (const std::exception&)
    {
        std::cout << "  default dictionary      (registry not found)\n";
    }
    std::cout << "\nThis machine:\n"
              << "  SHA-256                 "
              << (Sha256::using_hardware() ? "hardware (SHA-NI)" : "portable") << " - both give identical results\n";
    return 0;
}

// ---------------------------------------------------------------- dicts

int cmd_dicts(const Args& a)
{
    if (a.has("hash"))
    {
        // (the core opens a narrow path: the UTF-8 argument as this system spells it, the same bytes on Linux)
        const DictionaryFileInfo d = Dictionary::inspect_file(sieve::from_u8(a.get("hash")).string());
        std::cout << "file      " << a.get("hash") << "\n"
                  << "words     " << d.word_count << " (" << d.skipped_lines << " lines skipped: not a-z only)\n"
                  << "sha256    " << d.sha256 << "\n"
                  << "\nRegistry line (edit id, language and description; tab-separated):\n"
                  << "my-dictionary\t" << sieve::u8(sieve::from_u8(a.get("hash")).filename()) << "\ten\tno\t" << d.sha256
                  << "\tDescription of this word list\n";
        return 0;
    }
    const Registry reg = load_registry();
    std::cout << "registry  " << (reg.folder / "dictionaries.tsv").string() << "\n\n";
    for (const auto& e : reg.entries)
    {
        std::string status;
        if (!fs::exists(e.path)) status = "MISSING FILE";
        else
        {
            const DictionaryFileInfo d = Dictionary::inspect_file(e.path.string());
            status = d.sha256 == e.sha256 ? std::to_string(d.word_count) + " words, hash ok" : "HASH MISMATCH";
        }
        std::string id = e.id;
        id.resize(std::max<size_t>(id.size() + 2, 14), ' ');
        std::cout << (e.is_default ? "* " : "  ") << id << e.language << "  " << status << "\n    " << e.description << "\n";
    }
    std::cout << "\n* = default. Use one with --dict ID. To add a dictionary, see: sieve help dicts\n";
    return 0;
}

// ---------------------------------------------------------------- the models line

// Reads a Wavefront .obj: "v x y z" and "f" faces of any arity, split into a fan. Indices may be
// negative (counting back from the newest vertex), and may carry /vt/vn, which is ignored here:
// the models line holds geometry, and a texture is an address on the image line.
struct ObjMesh
{
    std::vector<ModelSpace::Vertex> verts;
    std::vector<ModelSpace::Face> faces;
};

// Reads files beside `path` for an importer (a glTF's buffers), never outside its folder.
sieve::ImportLoader beside(const std::string& path)
{
    const std::filesystem::path folder = std::filesystem::path(path).parent_path();
    return [folder](const std::string& uri) -> std::optional<std::string> {
        if (!sieve::import_uri_is_local(uri)) return std::nullopt;
        std::ifstream b(folder / uri, std::ios::binary);
        if (!b) return std::nullopt;
        return std::string((std::istreambuf_iterator<char>(b)), std::istreambuf_iterator<char>());
    };
}

// A file given on the command line, read whole. Not read_whole_file: these commands have always said
// "cannot read" (an invalid argument, as the file was the person's to give), and still do.
std::string read_given_file(const std::string& path)
{
    std::ifstream in(sieve::from_u8(path), std::ios::binary); // (UTF-8, as main gives the arguments, on any Windows)
    if (!in) throw std::invalid_argument("cannot read " + path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// Any model the importers read (.obj, .gltf, .glb; sieve/importers.hpp), as the CHARACTER page's
// importer reads it.
ObjMesh read_obj(const std::string& path)
{
    const std::string text = read_given_file(path);
    try
    {
        const sieve::ImportedModel m = sieve::read_model(text, beside(path));
        return {m.mesh.verts, m.mesh.faces};
    }
    catch (const std::invalid_argument& e)
    {
        throw std::invalid_argument(path + ": " + e.what());
    }
}

// sieve raid: the infinite RAID, stage 1 (IDEAS 19.176): saves kept on several folders, every piece
// named by its SHA-256, verified and repaired.
// Stage 3 (IDEAS 19.176): between machines, opt in only. `serve` keeps others' sealed chunks while it
// runs; `share` sends a version out sealed under the owner's key; `fetch` brings it back by its remote id.
namespace {

sieve::SealKey raid_key(const Args& a)
{
    if (!a.has("key")) throw std::invalid_argument("give the key file with --key FILE (made by: sieve raid key --out FILE)");
    return sieve::read_seal_key(read_given_file(a.get("key")));
}

// Connects to every peer that answers; says which do not.
sieve_cli::RaidPeers raid_peers(const Args& a)
{
    if (!a.has("peers")) throw std::invalid_argument("give the machines with --peers HOST:PORT,...");
    sieve_cli::RaidPeers out = sieve_cli::raid_connect_all(split_nonempty(a.get("peers"), ','), 30, [](const std::string& p, const std::string& why) {
        std::cout << "no answer from " << p << ": " << why << "\n";
    });
    if (out.owned.empty()) throw std::runtime_error("none of the peers answered");
    return out;
}

// The RAID on the folders of --drives (given: the callers have asked for it).
sieve::Raid raid_of(const Args& a)
{
    std::vector<std::filesystem::path> drives;
    for (const auto& d : split_nonempty(a.get("drives"), ',')) drives.emplace_back(d);
    return sieve::Raid(drives, a.get_u32("copies", 2));
}

// A version id as given, or a name for its latest version.
std::string version_of(const sieve::Raid& raid, const std::string& id_or_name)
{
    if (id_or_name.size() == 64) return id_or_name;
    const auto l = raid.latest(id_or_name);
    if (!l) throw std::invalid_argument("no save named " + id_or_name);
    return *l;
}

const char* kRaidWarning =
    "!! Opt in only. This machine now keeps chunks for whoever connects to the address above, up to the\n"
    "!! limits shown. They are sealed: you cannot read them, and they cannot be changed unseen. The\n"
    "!! address each comes from is kept only as a salted hash, to count it against its limit.\n";

// A save cut into pieces with parity, and where they would go (IDEAS 19.210): the format and the rule,
// tried on files; nothing is sent. -1 when `what` is none of these.
int raid_pieces_cmd(const Args& a, const std::string& what)
{
    if (what != "pieces" && what != "join" && what != "place" && what != "leave") return -1;
    if (what == "join")
    {
        if (a.positional.size() < 2 || !a.has("out")) throw std::invalid_argument("give the folder of pieces and --out FILE");
        std::vector<sieve::RaidPiece> pieces;
        std::vector<std::filesystem::path> files;
        // (paths as UTF-8 throughout, through sieve::from_u8 and sieve::u8: a folder named in another script than the
        // system's code page was not found on Windows before 1903; review 4)
        for (const auto& e : std::filesystem::directory_iterator(sieve::from_u8(a.positional[1])))
            if (e.is_regular_file()) files.push_back(e.path());
        std::sort(files.begin(), files.end());
        size_t left = 0;
        for (const auto& f : files)
        {
            const std::string b = read_given_file(sieve::u8(f));
            const std::string named = sieve::u8(f.filename());
            try
            {
                sieve::RaidPiece p = sieve::read_raid_piece(b);
                if (sieve::Sha256::hex_hash(b) != named) throw std::invalid_argument("its bytes are not its name");
                pieces.push_back(std::move(p));
            }
            catch (const std::invalid_argument& e)
            {
                std::cout << "left out " << named << ": " << e.what() << "\n";
                ++left;
            }
        }
        const std::string whole = sieve::raid_join(pieces);
        std::ofstream out(sieve::from_u8(a.get("out")), std::ios::binary);
        out.write(whole.data(), std::streamsize(whole.size()));
        if (!out) throw std::invalid_argument("cannot write " + a.get("out"));
        std::cout << "joined    " << pieces.size() << " pieces (" << pieces[0].k << " needed) into " << a.get("out") << " (" << whole.size() << " bytes, SHA-256 " << pieces[0].whole << ")\n";
        return 0;
    }
    if (a.positional.size() < 2) throw std::invalid_argument("give the whole: the file to cut into pieces");
    const std::string whole = read_given_file(a.positional[1]);
    if (whole.empty()) throw std::invalid_argument("an empty file has no pieces");
    auto [k, m] = sieve::raid_piece_shape(whole.size());
    if (a.has("k")) k = a.get_u32("k", k);
    if (a.has("m")) m = a.get_u32("m", m);
    if (what == "pieces")
    {
        const auto pieces = sieve::raid_pieces(whole, k, m);
        if (!a.has("out")) throw std::invalid_argument("give the folder to write the pieces in: --out DIR");
        const std::filesystem::path dir = sieve::from_u8(a.get("out"));
        std::filesystem::create_directories(dir);
        std::cout << "whole     " << whole.size() << " bytes, SHA-256 " << pieces[0].whole << ": " << k << " of data and " << m << " of parity, any " << k << " enough\n";
        for (const auto& p : pieces)
        {
            const std::string b = p.bytes(), name = sieve::Sha256::hex_hash(b); // (its name: its bytes' SHA-256, made once)
            std::ofstream out(dir / name, std::ios::binary);
            out.write(b.data(), std::streamsize(b.size()));
            if (!out) throw std::invalid_argument("cannot write in " + a.get("out"));
            std::cout << "piece     " << p.index << " " << name << " (" << b.size() << " bytes)\n";
        }
        return 0;
    }
    // Placing and leaving need only the whole's SHA-256 and a piece's size: its head and ceil(length / K) bytes, so
    // the pieces themselves (and the parity) are not made (review 4).
    if (k == 0 || k > sieve::kRaidPiecesMost || m > sieve::kRaidPiecesMost - k) throw std::invalid_argument("K is 1 or more and K + M at most 256");
    sieve::RaidPiece head;
    head.whole = sieve::Sha256::hex_hash(whole), head.length = whole.size(), head.k = k, head.m = m, head.index = 0;
    if (!a.has("tally")) throw std::invalid_argument("give the tally of who keeps pieces: --tally FILE");
    sieve::RaidTally tally = sieve::read_raid_tally(read_given_file(a.get("tally")));
    const uint64_t bytes = head.bytes().size() + (whole.size() / k + (whole.size() % k != 0 ? 1 : 0));
    std::string why;
    const auto homes = sieve::raid_place(head.whole, k + m, bytes, tally, &why);
    if (!homes)
    {
        std::cout << "refused   " << why << "\n";
        return 1;
    }
    if (what == "place")
    {
        for (uint32_t i = 0; i < k + m; ++i) std::cout << "piece     " << i << " to " << tally.keepers[(*homes)[i]].address << "\n";
        std::cout << tally.text();
        return 0;
    }
    if (!a.has("address")) throw std::invalid_argument("give the machine that leaves: --address HOST:PORT");
    const auto moves = sieve::raid_leave(head.whole, k + m, bytes, tally, *homes, a.get("address"), &why);
    if (!moves)
    {
        std::cout << "refused   " << why << "\n";
        return 1;
    }
    for (const auto& mv : *moves) std::cout << "move      piece " << mv.index << " from " << mv.from << " to " << mv.to << "\n";
    std::cout << "moves     " << moves->size() << "\n";
    return 0;
}

int raid_between_machines(const Args& a, const std::string& what)
{
    if (what == "key")
    {
        if (!a.has("out")) throw std::invalid_argument("give where to write the key: --out FILE");
        if (std::filesystem::exists(sieve::from_u8(a.get("out")))) throw std::invalid_argument(a.get("out") + " is there already; a key is never written over (what it sealed would be lost)");
        std::ofstream out(sieve::from_u8(a.get("out")), std::ios::binary);
        out << sieve::seal_key_text(sieve::new_seal_key());
        out.close();
        if (!out) throw std::invalid_argument("cannot write " + a.get("out"));
        std::error_code ec; // readable by its owner alone, where the file system says who may read
        std::filesystem::permissions(sieve::from_u8(a.get("out")), std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, ec);
        std::cout << "key       " << a.get("out") << "\n"
                  << "keep it safe and keep a copy: without it, what others keep for you cannot be read by anyone\n";
        return 0;
    }
    if (what == "serve")
    {
        if (!a.has("held") || !a.has("listen")) throw std::invalid_argument("give the folder to keep others' chunks in (--held DIR) and the address to listen on (--listen HOST:PORT)");
        sieve::HeldLimits lim;
        lim.space = sieve::cli::parse_whole(a.get("space", "1024"), "--space", 1ull << 30) << 20;
        lim.per_peer = sieve::cli::parse_whole(a.get("per-peer", "64"), "--per-peer", 1ull << 30) << 20;
        sieve::RaidHeld held(a.get("held"), lim);
        const size_t connections = a.get_u32("connections", 0);
        sieve_cli::raid_listen(
            a.get("listen"), connections, 30,
            [&] {
                std::cout << "listening " << a.get("listen") << "\n"
                          << "held      " << a.get("held") << " (" << held.used() << " bytes kept)\n"
                          << "limits    " << (lim.space >> 20) << " MiB in all, " << (lim.per_peer >> 20) << " MiB for any one address\n"
                          << kRaidWarning << std::flush;
            },
            [&](sieve::RaidStream& s, const std::string& from) {
                const size_t n = held.serve(s, from); // (several at once: RaidHeld keeps its counts one at a time)
                static std::mutex said;
                std::lock_guard<std::mutex> lock(said);
                std::cout << "answered  " << n << (n == 1 ? " request from " : " requests from ") << held.peer_key(from).substr(0, 12) << " (" << held.used_by(from) << " bytes kept for it)\n" << std::flush;
            });
        return 0;
    }
    if (what == "check")
    {
        // Kept whole by its owner (IDEAS 19.176, 13 November 2026): every peer asked which pieces it
        // holds; a piece on too few put back on the next of its homes, unless --no-repair.
        if (a.positional.size() < 2) throw std::invalid_argument("give the remote id to check");
        const auto key = raid_key(a);
        const auto connected = raid_peers(a);
        const std::vector<sieve::RaidPeer*>& peers = connected.peers;
        const uint32_t copies = a.get_u32("peer-copies", sieve::kRaidPeerCopies);
        const auto c = sieve::raid_check(a.positional[1], key, peers, copies, !a.has("no-repair"));
        std::cout << "checked   " << c.pieces << " pieces on " << peers.size() << " peers, asking for " << std::min<size_t>(copies, peers.size()) << " copies each\n"
                  << "whole     " << c.whole << "\n"
                  << "short     " << c.short_of << (a.has("no-repair") ? "" : ", put back " + std::to_string(c.repaired) + " (" + std::to_string(c.bytes_sent) + " bytes sent)") << "\n"
                  << "lost      " << c.lost << "\n";
        for (const auto& n : c.notes) std::cout << "  " << n << "\n";
        std::cout << (c.whole_now() ? "whole now: every piece on as many peers as asked\n" : "not whole\n");
        return c.whole_now() ? 0 : 1;
    }
    if (what == "fetch")
    {
        if (a.positional.size() < 2 || !a.has("out")) throw std::invalid_argument("give the remote id and --out FILE");
        const auto key = raid_key(a);
        const auto connected = raid_peers(a); // (held to the end, as the connections always were)
        const auto f = sieve::raid_fetch(a.positional[1], key, connected.peers);
        std::ofstream out(sieve::from_u8(a.get("out")), std::ios::binary);
        out.write(f.bytes.data(), std::streamsize(f.bytes.size()));
        if (!out) throw std::invalid_argument("cannot write " + a.get("out"));
        std::cout << "wrote     " << a.get("out") << " (" << f.bytes.size() << " bytes: " << f.manifest.name << ", version " << f.manifest.id() << ")\n";
        if (a.has("drives"))
        {
            sieve::Raid raid = raid_of(a); // (made before the line starts: a folder refused prints nothing)
            std::cout << "kept      in the RAID as " << raid.put(f.manifest.name, f.bytes) << "\n";
        }
        return 0;
    }
    return -1;
}

} // namespace

namespace {

// A ruleset's family and version, as the commands below name them.
std::string fractal_family_name(const sieve::Fractal& f)
{
    switch (f.family)
    {
    case sieve::Fractal::Family::Substitution: return "substitution";
    case sieve::Fractal::Family::LSystem: return "L-system";
    case sieve::Fractal::Family::Ifs: return "IFS";
    case sieve::Fractal::Family::Escape: return "escape-time";
    case sieve::Fractal::Family::Converge: return "convergence";
    case sieve::Fractal::Family::Elementary: return "elementary automaton";
    case sieve::Fractal::Family::Life: return "life-like automaton";
    case sieve::Fractal::Family::Attractor: return "strange attractor";
    case sieve::Fractal::Family::Flow: return "flow";
    case sieve::Fractal::Family::Aggregate: return "aggregate";
    }
    return "";
}
const char* fractal_version_name(const sieve::Fractal& f)
{
    return f.version == 6 ? sieve::kFractalVersion6 : f.version == 5 ? sieve::kFractalVersion5 : f.version == 4 ? sieve::kFractalVersion4 : f.version == 3 ? sieve::kFractalVersion3 : f.version == 2 ? sieve::kFractalVersion2 : sieve::kFractalVersion;
}

} // namespace

// The fractal dimension (IDEAS 19.191, 19.235; list S, step 1): its shelves, charted by hand, and any
// ruleset grown, drawn and checked.
// The structural four ticked in the [fractals] stack of --filters (list F): what compact numbers the survivors of.
sieve::FractalStructureFilters structural_filters(const Args& a)
{
    const FilterConfig cfg = load_filter_config(a);
    sieve::FractalStructureFilters f;
    f.draws = cfg.fractals.is_enabled("fractal-draws-v1");
    f.grows = cfg.fractals.is_enabled("fractal-grows-v1");
    f.no_idle = cfg.fractals.is_enabled("fractal-no-idle-v1");
    f.canonical = cfg.fractals.is_enabled("fractal-canonical-v1");
    return f;
}

int cmd_fractal(const Args& a)
{
    const std::string what = a.positional.empty() ? "list" : a.positional[0];
    const auto folder = a.has("folder") ? sieve::from_u8(a.get("folder")) : find_data_folder("fractals", "chart.txt");
    if (what == "list")
    {
        const auto chart = sieve::read_fractal_chart(folder);
        std::cout << "shelves   " << chart.size() << " fractals, charted by hand (" << sieve::u8(folder / "chart.txt") << ")\n";
        for (const auto& c : chart)
        {
            std::cout << "  " << c.id << "  " << fractal_family_name(c.fractal) << ", " << c.text.size() << " characters, grows to depth " << c.fractal.deepest();
            if (const auto d = sieve::fractal_box_dimension(c.fractal)) std::cout << ", dimension " << std::fixed << std::setprecision(2) << d->value;
            std::cout << ": " << c.title << (c.source.empty() ? "" : " (after " + c.source + ")") << "\n";
        }
        return 0;
    }
    // The whole space (fractal-space-v1, list X1): every ruleset the reader takes, at its address.
    const uint32_t longest = a.has("longest") ? a.get_u32("longest", sieve::kFractalSpaceLongestDefault) : sieve::kFractalSpaceLongestDefault;
    if (what == "count")
    {
        const sieve::FractalSpace space(longest);
        std::cout << "space     " << sieve::kFractalSpaceVersion << ": every " << sieve::kFractalVersion << " ruleset the reader takes, then every v2 and v3, " << sieve::kFractalSpaceShortest
                  << " to " << longest << " characters, then every v4, v5 and v6 to " << longest << "\n"
                  << "rulesets  " << space.count().to_decimal() << " (about 10^" << std::fixed << std::setprecision(1)
                  << double(space.count().bit_length()) * 0.30103 << ")\n"
                  << "v1        " << space.count_v1().to_decimal() << " of them, the first\n"
                  << "v4        " << space.count_v4().to_decimal() << " of them (IFS, escape-time and convergence; the shortest 26 characters)\n"
                  << "v5        " << space.count_v5().to_decimal() << " of them (cellular automata; the shortest 30 characters)\n"
                  << "v6        " << space.count_v6().to_decimal() << " of them, the last (attractors, flows and aggregates; the shortest 29 characters)\n";
        // (v4's shortest first, 26 to 30 characters, where it and v5's are alone; then 44 on, where every version is)
        for (uint32_t l = 26; l <= 30; ++l) std::cout << "  " << l << " characters: " << space.count_at(l).to_decimal() << "\n";
        for (uint32_t l = sieve::kFractalSpaceShortest; l <= std::min<uint32_t>(longest, sieve::kFractalSpaceShortest + 4); ++l)
            std::cout << "  " << l << " characters: " << space.count_at(l).to_decimal() << "\n";
        // With --filters, the [fractals] structural filters ticked there, counted exactly on v1 to v3 (list F:
        // fractal_count.hpp); v4 to v6 are judged only, as yet.
        if (a.has("filters"))
        {
            const FilterConfig cfg = load_filter_config(a);
            sieve::FractalStructureFilters f;
            f.draws = cfg.fractals.is_enabled("fractal-draws-v1");
            f.grows = cfg.fractals.is_enabled("fractal-grows-v1");
            f.no_idle = cfg.fractals.is_enabled("fractal-no-idle-v1");
            f.canonical = cfg.fractals.is_enabled("fractal-canonical-v1");
            std::string names;
            for (const char* n : {"fractal-draws-v1", "fractal-grows-v1", "fractal-no-idle-v1", "fractal-canonical-v1"})
                if (cfg.fractals.is_enabled(n)) names += (names.empty() ? "" : ", ") + std::string(n);
            auto kept = [](const sieve::BigUint& part, const sieve::BigUint& all) {
                std::ostringstream o;
                o << std::fixed << std::setprecision(2);
                if (part.is_zero()) o << "none";
                else o << "kept 10^" << part.log10_approx() - all.log10_approx();
                return o.str();
            };
            const sieve::BigUint v1 = space.count_v1_passing(f), v2 = space.count_v2_passing(f), v3 = space.count_v3_passing(f);
            std::cout << "passing   " << (names.empty() ? std::string("no structural filter ticked") : names) << "\n"
                      << "  v1      " << v1.to_decimal() << " (" << kept(v1, space.count_v1()) << ")\n"
                      << "  v2      " << v2.to_decimal() << " (" << kept(v2, space.count_v2()) << ")\n"
                      << "  v3      " << v3.to_decimal() << " (" << kept(v3, space.count_v3()) << ")\n"
                      << "  v4 to v6 judged only (not yet counted)\n";
            // The line in compact (list F, F-B): those of v1 to v3 numbered without gaps (at and index with --compact).
            if (f.any())
            {
                const sieve::FractalCompact compact(space, f);
                std::cout << "compact   " << compact.count().to_decimal() << " survivors numbered, v1 to v3's (at and index with --compact)\n";
            }
        }
        return 0;
    }
    if (what == "at")
    {
        if (a.positional.size() < 2) throw std::invalid_argument("give an address: decimal, or hex after 0x");
        const std::string s = a.positional[1];
        const sieve::BigUint i = s.rfind("0x", 0) == 0 ? sieve::BigUint::from_hex(s.substr(2)) : sieve::BigUint::from_decimal(s);
        const sieve::FractalSpace space(longest);
        // With --compact, a survivor's number among v1 to v3's under the [fractals] structural filters (list F, F-B).
        if (a.has("compact"))
        {
            const sieve::FractalStructureFilters f = structural_filters(a);
            if (!f.any()) throw std::invalid_argument("--compact numbers the survivors of the structural filters: tick one or more of fractal-draws-v1, -grows-v1, -no-idle-v1 and -canonical-v1 in [fractals] (--filters)");
            std::cout << sieve::FractalCompact(space, f).at(i);
            return 0;
        }
        std::cout << space.at(i);
        return 0;
    }
    if (a.positional.size() < 2) throw std::invalid_argument("give a charted fractal's id, or a .fractal file");
    if (what == "check")
    {
        // Each file given, a line each, 1 if any is not a ruleset (one process for many: CI checks hundreds; until
        // review 4 every file after the first was left unread and unsaid).
        int rc = 0;
        for (size_t i = 1; i < a.positional.size(); ++i)
        {
            const std::string t = read_given_file(a.positional[i]);
            std::string no;
            const auto g = sieve::read_fractal(t, &no);
            if (!g)
            {
                std::cout << "not a " << sieve::kFractalVersion << ", v2, v3, v4, v5 or v6 ruleset: " << no << "\n";
                rc = 1;
                continue;
            }
            std::cout << "a " << fractal_version_name(*g) << " ruleset, " << t.size() << " characters; it grows to depth " << g->deepest() << "\n";
        }
        return rc;
    }
    // A charted id, else a file.
    std::string text, name = a.positional[1];
    bool charted = false;
    for (const auto& c : sieve::read_fractal_chart(folder))
            if (c.id == name) text = c.text, name = c.id + ": " + c.title, charted = true;
    if (!charted) text = read_given_file(a.positional[1]);
    std::string why;
    const auto f = sieve::read_fractal(text, &why);
    if (!f) throw std::invalid_argument(name + " is not a " + sieve::kFractalVersion + ", v2, v3, v4, v5 or v6 ruleset: " + why);
    if (what == "index")
    {
        const sieve::FractalSpace space(longest);
        const auto i = space.index_of(text);
        if (!i) throw std::invalid_argument(name + " is longer than " + std::to_string(longest) + " characters (--longest)");
        if (a.has("compact"))
        {
            const sieve::FractalStructureFilters sf = structural_filters(a);
            if (!sf.any()) throw std::invalid_argument("--compact numbers the survivors of the structural filters: tick one or more of fractal-draws-v1, -grows-v1, -no-idle-v1 and -canonical-v1 in [fractals] (--filters)");
            const sieve::FractalCompact compact(space, sf);
            const auto k = compact.index_of(text);
            std::cout << "fractal   " << name << "\n";
            if (!k) std::cout << "survivor  none: " << (f->version > 3 ? "v4 to v6 are judged, not numbered" : "the ticked structural filters set it aside") << "\n";
            else std::cout << "survivor  " << k->to_decimal() << " (0x" << k->to_hex() << ") of " << compact.count().to_decimal() << ", v1 to v3's in compact\n";
            return 0;
        }
        std::cout << "fractal   " << name << "\n"
                  << "address   " << i->to_decimal() << " (0x" << i->to_hex() << ") of " << space.count().to_decimal() << ", in " << sieve::kFractalSpaceVersion << " to "
                  << longest << " characters\n";
        return 0;
    }
    const uint32_t depth = a.has("depth") ? a.get_u32("depth", 0) : std::min<uint32_t>(f->deepest(), 6);
    if (depth > f->deepest()) throw std::invalid_argument("it grows to depth " + std::to_string(f->deepest()) + " at most (" + std::to_string(sieve::kFractalMost) + " symbols)");
    const std::string word = f->rewrites() ? *f->grow(depth) : std::string();
    // (what a depth holds: a word's symbols, an IFS's points, or the steps each point is followed for)
    // (what a depth holds: a word's symbols, an IFS's points, an automaton's generation and cells, or the
    // steps each point is followed for)
    std::string held;
    if (f->family == sieve::Fractal::Family::Ifs) held = std::to_string(sieve::fractal_points(*f, depth)->size()) + " points";
    else if (f->rewrites()) held = std::to_string(word.size()) + " symbols";
    else if (f->is_path())
    {
        const auto p = sieve::fractal_path(*f, depth);
        held = std::to_string(p->size()) + (f->family == sieve::Fractal::Family::Flow ? " steps" : " points");
    }
    else if (f->family == sieve::Fractal::Family::Aggregate) held = std::to_string(16u << depth) + " particles";
    else if (f->is_automaton())
    {
        const auto c = sieve::fractal_cells(*f, depth);
        size_t live = 0;
        for (const uint8_t v : c->cells) live += v;
        held = "generation " + std::to_string(depth) + ", " + std::to_string(c->width) + " x " + std::to_string(c->height) + " cells, " + std::to_string(live) + " live";
    }
    else held = std::to_string(sieve::fractal_iterations(depth)) + " steps a point at most";
    if (what == "show")
    {
        std::string family = fractal_family_name(*f);
        if (f->family == sieve::Fractal::Family::LSystem) family += ", " + f->angle_written() + " degrees" + (f->scale_written().empty() ? std::string() : ", step scaled by " + f->scale_written());
        if (f->family == sieve::Fractal::Family::Ifs) family += ", " + std::to_string(f->maps.size()) + " map(s)";
        if (f->family == sieve::Fractal::Family::Elementary) family += ", rule " + std::to_string(f->rule_number) + ", starting " + (f->start.empty() ? std::string("1") : f->start);
        if (f->family == sieve::Fractal::Family::Life) family += ", " + f->life_rule_text() + ", starting " + std::to_string(f->start_rows.size()) + " row(s)";
        if (f->family == sieve::Fractal::Family::Flow) family += ", step " + f->step_text;
        if (f->is_path()) family += ", from " + (f->from ? f->from_text[0] + " " + f->from_text[1] + (f->family == sieve::Fractal::Family::Flow ? " " + f->from_text[2] : std::string()) : std::string(f->family == sieve::Fractal::Family::Flow ? "1 1 1" : "0 0"));
        if (f->family == sieve::Fractal::Family::Aggregate) family += ", seed " + std::to_string(f->seed);
        if (f->is_formula()) family += std::string(f->julia ? ", a Julia set" : "") + ", viewed at " + f->view_value_text();
        std::cout << "fractal   " << name << "\n"
                  << "family    " << family << "\n"
                  << "ruleset   " << text.size() << " characters (a unit of the text line over ascii96 that format-fractal-v6 passes)\n"
                  << "depth     " << depth << " of " << f->deepest() << ": " << held << "\n";
        if (f->family == sieve::Fractal::Family::Substitution) std::cout << "word      " << word.substr(0, 80) << (word.size() > 80 ? "..." : "") << "\n";
        else if (f->family == sieve::Fractal::Family::LSystem) std::cout << "lines     " << sieve::fractal_lines(*f, word).size() << " drawn\n";
        if (const auto d = sieve::fractal_box_dimension(*f))
            std::cout << "dimension " << std::fixed << std::setprecision(3) << d->value << " (box-counting, measured at depth " << d->depth << " on " << d->grids << " grids)\n";
        else if (f->family == sieve::Fractal::Family::LSystem || f->family == sieve::Fractal::Family::Ifs || f->family == sieve::Fractal::Family::Elementary ||
                 f->family == sieve::Fractal::Family::Attractor || f->family == sieve::Fractal::Family::Aggregate)
            std::cout << "dimension not measured (too few lines or points, or too small to lay three grids over)\n";
        return 0;
    }
    if (what == "draw")
    {
        if (!a.has("out")) throw std::invalid_argument("give where to write the picture: --out FILE.png");
        const uint32_t size = a.has("size") ? a.get_u32("size", 512) : 512;
        if (a.has("all-depths"))
        {
            // Depth as time (IDEAS 19.239): every depth to this one, a picture each, OUT-000.png and on.
            std::string out = a.get("out");
            if (out.size() > 4 && out.substr(out.size() - 4) == ".png") out.resize(out.size() - 4);
            for (uint32_t d = 0; d <= depth; ++d)
            {
                const auto img = sieve::draw_fractal(*f, d, size, size);
                if (!img) throw std::invalid_argument("it cannot be drawn at that size and depth " + std::to_string(d));
                std::vector<sieve::Rgb> rgb(size_t(img->width) * img->height);
                for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = {img->rgba[i * 4], img->rgba[i * 4 + 1], img->rgba[i * 4 + 2]};
                char n[16];
                std::snprintf(n, sizeof n, "-%03u.png", d);
                write_png(out + n, img->width, img->height, rgb, 1);
            }
            std::cout << "drew      " << name << " at depths 0 to " << depth << " to " << out << "-000.png to " << out << "-" << std::string(3 - std::min<size_t>(3, std::to_string(depth).size()), '0') + std::to_string(depth) << ".png (" << depth + 1 << " frames, " << size << " x " << size << ")\n";
            return 0;
        }
        const auto img = sieve::draw_fractal(*f, depth, size, size);
        if (!img) throw std::invalid_argument("it cannot be drawn at that size and depth");
        std::vector<sieve::Rgb> rgb(size_t(img->width) * img->height);
        for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = {img->rgba[i * 4], img->rgba[i * 4 + 1], img->rgba[i * 4 + 2]};
        write_png(a.get("out"), img->width, img->height, rgb, 1);
        std::cout << "drew      " << name << " at depth " << depth << " (" << held << ") to " << a.get("out") << " (" << size << " x " << size << ")\n";
        return 0;
    }
    throw std::invalid_argument("give what to do: list, show, draw, check, count, at or index");
}

int cmd_raid(const Args& a)
{
    if (a.positional.empty()) throw std::invalid_argument("give what to do: put, get, list, verify, repair, key, serve, share, fetch, check, pieces, join, place or leave");
    const std::string what = a.positional[0];
    if (const int r = raid_pieces_cmd(a, what); r >= 0) return r;
    if (const int r = raid_between_machines(a, what); r >= 0) return r;
    if (!a.has("drives")) throw std::invalid_argument("give the folders with --drives A,B,...");
    sieve::Raid raid = raid_of(a);
    auto report = [](const sieve::RaidReport& r, const char* found = "") {
        std::cout << "folders   " << r.folders << "\n"
                  << "saves     " << r.manifests << " versions, " << r.chunks << " chunks, " << r.good_copies << " good copies\n"
                  << "damaged   " << r.damaged << "\n"
                  << "short     " << r.missing << " (chunks on fewer folders than asked)\n"
                  << "lost      " << r.lost << " (no good copy anywhere)\n";
        if (r.repaired) std::cout << "repaired  " << r.repaired << " copies written\n";
        for (const auto& n : r.notes) std::cout << "  " << n << "\n";
        std::cout << found << (r.whole() ? "whole\n" : "not whole\n");
    };
    if (what == "put")
    {
        if (a.positional.size() < 2) throw std::invalid_argument("give the file to keep");
        const std::string path = a.positional[1];
        const std::string bytes = read_given_file(path);
        const std::string name = a.has("name") ? a.get("name") : std::filesystem::path(path).filename().string();
        const auto before = raid.latest(name);
        const std::string id = raid.put(name, bytes);
        std::cout << "kept      " << name << " (" << bytes.size() << " bytes) as " << id << (before && *before == id ? " (unchanged: already the latest)" : "") << "\n";
        return 0;
    }
    if (what == "get")
    {
        if (a.positional.size() < 2 || !a.has("out")) throw std::invalid_argument("give a version id (or a name, for its latest) and --out FILE");
        const std::string v = version_of(raid, a.positional[1]);
        const std::string bytes = raid.get(v);
        std::ofstream out(sieve::from_u8(a.get("out")), std::ios::binary);
        out.write(bytes.data(), std::streamsize(bytes.size()));
        if (!out) throw std::invalid_argument("cannot write " + a.get("out"));
        std::cout << "wrote     " << a.get("out") << " (" << bytes.size() << " bytes, version " << v << ")\n";
        return 0;
    }
    if (what == "list")
    {
        for (const auto& m : raid.list())
            std::cout << m.id() << "  " << m.size << " bytes  " << m.chunks.size() << " chunks  " << m.name << (m.previous.empty() ? "" : "  (after " + m.previous.substr(0, 12) + ")") << "\n";
        return 0;
    }
    if (what == "verify")
    {
        const auto r = raid.verify();
        report(r);
        return r.whole() ? 0 : 1;
    }
    if (what == "repair")
    {
        report(raid.repair(), "found     ");
        const auto after = raid.verify();
        std::cout << "after     " << (after.whole() ? "whole" : "still not whole") << "\n";
        return after.whole() ? 0 : 1;
    }
    if (what == "share")
    {
        if (a.positional.size() < 2) throw std::invalid_argument("give a version id (or a name, for its latest) to share");
        const std::string v = version_of(raid, a.positional[1]);
        const auto key = raid_key(a);
        const auto connected = raid_peers(a);
        const std::vector<sieve::RaidPeer*>& peers = connected.peers;
        const auto r = sieve::raid_share(raid, v, key, peers, a.get_u32("peer-copies", sieve::kRaidPeerCopies));
        std::cout << "shared    version " << v << " (" << r.chunks << " chunks) with " << peers.size() << " peers\n"
                  << "sent      " << r.sent << " pieces, " << r.bytes_sent << " bytes; " << r.had << " already there\n";
        for (const auto& n : r.notes) std::cout << "  " << n << "\n";
        std::cout << "remote    " << r.remote << "\n"
                  << (r.whole() ? "whole: every piece on as many peers as asked\n" : "not whole: " + std::to_string(r.short_of) + " pieces on fewer peers than asked\n")
                  << "keep the remote id and the key: with both, `sieve raid fetch` brings it back on any machine\n";
        return r.whole() ? 0 : 1;
    }
    throw std::invalid_argument("not something raid does: " + what + " (put, get, list, verify, repair, key, serve, share, fetch, check)");
}

// sieve catalogue: the catalogue of formats, stage 1 (IDEAS 19.165; docs/CATALOGUE-ROADMAP.md).
// Stage 4 of the catalogue (IDEAS 19.165): one file measured as Sieve packs it, alone, and the .sieve
// installed back and checked; its figures added to its kind's entry. Nothing about the file but its kind
// and sizes is kept.
void pack_with_items(const Args& a, Manifest& m, const std::filesystem::path& root, PackReport& rep); // (below)

namespace {

sieve::FormatStat measure_one_file(const Args& a, const std::filesystem::path& file, const std::string& machine, std::string& entry)
{
    namespace fs = std::filesystem;
    using clock = std::chrono::steady_clock;
    const auto bytes = read_file_bytes(file);
    vault::check_bytes(bytes, sieve::u8(file)); // the vault: a withheld file is never measured
    entry = sieve::format_id_of_file_kind(file_kind(bytes, bytes.size()));
    const auto t0 = clock::now();
    Manifest m = manifest_of_file(file);
    PackReport rep;
    pack_with_items(a, m, fs::absolute(file).parent_path(), rep);
    const std::vector<uint8_t> raw = raw_of_file(m.file());
    const auto t1 = clock::now();
    // Installed back into a folder of its own, and checked: install_tree checks every file against its
    // SHA-256, and the bytes are compared again here.
    const fs::path into = fs::temp_directory_path() / ("sieve-measure-" + std::to_string(std::random_device{}()));
    bool same = false;
    const auto t2 = clock::now();
    try
    {
        const Manifest back = manifest_of_installer_raw(raw);
        same = install_tree(back, into, true, [](int, size_t, size_t, const std::string&) {});
        if (same)
        {
            same = false;
            for (const auto& e : fs::recursive_directory_iterator(into))
                if (e.is_regular_file()) same = read_file_bytes(e.path()) == bytes;
        }
    }
    catch (const std::exception&)
    {
        same = false;
    }
    const auto t3 = clock::now();
    std::error_code ec;
    fs::remove_all(into, ec);
    auto us = [](auto d) { return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(d).count()); };
    sieve::FormatStat s;
    s.date = sieve::format_stats_today();
    s.machine = machine;
    s.what = "pack";
    s.result = same ? "lossless" : "differs";
    s.figures = {{"bytes", bytes.size()}, {"deflate", deflate_size(bytes)}, {"install-us", us(t3 - t2)}, {"lzma2", lzma2_size(bytes)}, {"make-us", us(t1 - t0)}, {"sieve", raw.size()}};
    return s;
}

} // namespace

int cmd_catalogue(const Args& a)
{
    // --check-records FILE (first: it needs nothing else, so nothing else can stop it): each line read as a measured-figure record (sieve-format-stat-v1), and
    // said whether it is one and, if not, why (CI sets these beside format-stat-record-v1's verdicts).
    if (a.has("check-records"))
    {
        std::ifstream in(sieve::from_u8(a.get("check-records")), std::ios::binary);
        if (!in) throw std::invalid_argument("cannot read " + a.get("check-records"));
        size_t good = 0, bad = 0;
        std::string l;
        while (std::getline(in, l))
        {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            try
            {
                (void)sieve::read_format_stat(l);
                ++good;
                std::cout << "record     pass  " << l << "\n";
            }
            catch (const std::exception& e) // (any reason it is not one: a verdict for every line)
            {
                ++bad;
                std::cout << "record     FAIL  " << l << "  (" << e.what() << ")\n";
            }
        }
        std::cout << good << " records, " << bad << " not\n";
        return bad ? 1 : 0;
    }
    // --check-format KIND --in FILE: each line a whole document of that kind, escaped (\n a line feed),
    // read by the format's own reader and said whether it reads (tools/check_formats.py sets these
    // beside the format's grammar's verdicts, IDEAS 19.185). KIND: actions, save, fractal. (The replay and the
    // personal dimension's world are read by the hallway: hallway --check-format.)
    if (a.has("check-format"))
    {
        const std::string kind = a.get("check-format");
        if (kind != "actions" && kind != "save" && kind != "fractal") throw std::invalid_argument("--check-format: actions, save or fractal (replay and world: hallway --check-format)");
        std::ifstream in(sieve::from_u8(a.get("in")), std::ios::binary);
        if (!in) throw std::invalid_argument("cannot read " + a.get("in"));
        size_t good = 0, bad = 0;
        std::string l;
        while (std::getline(in, l))
        {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            if (l.empty() || l[0] == '#') continue;
            const std::string doc = sieve::unescape_line(l);
            try
            {
                if (kind == "actions") (void)sieve::read_actions(doc);
                else if (kind == "save") (void)sieve::read_save(doc);
                else if (std::string why; !sieve::read_fractal(doc, &why)) throw std::invalid_argument(why);
                ++good;
                std::cout << "read       pass  " << doc.size() << " symbols\n";
            }
            catch (const std::exception& e)
            {
                ++bad;
                std::cout << "read       FAIL  " << doc.size() << " symbols  (" << e.what() << ")\n";
            }
        }
        std::cout << good << " read, " << bad << " not\n";
        return 0;
    }
    // The code's entries and the hand-written ones (data/catalogue, or --folder DIR).
    // data/catalogue and data/languages in the Sieve folder, else beside the program (where the build
    // copies them): one web (IDEAS 19.183). --folder DIR reads that one folder instead.
    // (and the decoded copy of each .sieve of entries in them: IDEAS 19.185, cli/sieve_cache.hpp)
    std::vector<std::string> folders, folder_notes;
    if (a.has("folder")) folders = catalogue_folder(sieve::from_u8(a.get("folder")), &folder_notes);
    else folders = catalogue_folders(&folder_notes);
    for (const auto& n : folder_notes) std::cerr << "warning: left out " << n << "\n";
    if (a.has("pack"))
    {
        // Entries kept as one .sieve (IDEAS 19.185): every .format in the folder read and checked first,
        // then packed, read back and written; a catalogue folder decodes it at start-up and reads its
        // entries as loose ones (cli/sieve_cache.hpp).
        if (!a.has("out")) throw std::invalid_argument("--pack FOLDER needs --out FILE.sieve");
        const std::filesystem::path folder = sieve::from_u8(a.get("pack")), out = sieve::from_u8(a.get("out"));
        const auto entries = sieve::read_format_folder(folder.string());
        if (entries.empty()) throw std::invalid_argument("--pack: no .format entries in " + a.get("pack"));
        pack_folder_sieve(folder, out, kCatalogueSieveRoof);
        std::cout << "packed    " << a.get("out") << " (" << std::filesystem::file_size(out) << " bytes): " << entries.size() << (entries.size() == 1 ? " entry" : " entries") << "\n";
        return 0;
    }
    const std::vector<sieve::FormatEntry> all = sieve::format_catalogue_with(folders);
    const std::filesystem::path stats = sieve::format_stats_folder(a.get("stats-folder", ""));
    if (a.has("measure"))
    {
        namespace fs = std::filesystem;
        const std::string machine = sieve::format_stats_machine(a.get("machine", ""));
        const fs::path where = sieve::from_u8(a.get("measure"));
        std::vector<fs::path> files;
        if (fs::is_regular_file(where)) files.push_back(where);
        else if (fs::is_directory(where))
        {
            for (const auto& e : fs::recursive_directory_iterator(where))
                if (e.is_regular_file()) files.push_back(e.path());
            std::sort(files.begin(), files.end());
        }
        else throw std::invalid_argument("--measure: no file or folder " + a.get("measure"));
        std::cout << "machine   " << machine << " (--machine NAME, or SIEVE_MACHINE, to name it)\n"
                  << "kept in   " << sieve::u8(stats) << "\n"
                  << "entry                bytes        sieve        lzma2      deflate  make ms  install ms  round trip\n";
        size_t lossless = 0, skipped = 0;
        for (const auto& f : files)
        {
            std::string entry;
            sieve::FormatStat st;
            try
            {
                st = measure_one_file(a, f, machine, entry);
            }
            catch (const std::exception& e) // (withheld by the vault, unreadable: said, and the rest measured)
            {
                std::cout << "skipped   " << sieve::u8(f) << ": " << e.what() << "\n";
                ++skipped;
                continue;
            }
            if (!a.has("no-stats")) sieve::add_format_stat(stats, entry, st);
            lossless += st.result == "lossless";
            std::printf("%-17s %12llu %12llu %12llu %12llu %8llu %11llu  %s\n", entry.c_str(), (unsigned long long)st.get("bytes"), (unsigned long long)st.get("sieve"),
                        (unsigned long long)st.get("lzma2"), (unsigned long long)st.get("deflate"), (unsigned long long)(st.get("make-us") / 1000),
                        (unsigned long long)(st.get("install-us") / 1000), st.result.c_str());
        }
        const size_t measured = files.size() - skipped;
        std::cout << measured << (measured == 1 ? " file" : " files") << " measured, " << lossless << (lossless == 1 ? " round trip lossless" : " round trips lossless")
                  << (a.has("no-stats") ? " (not kept: --no-stats)" : "") << "\n";
        if (skipped) std::cout << skipped << (skipped == 1 ? " file" : " files") << " skipped\n";
        return lossless == measured ? 0 : 1;
    }
    if (a.has("measured"))
    {
        const auto ids = sieve::measured_entries(stats);
        std::cout << ids.size() << " entries measured, kept in " << sieve::u8(stats) << "\n";
        for (const auto& id : ids)
        {
            std::cout << id << "\n";
            for (const auto& l : sieve::format_stats_summary(sieve::format_stats(stats, id))) std::cout << "  " << l << "\n";
        }
        return 0;
    }
    if (a.has("check"))
    {
        // Every entry reads back from its own text, and reaches "information" by its part-of links.
        size_t ok = 0;
        for (const auto& e : all)
        {
            bool good = !sieve::format_lineage(all, e.id).empty();
            if (!good) std::cout << "does not reach information: " << e.id << "\n";
            try
            {
                if (sieve::read_format_entry(e.text()).text() != e.text()) good = false;
            }
            catch (const std::exception& x)
            {
                std::cout << "does not read back: " << e.id << " (" << x.what() << ")\n";
                good = false;
            }
            ok += good;
        }
        std::cout << ok << " of " << all.size() << " entries read back and reach information\n";
        return ok == all.size() ? 0 : 1;
    }
    if (a.has("path"))
    {
        const std::string p = a.get("path");
        const size_t comma = p.find(',');
        if (comma == std::string::npos) throw std::invalid_argument("--path A,B: two entries");
        const auto chain = sieve::format_path(all, p.substr(0, comma), p.substr(comma + 1));
        if (chain.empty()) throw std::invalid_argument("no path between " + p.substr(0, comma) + " and " + p.substr(comma + 1) + " (or one is not an entry)");
        for (size_t i = 0; i < chain.size(); ++i) std::cout << (i ? " - " : "") << chain[i];
        std::cout << "\n";
        return 0;
    }
    if (!a.positional.empty())
    {
        const sieve::FormatEntry* e = sieve::format_in(all, a.positional[0]);
        if (!e) throw std::invalid_argument("no entry " + a.positional[0] + " (sieve catalogue lists them)");
        std::cout << e->text();
        std::cout << "version    " << e->version() << "\n";
        std::cout << "lineage   ";
        for (const auto& x : sieve::format_lineage(all, e->id)) std::cout << " " << x;
        std::cout << "\n";
        std::vector<std::string> under;
        for (const auto& o : all)
            for (const auto& l : o.links)
                if (l.to == e->id) under.push_back(o.id + (l.type == "part-of" ? "" : " (" + l.type + ")"));
        std::cout << "beneath    " << under.size() << " entries";
        for (size_t i = 0; i < under.size() && i < 40; ++i) std::cout << (i ? ", " : ": ") << under[i];
        if (under.size() > 40) std::cout << ", ...";
        std::cout << "\n";
        // Stage 4: what Sieve measured of it on this machine's records (none until measured).
        size_t skipped = 0;
        const auto lines = sieve::format_stats_summary(sieve::format_stats(stats, e->id, &skipped));
        for (const auto& l : lines) std::cout << l << "\n";
        if (lines.empty()) std::cout << "measured   not yet (sieve catalogue --measure FILE)\n";
        if (skipped) std::cout << "           " << skipped << " lines of its stats file are not records, and were skipped\n";
        return 0;
    }
    std::map<std::string, size_t> kinds;
    for (const auto& e : all) ++kinds[e.kind];
    const std::string only = a.get("kind", "");
    const std::string needle = ascii_lower(a.get("search", ""));
    if (needle.empty())
    {
        std::cout << all.size() << " entries:";
        for (const auto& [k, n] : kinds) std::cout << " " << n << " " << k;
        std::cout << "\n";
    }
    size_t shown = 0;
    for (const auto& e : all)
    {
        if (!only.empty() && e.kind != only) continue;
        if (!needle.empty())
        {
            if (ascii_lower(e.text()).find(needle) == std::string::npos) continue;
        }
        std::string id = e.id, kind = e.kind;
        id.resize(std::max<size_t>(id.size(), 30), ' ');
        kind.resize(9, ' ');
        std::cout << id << " " << kind << " " << e.name << "\n";
        ++shown;
    }
    if (!needle.empty()) std::cout << shown << " entries match\n";
    return 0;
}

// sieve dimensions: every dimension, built or planned, with its address, roof and links (IDEAS 19.162).
int cmd_dimensions(const Args& a)
{
    if (!a.positional.empty())
    {
        const sieve::Dimension* d = sieve::dimension_by_id(a.positional[0]);
        if (!d) throw std::invalid_argument("no dimension " + a.positional[0] + " (sieve dimensions lists them)");
        std::cout << d->name << " (" << d->id << "), " << sieve::dimension_state_name(d->state) << "\n"
                  << "address   " << d->address << "\n"
                  << "roof      " << d->roof << "\n"
                  << "links to  " << d->links << "\n";
        // And the dimensions that link to it.
        std::string from;
        for (const auto& o : sieve::dimensions())
        {
            const std::string links = " " + std::string(o.links) + " ";
            if (links.find(" " + std::string(d->id) + " ") != std::string::npos) from += (from.empty() ? "" : " ") + std::string(o.id);
        }
        std::cout << "linked by " << (from.empty() ? "none" : from) << "\n"
                  << "written   " << d->ideas << "\n";
        return 0;
    }
    for (const auto& d : sieve::dimensions())
    {
        std::string id(d.id), state(sieve::dimension_state_name(d.state));
        id.resize(11, ' ');
        state.resize(13, ' ');
        std::cout << id << state << d.address << "\n" << std::string(24, ' ') << "-> " << d.links << "\n";
    }
    return 0;
}

// sieve import FILE: what an existing model carries into Sieve (IDEAS 19.159, 19.162).
int cmd_import(const Args& a)
{
    if (a.has("formats"))
    {
        std::cout << "format  name               extensions  carries / leaves out\n";
        for (const auto& f : sieve::import_formats())
        {
            std::string id(f.id), name(f.name), ext(f.extensions);
            id.resize(7, ' ');
            name.resize(18, ' ');
            ext.resize(11, ' ');
            std::cout << id << " " << name << " " << ext << " carries: " << f.carries << "\n"
                      << std::string(39, ' ') << "leaves:  " << f.leaves << "\n";
        }
        return 0;
    }
    if (a.positional.empty()) throw std::invalid_argument("give a model file (or --formats)");
    const std::string path = a.positional[0];
    const std::string bytes = read_given_file(path);
    const sieve::ImportedModel m = sieve::read_model(bytes, beside(path));
    std::string name = m.format;
    for (const auto& f : sieve::import_formats())
        if (f.id == m.format) name = std::string(f.name);
    std::cout << "format    " << m.format << " (" << name << ")\n";
    std::cout << "read      " << m.mesh.verts.size() << " vertices, " << m.mesh.faces.size() << " triangles";
    if (m.format != "obj") std::cout << " (" << m.meshes << " meshes, " << m.primitives << " primitives, " << m.nodes << " nodes)";
    std::cout << "\n";
    if (!m.mesh.verts.empty())
    {
        const sieve::HeldImport h = sieve::import_model_for_hold(bytes, beside(path));
        std::cout << "held      " << h.hex << "\n"
                  << "kept      " << std::min<size_t>(h.vertices_in, sieve::kHeldVertices) << " of " << h.vertices_in << " vertices, " << h.faces_kept << " of "
                  << h.faces_in << " faces (the held models' roof: " << sieve::kHeldVertices << " and " << sieve::kHeldFaces << ")\n";
    }
    if (!m.skeleton.empty())
    {
        const sieve::Character c = sieve::skeleton_character(m);
        int32_t ex, ey, ez;
        c.extent(ex, ey, ez);
        std::cout << "skeleton  " << m.skeleton.size() << (m.skeleton.size() == 1 ? " joint" : " joints") << ", as " << sieve::kCharacterVersion3 << " " << c.id() << "\n";
        if (a.has("character-out"))
        {
            std::ofstream out(sieve::from_u8(a.get("character-out")), std::ios::binary);
            out << c.text();
            if (!out) throw std::invalid_argument("cannot write " + a.get("character-out"));
            std::cout << "wrote     " << a.get("character-out") << "\n";
        }
    }
    for (size_t i = 0; i < m.sampled.size(); ++i)
    {
        const sieve::Animation an = sieve::imported_animation(m, i);
        std::printf("animation %zu \"%s\": %u frames (%.2f s), %u bones, %s %s\n", i, m.sampled[i].name.c_str(), an.frames, double(an.frames) / sieve::kAnimationRate,
                    an.bones, an.moving() ? sieve::kAnimationVersion2 : sieve::kAnimationVersion, an.id().c_str());
    }
    if (a.has("animation-out"))
    {
        const sieve::Animation an = sieve::imported_animation(m, a.get_u32("which", 0));
        std::ofstream out(sieve::from_u8(a.get("animation-out")), std::ios::binary);
        out << an.text();
        if (!out) throw std::invalid_argument("cannot write " + a.get("animation-out"));
        std::cout << "wrote     " << a.get("animation-out") << "\n";
    }
    else if (a.has("character-out") && m.skeleton.empty())
        throw std::invalid_argument("no skeleton in it to write (a glTF's first skin is read as one)");
    for (const auto& l : m.left_out) std::cout << "left out  " << l << "\n";
    // Stage 4 of the catalogue: what this import kept, added to its importer's entry (--no-stats: not).
    if (!a.has("no-stats"))
    {
        const sieve::FormatStat s = sieve::import_format_stat(sieve::held_import_of(m), a.get("machine", ""));
        try
        {
            sieve::add_format_stat(sieve::format_stats_folder(a.get("stats-folder", "")), "model-" + m.format, s);
        }
        catch (const std::exception& e)
        {
            std::cerr << "warning: its figures were not kept: " << e.what() << "\n";
        }
    }
    return 0;
}

ModelSpace make_model_space(const Args& a)
{
    return ModelSpace(a.get_positive("vertices", 8), a.get_positive("faces", 12), a.get_positive("coords", 16),
                      a.get("key", "sieve"));
}

// A short readable summary of a model: its bounding box on the grid and its first faces.
std::string mesh_preview(const ModelSpace& sp, const ModelSpace::Parts& p)
{
    const auto verts = sp.mesh_of(p);
    const auto faces = sp.faces_of(p);
    uint32_t used = 0, degenerate = 0;
    std::vector<bool> seen(sp.vertices(), false);
    for (const auto& f : faces)
    {
        seen[f.a] = seen[f.b] = seen[f.c] = true;
        if (f.a == f.b || f.b == f.c || f.a == f.c) ++degenerate;
    }
    for (bool b : seen)
        if (b) ++used;
    std::string out = "  " + std::to_string(sp.vertices()) + " vertices (" + std::to_string(used) + " used), " +
                      std::to_string(sp.face_count()) + " faces (" + std::to_string(degenerate) + " degenerate)\n";
    for (uint32_t i = 0; i < std::min<uint32_t>(3, sp.vertices()); ++i)
        out += "  v" + std::to_string(i + 1) + " " + fixed(double(verts[i].x), 4) + " " + fixed(double(verts[i].y), 4) + " " +
               fixed(double(verts[i].z), 4) + "\n";
    if (sp.vertices() > 3) out += "  ...\n";
    return out;
}

int cmd_mesh(const Args& a)
{
    const ModelSpace sp = make_model_space(a);
    auto shape = [&] {
        std::cout << "line         models\n"
                  << "space        " << sp.id() << "\n"
                  << "unit         " << sp.vertices() << " vertices on a grid of " << sp.coords() << " points per axis, "
                  << sp.face_count() << " triangles\n";
    };
    // --read ADDRESS: the model at an address, as canonical .obj.
    if (a.has("read"))
    {
        const AddressMode m = address_mode_from_string(a.get("mode", "positional"));
        const ModelSpace::Parts p = sp.parts_at(sp.parse(a.get("read")), m);
        const std::string obj = sp.to_obj(p);
        vault::check_bytes(std::vector<uint8_t>(obj.begin(), obj.end()), "the model"); // the vault
        if (a.has("out"))
        {
            std::ofstream out(sieve::from_u8(a.get("out")), std::ios::binary);
            out << obj;
            if (!out) throw std::invalid_argument("cannot write " + a.get("out"));
            std::cerr << "wrote " << a.get("out") << " (" << obj.size() << " bytes)\n";
        }
        else std::cout << obj;
        std::cerr << mesh_preview(sp, p);
        return 0;
    }
    // --warp FILE: where a mesh lives on this line.
    if (a.has("warp"))
    {
        const ObjMesh mesh = read_obj(a.get("warp"));
        ModelSpace::Fitted fit = sp.fit(mesh.verts, mesh.faces);
        // --canonical: the one encoding canonical-mesh-v1 keeps (the same mesh, reordered).
        std::string canonical_note;
        if (a.has("canonical"))
        {
            if (const auto c = canonical_mesh(sp, fit.parts))
            {
                canonical_note = c->verts == fit.parts.verts && c->faces == fit.parts.faces ? "already canonical" : "vertices and faces reordered";
                fit.parts = *c;
            }
            else canonical_note = "none (two vertices on one grid point, a face naming a vertex twice, or a face twice): left as fitted";
        }
        {
            const std::string obj = sp.to_obj(fit.parts);
            vault::check_bytes(std::vector<uint8_t>(obj.begin(), obj.end()), "the model given"); // the vault
        }
        shape();
        std::cout << "fitted       " << mesh.verts.size() << " vertices in, " << mesh.faces.size() << " triangles in; scaled by "
                  << fixed(double(fit.scale), 4) << "\n";
        if (fit.vertices_dropped) std::cout << "             " << fit.vertices_dropped << " vertices dropped (past --vertices)\n";
        if (fit.faces_dropped) std::cout << "             " << fit.faces_dropped << " faces dropped (past --faces)\n";
        if (fit.faces_added) std::cout << "             " << fit.faces_added << " filler faces added\n";
        if (fit.indices_clamped) std::cout << "             " << fit.indices_clamped << " indices clamped into range\n";
        if (!canonical_note.empty()) std::cout << "canonical    " << canonical_note << "\n";
        for (const char* m : {"positional", "scrambled"})
        {
            const BigUint k = sp.index_of(fit.parts, address_mode_from_string(m));
            std::cout << "  " << std::setw(11) << std::left << m << show_address(sp.hex_of(k), a.has("short")) << "\n";
        }
        // The models line's filters ([models] in the settings), when any are ticked.
        const ModelSieve ms = build_model_sieve(sp, load_filter_config(a).models);
        if (!ms.empty())
        {
            const BigUint k = sp.index_of(fit.parts, AddressMode::Positional);
            const std::string fail = ms.first_failure(k);
            if (!fail.empty()) std::cout << "stack: fails at " << fail << "\n";
            else if (!ms.can_rank()) std::cout << "stack: passes (compact unavailable: " << ms.blocker() << ")\n";
            else
            {
                std::cout << "stack: passes, survivor number " << ms.index_of(k, AddressMode::Positional).to_decimal() << "\n";
                for (const auto m : {AddressMode::Positional, AddressMode::Scrambled})
                    std::cout << "  compact " << std::setw(11) << std::left << to_string(m) << show_address(ms.hex_of(ms.index_of(k, m)), a.has("short")) << "\n";
            }
        }
        std::cout << mesh_preview(sp, fit.parts);
        return 0;
    }
    // --browse N: models off the shelf.
    if (a.has("browse"))
    {
        const uint32_t n = a.get_positive("browse", 5);
        std::mt19937_64 rng(a.has("seed") ? a.get_u32("seed", 0) : std::random_device{}());
        const AddressMode m = address_mode_from_string(a.get("mode", "positional"));
        for (uint32_t i = 0; i < n; ++i)
        {
            const BigUint k = random_below(sp.size(), rng);
            const ModelSpace::Parts p = sp.parts_at(k, m);
            const std::string obj = sp.to_obj(p);
            if (vault::withheld_bytes(std::vector<uint8_t>(obj.begin(), obj.end()))) { std::cout << "(withheld)\n"; continue; }
            std::cout << show_address(sp.hex_of(k), a.has("short")) << "\n" << mesh_preview(sp, p);
        }
        return 0;
    }
    shape();
    std::cout << "models       ~10^" << std::floor(sp.size().log10_approx() * 100) / 100 << "\n"
              << "address      " << sp.size().bit_length() << " bits, " << sp.hex_width() << " hex digits\n";
    if (sp.size().log10_approx() < 60) std::cout << "exact        " << sp.size().to_decimal() << "\n";
    std::cout << "as text      " << sp.obj_length() << " characters of canonical .obj, so a page of that length on an\n"
              << "             ascii96 line holds the same model (see: sieve help alphabets)\n";
    {
        const LineLoop loop(sp.size());
        std::cout << "hallway      one loop is "
                  << (loop.tiles().log10_approx() < 30 ? loop.tiles().to_decimal()
                                                       : "~10^" + std::to_string(int(loop.tiles().log10_approx())))
                  << " tiles of " << sieve::books_per_tile() << " models\n";
    }
    return 0;
}

// ---------------------------------------------------------------- worlds

// A world (worldspace-v1, sieve/worldspace.hpp): a cover of the image line, a title in the text
// alphabet, and N models of the models line, each placed in a cell of the grid with one of 24
// turns, from the hallway's own option names, so the same options give the same addresses in both.
struct World
{
    Line cover;
    std::optional<Space> title;
    Args title_shape;
    std::unique_ptr<WorldSpace> space;
};

World make_world(const Args& a)
{
    const std::string key = a.get("key", "sieve");
    Args cv;
    cv.opts = {{"line", "image"}, {"key", key}, {"width", a.get("image-width", "10")}, {"height", a.get("image-height", "10")},
               {"palette", a.get("image-palette", "mono")}, {"model", "none"}};
    World w{make_line(cv), std::nullopt, {}, nullptr};
    if (const uint32_t length = a.get_u32("title-length", 32); length > 0) w.title = Space(alphabet_of(a.get("alphabet", "lower27")), length, key);
    w.title_shape.opts = {{"line", "text"}, {"alphabet", a.get("alphabet", "lower27")}, {"length", std::to_string(w.title ? w.title->unit_length() : 1)},
                          {"canon", a.get("canon", "v2")}, {"key", key}, {"model", "none"}};
    w.space = std::make_unique<WorldSpace>(w.cover.space, w.title, make_model_space(a), a.get_positive("world-models", 4), a.get_positive("world-grid", 8));
    return w;
}

// "MODEL:x.y.z.turn|..." (each model its positional index on the models line, in hex), as the
// vectors and `--read` write a world's slots.
std::string slots_text(const WorldSpace& ws, const WorldSpace::Parts& p)
{
    std::string out;
    for (const WorldSpace::Slot& s : p.slots)
        out += (out.empty() ? "" : "|") + ws.model_space().hex_of(s.model) + ":" + std::to_string(s.x) + "." + std::to_string(s.y) + "." +
               std::to_string(s.z) + "." + std::to_string(s.turn);
    return out;
}

int cmd_world(const Args& a)
{
    World w = make_world(a);
    const WorldSpace& ws = *w.space;
    std::cout << "line         worlds  (" << ws.id() << ")\n"
              << "cover        " << w.cover.describe_symbols() << "\n"
              << "title        " << (w.title ? std::to_string(w.title->unit_length()) + " characters of " + w.title->symbols_id() : std::string("none")) << "\n"
              << "models       " << ws.slots() << " x " << ws.model_space().id() << ", each in a cell of " << ws.grid() << "^3 with one of "
              << kTurns << " turns (" << ws.places() << " places)\n"
              << "worlds       ~2^" << ws.size().bit_length() - 1 << " (" << ws.size().bit_length() << " bits an address)\n";
    const FilterConfig cfg = load_filter_config(a);
    std::optional<FilterLine> title_line;
    if (w.title) title_line = FilterLine{"text", w.title->symbols_id(), w.title->base(), w.title->unit_length(), &alphabet_of(a.get("alphabet", "lower27")), 0, 0, 0};
    const WorldStacks stacks = build_world_stacks(w.cover, title_line, ws.model_space(), cfg.worlds);
    const WorldSieve sieve(ws, stacks.cover, stacks.title, stacks.models);
    // --read ADDRESS: the world at an address, as one .obj (--compact: a compact address under the
    // [worlds] filters).
    if (a.has("read"))
    {
        const AddressMode m = address_mode_from_string(a.get("mode", "positional"));
        WorldSpace::Parts p;
        if (a.has("compact"))
        {
            if (sieve.empty()) throw std::invalid_argument("--compact needs ticked filters (in [worlds] of the settings)");
            if (!sieve.can_rank()) throw std::invalid_argument("these filters cannot rank their survivors: " + sieve.blocker());
            p = sieve.parts_at(sieve.parse(a.get("read")), m);
        }
        else p = ws.parts_at(ws.parse(a.get("read")), m);
        const std::string obj = ws.to_obj(p);
        vault::check_bytes(std::vector<uint8_t>(obj.begin(), obj.end()), "the world"); // the vault
        std::cout << "slots        " << slots_text(ws, p) << "\n";
        if (w.title) std::cout << "title        \"" << utf8_encode(w.title->text_of(p.title)) << "\"\n";
        if (a.has("out"))
        {
            const std::string out_name = a.get("out"); // one string: begin() and end() of two copies would not be one range
            std::ofstream out(std::filesystem::path(std::u8string(out_name.begin(), out_name.end())), std::ios::binary);
            out << obj;
            if (!out) throw std::invalid_argument("cannot write " + a.get("out"));
            std::cout << "wrote        " << a.get("out") << " (" << obj.size() << " bytes, " << ws.slots() * ws.model_space().vertices() << " vertices, "
                      << ws.slots() * ws.model_space().face_count() << " triangles)\n";
        }
        else std::cout << obj;
        return 0;
    }
    // --compose "MODEL:x.y.z.turn|...": where a world of those models, so placed, lives (--title
    // TEXT, --cover PICTURE: its own; missing slots are model 0 in cell 0 unturned).
    if (a.has("compose"))
    {
        WorldSpace::Parts p;
        p.cover.assign(w.cover.space.unit_length(), 0);
        if (w.title) p.title.assign(w.title->unit_length(), 0);
        std::stringstream ss(a.get("compose"));
        std::string slot;
        while (std::getline(ss, slot, '|'))
        {
            const size_t colon = slot.find(':');
            if (colon == std::string::npos) throw std::invalid_argument("a slot is MODEL:x.y.z.turn (the model's address on the models line, in hex)");
            WorldSpace::Slot s;
            s.model = ws.model_space().parse(slot.substr(0, colon));
            std::stringstream ps(slot.substr(colon + 1));
            std::string v;
            std::vector<uint32_t> place;
            while (std::getline(ps, v, '.')) place.push_back(uint32_t(parse_whole(v, "a slot's place")));
            if (place.size() != 4) throw std::invalid_argument("a slot's place is x.y.z.turn");
            s.x = place[0];
            s.y = place[1];
            s.z = place[2];
            s.turn = place[3];
            p.slots.push_back(std::move(s));
        }
        if (p.slots.size() > ws.slots())
            throw std::invalid_argument("that is " + std::to_string(p.slots.size()) + " models, more than a world holds (" + std::to_string(ws.slots()) + ")");
        p.slots.resize(ws.slots());
        if (a.has("title"))
        {
            if (!w.title) throw std::invalid_argument("--title with --title-length 0: this line has no titles");
            Args in;
            in.positional = {a.get("title")};
            p.title = read_warp_input(make_line(w.title_shape), in).units.front();
        }
        if (a.has("cover"))
        {
            Args in;
            in.opts["file"] = a.get("cover");
            p.cover = read_warp_input(w.cover, in).units.front();
        }
        ws.check(p); // a cell or turn out of range
        for (const char* m : {"positional", "scrambled"})
            std::cout << "  " << std::setw(11) << std::left << m << show_address(ws.hex_of(ws.index_of(p, address_mode_from_string(m))), a.has("short")) << "\n";
        if (!sieve.empty())
        {
            const std::string fail = sieve.first_failure(p);
            if (!fail.empty()) std::cout << "stack: fails at " << fail << "\n";
            else if (!sieve.can_rank()) std::cout << "stack: passes (compact unavailable: " << sieve.blocker() << ")\n";
            else
            {
                std::cout << "stack: passes, survivor number " << sieve.rank(p).to_decimal() << "\n";
                for (const auto m : {AddressMode::Positional, AddressMode::Scrambled})
                    std::cout << "  compact " << std::setw(11) << std::left << to_string(m) << show_address(sieve.hex_of(sieve.index_of(p, m)), a.has("short")) << "\n";
            }
        }
        return 0;
    }
    if (!sieve.empty())
    {
        if (sieve.can_rank()) std::cout << "survivors    " << sieve.count().to_decimal() << " under the [worlds] filters\n";
        else std::cout << "survivors    not counted: " << sieve.blocker() << "\n";
    }
    return 0;
}

// ---------------------------------------------------------------- alphabets

int cmd_alphabets(const Args& a)
{
    auto hex = [](char32_t c) {
        std::string s;
        for (int i = 20; i >= 0; i -= 4)
        {
            const int d = int(c >> i) & 15;
            if (!s.empty() || d || i <= 12) s += "0123456789ABCDEF"[d];
        }
        return "U+" + s;
    };
    // One alphabet in detail: what a spec works out to, before a line is built with it.
    if (a.has("spec"))
    {
        const sieve::Alphabet& al = sieve::alphabet_of(a.get("spec"));
        std::cout << "alphabet  " << al.id() << "\n"
                  << "symbols   " << al.size() << "\n"
                  << "holds     " << al.description() << "\n";
        for (const sieve::CodeRange& r : al.ranges())
            std::cout << "range     " << hex(r.first) << " - " << hex(r.last) << "  (" << r.count() << ")\n";
        std::cout << "digit 0   " << hex(al.symbol(0)) << "\n";
        if (!al.text_is_encodable())
            std::cout << "note      holds surrogates: units over it can be addressed and drawn, but have no text form\n";
        return 0;
    }
    std::cout << "Built in, pinned with the specification:\n\n";
    for (const std::string& id : sieve::alphabet_ids())
    {
        const sieve::Alphabet& al = sieve::alphabet_by_id(id);
        std::string name = id;
        name.resize(std::max<size_t>(name.size() + 2, 12), ' ');
        std::cout << "  " << name << std::setw(8) << al.size() << "  " << al.description() << "\n";
    }
    std::cout << "\nUnicode blocks, to use on their own or stacked with '+':\n\n";
    for (const sieve::Block& b : sieve::blocks())
    {
        std::string id(b.id);
        id.resize(std::max<size_t>(id.size() + 2, 34), ' ');
        std::cout << "  " << id << std::setw(8) << b.range.count() << "  " << hex(b.range.first) << " - " << hex(b.range.last)
                  << "\n    " << b.name << ". " << b.description << "\n";
    }
    std::cout << "\nStack them with '+', in any order: --alphabet greek+cyrillic. A raw range works too\n"
                 "(--alphabet u+0370-u+03ff), and stacked code points are unioned, so blocks that\n"
                 "overlap never give a symbol twice. To see what a stack works out to:\n"
                 "  sieve alphabets --spec greek+cyrillic\n";
    return 0;
}

// ---------------------------------------------------------------- models

// sieve speak TEXT: Sieve's own voice (tools/cli/voice.hpp) says it, into a WAV file.
int cmd_speak(const Args& a)
{
    if (a.positional.empty()) throw std::runtime_error("speak needs the words to say (see: sieve help speak)");
    std::string text;
    for (const std::string& p : a.positional) text += (text.empty() ? "" : " ") + p;
    const auto voice = cli::Voice::find(sieve::from_u8(a.get("voice")));
    if (a.has("phones"))
    {
        for (const std::string& p : voice->phones(text)) std::cout << p << " ";
        std::cout << "\n";
    }
    const std::vector<int16_t> pcm = revoice(voice->speak(text), int(a.get_u32("speed", 100)), int(a.get_u32("pitch", 100)));
    const std::string out = a.get("out", "spoken.wav");
    const std::vector<uint8_t> wav = cli::wav_of(pcm, cli::Voice::kRate);
    std::ofstream f(sieve::from_u8(out), std::ios::binary);
    f.write(reinterpret_cast<const char*>(wav.data()), std::streamsize(wav.size()));
    if (!f) throw std::runtime_error("cannot write " + out);
    std::cout << "said in " << pcm.size() << " samples (" << std::fixed << std::setprecision(2) << double(pcm.size()) / cli::Voice::kRate
              << " s) from " << voice->diphones() << " diphones' " << voice->takes() << " takes: " << out << "\n";
    return 0;
}

int cmd_models(const Args& a)
{
    if (a.has("all")) // every model there is to use, as CHAT's list has them (cli/model_catalogue.hpp)
    {
        std::vector<fs::path> known;
        if (!a.get("all").empty()) known.push_back(from_u8(a.get("all"))); // (the first is read as --all's own)
        for (const std::string& p : a.positional) known.push_back(from_u8(p));
        for (const CatalogueModel& m : model_catalogue(known, training_run_dirs()))
        {
            std::string kind = kind_name(m.kind);
            kind.resize(9, ' ');
            std::cout << kind << m.name << "\n         " << (m.usable() ? m.what : "NOT USABLE: " + m.trouble) << "\n         " << u8(m.path) << "\n";
        }
        return 0;
    }
    const ModelRegistry reg = load_model_registry();
    if (reg.entries.empty())
    {
        std::cout << "no model registry found (data/models/models.tsv). Guided addressing is unavailable.\n";
        return 0;
    }
    std::cout << "registry  " << (reg.folder / "models.tsv").string() << "\n\n";
    for (const auto& e : reg.entries)
    {
        std::string status;
        if (!fs::exists(e.path)) status = "MISSING FILE";
        else
        {
            try
            {
                const CharModel m = CharModel::load_file(e.path.string());
                if (m.sha256() != e.sha256) status = "HASH MISMATCH";
                else
                    status = "order " + std::to_string(m.order()) + ", " + std::to_string(m.context_count()) + " contexts, trained on " +
                             std::to_string(m.trained_symbols()) + " symbols, hash ok";
            }
            catch (const std::exception& ex) { status = std::string("UNREADABLE: ") + ex.what(); }
        }
        std::string id = e.id;
        id.resize(std::max<size_t>(id.size() + 2, 22), ' ');
        std::cout << (e.is_default ? "* " : "  ") << id << e.symbols << "  " << status << "\n    " << e.description << "\n";
    }
    std::cout << "\n* = default for its alphabet. Use one with --model ID. Build one with: sieve train\n";
    return 0;
}

// ---------------------------------------------------------------- train

// The corpus manifest: --corpus, else the repository's copy (from the project folder), else the
// copy the build places next to the executable.
std::string default_corpus(const Args& a)
{
    if (a.has("corpus")) return a.get("corpus");
    const fs::path here = "data/models/corpus/gutenberg-nltk.tsv";
    if (fs::exists(here)) return here.string();
    return (install_dir() / "models" / "corpus" / "gutenberg-nltk.tsv").string();
}

int cmd_train(const Args& a)
{
    if (!a.has("out")) throw std::invalid_argument("missing --out FILE (the model to write)");
    const Corpus corpus = load_corpus(default_corpus(a));
    const fs::path dir = sieve::from_u8(a.get("texts", "corpus/gutenberg"));
    const Alphabet& alpha = alphabet_of(a.get("alphabet", "lower27"));
    ModelParams p;
    p.symbols_id = alpha.id();
    p.base = alpha.size();
    p.order = a.get_u32("order", 5);
    p.min_count = a.get_positive("min-count", 8);
    p.padding = alpha.digit_of(U' ');

    const auto t0 = std::chrono::steady_clock::now();
    const auto stream = training_stream(corpus, dir, alpha, p.corpus);
    const auto t1 = std::chrono::steady_clock::now();
    const CharModel m = CharModel::train(stream, p);
    const auto t2 = std::chrono::steady_clock::now();
    const std::string text = m.serialise();
    std::ofstream out(sieve::from_u8(a.get("out")), std::ios::binary);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) throw std::runtime_error("cannot write " + a.get("out"));

    const auto secs = [](auto d) { return fixed(std::chrono::duration<double>(d).count(), 2) + " s"; };
    std::cout << "corpus    " << corpus.manifest.string() << " (" << p.corpus << ")\n"
              << "stream    " << stream.size() << " symbols of " << alpha.id() << " (canonicalised in " << secs(t1 - t0) << ")\n"
              << "model     order " << p.order << ", min count " << p.min_count << ": " << m.context_count()
              << " contexts (counted in " << secs(t2 - t1) << ")\n"
              << "wrote     " << a.get("out") << " (" << text.size() << " bytes)\n"
              << "sha256    " << m.sha256() << "\n"
              << "\nRegistry line for data/models/models.tsv (edit id and description; tab-separated):\n"
              << "my-model\t" << sieve::u8(sieve::from_u8(a.get("out")).filename()) << "\t" << alpha.id() << "\tno\t" << m.sha256()
              << "\tDescription of this model\n";
    return 0;
}

// ---------------------------------------------------------------- measure

int cmd_measure(const Args& a)
{
    const Alphabet& alpha = alphabet_of(a.get("alphabet", "lower27"));
    const LoadedModel lm = resolve_model(a.get("model"), alpha.id());
    if (!lm.model) throw std::invalid_argument("no model for alphabet " + alpha.id() + " (see: sieve models)");
    const uint32_t length = a.get_positive("length", 1000);
    const GuidedLine g(lm.model, length);

    std::vector<std::pair<std::string, std::string>> inputs; // (name, utf-8 text)
    for (const auto& f : a.positional)
    {
        std::ifstream in(f, std::ios::binary);
        if (!in) throw std::runtime_error("cannot read " + f);
        std::ostringstream ss;
        ss << in.rdbuf();
        inputs.emplace_back(f, ss.str());
    }
    if (inputs.empty())
    {
        // The corpus's held-out files: text the model has never seen.
        const Corpus corpus = load_corpus(default_corpus(a));
        const fs::path dir = sieve::from_u8(a.get("texts", "corpus/gutenberg"));
        const std::string role = a.get("role", "test");
        for (const auto& f : corpus.files)
            if (role == "all" || f.role == role) inputs.emplace_back(f.file, read_corpus_file(dir, f));
    }

    const double raw = std::log2(double(alpha.size()));
    std::cout << "model     " << lm.id << " (" << lm.model->sha256().substr(0, 16) << "..., order " << lm.model->order() << ")\n"
              << "raw       " << fixed(raw, 3) << " bits/symbol (every unit equally likely)\n"
              << "stream    bits/symbol coding each text as one long history\n"
              << "guided    bits/symbol of the guided addresses of its " << length << "-symbol units\n\n";
    std::printf("%-28s %10s %8s %8s %9s\n", "text", "symbols", "stream", "guided", "vs raw");
    uint64_t all_symbols = 0, all_bits = 0;
    double all_stream = 0;
    for (const auto& [name, text] : inputs)
    {
        const auto s = canonical_stream(text, alpha);
        if (s.empty()) continue;
        const double stream_bits = lm.model->stream_bits(s);
        uint64_t bits = 0;
        for (size_t i = 0; i < s.size(); i += length)
        {
            std::vector<uint32_t> unit(s.begin() + std::ptrdiff_t(i), s.begin() + std::ptrdiff_t(std::min(s.size(), i + length)));
            unit.resize(length, *alpha.digit_of(U' '));
            bits += g.code(unit).bits;
        }
        const double per = double(bits) / double(s.size());
        std::printf("%-28s %10zu %8.3f %8.3f %8.2fx\n", name.c_str(), s.size(), stream_bits / double(s.size()), per, raw / per);
        all_symbols += s.size();
        all_bits += bits;
        all_stream += stream_bits;
    }
    if (inputs.size() > 1 && all_symbols)
        std::printf("%-28s %10llu %8.3f %8.3f %8.2fx\n", "all", static_cast<unsigned long long>(all_symbols), all_stream / double(all_symbols),
                    double(all_bits) / double(all_symbols), raw / (double(all_bits) / double(all_symbols)));
    return 0;
}

// ---------------------------------------------------------------- filters

int cmd_check_book(const Args& a);
int cmd_filters_books(const Args& a);

// --params "a=1,b=2" into values.
FilterValues parse_params(const std::string& s)
{
    FilterValues v;
    size_t at = 0;
    while (at < s.size())
    {
        const size_t comma = s.find(',', at);
        const std::string item = s.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
        const size_t eq = item.find('=');
        if (eq == std::string::npos || eq == 0) throw std::invalid_argument("--params expects NAME=VALUE, commas between: '" + item + "'");
        v[item.substr(0, eq)] = item.substr(eq + 1);
        if (comma == std::string::npos) break;
        at = comma + 1;
    }
    return v;
}

// What a plugin's rule is to every other custom filter for the same line, at their default
// settings: the same (a duplicate), stricter (it implies the other), looser (implied by it), or
// neither. Exact, over every length (sieve/dfa.hpp: subset).
void print_relations(const std::string& self_name, const Dfa& d, const FilterLine& fl)
{
    bool any = false;
    for (const FilterSpec& other : plugin_registry())
    {
        if (other.name() == self_name || !other.applies(fl)) continue;
        std::unique_ptr<Filter> f;
        try
        {
            static const AppResources resources;
            f = other.make(fl, {}, resources);
        }
        catch (const std::exception&)
        {
            continue;
        }
        const Dfa* o = plugin_dfa(*f);
        if (!o) continue;
        const bool in = subset(d, *o), out = subset(*o, d);
        const char* what = in && out ? "the same rule as" : in ? "stricter than (implies)" : out ? "looser than (implied by)" : nullptr;
        if (!what) continue;
        std::cout << "relation   " << what << " " << other.name() << (in && out ? "  -- a duplicate" : "") << "\n";
        any = true;
    }
    if (!any) std::cout << "relation   none: no other custom filter for this line is the same, stricter or looser\n";
}

// One plugin file: its header, its automaton and, at the line's length, what it keeps. The same
// report as the oracle's `sieve_ref.py plugin`, line for line, so CI can compare them.
int cmd_filters_plugin(const Args& a)
{
    // (a filter kept as .sieve is read from its decoded copy, beside its lists: IDEAS 19.185)
    const std::filesystem::path file_path = sfilter_file(sieve::from_u8(a.get("plugin")));
    const std::vector<uint8_t> bytes = read_file_bytes(file_path);
    const std::string text(bytes.begin(), bytes.end());
    const std::string sha = Sha256::hex(Sha256::hash(text));
    const std::u8string folder = file_path.parent_path().u8string();
    const auto def = parse_plugin(text, sha, std::string(folder.begin(), folder.end()));
    const PluginHeader& h = plugin_header(*def);
    // The line: as given, or the one the plugin's symbols name.
    Args b = a;
    if (!a.has("line"))
    {
        if (h.symbols == "notes104" || h.symbols == "notes*") b.opts["line"] = "audio"; // notes*: every note line (v2)
        else if (h.symbols == "notes3*")
        {
            b.opts["line"] = "audio";
            if (!a.has("note-set")) b.opts["note-set"] = "notes3";
        }
        else if (h.symbols.rfind("palette:", 0) == 0)
        {
            b.opts["line"] = "image";
            b.opts["palette"] = h.symbols.substr(8);
        }
        else if (h.symbols != "any" && !a.has("alphabet")) b.opts["alphabet"] = h.symbols;
    }
    const LineKind kind = line_from_string(b.get("line", "text"));
    if (kind == LineKind::Audio && a.has("length")) b.opts["notes"] = a.get("length"); // a melody's length is its notes
    if (!b.has("length") && kind == LineKind::Text) b.opts["length"] = "32";
    const Line line = make_line(b);
    const FilterLine fl = filter_line(line);
    const FilterValues values = a.has("params") ? parse_params(a.get("params")) : FilterValues{};
    for (const auto& [k, v] : values)
        if (std::none_of(h.params.begin(), h.params.end(), [&](const FilterParam& p) { return p.key == k; }))
            throw std::invalid_argument(h.name() + " has no parameter '" + k + "'");
    size_t declared = 0;
    static const AppResources resources;
    std::string data;
    // A note line of several voices: the plugin judges each voice, as in a stack (FilterStack), so
    // it is compiled for one voice's line and counted through the voices.
    uint32_t voices = 1;
    FilterLine one = fl;
    if (line_voices(fl) > 1 || (fl.kind == "audio" && is_note_symbols(fl.symbols_id)))
    {
        voices = line_voices(fl);
        one.length = fl.length / voices;
    }
    const Dfa d = compile_plugin(*def, one, values, resources, &declared, &data);
    std::string params;
    for (const auto& p : h.params)
    {
        const auto it = values.find(p.key);
        params += (params.empty() ? "" : " ") + p.key + "=" + (it == values.end() ? p.default_value : it->second);
    }
    std::cout << "plugin     " << h.name() << "\n"
              << "sha256     " << sha << "\n"
              << "origin     " << h.origin << "\n"
              << "author     " << h.author << "\n"
              << "symbols    " << h.symbols << "\n"
              << "params     " << (params.empty() ? "(none)" : params) << "\n";
    std::string reqs;
    for (const auto& r : h.prerequisites)
    {
        reqs += (reqs.empty() ? "" : "; ") + r.name;
        for (const auto& [k, v] : r.values) reqs += " " + k + "=" + v;
    }
    std::cout << "requires   " << (reqs.empty() ? "(none)" : reqs) << "\n"
              << "form       " << h.form << (data.empty() ? std::string() : "  " + data) << "\n"
              << "states     " << (h.form == "tokens" ? std::to_string(declared) + " words, " : std::to_string(declared) + " declared, ") << d.states()
              << " minimal\n";
    // `within N` (the token form): the automaton judges the first N, and only separators follow.
    const uint32_t within = plugin_within(*def, one, values);
    const std::unique_ptr<Filter> within_filter = within ? make_plugin_filter(def, one, values, resources) : nullptr;
    if (within) std::cout << "within     " << within << "\n";
    std::cout << "length     " << fl.length << "\n";
    if (a.has("relations")) print_relations(h.name(), d, fl);
    // --judge FILE: each line of a text file judged as one unit of its own length (the oracle's
    // `plugin --judge` prints the same, so CI compares verdicts on real and shuffled sentences).
    auto judge_lines = [&]() {
        if (!a.has("judge")) return;
        if (!fl.alphabet) throw std::invalid_argument("--judge reads text: the plugin is not for a text line");
        const std::string jf = a.get("judge");
        std::ifstream in(std::filesystem::path(std::u8string(jf.begin(), jf.end())), std::ios::binary);
        if (!in) throw std::invalid_argument("cannot read " + jf);
        std::string l;
        while (std::getline(in, l))
        {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            if (l.empty() || l[0] == '#') continue; // a comment
            // --escaped: a whole document of several lines on one (\n a line feed, \\ a backslash),
            // for the formats' grammars (tools/check_formats.py)
            if (a.has("escaped")) l = sieve::unescape_line(l);
            std::vector<uint32_t> u;
            bool spelled = true;
            for (char32_t cp : utf8_decode(l))
            {
                const auto dg = fl.alphabet->digit_of(cp);
                if (!dg) { spelled = false; break; }
                u.push_back(*dg);
            }
            const bool ok = spelled && (within_filter ? within_filter->passes(u) : d.accepts(u));
            std::cout << "judge      " << (!spelled ? "unspellable" : ok ? "pass" : "FAIL") << "  "
                      << (a.has("escaped") ? std::to_string(u.size()) + " symbols" : l) << "\n";
        }
    };
    if (DfaRanker::table_bytes(d.states(), d.base, within ? std::min(within, one.length) : one.length) > filter_memory())
    {
        std::cout << "survivors  (judge only: " << over_table_limit("the table") << ")\n";
        judge_lines();
        return 0;
    }
    const DfaRanker one_voice(d, within ? std::min(within, one.length) : one.length);
    const std::unique_ptr<Ranker> all_voices = voices > 1 ? voices_ranker(one_voice, voices) : nullptr;
    const Ranker& r = within_filter ? *within_filter->ranker() : all_voices ? *all_voices : static_cast<const Ranker&>(one_voice);
    BigUint excluded = BigUint::pow(fl.base, fl.length);
    excluded -= r.count();
    std::cout << "survivors  " << r.count().to_decimal() << "\n"
              << "excluded   " << excluded.to_decimal() << "\n";
    if (!r.count().is_zero())
    {
        BigUint third = r.count();
        third.divmod_small(3);
        BigUint last = r.count();
        last -= BigUint(1);
        std::vector<BigUint> ks{BigUint(0)};
        if (!(third == BigUint(0)) && !(third == last)) ks.push_back(third);
        if (!(last == BigUint(0))) ks.push_back(last);
        for (const BigUint& k : ks)
        {
            std::string digits;
            for (uint32_t c : r.unrank(k)) digits += (digits.empty() ? "" : ",") + std::to_string(c);
            std::cout << "rank       " << k.to_decimal() << "  " << (digits.empty() ? "-" : digits) << "\n";
        }
    }
    judge_lines();
    return 0;
}


// The binary line's filters (binary-kind-v1), its sieve, and what each kind is of the line: the
// calculator for where the binary line's files stand, exact at any length.
// The other lines, as not-an-item-v1 sees them from the command line: the pages line of --alphabet
// and --page-length (default lower27, 32), and the other lines at their default shapes.
struct OtherLines
{
    static Line line(const Args& a, const char* kind)
    {
        Args b;
        b.opts["line"] = kind;
        b.opts["model"] = "none";
        if (std::string(kind) == "text")
        {
            b.opts["alphabet"] = a.get("alphabet", "lower27");
            b.opts["length"] = a.get("page-length", "32");
        }
        return make_line(b);
    }
    Line pages, image, video, audio;
    ModelSpace models{8, 12, 16};
    BinaryItems items;
    explicit OtherLines(const Args& a)
        : pages(line(a, "text")), image(line(a, "image")), video(line(a, "video")), audio(line(a, "audio"))
    {
        items = binary_items(&pages, &image, &video, &audio, &models);
    }
};

// The models line's filters: what it offers, what is ticked ([models] in the settings), and the
// stack's survivors, exact (sieve/modelsieve.hpp).
// The fractal dimension's filters ([fractals]): each listed, and with --sample N, how many of N rulesets
// spread evenly over the whole space (address k x count / N) each passes, and the ticked stack.
int cmd_filters_fractals(const Args& a)
{
    const uint32_t longest = a.has("longest") ? a.get_u32("longest", sieve::kFractalSpaceLongestDefault) : sieve::kFractalSpaceLongestDefault;
    const FilterConfig cfg = load_filter_config(a);
    const LineFilters& lf = cfg.fractals;
    const FilterLine fl = fractal_filter_line(longest);
    std::cout << "line         fractals  (" << sieve::kFractalSpaceVersion << ", 44 to " << longest << " characters)\n"
              << "settings     " << filters_path(a) << "\n"
              << "mode         " << to_string(lf.mode) << "\n\n";
    const auto list = filters_for(fl);
    for (const FilterSpec* f : list)
    {
        std::cout << (lf.is_enabled(f->name()) ? "[x] " : "[ ] ") << f->name() << (f->category.empty() ? "" : "   (" + f->category + (f->judge_only ? ", judge-only" : "") + ")") << "\n";
        print_indented(f->description, "      ");
    }
    const FilterStack st = build_stack(fl, lf);
    if (!st.empty()) std::cout << "\nstack        " << st.id().substr(0, 16) << "...  " << st.provenance() << "\n";
    if (!a.has("sample")) return 0;
    const uint32_t n = a.get_positive("sample", 1000);
    const sieve::FractalSpace space(longest);
    std::vector<FilterStack> one;
    for (const FilterSpec* f : list) one.emplace_back(fl, std::vector<FilterStack::Entry>{{f, lf.values_of(f->name())}}, AppResources());
    std::vector<uint64_t> passed(list.size(), 0);
    uint64_t stack_passed = 0, all_passed = 0;
    for (uint32_t k = 0; k < n; ++k)
    {
        sieve::BigUint i = space.count();
        i.mul_small(k);
        i.divmod_small(n);
        const std::string t = space.at(i);
        const std::vector<uint32_t> u(t.begin(), t.end());
        bool all = true;
        // (a degree window judges a ruleset by its place: here its address in the whole space)
        for (size_t j = 0; j < list.size(); ++j)
            if (one[j].first_failure_at(u, i, space.count()) < 0) ++passed[j];
            else all = false;
        all_passed += all;
        if (!st.empty() && st.first_failure_at(u, i, space.count()) < 0) ++stack_passed;
    }
    auto pct = [n](uint64_t c) {
        std::ostringstream o;
        o << c << " of " << n << " (" << std::fixed << std::setprecision(2) << 100.0 * double(c) / double(n) << "%)";
        return o.str();
    };
    std::cout << "\nsample       " << n << " rulesets spread evenly over the space's " << space.count().to_decimal() << " (address k x count / " << n << ")\n";
    for (size_t j = 0; j < list.size(); ++j) std::cout << "  " << list[j]->name() << " passes " << pct(passed[j]) << "\n";
    std::cout << "  all of them pass " << pct(all_passed) << "\n";
    if (!st.empty()) std::cout << "  the ticked stack passes " << pct(stack_passed) << "\n";
    return 0;
}

int cmd_filters_models(const Args& a)
{
    const ModelSpace space = make_model_space(a);
    const FilterConfig cfg = load_filter_config(a);
    const LineFilters& lf = cfg.models;
    const FilterLine fl = models_filter_line(space.vertices(), space.face_count(), space.coords());
    std::cout << "line         models  (" << space.id() << ")\n"
              << "settings     " << filters_path(a) << "\n"
              << "mode         " << to_string(lf.mode) << "\n\n";
    for (const FilterSpec* f : filters_for(fl))
    {
        std::cout << (lf.is_enabled(f->name()) ? "[x] " : "[ ] ") << f->name() << (f->category.empty() ? "" : "   (" + f->category + (f->judge_only ? ", judge-only" : "") + ")") << "\n";
        print_indented(f->description, "      ");
    }
    const ModelSieve ms = build_model_sieve(space, lf);
    if (ms.empty()) return 0;
    if (!ms.can_rank())
    {
        std::cout << "\nstack        " << ms.id().substr(0, 16) << "...  " << ms.provenance() << "\n"
                  << "compact      unavailable: " << ms.blocker() << "\n";
        return 0;
    }
    const BigUint& all = space.size();
    auto share = [&](const BigUint& part) {
        if (part.is_zero()) return std::string("none");
        std::ostringstream o;
        const double x = part.log10_approx() - all.log10_approx();
        if (x > -0.005) return std::string("about all");
        o << "10^" << std::fixed << std::setprecision(2) << x;
        return o.str();
    };
    BigUint excluded = all;
    excluded -= ms.count();
    std::cout << "\nstack        " << ms.id().substr(0, 16) << "...  " << ms.provenance() << "\n"
              << "survivors    " << ms.count().to_decimal() << " (exact; compact mode available)\n"
              << "excluded     " << excluded.to_decimal() << " (exact)\n"
              << "share        the stack keeps " << share(ms.count()) << " of the line and sets aside " << share(excluded) << "\n";
    return 0;
}

int cmd_filters_binary(const Args& a)
{
    const uint64_t n = a.has("length") ? parse_whole(a.get("length"), "--length", UINT64_MAX) : 32;
    const BinarySpace space(std::max<uint64_t>(1, n), a.get("key", "sieve"));
    const FilterConfig cfg = load_filter_config(a);
    const LineFilters& lf = cfg.binary;
    const OtherLines others(a);
    const FilterLine fl = binary_filter_line(space.max_bytes());
    std::cout << "line         binary  (" << space.id() << ")\n"
              << "settings     " << filters_path(a) << "\n"
              << "mode         " << to_string(lf.mode) << "\n\n";
    for (const FilterSpec* f : filters_for(fl))
    {
        std::cout << (lf.is_enabled(f->name()) ? "[x] " : "[ ] ") << f->name() << (f->category.empty() ? "" : "   (" + f->category + (f->judge_only ? ", judge-only" : "") + ")") << "\n";
        print_indented(f->description, "      ");
        const auto vit = lf.values.find(f->name());
        for (const auto& p : f->params)
            std::cout << "      " << p.key << " = " << param_value(*f, vit == lf.values.end() ? FilterValues{} : vit->second, p.key) << "   "
                      << p.description << "\n";
    }
    const BigUint& all = space.size();
    auto share = [&](const BigUint& part) {
        if (part.is_zero()) return std::string("none");
        std::ostringstream o;
        const double x = part.log10_approx() - all.log10_approx();
        if (x > -0.005) return std::string("about all");
        o << "10^" << std::fixed << std::setprecision(2) << x;
        return o.str();
    };
    const BinarySieve bs = build_binary_sieve(space, lf, &others.items);
    if (!bs.empty() && !bs.can_rank())
        std::cout << "\nstack        " << bs.id().substr(0, 16) << "...  " << bs.provenance() << "\n"
                  << "compact      unavailable: " << bs.blocker() << "\n";
    else if (!bs.empty())
    {
        BigUint excluded = all;
        excluded -= bs.count();
        std::cout << "\nstack        " << bs.id().substr(0, 16) << "...  " << bs.provenance() << "\n"
                  << "survivors    " << bs.count().to_decimal() << " (exact; compact mode available)\n"
                  << "excluded     " << excluded.to_decimal() << " (exact)\n"
                  << "share        the stack keeps " << share(bs.count()) << " of the line and sets aside " << share(excluded) << "\n";
    }
    // Every kind's share of the line (display: its power of ten; --exact for the counts).
    std::cout << "\nkinds        every file of 0.." << space.max_bytes() << " bytes by " << kFileKindsVersion << ", of "
              << all.to_decimal().size() << "-digit total\n";
    const auto& kinds = file_kinds();
    for (size_t i = 0; i < kinds.size(); ++i)
    {
        KindSet one(kinds.size(), 0);
        one[i] = 1;
        const KindCounter k(space.max_bytes(), one);
        std::cout << "  " << std::left << std::setw(10) << kinds[i] << std::right << std::setw(12) << share(k.count());
        if (a.has("exact")) std::cout << "  " << k.count().to_decimal();
        std::cout << "\n";
    }
    return 0;
}

// A file on the binary line: its kind, each binary filter's verdict, and its survivor number and
// compact addresses where the stack keeps it.
int cmd_check_binary(const Args& a)
{
    if (!a.has("file")) throw std::invalid_argument("check --line binary needs --file PATH");
    const std::string file = a.get("file");
    const auto bytes = read_file_bytes(std::filesystem::path(std::u8string(file.begin(), file.end())));
    vault::check_bytes(bytes, file); // the vault: a withheld file is never placed
    const uint64_t n = a.has("length") ? parse_whole(a.get("length"), "--length", UINT64_MAX) : std::max<uint64_t>(32, bytes.size());
    if (bytes.size() > n) throw std::invalid_argument("the file is " + std::to_string(bytes.size()) + " bytes, longer than the line's " + std::to_string(n));
    const BinarySpace space(std::max<uint64_t>(1, n), a.get("key", "sieve"));
    const FilterConfig cfg = load_filter_config(a);
    const FilterLine fl = binary_filter_line(space.max_bytes());
    const OtherLines others(a);
    const BinarySieve bs = build_binary_sieve(space, cfg.binary, &others.items);
    std::cout << "line         binary  (" << space.id() << ")\n"
              << "file         " << file << ", " << bytes.size() << " bytes\n"
              << "kind         " << file_kind(bytes, bytes.size()) << " (" << kFileKindsVersion << ")\n"
              << "stack        " << (bs.empty() ? std::string("(none ticked)") : bs.id().substr(0, 16) + "...  " + bs.provenance()) << "\n";
    for (const FilterSpec* f : filters_for(fl))
    {
        LineFilters one = cfg.binary;
        one.enabled = {f->name()};
        const BinarySieve single = build_binary_sieve(space, one, &others.items);
        std::cout << "  " << (cfg.binary.is_enabled(f->name()) ? "[x] " : "[ ] ") << f->name()
                  << std::string(std::max<size_t>(1, 24 - f->name().size()), ' ') << (single.first_failure_of(bytes).empty() ? "pass" : "FAIL") << "\n";
    }
    if (!bs.empty())
    {
        const std::string fail = bs.first_failure_of(bytes);
        std::cout << "  stack: " << (fail.empty() ? "passes" : "fails at " + fail);
        if (fail.empty() && bs.can_rank())
            std::cout << ", survivor number " << bs.index_of(bytes, AddressMode::Positional).to_decimal() << " of " << bs.count().to_decimal()
                      << "\n  compact      positional " << bs.hex_of(bs.index_of(bytes, AddressMode::Positional)) << "\n"
                      << "               scrambled  " << bs.hex_of(bs.index_of(bytes, AddressMode::Scrambled));
        std::cout << "\n";
    }
    return 0;
}

int cmd_filters(const Args& a)
{
    if (a.has("plugin")) return cmd_filters_plugin(a);
    if (a.has("pack"))
    {
        // A filter and the lists it reads, kept as one .sieve (IDEAS 19.185): packed, read back and
        // checked before it is written, and loaded from the filters folder as a loose .sfilter is.
        if (!a.has("out")) throw std::invalid_argument("--pack FOLDER needs --out FILE.sieve");
        const std::filesystem::path folder = sieve::from_u8(a.get("pack")), out = sieve::from_u8(a.get("out"));
        if (!std::filesystem::is_directory(folder)) throw std::invalid_argument("--pack: not a folder: " + a.get("pack"));
        pack_filter_sieve(folder, out);
        const auto held = sfilters_in_sieve(out);
        std::cout << "packed    " << a.get("out") << " (" << std::filesystem::file_size(out) << " bytes): " << held.size()
                  << (held.size() == 1 ? " filter" : " filters");
        for (const auto& [name, text] : held) std::cout << ", " << name;
        std::cout << "\n";
        if (held.empty()) std::cerr << "warning: it holds no .sfilter, so the filters folder will refuse it\n";
        return 0;
    }
    if (a.has("plugins"))
    {
        const auto& list = load_plugins();
        if (list.empty()) std::cout << "No plugin files found (a filters folder beside the programs, or data/filters).\n";
        for (const PluginFile& p : list)
            std::cout << (p.error.empty() ? "loaded   " : "REFUSED  ") << (p.name.empty() ? std::string("?") : p.name) << "  "
                      << (p.sha256.empty() ? std::string("-") : p.sha256.substr(0, 16)) << "  " << (p.packed.empty() ? p.path : p.packed + " (packed)")
                      << (p.error.empty() ? std::string() : "\n         " + p.error) << "\n";
        return 0;
    }
    if (a.get("line", "text") == "books") return cmd_filters_books(a);
    if (a.get("line", "text") == "binary") return cmd_filters_binary(a);
    if (a.get("line", "text") == "models") return cmd_filters_models(a);
    if (a.get("line", "text") == "ai") return cmd_filters_ai(a);
    if (a.get("line", "text") == "fractals") return cmd_filters_fractals(a);
    const Line line = make_line(a.has("length") || line_from_string(a.get("line", "text")) != LineKind::Text ? a : [&] {
        Args b = a;
        b.opts["length"] = "32";
        return b;
    }());
    const FilterConfig cfg = load_filter_config(a);
    const LineFilters& lf = cfg.of(line.kind);
    const FilterLine fl = filter_line(line);
    std::cout << "line         " << to_string(line.kind) << "  (" << line.space.id() << ")\n"
              << "settings     " << filters_path(a) << "\n"
              << "mode         " << to_string(lf.mode) << "\n\n";
    const auto list = filters_for(fl);
    if (list.empty()) std::cout << "No filters for this line yet.\n";
    for (const FilterSpec* f : list)
    {
        std::cout << (lf.is_enabled(f->name()) ? "[x] " : "[ ] ") << f->name() << (f->category.empty() ? "" : "   (" + f->category + (f->judge_only ? ", judge-only" : "") + ")")
                  << (f->plugin_sha256.empty() ? "" : "   (custom)") << (!f->retired ? "" : f->replaced_by.empty() ? "   (retired: judges only)" : "   (retired: replaced by " + f->replaced_by + ")") << "\n";
        print_indented(f->description, "      ");
        if (!f->plugin_sha256.empty())
        {
            std::cout << "      by " << f->author << " (" << f->origin << "), file " << f->plugin_sha256.substr(0, 12) << "\n";
            for (const auto& r : f->prerequisites)
            {
                std::cout << "      requires " << r.name;
                for (const auto& [k, v] : r.values) std::cout << " " << k << "=" << v;
                std::cout << " (ticked with it)\n";
            }
        }
        const auto vit = lf.values.find(f->name());
        for (const auto& p : f->params)
        {
            const std::string v = param_value(*f, vit == lf.values.end() ? FilterValues{} : vit->second, p.key);
            std::cout << "      " << p.key << " = " << (v.empty() ? "(default)" : v) << "   " << p.description << "\n";
        }
        if (!f->implies.empty())
        {
            std::cout << "      implies:";
            for (const auto& i : f->implies) std::cout << " " << i;
            std::cout << "\n";
        }
    }
    for (const std::string& n : prerequisite_notes(lf)) std::cout << "\nnote         " << n;
    const FilterStack st = build_stack(line, lf);
    if (!st.empty())
    {
        std::cout << "\nstack        " << st.id().substr(0, 16) << "...  " << st.provenance() << "\n";
        if (st.ranker())
        {
            std::cout << "survivors    " << st.ranker()->count().to_decimal() << " (exact; compact mode available)\n";
            // What the stack sets aside: the rest of the line (the hallway's excluded mode shows them).
            BigUint excluded = line.space.size();
            excluded -= st.ranker()->count();
            std::cout << "excluded     " << excluded.to_decimal() << " (exact)\n";
            // As powers of ten of the line (display only): what the numbers above come to.
            auto share = [&](const BigUint& part) {
                if (part.is_zero()) return std::string("none");
                std::ostringstream o;
                const double x = part.log10_approx() - line.space.size().log10_approx();
                if (x > -0.005) return std::string("about all");
                o << "10^" << std::fixed << std::setprecision(2) << x;
                return o.str();
            };
            std::cout << "share        the stack keeps " << share(st.ranker()->count()) << " of the line and sets aside " << share(excluded) << "\n";
        }
        else
        {
            if (const BigUint* n = st.counted())
            {
                BigUint excluded = line.space.size();
                excluded -= *n;
                std::cout << "survivors    " << n->to_decimal() << " (exact; judged)\n"
                          << "excluded     " << excluded.to_decimal() << " (exact)\n";
            }
            std::cout << "compact      unavailable: " << st.compact_blocker() << "\n";
        }
    }
    return 0;
}

int cmd_check(const Args& a)
{
    if (a.has("book")) return cmd_check_book(a);
    if (a.get("line", "text") == "binary") return cmd_check_binary(a);
    const Line line = make_line(a);
    const FilterConfig cfg = load_filter_config(a);
    const LineFilters& lf = cfg.of(line.kind);
    const WarpInput w = read_warp_input(line, a);
    // Every filter available for the line, with its settings, whether ticked or not.
    const FilterLine fl = filter_line(line);
    std::vector<std::pair<std::string, FilterStack>> each;
    for (const FilterSpec* f : filters_for(fl))
    {
        LineFilters one = lf;
        one.enabled = {f->name()};
        each.emplace_back(f->name(), build_stack(line, one));
    }
    const FilterStack st = build_stack(line, lf);
    print_header(line);
    std::cout << "canon        " << w.report.front() << "\n"
              << "stack        " << (st.empty() ? std::string("(none ticked)") : st.id().substr(0, 16) + "...  " + st.provenance()) << "\n";
    for (size_t i = 0; i < w.units.size(); ++i)
    {
        const auto& u = w.units[i];
        std::cout << "\nunit " << i + 1 << "/" << w.units.size() << "  " << preview(line, u) << "\n";
        for (const auto& [name, one] : each)
            std::cout << "  " << (lf.is_enabled(name) ? "[x] " : "[ ] ") << name << std::string(std::max<size_t>(1, 24 - name.size()), ' ')
                      << (one.passes(u) ? "pass" : "FAIL") << "\n";
        if (!st.empty())
        {
            const int fail = st.first_failure(u);
            std::cout << "  stack: " << (fail < 0 ? "passes" : "fails at " + st.filter_name(size_t(fail)));
            if (fail < 0 && st.ranker()) std::cout << ", survivor number " << st.ranker()->rank(u).to_decimal() << " of " << st.ranker()->count().to_decimal();
            std::cout << "\n";
        }
    }
    return 0;
}

// A unit's bearing on its line, and the degree windows about it (degree-window-v2): for each
// width (a whole degree, a tenth, ... down to --decimals), the window that holds the unit, how many
// of the stack's survivors it keeps, and what the unit's address costs inside it plus naming the
// window, against its address under the stack alone. A window pays only where the stack's
// survivors are thinner about the unit than round the rest of the loop.
int cmd_window(const Args& a)
{
    const std::string name = a.get("line", "text");
    if (name == "books" || name == "binary") throw std::invalid_argument("'sieve window' takes the lines of digits (not --line " + name + ")");
    const Line line = make_line(a);
    const FilterConfig cfg = load_filter_config(a);
    const LineFilters& lf = cfg.of(line.kind);
    const WarpInput w = read_warp_input(line, a);
    if (w.units.empty()) throw std::invalid_argument("no input to find the bearing of");
    const uint32_t most = a.get_u32("decimals", 3);
    if (most > 9) throw std::invalid_argument("--decimals must be 0..9");
    const FilterLine fl = filter_line(line);
    const FilterSpec* win = find_filter("degree-window-v2");
    const FilterStack st = build_stack(fl, lf);
    const BigUint all = BigUint::pow(fl.base, fl.length);
    const Ranker* rk = st.empty() ? nullptr : st.ranker();
    if (!st.empty() && !rk) throw std::invalid_argument("the stack cannot be counted, so no window over it can be: " + st.compact_blocker());
    const BigUint count = rk ? rk->count() : all;
    auto log2_of = [](const BigUint& x) { return x.is_zero() ? 0.0 : x.log10_approx() / std::log10(2.0); };
    auto fixed = [](double x, int places) {
        std::ostringstream o;
        o << std::fixed << std::setprecision(places) << x;
        return o.str();
    };
    print_header(line);
    std::cout << "stack        " << (st.empty() ? std::string("(none ticked: every unit)") : st.provenance()) << "\n"
              << "survivors    " << count.to_decimal() << " (" << fixed(log2_of(count), 1) << " bits a unit)\n";
    for (size_t i = 0; i < w.units.size(); ++i)
    {
        const auto& u = w.units[i];
        std::cout << "\nunit " << i + 1 << "/" << w.units.size() << "  " << preview(line, u) << "\n";
        if (!st.empty() && !st.passes(u))
        {
            std::cout << "  the stack sets it aside: no window over the stack holds it\n";
            continue;
        }
        const BigUint v = BigUint::from_digits(u, fl.base);
        std::cout << "  bearing    ";
        uint64_t whole = 360;
        std::vector<uint64_t> at;
        for (uint32_t d = 0; d <= most; ++d, whole *= 10)
        {
            BigUint q, r;
            BigUint::divmod(BigUint::mul(v, BigUint(whole)), all, q, r);
            at.push_back(q.is_zero() ? 0 : q.limbs()[0]);
        }
        {
            std::string b = std::to_string(at[most]);
            if (most > 0)
            {
                if (b.size() <= most) b.insert(0, most + 1 - b.size(), '0');
                b.insert(b.size() - most, ".");
            }
            std::cout << b << " degrees\n";
        }
        std::cout << "  width          window                     kept of the stack         share  route  name  total  against\n";
        const double alone = log2_of(count);
        double best = alone;
        std::string best_at = "no window";
        whole = 360;
        for (uint32_t d = 0; d <= most; ++d, whole *= 10)
        {
            LineFilters one = lf;
            one.set_enabled(win->name(), true);
            one.values[win->name()] = {{"from", std::to_string(at[d])}, {"width", "1"}, {"decimals", std::to_string(d)}};
            const FilterStack ws = build_stack(fl, one);
            const Ranker* wr = ws.ranker();
            if (!wr) throw std::logic_error("a window over a stack that counts did not count");
            const BigUint in = wr->count();
            const double route = log2_of(in), naming = std::log2(double(whole)), total = route + naming;
            // the window's share of the stack's survivors, against its share of the loop (1: as many as an even spread)
            const double share = (count.is_zero() ? 0.0 : std::pow(10.0, in.log10_approx() - count.log10_approx())) * double(whole);
            auto bound = [&](uint64_t x) {
                std::string b = std::to_string(x);
                if (d > 0)
                {
                    if (b.size() <= d) b.insert(0, d + 1 - b.size(), '0');
                    b.insert(b.size() - d, ".");
                }
                return b;
            };
            const std::string range = "[" + bound(at[d]) + ", " + bound(at[d] + 1) + ")";
            const std::string width = d == 0 ? "1 degree" : "1/" + std::to_string(whole / 360) + " degree";
            const std::string kept = "10^" + fixed(in.log10_approx() - count.log10_approx(), 2);
            std::cout << "  " << std::left << std::setw(15) << width << std::setw(27) << range << std::setw(26) << kept << std::right
                      << std::setw(5) << fixed(share, 2) << "  " << std::setw(5) << fixed(route, 1) << "  " << std::setw(4) << fixed(naming, 1) << "  "
                      << std::setw(5) << fixed(total, 1) << "  " << fixed(alone, 1) << "\n";
            if (total < best)
            {
                best = total;
                best_at = range + " at " + std::to_string(d) + " decimal" + (d == 1 ? "" : "s");
            }
        }
        std::cout << "  best         " << best_at << ": " << fixed(best, 1) << " bits against " << fixed(alone, 1) << " ("
                  << (best < alone ? fixed(alone - best, 2) + " bits saved)" : "no window pays)") << "\n";
    }
    return 0;
}

// The line's filters tailored to one unit of the input (cli/tailor.hpp): each filter's settings
// searched for those that keep it and set aside the most, then the set of them that can be counted
// together and leaves the fewest survivors. With --out, the settings file with this line's filters
// replaced by those found, in compact mode.
int cmd_tailor(const Args& a)
{
    const std::string name = a.get("line", "text");
    if (name == "books" || name == "binary" || name == "models")
        throw std::invalid_argument("'sieve tailor' takes the text, image, audio and video lines (not --line " + name + ", yet)");
    const Line line = make_line(a);
    FilterConfig cfg = load_filter_config(a);
    LineFilters& lf = cfg.of(line.kind);
    const WarpInput w = read_warp_input(line, a);
    if (w.units.empty()) throw std::invalid_argument("no input to tailor the filters to");
    // The anchors: one unit of the input (--unit N), or every one (--unit all), kept by one stack.
    std::vector<std::vector<uint32_t>> anchors;
    if (a.get("unit", "1") == "all") anchors = w.units;
    else
    {
        const uint32_t which = a.get_positive("unit", 1);
        if (which > w.units.size())
            throw std::invalid_argument("--unit " + std::to_string(which) + ": the input makes " + std::to_string(w.units.size()) + " unit(s)");
        anchors.push_back(w.units[which - 1]);
    }
    print_header(line);
    std::cout << "canon        " << w.report.front() << "\n";
    if (anchors.size() == 1) std::cout << "unit         " << (a.get("unit", "1") == "all" ? "1" : a.get("unit", "1")) << "/" << w.units.size() << "  " << preview(line, anchors[0]) << "\n";
    else std::cout << "units        all " << anchors.size() << ", kept by one stack\n";
    std::cout << "\n";
    const FilterLine fl = filter_line(line);
    TailorOptions options;
    options.count_description = a.has("describe");
    const TailorResult r = tailor_filters(fl, anchors, lf, nullptr, options);
    auto bits = [](double b) {
        std::ostringstream o;
        o << std::fixed << std::setprecision(1) << b << " bits";
        return o.str();
    };
    for (const TailorChoice& c : r.choices)
    {
        std::cout << (c.used ? "[x] " : "[ ] ") << c.name << std::string(std::max<size_t>(1, 24 - c.name.size()), ' ');
        if (c.bits >= 0) std::cout << bits(c.bits) << " alone";
        for (const auto& [k, v] : c.values) std::cout << "  " << k << "=" << v;
        std::cout << "\n";
        if (!c.used) std::cout << "      " << c.why_not << "\n";
    }
    std::cout << "\naddress      " << bits(r.line_bits) << " (the shortest route" << (anchors.size() == 1 ? "" : "s") << " on the line, unfiltered)\n";
    if (r.filters.enabled.empty()) std::cout << "tailored     nothing found that keeps " << (anchors.size() == 1 ? "this unit" : "these units") << " and shortens " << (anchors.size() == 1 ? "its route" : "their routes") << "\n";
    else
    {
        const FilterStack st = build_stack(fl, r.filters);
        std::cout << "tailored     " << bits(r.route_bits) << " of route" << (anchors.size() == 1 ? "" : "s") << ", " << std::fixed << std::setprecision(1)
                  << (r.line_bits > 0 ? r.route_bits / r.line_bits * 100 : 0) << "% of the address\n"
                  << "description  " << bits(r.description_bits) << " to write the stack down" << (options.count_description ? " (counted: the search paid for it)" : " (not counted; --describe)") << "\n"
                  << "total        " << bits(r.route_bits + r.description_bits) << " with the description, against " << bits(r.line_bits) << "\n"
                  << "compact      " << bits(r.count_bits) << " wide (every survivor's fixed-width address)\n"
                  << "stack        " << st.provenance() << "\n";
        if (const Ranker* rk = st.ranker())
            for (const auto& u : anchors)
            {
                const BigUint k = rk->rank(u);
                std::cout << "survivor     " << k.to_decimal() << " of " << rk->count().to_decimal() << ", route " << shortest_path(k, rk->count(), 20).written << "\n";
            }
    }
    if (a.has("out"))
    {
        if (!r.filters.enabled.empty()) lf = r.filters;
        cfg.save(sieve::from_u8(a.get("out")));
        std::cout << "saved        " << a.get("out") << (r.filters.enabled.empty() ? " (the filters as they were)" : "") << "\n";
    }
    return 0;
}

// ---------------------------------------------------------------- books

// The text of a section's units, joined, without the padding at the end.
std::string section_text(const DecodedSection& d)
{
    std::u32string t;
    for (const auto& u : d.units) t += d.line.space.text_of(u);
    while (!t.empty() && t.back() == U' ') t.pop_back();
    return utf8_encode(t);
}

int cmd_bind(const Args& a)
{
    if (!a.has("out")) throw std::invalid_argument("missing --out FILE.book");
    if (!a.has("pages") && !a.has("title") && !a.has("cover")) throw std::invalid_argument("give --title TEXT, --cover PICTURE and/or --pages FILE");
    const std::string mode = a.get("mode", "scrambled");
    const std::string key = a.get("key", "sieve");
    const uint32_t page_length = a.get_positive("length", 3200);
    Book b;
    auto text_shape = [&](uint32_t length) {
        Args s;
        s.opts = {{"line", "text"}, {"alphabet", a.get("alphabet", "lower27")}, {"length", std::to_string(length)},
                  {"canon", a.get("canon", "v2")}, {"key", key}};
        if (a.has("model")) s.opts["model"] = a.get("model");
        return s;
    };
    auto text_units = [&](const Args& shape, const Args& input) {
        Args full = shape;
        if (mode != "guided") full.opts["model"] = "none";
        const Line line = make_line(full);
        const WarpInput w = read_warp_input(line, input);
        std::cerr << "  " << w.report.front() << "\n";
        return w.units;
    };
    if (a.has("title"))
    {
        // A title is a page like any other, of its own length (default: the page length).
        const Args shape = text_shape(a.get_positive("title-length", page_length));
        Args in;
        in.positional = {a.get("title")};
        std::cerr << "title\n";
        b.sections.push_back(make_section("title", shape, mode, text_units(shape, in)));
    }
    if (a.has("cover"))
    {
        // A cover is an image. The image line has no guided ordering, so a guided book writes
        // its cover scrambled.
        Args shape;
        shape.opts = {{"line", "image"}, {"width", std::to_string(a.get_positive("cover-width", 10))},
                      {"height", std::to_string(a.get_positive("cover-height", 10))}, {"palette", a.get("cover-palette", "mono")},
                      {"key", key}, {"model", "none"}};
        Args in;
        in.opts["file"] = a.get("cover");
        const Line line = make_line(shape);
        const WarpInput w = read_warp_input(line, in);
        std::cerr << "cover\n  " << w.report.front() << "\n";
        b.sections.push_back(make_section("cover", shape, mode == "guided" ? "scrambled" : mode, w.units));
    }
    if (a.has("pages"))
    {
        const Args shape = text_shape(page_length);
        Args in;
        in.opts["file"] = a.get("pages");
        std::cerr << "pages\n";
        b.sections.push_back(make_section("pages", shape, mode, text_units(shape, in)));
    }
    // Read it back before writing: every address must decode to its unit.
    const auto decoded = decode_book(b);
    b.id = book_id(decoded);
    const std::string record = serialise_book(b);
    // And read back the very text that will be written (a key with a line break, say, would not).
    if (book_id(decode_book(parse_book(record))) != b.id) throw std::runtime_error("the record does not read back as the same book");
    std::ofstream out(sieve::from_u8(a.get("out")), std::ios::binary);
    out << record;
    if (!out) throw std::runtime_error("cannot write " + a.get("out"));
    std::cout << "book         " << b.id << "\n";
    for (const auto& d : decoded)
        std::cout << "  " << d.section->role << std::string(std::max<size_t>(1, 11 - d.section->role.size()), ' ') << d.units.size()
                  << " unit(s) on " << d.line.space.id() << ", " << d.section->mode << "\n";
    std::cout << "record       " << record.size() << " bytes -> " << a.get("out") << "\n";
    return 0;
}

// The books line's lines: the cover (image) line and the page (text) line, from the options.
std::pair<Line, Line> book_lines(const Args& a)
{
    Args c = a, t = a;
    c.opts["line"] = "image";
    c.opts["model"] = "none";
    t.opts["line"] = "text";
    if (!t.has("length")) t.opts["length"] = "3200";
    return {make_line(c), make_line(t)};
}

void print_book_stacks(const BookStacks& st, const BookSieve& sieve)
{
    const char* names[3] = {"cover", "title", "pages"};
    const FilterStack* parts[3] = {&st.cover, &st.title, &st.pages};
    for (int i = 0; i < 3; ++i)
    {
        const FilterStack& s = *parts[i];
        std::cout << names[i] << std::string(13 - std::min<size_t>(13, std::string(names[i]).size()), ' ')
                  << (s.empty() ? std::string("(none ticked)") : s.id().substr(0, 16) + "...  " + s.provenance()) << "\n";
    }
    if (sieve.empty()) return;
    if (sieve.can_rank()) std::cout << "survivors    " << sieve.count().to_decimal() << " books (exact; compact mode available)\n";
    else std::cout << "compact      unavailable: " << sieve.blocker() << "\n";
}

int cmd_filters_books(const Args& a)
{
    const auto [cover, page] = book_lines(a);
    const uint32_t pages = a.has("book-pages") ? a.get_positive("book-pages", 4) : 4;
    const FilterConfig cfg = load_filter_config(a);
    const BookSpace space(cover.space, page.space, pages);
    std::cout << "line         books  (" << space.id() << ")\n"
              << "settings     " << filters_path(a) << "\n"
              << "mode         " << to_string(cfg.books.mode) << "\n";
    const char* heads[3] = {"COVER: a picture of the image line", "TITLE: one page of the text line",
                            "PAGES: all pages read as one text"};
    for (int i = 0; i < 3; ++i)
    {
        FilterLine fl = filter_line(i == 0 ? cover : page);
        if (i == 2) fl.length = uint32_t(std::min<uint64_t>(uint64_t(fl.length) * pages, UINT32_MAX));
        const LineFilters& lf = cfg.books.parts[i];
        std::cout << "\n" << heads[i] << " (" << fl.length << " symbols)\n";
        for (const FilterSpec* f : filters_for(fl)) std::cout << "  " << (lf.is_enabled(f->name()) ? "[x] " : "[ ] ") << f->name() << "\n";
    }
    const BookStacks st = build_book_stacks(cover, page, pages, cfg.books);
    const BookSieve sieve(space, st.cover, st.title, st.pages);
    std::cout << "\n";
    print_book_stacks(st, sieve);
    return 0;
}

// A book record judged by the books line's filters. The line takes the record's own shape: its
// cover's picture, its pages' length, and as many pages as it has (or --book-pages).
int cmd_check_book(const Args& a)
{
    const Book b = parse_book(read_whole_file(a.get("book")));
    const auto decoded = decode_book(b);
    if (book_id(decoded) != b.id) throw std::runtime_error("the book's content does not match its id (" + b.id + ")");
    auto [cover, page] = book_lines(a);
    size_t record_pages = 0;
    bool have_pages = false;
    for (const auto& d : decoded)
    {
        if (d.section->role == "cover") cover = d.line;
        else if (d.section->role == "pages")
        {
            page = d.line; // the pages set the page shape (a title may be bound shorter)
            record_pages = d.units.size();
            have_pages = true;
        }
        else if (d.section->role == "title" && !have_pages) page = d.line;
    }
    const uint32_t pages = a.has("book-pages") ? a.get_positive("book-pages", 4) : uint32_t(record_pages);
    const FilterConfig cfg = load_filter_config(a);
    const BookSpace space(cover.space, page.space, pages);
    const BookSpace::Parts parts = record_parts(decoded, space);
    const BookStacks st = build_book_stacks(cover, page, pages, cfg.books);
    const BookSieve sieve(space, st.cover, st.title, st.pages);
    std::cout << "book         " << b.id << "\n"
              << "line         " << space.id() << "\n"
              << "settings     " << filters_path(a) << "\n";
    print_book_stacks(st, sieve);
    // Every filter each part is offered, ticked or not, with the part's settings.
    const char* names[3] = {"cover", "title", "pages"};
    const std::vector<uint32_t> body = BookSieve::body(parts);
    const std::vector<uint32_t>* units[3] = {&parts.cover, &parts.title, &body};
    for (int i = 0; i < 3; ++i)
    {
        FilterLine fl = filter_line(i == 0 ? cover : page);
        if (i == 2) fl.length = uint32_t(body.size());
        if (fl.length == 0) continue;
        std::cout << "\n" << names[i] << "\n";
        for (const FilterSpec* f : filters_for(fl))
        {
            LineFilters one = cfg.books.parts[i];
            one.enabled = {f->name()};
            const FilterStack s = build_stack(fl, one);
            std::cout << "  " << (cfg.books.parts[i].is_enabled(f->name()) ? "[x] " : "[ ] ") << f->name()
                      << std::string(std::max<size_t>(1, 24 - f->name().size()), ' ') << (s.passes(*units[i]) ? "pass" : "FAIL") << "\n";
        }
    }
    const std::string fail = sieve.first_failure(parts);
    std::cout << "\nbook: " << (sieve.empty() ? std::string("no filters ticked") : fail.empty() ? std::string("passes") : "fails at " + fail);
    if (!sieve.empty() && fail.empty() && sieve.can_rank())
    {
        const BigUint k = sieve.rank(parts); // ranked once; both compact addresses follow from k
        std::cout << ", survivor number " << k.to_decimal() << " of " << sieve.count().to_decimal() << "\n"
                  << "compact      positional " << sieve.hex_of(sieve.index_of_rank(k, AddressMode::Positional)) << "\n"
                  << "             scrambled  " << sieve.hex_of(sieve.index_of_rank(k, AddressMode::Scrambled));
    }
    std::cout << "\n";
    return 0;
}

// locate: a file's place on the binary line, or a folder's manifest (SPECIFICATIONS §12.2).
// The program as it was run, for finding what lies beside it (sieve-install, for --program).
const char* g_argv0 = nullptr;

// --weigh (sieve locate): every file weighed against its own address, under the pages, image,
// audio and video lines (their options as given, as every line command takes them, but a page is
// --page-length characters long, 32 unless given, as --length is the audio line's) and the
// settings file's filters; with
// --tailored, each line's filters tailored to the files that are its items (cli/weigh.hpp).
void print_weighing(const Args& a, const std::filesystem::path& root, const std::vector<std::string>& files, std::ostream& out)
{
    auto line_of_kind = [&](const char* kind) {
        Args b = a;
        b.opts["line"] = kind;
        if (std::string(kind) == "text") b.opts["length"] = a.get("page-length", "32");
        b.opts["model"] = "none";
        return make_line(b);
    };
    const Line pages = line_of_kind("text"), image = line_of_kind("image"), audio = line_of_kind("audio"), video = line_of_kind("video");
    WeighLines lines;
    lines.pages = &pages;
    lines.image = &image;
    lines.audio = &audio;
    lines.video = &video;
    lines.filters = load_filter_config(a);
    // The search's time (--search-per-file, --search-total, seconds): either gives the other, the
    // files counted; both given, each bounds it.
    WeighBudget budget;
    auto seconds = [&](const char* key) { return parse_seconds(a.get(key), std::string("--") + key); };
    if (a.has("search-per-file")) budget.per_file = seconds("search-per-file");
    if (a.has("search-total")) budget.total = seconds("search-total");
    if (a.has("search-per-file") && !a.has("search-total")) budget.total = budget_total(budget.per_file, files.size());
    if (a.has("search-total") && !a.has("search-per-file")) budget.per_file = budget_per_file(budget.total, files.size());
    const Weighing w = weigh_files(root, files, lines, a.has("tailored"), nullptr, budget);
    out << "\n" << weighing_table(w);
    if (a.has("tailored") && a.has("out-filters"))
    {
        FilterConfig cfg = lines.filters;
        for (const LineWeight& l : w.lines)
            if (l.tailored)
            {
                const LineKind k = l.name == "pages" ? LineKind::Text : line_from_string(l.name);
                cfg.of(k) = l.tailored->filters;
            }
        cfg.save(sieve::from_u8(a.get("out-filters")));
        out << "  filters tailored to these files written to " << a.get("out-filters") << "\n";
    }
}

// Packs an installer's files (v4), and with --items carries those that are items of Sieve's lines as
// their lines and places there: v8, each place at its least, the AI line's models among them, and
// files pulled tight by the rope where that is smaller (--search-per-file: its search's time)
// (--v14: no rope-wave-v5; --v13: and no archives optimised; --v12: no pieces, v13's; --v11: no trimming, v12's; --v10, --v9, --v8: the rope's ways those versions have, rope-wave-v3, v2, v1; --v7: no rope; --v6: as v6 wrote them; --v5: as v5 did, in hex, without the AI line; cli/items.hpp).
void pack_with_items(const Args& a, Manifest& m, const fs::path& root, PackReport& rep)
{
    // The newest instructions unless --v4 asks for the plain installer (every file packed by LZMA2,
    // no items, no rope); --items is the default, kept so older command lines still work.
    if (a.has("v4"))
    {
        add_packed(m, root, &rep);
        return;
    }
    const double rope_seconds = a.has("search-per-file") ? parse_seconds(a.get("search-per-file"), "--search-per-file") : 0;
    // v31: --compressed-temporary (made again exactly, else left as it is) or --compressed-permanent
    // (carried as what it holds); either alone asks Optimise Compressed Formats; both, made again where
    // Sieve can, else carried as what it holds. --optimise-compressed alone is temporary: permanent,
    // which changes what is installed, only where asked for by name (7 November 2026, Edward, after an
    // installer's cab was installed as its files from encode.su).
    const bool temporary = a.has("compressed-temporary"), permanent = a.has("compressed-permanent");
    set_compressed_modes(temporary || !permanent, permanent);
    // Sound as FLAC (v34; three ways, 9 November 2026: pack.hpp's SoundMode): --sound-temporary
    // (the default: only what Sieve gives back byte for byte), --sound-permanent or --sound-to-flac (also
    // installed as .flac where smaller: it changes what is installed, so asked for by name), --sound-off.
    if (int(a.has("sound-temporary")) + int(a.has("sound-permanent") || a.has("sound-to-flac")) + int(a.has("sound-off")) > 1)
        throw std::invalid_argument("give one of --sound-temporary, --sound-permanent (--sound-to-flac) and --sound-off");
    set_sound_mode(a.has("sound-off") ? SoundMode::off : a.has("sound-permanent") || a.has("sound-to-flac") ? SoundMode::permanent : SoundMode::temporary);
    // --progress: what the packer says as it goes (each file's ways weighed and the one taken, each
    // step's new best), to standard error with the seconds since the start, as the hallway's Keep a
    // log writes it (2 November 2026: so a run's reasons are seen without the hallway).
    const auto progress_start = std::chrono::steady_clock::now();
    std::mutex progress_mx;
    std::optional<StopScope> said;
    if (a.has("progress"))
        said.emplace(nullptr, [&](const std::string& what, double best, double) {
            if (best >= 0) return; // (a step's new best: the graph's, not a line)
            std::lock_guard<std::mutex> lock(progress_mx);
            std::fprintf(stderr, "%9.3f  %s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - progress_start).count(), what.c_str());
        });
    add_packed_items(m, root, a, &rep, a.has("v5") ? 5 : a.has("v6") ? 6 : a.has("v7") ? 7 : 8, a.has("item-hashes") || a.has("file-hashes"),
                     rope_seconds, a.has("v8") ? 1 : a.has("v9") ? 2 : a.has("v10") ? 3 : a.has("v11") || a.has("v12") || a.has("v13") || a.has("v14") ? 4 :
                     a.has("v15") || a.has("v16") || a.has("v19") || a.has("v20") || a.has("v21") || a.has("v22") ? 5 :
                     a.has("v23") ? 6 : a.has("v24") ? 7 : a.has("v25") ? 8 : a.has("v26") ? 9 : a.has("v27") ? 10 : a.has("v28") ? 11 : a.has("v29") ? 12 : a.has("v30") ? 13 : a.has("v31") ? 14 : a.has("v32") ? 15 : a.has("v33") ? 16 : kNewestRope,
                     !(a.has("v8") || a.has("v9") || a.has("v10") || a.has("v11")),
                     !(a.has("v8") || a.has("v9") || a.has("v10") || a.has("v11") || a.has("v12")),
                     (a.has("optimise-compressed") || a.has("optimise-archives") || temporary || permanent) && !a.has("v13"), !a.has("v15"), !a.has("v16"),
                     !a.has("v19"), !a.has("v20") && !a.has("v19"), !a.has("v21") && !a.has("v20") && !a.has("v19"));
}

int cmd_locate(const Args& a)
{
    namespace fs = std::filesystem;
    if (a.positional.empty()) throw std::invalid_argument("locate needs a file or a folder (see: sieve help locate)");
    const std::string arg = a.positional[0];
    const fs::path target(std::u8string(arg.begin(), arg.end()));
    auto u8 = [](const fs::path& p) {
        const std::u8string u = p.generic_u8string();
        return std::string(u.begin(), u.end());
    };
    auto address_bytes = [](const BigUint& v) { return uint64_t((v.bit_length() + 7) / 8); };
    auto head_tail = [](const std::string& h) { return h.size() <= 64 ? h : h.substr(0, 32) + "..." + h.substr(h.size() - 32); };
    Comparison cmp;
    if (fs::is_regular_file(target))
    {
        const auto bytes = read_file_bytes(target);
        vault::check_bytes(bytes, u8(target)); // the vault: a withheld file is never located
        const BigUint addr = binary_address(bytes);
        const std::string hex = addr.is_zero() ? "0" : addr.to_hex();
        std::cout << "file      " << u8(target) << "\n"
                  << "bytes     " << bytes.size() << "\n"
                  << "sha256    " << sha256_hex(bytes) << "\n"
                  << "kind      " << file_kind(bytes, bytes.size()) << " (" << kFileKindsVersion << ", from its first bytes)\n"
                  << "line      binary (binary-v1), positional; on every binary line of length " << bytes.size() << " or more\n"
                  << "address   " << hex.size() << " hex digits: " << head_tail(hex) << "\n";
        if (a.has("out"))
        {
            const std::string o = a.get("out");
            std::ofstream out(fs::path(std::u8string(o.begin(), o.end())), std::ios::binary);
            out << hex << "\n";
            out.close(); // (checked once closed: a small file is written as it closes)
            if (!out) throw std::runtime_error("cannot write " + o);
            std::cout << "wrote     " << o << "\n";
        }
        if (a.has("compare"))
        {
            cmp.original = bytes.size();
            cmp.deflate = deflate_size(bytes);
            cmp.lzma2 = lzma2_size(bytes);
            if (a.has("more-formats")) cmp.more = more_format_sizes(bytes);
            cmp.address_bytes = address_bytes(addr);
            cmp.address_hex = addr.is_zero() ? 0 : hex.size();
        }
        // Sieve instructions for the one file, exactly as for a folder holding just it: its name,
        // size and SHA-256, then its bytes, packed (v4; --v3: as they are), as one number. And as
        // an installer program.
        if (a.has("installer") || a.has("program") || a.has("compare"))
        {
            Manifest m = manifest_of_file(target);
            PackReport rep;
            if (a.has("v3")) add_contents(m, fs::absolute(target).parent_path());
            else pack_with_items(a, m, fs::absolute(target).parent_path(), rep);
            if ((a.has("installer") || a.has("program")) && m.packed) std::cout << pack_report_text(rep, m.bytes);
            if (const std::string w = rar_remake_warning(m); !w.empty()) std::cerr << "warning: " << w << "\n";
            if (const std::string w = changed_files_warning(m); !w.empty()) std::cerr << "warning: " << w << "\n";
            const std::vector<uint8_t> ibytes = m.file();
            const std::vector<uint8_t> iraw = raw_of_file(ibytes); // (its address's raw bytes, with no number made)
            if (a.has("installer"))
            {
                const std::string o = a.get("installer");
                write_raw_address_file(fs::path(std::u8string(o.begin(), o.end())), iraw, a.has("hex"));
                std::cout << "installer " << o << ": Sieve instructions for the file (its name, size and SHA-256, then its bytes"
                          << (m.items ? std::string(", as an item of a line: ") + m.version() : m.packed ? ", packed: sieve-manifest-v4" : ", as they are: sieve-manifest-v3") << "), as " << (a.has("hex") ? "hex" : "raw bytes") << "\n";
            }
            if (a.has("program"))
            {
                const std::string o = a.get("program");
                const auto stub = installer_program_beside(own_executable(g_argv0).parent_path());
                if (!stub) throw std::runtime_error("--program needs sieve-install beside sieve (build it with the client)");
                std::string carried;
                write_installer_program(*stub, iraw, fs::path(std::u8string(o.begin(), o.end())), carried_dictionaries_block(&carried),
                                        a.has("install-folder") ? a.get("install-folder") : std::string());
                std::cout << "program   " << o << ": sieve-install with the instructions attached; run it to install\n";
                std::cout << "          dictionaries: " << carried << "\n";
                if (a.has("install-folder")) std::cout << "          offers to install into: " << a.get("install-folder") << "\n";
            }
            if (a.has("compare"))
            {
                cmp.manifest = ibytes.size();
                cmp.manifest_deflate = deflate_size(ibytes);
                cmp.manifest_lzma2 = lzma2_size(ibytes);
                cmp.installer_hex = raw_hex_digits(iraw);
                cmp.installer_raw = iraw.size();
                cmp.packed = m.packed;
                cmp.version = m.version();
            }
        }
        if (a.has("compare")) std::cout << "\n" << comparison_table(cmp);
        if (a.has("weigh")) print_weighing(a, fs::path(), {u8(target)}, std::cout);
        return 0;
    }
    if (!fs::is_directory(target)) throw std::invalid_argument(arg + " is neither a file nor a folder");
    Manifest m = walk_folder(target);
    {
        // Two names that are one where case is ignored: this folder's instructions will not install
        // on Windows or macOS, which refuse them rather than write one file over the other.
        std::vector<std::string> names;
        for (const ManifestEntry& e : m.entries)
            if (!e.dir) names.push_back(e.path);
        if (auto pair = names_one_ignoring_case(names))
            std::cerr << "warning: " << pair->first << " and " << pair->second
                      << " are one name where case is ignored: Windows and macOS will refuse to install them\n";
        else if (auto two_ways = names_one_on_macos(names))
            std::cerr << "warning: " << two_ways->first << " and " << two_ways->second
                      << " are one name on macOS, the same letters written in two ways: macOS will refuse to install them\n";
        if (auto bad = name_windows_cannot_hold(names))
            std::cerr << "warning: " << bad->first << " is a name Windows cannot hold (" << bad->second << "): Windows will refuse to install it\n";
    }
    // Which manifest: v2 lists every file's address (--with-addresses); an installer's has every
    // file's bytes after its text, packed (v4; --v3: as they are), and the installer is its
    // address; otherwise v1.
    const bool installer = a.has("installer") || a.has("program");
    PackReport rep;
    auto add_files = [&](Manifest& x) {
        if (a.has("v3")) add_contents(x, target);
        else pack_with_items(a, x, target, rep);
    };
    if (a.has("with-addresses")) add_addresses(m, target);
    else if (installer) add_files(m);
    const std::string text = m.text();
    const std::vector<uint8_t> mbytes = m.file();
    // An installer is always made with its files, whichever manifest is written out.
    Manifest inst;
    if (installer && !m.with_contents)
    {
        inst = m;
        add_files(inst);
    }
    // (A reference where the manifest is the installer's, not a third copy of the instructions.)
    const std::vector<uint8_t> ibytes_own = installer && !m.with_contents ? inst.file() : std::vector<uint8_t>{};
    const std::vector<uint8_t>& ibytes = installer && m.with_contents ? mbytes : ibytes_own;
    const std::vector<uint8_t> mraw = raw_of_file(mbytes); // (the manifest's address's raw bytes, with no number made)
    // The manifest to --manifest, or to standard output (a v3 manifest's text part only: its
    // files' bytes are no use on a terminal); what it says about itself to standard error when
    // the manifest is on standard output, so the two never mix.
    std::ostream* info = &std::cout;
    if (a.has("manifest"))
    {
        const std::string o = a.get("manifest");
        std::ofstream out(fs::path(std::u8string(o.begin(), o.end())), std::ios::binary);
        out.write(reinterpret_cast<const char*>(mbytes.data()), std::streamsize(mbytes.size()));
        out.close(); // (checked once closed: a small file is written as it closes)
        if (!out) throw std::runtime_error("cannot write " + o);
    }
    else
    {
        std::cout << text;
        info = &std::cerr;
    }
    size_t dirs = 0;
    for (const auto& e : m.entries) dirs += e.dir ? 1 : 0;
    *info << "folder    " << u8(target) << ": " << m.files << " files, " << dirs << " folders, " << m.bytes << " bytes";
    if (m.skipped) *info << " (" << m.skipped << " links and other entries skipped)";
    *info << "\nmanifest  " << text.substr(0, text.find('\n')) << ", " << mbytes.size() << " bytes" << (a.has("manifest") ? ", written to " + a.get("manifest") : std::string())
          << "\nsha256    " << sha256_hex(mbytes) << (m.with_addresses || m.with_contents ? "\n" : "  (the tree's identity)\n")
          << "address   " << raw_hex_digits(mraw) << " hex digits: the manifest's own place on the binary line\n";
    // Every file's address, as <DIR>/<path>.hex, and the comparison over all of them.
    const fs::path root = fs::absolute(target).lexically_normal();
    std::vector<uint8_t> all; // every file, in manifest order, for the solid LZMA2 stream
    const bool compare = a.has("compare");
    if (a.has("addresses") || compare)
    {
        const std::string d = a.get("addresses");
        const fs::path dir(std::u8string(d.begin(), d.end()));
        for (const auto& e : m.entries)
        {
            // (a member, a file's part the packer lists apart, such as the binary a text writes out:
            // not a file on the disk, and its bytes counted already in the file it is part of)
            if (e.dir || e.member) continue;
            const fs::path file = root / fs::path(std::u8string(e.path.begin(), e.path.end()));
            const auto bytes = read_file_bytes(file);
            const BigUint addr = binary_address(bytes);
            const std::string hex = addr.is_zero() ? "0" : addr.to_hex();
            if (a.has("addresses"))
            {
                const fs::path out_path = dir / fs::path(std::u8string(e.path.begin(), e.path.end()) + u8".hex");
                fs::create_directories(out_path.parent_path());
                std::ofstream out(out_path, std::ios::binary);
                out << hex << "\n";
                out.close(); // (checked once closed: a small file is written as it closes)
                if (!out) throw std::runtime_error("cannot write " + u8(out_path));
            }
            if (compare)
            {
                cmp.original += bytes.size();
                cmp.deflate += deflate_size(bytes);
                cmp.address_bytes += address_bytes(addr);
                cmp.address_hex += addr.is_zero() ? 0 : hex.size();
                all.insert(all.end(), bytes.begin(), bytes.end());
            }
        }
        if (a.has("addresses")) *info << "addresses " << m.files << " files' addresses written under " << d << "\n";
    }
    const std::vector<uint8_t> iraw_own = installer && !m.with_contents ? raw_of_file(ibytes) : std::vector<uint8_t>{};
    const std::vector<uint8_t>& iraw = m.with_contents ? mraw : iraw_own;
    if (installer && !a.has("v3")) *info << pack_report_text(rep, m.bytes);
    if (const std::string w = rar_remake_warning(m.with_contents ? m : inst); !w.empty()) std::cerr << "warning: " << w << "\n";
    if (const std::string w = changed_files_warning(m.with_contents ? m : inst); !w.empty()) std::cerr << "warning: " << w << "\n";
    if (a.has("program"))
    {
        // The installer attached to a copy of sieve-install: one program to hand to someone.
        const std::string o = a.get("program");
        const auto stub = installer_program_beside(own_executable(g_argv0).parent_path());
        if (!stub) throw std::runtime_error("--program needs sieve-install beside sieve (build it with the client)");
        std::string carried;
        write_installer_program(*stub, iraw, fs::path(std::u8string(o.begin(), o.end())), carried_dictionaries_block(&carried),
                                a.has("install-folder") ? a.get("install-folder") : std::string());
        *info << "program   " << o << ": sieve-install with the installer attached (" << fs::file_size(fs::path(std::u8string(o.begin(), o.end())))
              << " bytes); run it to install\n";
        *info << "          dictionaries: " << carried << "\n";
        if (a.has("install-folder")) *info << "          offers to install into: " << a.get("install-folder") << "\n";
        std::error_code ec;
        if (fs::exists(stub->parent_path() / "SDL3.dll", ec))
            *info << "          note: this sieve-install uses SDL3.dll, so the program needs SDL3.dll beside it too;\n"
                     "          build with a static SDL (the fetched one is) for a program that stands alone\n";
    }
    if (a.has("installer"))
    {
        const std::string o = a.get("installer");
        write_raw_address_file(fs::path(std::u8string(o.begin(), o.end())), iraw, a.has("hex"));
        *info << "installer " << o << ": the address of the installer's manifest (" << (!(m.with_contents ? m.packed : inst.packed) ? "v3: the listing, then every file's bytes"
                                    : (m.with_contents ? m.v34 : inst.v34) ? "v34: as v33, and GIFs, sound (through FLAC), MP3s (through packMP3), TIFFs, PCX and PDFs opened, zlib streams inside files, programs mixed with the x86 instruction model, pictures' shapes from their headers, and the x86 filter restarted at each program"
                                    : (m.with_contents ? m.v33 : inst.v33) ? "v33: as v32, and copies, runs and ramps, binary written as text decoded, pictures mixed as their palette, web text mixed primed on MDN's examples, and mixing's match model's ways and the x86 filter"
                                    : (m.with_contents ? m.v32 : inst.v32) ? "v32: as v31, and files alike carried as their differences, JPEGs and PNGs recoded, mixing's word list counted by use, and a smaller head"
                                    : (m.with_contents ? m.v31 : inst.v31) ? "v31: as v30, and archives made again from their skeleton with their files carried apart"
                                    : (m.with_contents ? m.v30 : inst.v30) ? "v30: as v29, and files mixed together in groups, decoded at once"
                                    : (m.with_contents ? m.v29 : inst.v29) ? "v29: as v28, and the files carried together mixed"
                                    : (m.with_contents ? m.v28 : inst.v28) ? "v28: as v27, and files carried by mix-v4 (no SSE stages: quicker to decode)"
                                    : (m.with_contents ? m.v27 : inst.v27) ? "v27: as v26, and text carried by mix-v3, with a word list"
                                    : (m.with_contents ? m.v26 : inst.v26) ? "v26: as v25, and files carried by mix-v2 (pictures too)"
                                    : (m.with_contents ? m.v25 : inst.v25) ? "v25: as v24, and PNGs made again from their skeletons"
                                    : (m.with_contents ? m.v24 : inst.v24) ? "v24: as v23, and files carried by mixing (mix-v1)"
                                    : (m.with_contents ? m.v23 : inst.v23) ? "v23: as v22, and the rope's triangle (rope-wave-v6)"
                                    : (m.with_contents ? m.v22 : inst.v22) ? "v22: as v21, and a RAR made again by the machine's own rar where it is found"
                                    : (m.with_contents ? m.v21 : inst.v21) ? "v21: as v20, and gzip, zip and 7z files made again from a skeleton"
                                    : (m.with_contents ? m.v20 : inst.v20) ? "v20: as v19, the listing's body in bytes, and lz4, brotli, lzma, lzip and libarchive's archives optimised"
                                    : (m.with_contents ? m.more_archives : inst.more_archives) ? "v19: as v17, and a bzip2 or zstd file remade exactly or carried as its contents"
                                    : (m.with_contents ? m.remake_gz : inst.remake_gz) ? "v17: as v16, and a gzip file remade exactly from what it holds"
                                    : (m.with_contents ? m.binary : inst.binary) ? "v16: as v15, its head in bytes (its streams' sizes, the tree's SHA-256) rather than text"
                                    : (m.with_contents ? m.rope_above : inst.rope_above) ? "v15: as v14, and the rope's columns by line counted by the byte above as well"
                                    : (m.with_contents ? m.archives : inst.archives) ? "v14: as v13, with archives optimised: remade exactly from what they hold, or carried as their contents"
                                    : (m.with_contents ? m.pieces : inst.pieces) ? "v13: as v12, and a file cut into pieces where that is smaller, LZMA2's where its bytes repeat and the rope's where they are unevenly spread"
                                    : (m.with_contents ? m.trimmed : inst.trimmed) ? "v12: the listing, every other file packed (or carried as it is where packing makes it no smaller), the items' places, then the files pulled tight by the rope, with no line for a stream that is empty"
                                    : (m.with_contents ? m.rope_groups : inst.rope_groups) ? "v11: the listing, every other file packed, the items' places, then the files pulled tight by the rope, column by column or by line, the columns sharing tables, where that helps"
                                    : (m.with_contents ? m.rope_lines : inst.rope_lines) ? "v10: the listing, every other file packed, the items' places, then the files pulled tight by the rope, column by column or by line where that helps"
                                    : (m.with_contents ? m.rope_columns : inst.rope_columns) ? "v9: the listing, every other file packed, the items' places, then the files pulled tight by the rope, column by column where that helps"
                                    : (m.with_contents ? m.roped : inst.roped) ? "v8: the listing, every other file packed, the items' places, then the files pulled tight by the rope"
                                    : (m.with_contents ? m.compact : inst.compact) ? "v7: the listing, every other file packed, then the items' places, the AI line's coded where that is smaller"
                                    : (m.with_contents ? m.minimal : inst.minimal) ? "v6: the listing, every other file packed, then the items' places as raw bytes"
                                    : (m.with_contents ? m.items : inst.items) ? "v5: the listing, the items of Sieve's lines by their places, then every other file packed"
                                                                               : "v4: the listing, then every file packed") << "), as "
              << (a.has("hex") ? "hex" : "raw bytes") << "; install it with\n"
              << "          sieve-install " << o << "   (or: sieve install " << o << (a.has("hex") ? " --hex" : "") << " --to FOLDER)\n";
    }
    if (compare)
    {
        cmp.lzma2 = lzma2_size(all);
        if (a.has("more-formats")) cmp.more = more_format_sizes(all);
        cmp.manifest = text.size();
        if (installer)
        {
            // The installer's manifest itself, compressed: the tree's bytes and a little text.
            cmp.manifest = ibytes.size();
            cmp.manifest_deflate = deflate_size(ibytes);
            cmp.manifest_lzma2 = lzma2_size(ibytes);
            cmp.installer_hex = raw_hex_digits(iraw);
            cmp.installer_raw = iraw.size();
            cmp.packed = m.with_contents ? m.packed : inst.packed;
            {
                const Manifest& made = m.with_contents ? m : inst;
                cmp.version = made.version();
            }
        }
        *info << "\n" << comparison_table(cmp);
    }
    if (a.has("weigh"))
    {
        std::vector<std::string> files;
        for (const auto& e : m.entries)
            if (!e.dir) files.push_back(e.path);
        print_weighing(a, root, files, *info);
    }
    return 0;
}

// map: a folder's map (node graph of verified anchors), a map of some files (a release's), or a
// map read back; changed an anchor at a time (--add, --remove) or sealed; written as the map
// itself, as DOT or as GraphML.
int cmd_site(const Args& a)
{
    namespace fs = std::filesystem;
    auto path_of = [](const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); };
    const std::string what = a.positional.empty() ? "" : a.positional[0];
    if (what == "build")
    {
        if (a.positional.size() != 2 || !a.has("out")) throw std::invalid_argument("site build needs a SRC folder and --out OUT");
        SiteOptions o;
        o.pages = a.has("sieve-pages");
        if (a.has("plain")) o.plain = split_nonempty(a.get("plain"), ',');
        if (a.has("sieve"))
        {
            o.sieve_kinds.clear();
            for (std::string e : split_nonempty(a.get("sieve"), ','))
            {
                if (!e.empty() && e[0] == '.') e = e.substr(1);
                for (char& c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
                o.sieve_kinds.push_back(e);
            }
        }
        if (a.has("search-per-file")) o.search_per_file = parse_seconds(a.get("search-per-file"), "--search-per-file");
        o.keep_originals = a.has("keep-originals");
        if (a.has("served-at")) o.served_at = a.get("served-at");
        o.progress = [](size_t k, size_t n, const std::string& f) { std::cerr << "making    " << k << " of " << n << ": " << f << "\n"; };
        const auto t0 = std::chrono::steady_clock::now();
        const SiteReport r = build_site(path_of(a.positional[1]), path_of(a.get("out")), o);
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        for (const std::string& note : r.notes) std::cerr << "note      " << note << "\n";
        auto n = [](size_t k, const char* one, const char* many) { return std::to_string(k) + " " + (k == 1 ? one : many); };
        std::cerr << "site      " << n(r.files, "file", "files") << ", " << r.made << " made into .sieve files (" << r.pages_made << " of them pages), "
                  << n(r.links, "link", "links") << (r.links == 1 ? " given its hash" : " given their hashes")
                  << (r.resources ? ", " + n(r.resources, "script or stylesheet", "scripts and stylesheets") + " given " + (r.resources == 1 ? "its" : "their") + " integrity" : "")
                  << ", in " << std::fixed << std::setprecision(1) << s << " s\n";
        std::cout << "index.sieve sha256 " << r.map_sha256 << "   (the site's table: keep this, for the crawler and to check it)\n";
        return 0;
    }
    if (what == "check")
    {
        if (a.positional.size() != 2) throw std::invalid_argument("site check needs a DIR");
        const SiteCheck c = check_site(path_of(a.positional[1]), a.has("served-at") ? a.get("served-at") : std::string());
        for (const std::string& m : c.mismatches) std::cout << "mismatch  " << m << "\n";
        std::cerr << "site      " << c.checked << " checked, " << c.mismatches.size() << " not as stated" << (c.kept ? ", " + std::to_string(c.kept) + " kept as written (not checked)" : "")
                  << (c.unread ? ", " + std::to_string(c.unread) + " from the server's root not read (give --served-at)" : "") << "\n";
        return c.mismatches.empty() ? 0 : 1;
    }
    throw std::invalid_argument("site needs build or check (see: sieve help site)");
}

int cmd_map(const Args& a)
{
    namespace fs = std::filesystem;
    if (a.has("new"))
    {
        // An empty map: only its root (sealed with --seal, as the checks use for a read-only map).
        const std::string name = a.get("new");
        Map empty = Map::empty(name);
        empty.sealed = a.has("seal");
        const std::string to = a.has("out") ? a.get("out") : name + ".sieve";
        if (sieve::from_u8(to).extension() == ".map") throw std::invalid_argument("maps are written as Sieve instructions now: name it .sieve (IDEAS 19.93)");
        write_map_instructions(empty, fs::path(std::u8string(to.begin(), to.end())));
        std::cerr << "map       " << name << (empty.sealed ? " (sealed)" : "") << ": empty, written to " << to << "\n";
        return 0;
    }
    if (a.positional.empty()) throw std::invalid_argument("map needs a FOLDER, FILEs, or a MAP file (see: sieve help map)");
    auto path_of = [](const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); };
    auto name_of = [](const fs::path& p) {
        fs::path r = fs::absolute(p).lexically_normal();
        if (!r.has_filename()) r = r.parent_path();
        const std::u8string u = r.filename().u8string();
        return std::string(u.begin(), u.end());
    };
    const fs::path first = path_of(a.positional[0]);
    Map m;
    if (a.positional.size() == 1 && fs::is_directory(first)) m = map_of_folder(first, a.has("name") ? a.get("name") : name_of(first));
    else if (a.positional.size() == 1 && (is_old_map_file(first) || first.extension() == ".sieve"))
    {
        // A map: Sieve instructions (their graph part, or the tree they carry), or an older map file.
        m = read_map_file(first);
        if (a.has("name")) m.name = a.get("name");
    }
    else
    {
        std::vector<fs::path> files;
        for (const auto& f : a.positional) files.push_back(path_of(f));
        m = map_of_files(files, a.has("name") ? a.get("name") : "files");
    }
    if (a.has("remove"))
    {
        const uint32_t id = uint32_t(parse_whole(a.get("remove"), "--remove"));
        const std::string gone = id < m.nodes.size() ? m.label(id) : "";
        m.remove(id);
        std::cerr << "removed   node " << id << " (" << gone << ")\n";
    }
    if (a.has("add"))
    {
        const fs::path f = path_of(a.get("add"));
        const std::string label = a.has("as") ? a.get("as") : name_of(f);
        const uint32_t id = m.add_held(label, read_file_bytes(f));
        std::cerr << "added     " << label << " as node " << id << ", held in the map\n";
    }
    if (a.has("meta"))
    {
        // NODE:key=value (an empty value removes the key)
        const std::string spec = a.get("meta");
        const size_t colon = spec.find(':'), eq = spec.find('=');
        if (colon == std::string::npos || eq == std::string::npos || eq < colon) throw std::invalid_argument("--meta takes NODE:key=value");
        m.set_meta(uint32_t(parse_whole(spec.substr(0, colon), "--meta's NODE")), spec.substr(colon + 1, eq - colon - 1), spec.substr(eq + 1));
        std::cerr << "metadata  node " << spec.substr(0, colon) << ": " << spec.substr(colon + 1) << "\n";
    }
    if (a.has("seal")) m.sealed = true;
    auto write = [&](const std::string& to, const std::vector<uint8_t>& bytes) {
        std::ofstream out(path_of(to), std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        if (!out) throw std::runtime_error("cannot write " + to);
    };
    size_t files = 0, held = 0;
    for (const auto& n : m.nodes)
    {
        files += n.folder() ? 0 : 1;
        held += n.kind == MapNode::Held ? 1 : 0;
    }
    std::ostream* info = &std::cout;
    std::vector<uint8_t> written;
    if (a.has("out"))
    {
        // Written as Sieve instructions (v18): its held files packed, its text their graph part.
        const std::string to = a.get("out");
        if (path_of(to).extension() == ".map") throw std::invalid_argument("maps are written as Sieve instructions now: name it .sieve (IDEAS 19.93)");
        const double search = a.has("search-per-file") ? parse_seconds(a.get("search-per-file"), "--search-per-file") : kMapSearchSeconds;
        write_map_instructions(m, path_of(to), search);
        written = read_file_bytes(path_of(to));
    }
    else if (!a.has("dot") && !a.has("graphml"))
    {
        const std::string text = m.text(); // the text: held files' bytes are no use on a terminal
        // The map's own bytes, on every system: Windows would make each line feed CR LF.
        std::cout.flush();
#ifdef _WIN32
        _setmode(_fileno(stdout), _O_BINARY);
#endif
        std::cout << text;
        std::cout.flush();
        info = &std::cerr;
    }
    auto as_bytes = [](const std::string& t) { return std::vector<uint8_t>(t.begin(), t.end()); };
    if (a.has("dot")) write(a.get("dot"), as_bytes(m.dot()));
    if (a.has("graphml")) write(a.get("graphml"), as_bytes(m.graphml()));
    *info << "map       " << m.name << (m.sealed ? " (sealed)" : "") << ": " << m.nodes.size() << " nodes (" << files << " files, " << held
          << " held; " << m.nodes.size() - files << " folders), " << m.edges.size() << " edges\n";
    if (!written.empty())
    {
        // Its version from its head alone (the binary head's byte 5, else the text's first line).
        const std::vector<uint8_t> mb = file_at(read_address_file(path_of(a.get("out")), false));
        const std::string version = mb.size() > 5 && std::equal(mb.begin(), mb.begin() + 5, "sieve")
                                        ? "sieve-manifest-v" + std::to_string(mb[5])
                                        : std::string(mb.begin(), std::find(mb.begin(), mb.end(), uint8_t('\n')));
        *info << "wrote     " << a.get("out") << ": Sieve instructions (" << version << "), " << written.size() << " bytes\n"
              << "sha256    " << sha256_hex(written) << "  (the map's identity)\n";
    }
    if (a.has("dot")) *info << "wrote     " << a.get("dot") << " (Graphviz DOT)\n";
    if (a.has("graphml")) *info << "wrote     " << a.get("graphml") << " (GraphML)\n";
    return 0;
}

// install: a folder put back from one address, the address of its installer's manifest.
int cmd_install(const Args& a)
{
    namespace fs = std::filesystem;
    if (a.positional.empty() || !a.has("to")) throw std::invalid_argument("install needs an address file and --to FOLDER (see: sieve help install)");
    const std::string in = a.positional[0], to = a.get("to");
    // An installer, an installer program, or an installer's manifest itself.
    using clock = std::chrono::steady_clock;
    const auto t0 = clock::now();
    const Manifest m = installable_manifest(fs::path(std::u8string(in.begin(), in.end())), a.has("hex"));
    const auto t1 = clock::now();
    std::cout << "manifest  " << m.root << ": " << m.files << " files, " << m.bytes << " bytes\n";
    const fs::path dest(std::u8string(to.begin(), to.end()));
    std::vector<InstallNote> notes;
    install_tree(
        m, dest, a.has("force"),
        [&](int phase, size_t done, size_t total, const std::string& path) {
            if (phase == 1) std::cout << "  " << done << "/" << total << "  " << path << "\n";
        },
        nullptr, &notes);
    const auto t2 = clock::now();
    std::cout << "installed " << m.files << (m.files == 1 ? " file into " : " files into ") << to
              << (m.files == 1 ? ", checked against its SHA-256\n" : ", every one checked against its SHA-256\n");
    std::cout << "time      " << install_times_text(std::chrono::duration<double>(t1 - t0).count(), std::chrono::duration<double>(t2 - t1).count())
              << "\n";
    // v18: a map names files it does not carry; installing cannot make them, so it says so.
    if (!m.graph.empty())
    {
        const Map g = Map::parse(m.graph, false);
        size_t named = 0;
        for (const MapNode& n : g.nodes) named += n.kind == MapNode::File ? 1 : 0;
        std::cout << "map       " << g.name << (g.sealed ? " (sealed)" : "") << ": " << g.nodes.size() << " nodes";
        if (named) std::cout << "; it names " << named << (named == 1 ? " file" : " files") << " it does not carry (sieve map " << in << " lists them)";
        std::cout << "\n";
    }
    // What the install has to say (an archive given as its contents, a RAR made again or not, and
    // why): install_tree's notes, as every program that installs shows them.
    for (const InstallNote& n : notes) std::cout << (n.warning ? "warning   " : "note      ") << n.text << "\n";
    return 0;
}

int cmd_unbind(const Args& a)
{
    if (a.positional.size() != 1) throw std::invalid_argument("give one BOOK file");
    const Book b = parse_book(read_whole_file(a.positional[0]));
    const auto decoded = decode_book(b);
    const std::string id = book_id(decoded);
    if (id != b.id) throw std::runtime_error("the book's content does not match its id (" + b.id + ")");
    std::cerr << "book " << id << " (id checked)\n";
    for (const auto& d : decoded)
    {
        const std::string& role = d.section->role;
        std::cerr << "  " << role << ": " << d.units.size() << " unit(s) on " << d.line.space.id() << ", " << d.section->mode << "\n";
        if (d.line.kind == LineKind::Text)
        {
            const std::string text = section_text(d);
            if (role == "pages" && a.has("pages"))
            {
                std::ofstream out(sieve::from_u8(a.get("pages")), std::ios::binary);
                out << text << "\n";
                if (!out) throw std::runtime_error("cannot write " + a.get("pages"));
                std::cerr << "  saved " << a.get("pages") << "\n";
            }
            else std::cout << text << "\n";
        }
        else
        {
            if (role == "cover" && a.has("cover") && d.units.empty()) std::cerr << "  the cover section is empty: nothing to save\n";
            else if (role == "cover" && a.has("cover"))
            {
                save_unit(d.line, d.units.front(), a.get("cover"), a.get_positive("scale", 16));
                std::cerr << "  saved " << a.get("cover") << "\n";
            }
            else if (role == "units" && a.has("units") && !d.units.empty())
            {
                // A track's or movie's units joined, as one unit of its line N long: one melody,
                // one sound or one video.
                save_unit(joined_line(d.line, uint32_t(d.units.size())), join_units(d.units, strands_of(d.line)), a.get("units"),
                          a.get_positive("scale", 16), a.get_positive("fps", kDefaultExportFps));
                std::cerr << "  saved " << a.get("units") << "\n";
            }
            else
                for (const auto& u : d.units) print_indented(preview(d.line, u), "");
        }
    }
    return 0;
}

// vault: what the vault holds (how many entries, from which files, which decoders) and whether files
// are withheld, as they are or (--written) as text that is a known file written out.
int cmd_vault(const Args& a)
{
    namespace fs = std::filesystem;
    if (a.has("chunks"))
    {
        // A whole vault file on standard output, one `chunks` entry per FILE (docs/VAULT.md).
        if (a.positional.empty()) throw std::invalid_argument("give the files to list: sieve vault --chunks FILE...");
        std::set<std::string> common;
        if (a.has("common"))
        {
            const std::string c = a.get("common");
            const fs::path folder(std::u8string(c.begin(), c.end()));
            if (!fs::is_directory(folder)) throw std::invalid_argument("--common expects a folder");
            for (const auto& e : fs::recursive_directory_iterator(folder))
                if (e.is_regular_file())
                {
                    const std::vector<uint8_t> b = read_file_bytes(e.path());
                    for (const cdc::Chunk& ch : cdc::chunks(b)) common.insert(Sha256::hex(ch.sha256));
                }
        }
        std::vector<std::string> lines;
        for (const std::string& arg : a.positional)
        {
            const std::string line = vault::chunks_entry(read_file_bytes(fs::path(std::u8string(arg.begin(), arg.end()))), common);
            if (line.empty()) std::cerr << "note: " << arg << " has no chunks left to list (too small, one repeated byte, or all common)\n";
            else lines.push_back(line);
        }
        std::cout << vault::kVersion << "\nentries " << lines.size() << "\n";
        for (const std::string& l : lines) std::cout << l << "\n";
        std::cout << "end\n";
        return 0;
    }
    if (a.has("test-file"))
    {
        const std::vector<uint8_t> b = vault::test_file_bytes();
        const std::string out = a.get("test-file");
        std::ofstream f(fs::path(std::u8string(out.begin(), out.end())), std::ios::binary);
        if (!f) throw std::runtime_error("cannot write '" + out + "'");
        f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
        f.close(); // (checked once closed: a small file is written as it closes)
        if (!f) throw std::runtime_error("cannot write '" + out + "'");
        std::cout << "wrote     " << out << "\n";
        return 0;
    }
    const vault::Status st = vault::status();
    std::cout << "vault     " << st.builtin << " built in, " << st.loaded << " from files (" << st.sha256 << " sha256, " << st.pdq << " pdq, "
              << st.chunk_files << " chunks: " << st.chunks << " chunks in all)\n";
    for (const auto& f : st.files) std::cout << "file      " << f << "\n";
    {
        std::cout << "decoders  " << vault::kDecoders << ":";
        for (const auto& n : vault::decoder_names()) std::cout << " " << n;
        std::cout << "\n";
        std::cout << "pictures  " << vault::kPdqMatch << ": quality " << vault::kPdqMinQuality << " or more, within "
                  << vault::kPdqMaxDistance << " bits, any of 8 orientations\n";
        std::cout << "pieces    " << vault::kChunkMatch << ": " << cdc::kVersion << " chunks (" << cdc::kMin << " to " << cdc::kMax
                  << " bytes), two of one entry\n";
    }
    if (st.failed_closed) std::cout << "FAILED CLOSED: everything is withheld until this is fixed or removed:\n  " << st.error << "\n";
    if (a.has("test-picture"))
    {
        // The test picture, 64 x 64, for seeing the perceptual check work (docs/VAULT.md).
        const std::vector<uint8_t> px = vault::test_picture_rgba();
        std::vector<Rgb> rgb(size_t(64) * 64);
        for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = Rgb{px[i * 4], px[i * 4 + 1], px[i * 4 + 2]};
        write_png(a.get("test-picture"), 64, 64, rgb, a.has("scale") ? a.get_positive("scale", 1) : 1);
        std::cout << "wrote     " << a.get("test-picture") << "\n";
        return 0;
    }
    int withheld = 0;
    for (const std::string& arg : a.positional)
    {
        const fs::path p(std::u8string(arg.begin(), arg.end()));
        if (a.has("parse"))
        {
            std::ifstream in(p, std::ios::binary);
            std::ostringstream text;
            text << in.rdbuf();
            const auto entries = vault::parse(text.str());
            std::cout << "parsed    " << arg << ": " << entries.size() << " entries (" << entries.sha256.size() << " sha256, "
                      << entries.pdq.size() << " pdq, " << entries.chunks.size() << " chunks), well formed\n";
            continue;
        }
        if (a.has("pdq"))
        {
            const auto hs = vault::picture_hashes(read_file_bytes(p));
            if (hs.empty()) std::cout << "not a picture (or under 5 pixels either way)  " << arg << "\n";
            for (size_t i = 0; i < hs.size(); ++i)
                std::cout << hs[i].hex << "  quality " << hs[i].quality << "  " << arg << (hs.size() > 1 ? "  frame " + std::to_string(i + 1) : std::string()) << "\n";
            continue;
        }
        // --written: the file read as text that may be a known file written out (vault_decode.hpp).
        const std::vector<uint8_t> bytes = read_file_bytes(p);
        const bool w = a.has("written") ? vault::withheld_written(std::string(bytes.begin(), bytes.end()))
                                        : vault::withheld_bytes(bytes);
        std::cout << (w ? "withheld  " : "clear     ") << arg << "\n";
        if (w) ++withheld;
    }
    return withheld ? 3 : 0;
}

// v32: how much of one file another holds, as the delta way would find it and what
// its script would come to (IDEAS §19.106), so a pair can be weighed without packing the folder.
int cmd_alike(const Args& a)
{
    if (a.positional.size() != 2) throw std::invalid_argument("alike: two files, BASE and FILE");
    const auto t0 = std::chrono::steady_clock::now();
    auto path_of = [](const std::string& p) { return std::filesystem::path(std::u8string(p.begin(), p.end())); };
    const std::vector<uint8_t> base = read_file_bytes(path_of(a.positional[0])), other = read_file_bytes(path_of(a.positional[1]));
    std::unordered_map<uint64_t, uint32_t> in_base;
    for (const delta::Block& b : delta::blocks_of(base)) in_base[b.print] = b.length;
    uint64_t found = 0, blocks = 0, found_blocks = 0;
    for (const delta::Block& b : delta::blocks_of(other))
    {
        ++blocks;
        if (in_base.count(b.print)) found += b.length, ++found_blocks;
    }
    const delta::Script s = delta::make(base, other);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    auto pct = [](uint64_t part, uint64_t whole) {
        char b[32];
        std::snprintf(b, sizeof b, "%.1f%%", whole ? 100.0 * double(part) / double(whole) : 0.0);
        return std::string(b);
    };
    std::cout << "base      " << a.positional[0] << ": " << base.size() << " bytes\n"
              << "file      " << a.positional[1] << ": " << other.size() << " bytes\n"
              << "blocks    " << found_blocks << " of the file's " << blocks << " found in the base, " << found << " bytes (" << pct(found, other.size())
              << "): the packer pairs them where this is at least half\n"
              << "delta     " << s.copies << " copies covering " << s.copied << " bytes (" << pct(s.copied, other.size()) << "), " << s.fresh
              << " new bytes; a script of " << s.bytes.size() << " bytes before LZMA2\n"
              << "taken     " << (other.size() > (uint64_t(8) << 20) && found * 2 >= other.size() && s.copied * 2 >= other.size() ? "yes" : "no")
              << " (over 8 MiB, at least half found, at least half copied)\n";
    std::printf("took      %.2f s\n", secs);
    return 0;
}

bool is_command(const std::string& name)
{
    return name == "info" || name == "warp" || name == "read" || name == "browse" || name == "sift" || name == "sieve" || name == "dicts" || name == "alphabets" || name == "mesh" || name == "import" || name == "dimensions" || name == "raid" || name == "fractal" || name == "catalogue" || name == "world" || name == "tensors" || name == "rope" || name == "alike" || name == "mix" || name == "chat" || name == "ai" || name == "ai-train" || name == "diffuse" || name == "depth" || name == "solid" || name == "cipher" || name == "seeds" || name == "compress" ||
           name == "version" || name == "models" || name == "train" || name == "measure" ||
           name == "filters" || name == "check" || name == "tailor" || name == "window" || name == "bind" || name == "unbind" || name == "site" || name == "speak";
}

} // namespace

int main(int argc, char** argv)
{
#ifdef _WIN32
    // The arguments as UTF-8 where Windows does not give them so (0.13.78): the manifest asks for
    // UTF-8 as the process code page, which Windows 10 1903 and later honour; before it (and on
    // Windows 7) a name with an accent arrived in the system's code page, or as "?". So the
    // command line is read again as Windows keeps it, in UTF-16, and each argument made UTF-8,
    // as SDL does for the windowed programs.
    static std::vector<std::string> utf8_args;
    static std::vector<char*> utf8_argv;
    if (GetACP() != CP_UTF8)
    {
        int n = 0;
        if (LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n))
        {
            for (int i = 0; i < n; ++i)
            {
                const int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
                std::string s(size_t(std::max(len, 1)) - 1, '\0');
                if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, s.data(), len, nullptr, nullptr);
                utf8_args.push_back(std::move(s));
            }
            LocalFree(w);
            for (std::string& s : utf8_args) utf8_argv.push_back(s.data());
            utf8_argv.push_back(nullptr);
            argc = n;
            argv = utf8_argv.data();
        }
    }
#endif
    g_argv0 = argv[0];
    try
    {
        if (argc < 2)
        {
            print_usage();
            return 1;
        }
        const std::string first = argv[1];
        if (first == "--version") return cmd_version();
        // Started by a browser through native messaging (the web plugin, IDEAS §19.92): its first
        // argument is the extension's origin, and it talks over standard input and output.
        if (first.rfind("chrome-extension://", 0) == 0 || first.rfind("moz-extension://", 0) == 0 || first == "web-host")
        {
#ifdef _WIN32
            _setmode(_fileno(stdin), _O_BINARY);
            _setmode(_fileno(stdout), _O_BINARY);
#endif
            std::ios::sync_with_stdio(false);
            // What installing has: archives remade, and mixing's word lists and primers (3 November
            // 2026: since v33's W1 mixes web pages under 4 KiB too, with the word list, the host
            // refused a page of the test site's directory.sieve without them).
            use_item_maker();
            return run_web_host(std::cin, std::cout, SIEVE_VERSION);
        }
        if (first == "help" || first == "--help" || first == "-h")
        {
            if (argc >= 3)
            {
                if (print_help(argv[2])) return 0;
                std::cerr << "no help for '" << argv[2] << "'\n\n";
                print_usage();
                return 1;
            }
            print_usage();
            return 0;
        }
        const Args a = parse_args(argc, argv);
        if (a.help && print_help(a.command == "sieve" ? "sift" : a.command)) return 0;
        // The options applied above whatever the command (the block below), so never reported as
        // not the command's own: each of them takes effect (review 5).
        const auto is_global_option = [](const std::string& key) {
            static const char* const global[] = {"timings", "search-every-wave", "prioritise-decoding", "priority", "optimise-search", "filter-memory", "merge-cache", "unit-time", "ffmpeg"};
            return key == draft_flag() || std::find(std::begin(global), std::end(global), key) != std::end(global);
        };
        // --timings, on any command: how long each phase took, to standard error at exit.
        if (a.has("timings")) timings::enable();
        if (a.has("search-every-wave")) set_rope_search_every_wave(true); // the rope's search through every wave
        if (a.has("prioritise-decoding")) set_prioritise_decoding(true);   // no file mixed: quicker to install
        if (a.has("priority"))                                             // size, balanced or speed (mix.hpp's Priority)
        {
            Priority p = Priority::size;
            if (!priority_from_name(a.get("priority"), p)) throw std::invalid_argument("--priority: size, balanced or speed, not " + a.get("priority"));
            if (a.has("prioritise-decoding") && p != Priority::speed) throw std::invalid_argument("--prioritise-decoding is --priority speed: not with --priority " + a.get("priority"));
            set_priority(p);
        }
        if (a.has(draft_flag())) set_draft(true);                          // the next version's draft (draft.hpp)
        if (a.has("optimise-search")) set_optimise_search(true);           // Try every way chosen file by file
        // --filter-memory MB, on any command: what one count's tables may take (the setup menu's
        // FILTER MEMORY; 512 MB unless given).
        if (a.has("filter-memory")) set_filter_memory(double(a.get_positive("filter-memory", 512)) * 1024 * 1024);
        // --merge-cache PCT: the share of it kept for merged automata between counts (the setup
        // menu's MERGE CACHE; 50 unless given).
        if (a.has("merge-cache")) set_merge_cache_share(std::min(a.get_u32("merge-cache", 50), 100u) / 100.0);
        // --unit-time MS: the time budget, what a ranker whose time grows faster than its table may
        // take a unit (the setup menu's TIME BUDGET; 50 unless given).
        if (a.has("unit-time")) set_unit_time_ms(double(a.get_positive("unit-time", 50)));
        // --ffmpeg PATH: the ffmpeg that reads other picture and video formats (cli/media_decode.hpp).
        if (a.has("ffmpeg")) set_ffmpeg_path(a.get("ffmpeg"));
        load_plugins(); // the filter plugins, registered beside the built-in filters
        // The training runs the AI line's filters can name (language-v1, near-model-v1): beside the
        // programs, then data/training.
        use_training_runs({install_dir() / "training", std::filesystem::path("data") / "training"});
        // The fractal chart the other lines' filters judge by (fractal-drawn-v2), where there is one.
        try
        {
            sieve::set_fractal_chart_folder(find_data_folder("fractals", "chart.txt"));
        }
        catch (const std::exception&)
        {
        }
        // Sieve instructions that carry items of Sieve's lines (v5) are made again here.
        use_item_maker();
        const std::string command_phase = "sieve " + a.command;
        timings::Scope timed(command_phase.c_str());
        // A mistyped option would otherwise be ignored without a word.
        {
            const auto known = documented_options(a.command == "sieve" ? "sift" : a.command);
            if (!known.empty())
                for (const auto& [key, value] : a.opts)
                    if (!is_global_option(key) && std::find(known.begin(), known.end(), key) == known.end())
                        std::cerr << "warning: --" << key << " is not an option of 'sieve " << a.command << "' (see: sieve help " << a.command
                                  << "); ignored\n";
        }
        if (is_composed_line(a))
        {
            if (a.command == "info") return cmd_info_composed(a);
            if (a.command == "warp") return cmd_warp_composed(a);
            if (a.command == "read") return cmd_read_composed(a);
            if (a.command == "filters") return cmd_filters_composed(a);
            if (a.command == "bind") return cmd_bind_composed(a);
            throw std::invalid_argument("'sieve " + a.command + "' does not take --line " + a.get("line") + " (info, warp, read, filters and bind do)");
        }
        if (a.command == "info") return cmd_info(a);
        if (a.command == "warp") return cmd_warp(a);
        if (a.command == "read") return cmd_read(a);
        if (a.command == "browse") return cmd_browse(a);
        if (a.command == "sift" || a.command == "sieve") return cmd_sieve(a); // "sieve" kept as an alias
        if (a.command == "dicts") return cmd_dicts(a);
        if (a.command == "alphabets") return cmd_alphabets(a);
        if (a.command == "mesh") return cmd_mesh(a);
        if (a.command == "import") return cmd_import(a);
        if (a.command == "dimensions") return cmd_dimensions(a);
        if (a.command == "raid") return cmd_raid(a);
        if (a.command == "fractal") return cmd_fractal(a);
        if (a.command == "catalogue") return cmd_catalogue(a);
        if (a.command == "world") return cmd_world(a);
        if (a.command == "tensors") return cmd_tensors(a);
        if (a.command == "rope") return cmd_rope(a);
        if (a.command == "alike") return cmd_alike(a);
        if (a.command == "mix") return cmd_mix(a);
        if (a.command == "chat") return cmd_chat(a);
        if (a.command == "ai") return cmd_ai(a);
        if (a.command == "ai-train") return cmd_ai_train(a);
        if (a.command == "diffuse") return cmd_diffuse(a);
        if (a.command == "depth") return cmd_depth(a);
        if (a.command == "solid") return cmd_solid(a);
        if (a.command == "cipher") return cmd_cipher(a);
        if (a.command == "seeds") return cmd_seeds(a);
        if (a.command == "compress") return cmd_compress(a);
        if (a.command == "version") return cmd_version();
        if (a.command == "models") return cmd_models(a);
        if (a.command == "speak") return cmd_speak(a);
        if (a.command == "train") return cmd_train(a);
        if (a.command == "measure") return cmd_measure(a);
        if (a.command == "filters") return cmd_filters(a);
        if (a.command == "check") return cmd_check(a);
        if (a.command == "tailor") return cmd_tailor(a);
        if (a.command == "window") return cmd_window(a);
        if (a.command == "bind") return cmd_bind(a);
        if (a.command == "unbind") return cmd_unbind(a);
        if (a.command == "locate") return cmd_locate(a);
        if (a.command == "install") return cmd_install(a);
        if (a.command == "map") return cmd_map(a);
        if (a.command == "site") return cmd_site(a);
        if (a.command == "vault") return cmd_vault(a);
        std::cerr << "unknown command '" << a.command << "'\n\n";
        print_usage();
        return 1;
    }
    catch (const std::exception& e)
    {
        std::cerr << "error: " << e.what() << "\n";
        if (argc >= 2 && is_command(argv[1]))
            std::cerr << "(see: sieve help " << (std::string(argv[1]) == "sieve" ? "sift" : argv[1]) << ")\n";
        return 1;
    }
}
