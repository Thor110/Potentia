// Sieve CLI -- files carried as items of Sieve's lines (see items.hpp).
#include "cli/items.hpp"

#include "cli/dictionaries.hpp" // v27: mix-v3's word lists
#include "cli/filter_config.hpp"
#include "cli/locate.hpp"
#include "sieve/digit_histogram.hpp"
#include "sieve/hex.hpp"
#include "sieve/mix.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <sstream>
#include <stdexcept>
#include <filesystem>
#include <string>
#include <system_error>
#include <string_view>
#include <vector>

namespace sieve::cli {

namespace {

std::string options_text(const Args& b)
{
    std::string t;
    for (const auto& [k, v] : b.opts)
    {
        if (v.find(' ') != std::string::npos || v.find('=') != std::string::npos)
            throw std::invalid_argument("a line's option holds a space or '=', which a listing cannot write: " + k);
        t += (t.empty() ? "" : " ") + k + "=" + v;
    }
    return t;
}

ItemLine item_line(Args b)
{
    b.opts["model"] = "none"; // the guided model is no part of a positional address
    ItemLine l;
    l.line = make_line(b);
    l.spec = l.line->space.id() + " " + options_text(b);
    l.width = place_width(l.line->space.size());
    return l;
}

// The AI line's options, as a listing writes them and as ai_of_options reads them back.
std::shared_ptr<const AiSpace> ai_of_options(const Args& b)
{
    AiShape shape;
    shape.layers = b.get_u32("ai-layers", shape.layers);
    shape.width = b.get_u32("ai-width", shape.width);
    shape.heads = b.get_u32("ai-heads", shape.heads);
    shape.bits = b.get_u32("ai-bits", shape.bits);
    shape.check();
    return std::make_shared<const AiSpace>(shape, b.get("key", "sieve"));
}

ItemLine ai_item_line(const Args& a)
{
    Args b;
    b.opts["line"] = "ai";
    for (const char* k : {"ai-layers", "ai-width", "ai-heads", "ai-bits"})
        if (a.has(k)) b.opts[k] = a.get(k);
    b.opts["key"] = a.get("key", "sieve");
    ItemLine l;
    l.ai = ai_of_options(b);
    // Every option written, so that a change to the defaults can never quietly make another model.
    b.opts["ai-layers"] = std::to_string(l.ai->shape().layers);
    b.opts["ai-width"] = std::to_string(l.ai->shape().width);
    b.opts["ai-heads"] = std::to_string(l.ai->shape().heads);
    b.opts["ai-bits"] = std::to_string(l.ai->shape().bits);
    l.spec = l.ai->id() + " " + options_text(b);
    l.width = place_width(l.ai->size());
    return l;
}

Args args_of_options(const std::string& options)
{
    Args b;
    std::istringstream in(options);
    for (std::string kv; in >> kv;)
    {
        const size_t eq = kv.find('=');
        if (eq == std::string::npos || eq == 0) throw std::invalid_argument("a line's options are key=value: " + kv);
        b.opts[kv.substr(0, eq)] = kv.substr(eq + 1);
    }
    return b;
}

// v7: a line's options with those its id already gives left out: each option the id spells out
// (the AI line's shape and key, the pages' alphabet and length) whose absence makes the same space
// id, and the guided model, which the maker sets to none itself. Reading it back makes the same line
// or refuses it (its id is checked), so nothing is lost. Any other option is kept, even where the id
// would not change without it: it may change the file the line writes without changing its places.
std::string trimmed_spec(const ItemLine& l)
{
    const size_t sp = l.spec.find(' ');
    const std::string id = l.spec.substr(0, sp);
    Args all = args_of_options(l.spec.substr(sp + 1));
    auto id_of = [&](Args b) {
        if (b.get("line") == "ai") return ai_of_options(b)->id();
        if (!b.has("model")) b.opts["model"] = "none";
        return make_line(b).space.id();
    };
    Args kept = all;
    for (const auto& [k, v] : all.opts)
    {
        static const char* const spelt_out[] = {"ai-layers", "ai-width", "ai-heads", "ai-bits", "key", "alphabet", "length", "model"};
        if (std::find(std::begin(spelt_out), std::end(spelt_out), k) == std::end(spelt_out)) continue;
        Args without = kept;
        without.opts.erase(k);
        if (k == "model" && v == "none") kept = without;
        else
        {
            try
            {
                if (id_of(without) == id) kept = without;
            }
            catch (const std::exception&)
            {
            }
        }
    }
    if (id_of(kept) != id) throw std::logic_error("a line's options trimmed to another line");
    return id + " " + options_text(kept);
}

std::vector<uint64_t> ai_segments(const AiSpace& ai)
{
    std::vector<uint64_t> seg;
    for (const AiSpace::Tensor& t : ai.tensors()) seg.push_back(uint64_t(t.rows) * t.cols);
    return seg;
}

} // namespace

std::vector<uint8_t> ai_place_code(const AiSpace& ai, const std::string& place)
{
    const AiSpace::Digits d = ai.digits_at(ai.parse(place), AddressMode::Positional);
    const BigUint z = digit_histogram_number(d, ai_segments(ai), 1u << ai.shape().bits);
    return z.to_bytes((z.bit_length() + 7) / 8);
}

std::vector<uint8_t> ai_digits_of_code(const AiSpace& ai, std::span<const uint8_t> code)
{
    if (!code.empty() && code[0] == 0) throw std::runtime_error("manifest: a model's code begins with a zero byte (not the fewest bytes)");
    return digit_histogram_digits(BigUint::from_bytes(code), ai_segments(ai), 1u << ai.shape().bits);
}

uint32_t place_width(const BigUint& size)
{
    if (size.is_zero()) return 0;
    BigUint largest = size;
    largest -= BigUint(1);
    return uint32_t((largest.bit_length() + 7) / 8);
}

std::vector<uint8_t> place_bytes(const std::string& hex, uint32_t width)
{
    const std::string h = BigUint::from_hex(hex).to_hex(size_t(width) * 2);
    if (h.size() != size_t(width) * 2) throw std::runtime_error("a place is wider than its line's places");
    std::vector<uint8_t> out(width);
    auto digit = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    for (uint32_t i = 0; i < width; ++i) out[i] = uint8_t(digit(h[2 * i]) * 16 + digit(h[2 * i + 1]));
    return out;
}

std::string place_hex(std::span<const uint8_t> bytes)
{
    return bytes.empty() ? std::string("0") : sieve::hex_of(bytes);
}

std::vector<ItemLine> item_lines(const Args& a, bool with_ai)
{
    std::vector<ItemLine> out;
    {
        Args b;
        b.opts["line"] = "text";
        b.opts["alphabet"] = a.get("alphabet", "lower27");
        b.opts["length"] = a.get("page-length", "32");
        out.push_back(item_line(b));
    }
    for (const char* kind : {"image", "video", "audio"})
    {
        Args b;
        b.opts["line"] = kind;
        out.push_back(item_line(b));
    }
    if (with_ai) out.push_back(ai_item_line(a));
    return out;
}

Line line_of_options(const std::string& options) { return make_line(args_of_options(options)); }

ItemFinder item_finder(const std::vector<ItemLine>& lines)
{
    return [&lines](const std::vector<uint8_t>& bytes) -> std::optional<std::pair<size_t, std::string>> {
        for (size_t k = 0; k < lines.size(); ++k)
        {
            const ItemLine& l = lines[k];
            if (l.ai)
            {
                // A model of the line: its file read back to digits, and taken only when the line
                // writes exactly that file for them (the same bytes, header and all).
                const std::string_view file(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                const auto digits = l.ai->digits_of_safetensors(file);
                if (digits && l.ai->safetensors_of(*digits) == file)
                    return std::make_pair(k, l.ai->hex_of(l.ai->index_of(*digits, AddressMode::Positional)));
                continue;
            }
            if (const auto unit = item_of(*l.line, bytes)) return std::make_pair(k, l.line->space.address_of(*unit, AddressMode::Positional));
        }
        return std::nullopt;
    };
}

void add_packed_items(Manifest& m, const std::filesystem::path& root, const Args& a, PackReport* report, int version, bool item_hashes,
                      double rope_seconds, uint32_t rope_newest, bool trim, bool pieces, bool optimise_archives, bool binary, bool gzip,
                      bool v20, bool v21, bool v22)
{
    if (version < 5 || version > 8) throw std::invalid_argument("Sieve instructions with items are v5, v6, v7 or v8");
    const Manifest before = m; // (for the plain installer's weighing, after)
    const std::vector<ItemLine> lines = item_lines(a, version >= 6);
    m.minimal = version >= 6;
    m.compact = version >= 7;
    m.lines.clear();
    m.line_widths.clear();
    m.line_codings.clear();
    for (const ItemLine& l : lines)
    {
        m.lines.push_back(m.compact ? trimmed_spec(l) : l.spec);
        m.line_widths.push_back(l.width);
    }
    const ItemFinder finder = item_finder(lines);
    const PlaceCoder coder = [&lines](size_t k, const std::string& place) -> std::optional<std::vector<uint8_t>> {
        if (!lines.at(k).ai) return std::nullopt;
        return ai_place_code(*lines[k].ai, place);
    };
    add_packed(m, root, report, &finder, item_hashes, m.compact ? &coder : nullptr, version >= 8 ? rope_seconds : -1, rope_newest,
               version >= 8 && trim, version >= 8 && trim && pieces, version >= 8 && trim && pieces && optimise_archives,
               version >= 8 && trim && pieces && rope_newest >= 5 && binary, gzip, gzip && v20, gzip && v20 && v21, gzip && v20 && v21 && v22);
    // v33 or newer asked for (an older version by name is made as it was): the whole set weighed as the
    // plain installer too, the smaller kept. (Begun 12 November 2026, when v33 was the newest: 16, so
    // `--v33` makes what v33 made.)
    if (version == 8 && rope_newest >= 16 && gzip && v20 && v21 && v22) weigh_plain(m, before, root, report);
}

void weigh_plain(Manifest& m, const Manifest& before, const std::filesystem::path& root, PackReport* report)
{
    // Each file's way is weighed alone, so files that share content but are given different ways
    // lose what they share: a film carried by the rope and its trailer in LZMA2's stream, the
    // trailer's packets never seen beside the film's (10.5% larger than the plain installer;
    // results/video-packets-2026-11-12.md). So the whole set is weighed once more as the plain
    // installer, every file in one LZMA2 stream, and the smaller kept. Not where the packing
    // changed a file (a permanent repack installs other bytes than the folder's), nor for one file,
    // nor where the instructions carry what only newer versions hold (a map's graph part, the
    // items of Sieve's lines), which the plain installer has no place for.
    if (!m.changed_on_packing.empty() || !before.graph.empty() || m.items) return;
    size_t files = 0;
    for (const ManifestEntry& e : m.entries) files += !e.dir;
    if (files < 2) return;
    const uint64_t newest = m.file().size();
    Manifest plain = before;
    PackReport pr;
    add_packed(plain, root, &pr);
    const uint64_t weighed = plain.file().size();
    const bool keep = weighed < newest;
    if (keep) m = std::move(plain);
    if (report)
    {
        if (keep) *report = std::move(pr);
        report->plain_weighed = weighed, report->plain_newest = newest, report->plain_kept = keep;
    }
}

void add_packed_newest(Manifest& m, const std::filesystem::path& root, PackReport* report, double rope_seconds, bool optimise_compressed,
                       bool items)
{
    const Manifest before = m;
    if (items)
    {
        add_packed_items(m, root, Args{}, report, 8, false, rope_seconds, kNewestRope, true, true, optimise_compressed);
        return; // (add_packed_items weighs the plain installer itself)
    }
    // Nothing carried as items: no lines in the listing.
    m.minimal = m.compact = true;
    m.lines.clear();
    m.line_widths.clear();
    m.line_codings.clear();
    add_packed(m, root, report, nullptr, false, nullptr, rope_seconds, kNewestRope, true, true, optimise_compressed, true, true, true, true, true);
    weigh_plain(m, before, root, report);
}

const MixDictionary& mix_word_list(uint32_t list)
{
    // v27: a SCOWL list from the dictionary registry, its SHA-256 checked, made ready once a run.
    static std::mutex mx;
    static std::map<uint32_t, std::unique_ptr<const MixDictionary>> made;
    std::lock_guard<std::mutex> lock(mx);
    if (auto it = made.find(list); it != made.end()) return *it->second;
    auto registered = [](uint32_t size) {
        const ResolvedDictionary d = resolve_dictionary(std::to_string(size));
        std::vector<uint8_t> bytes = read_file_bytes(d.path);
        if (!d.expected_sha256.empty() && sha256_hex(bytes) != d.expected_sha256)
            throw std::runtime_error("the word list " + d.id + " (" + d.path + ") is not the one registered: its SHA-256 differs");
        return bytes;
    };
    // v32: scowl-en-80 counted by use, by the commoner lists scowl-en-35 and -60 ("F80").
    if (list & kMixWordsByUse)
    {
        if ((list & ~kMixWordsByUse) != 80) throw std::runtime_error("a word list counted by use is scowl-en-80's only");
        const std::vector<uint8_t> all = registered(80), b35 = registered(35), b60 = registered(60);
        const std::vector<std::span<const uint8_t>> commoner = {b35, b60};
        return *made.emplace(list, std::make_unique<const MixDictionary>(all, commoner, 64)).first->second;
    }
    return *made.emplace(list, std::make_unique<const MixDictionary>(registered(list))).first->second;
}

std::span<const uint8_t> mix_primer_bytes(uint32_t n)
{
    // v33 (W<n>): a primer from the dictionaries' folder (where dictionaries.tsv is found), its
    // SHA-256 checked against the one the format names, read once a run.
    static std::mutex mx;
    static std::map<uint32_t, std::vector<uint8_t>> read;
    std::lock_guard<std::mutex> lock(mx);
    if (auto it = read.find(n); it != read.end()) return it->second;
    if (n < 1 || n > kMixPrimers) throw std::runtime_error("no primer W" + std::to_string(n));
    const std::filesystem::path path = load_registry().folder / kMixPrimerFile[n];
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) throw std::runtime_error(std::string("the primer ") + kMixPrimerFile[n] + " not found: " + path.string());
    std::vector<uint8_t> bytes = read_file_bytes(path);
    if (sha256_hex(bytes) != kMixPrimerSha256[n])
        throw std::runtime_error(std::string("the primer ") + kMixPrimerFile[n] + " (" + path.string() + ") is not the one registered: its SHA-256 differs");
    return read.emplace(n, std::move(bytes)).first->second;
}

std::string first_reason(const std::string& what)
{
    std::string why = what.substr(0, what.find('\n'));
    if (const size_t at = why.find(" Looked in:"); at != std::string::npos) why.resize(at);
    if (!why.empty() && why.back() == '.') why.pop_back();
    return why;
}

std::string mix_word_list_problem()
{
    try
    {
        for (const char* size : {"35", "60", "80"})
        {
            const ResolvedDictionary d = resolve_dictionary(size);
            std::error_code ec;
            if (!std::filesystem::is_regular_file(d.path, ec)) return "the word list " + d.id + " not found: " + d.path;
        }
    }
    catch (const std::exception& x)
    {
        return first_reason(x.what());
    }
    return {};
}

void use_item_maker()
{
    set_remaker(remake_archive); // v14: archives remade exactly from what they hold
    set_mix_words(mix_word_list); // v27: mix-v3's word lists, from the dictionary registry
    set_mix_primer(mix_primer_bytes); // v33: mixing's primers (W), from the dictionaries' folder
    // A line made from a listing's options: one of the CLI's lines, or the AI line.
    struct MadeLine
    {
        std::shared_ptr<const Line> line;
        std::shared_ptr<const AiSpace> ai;
    };
    auto made = std::make_shared<std::map<std::string, std::shared_ptr<const MadeLine>>>();
    auto mu = std::make_shared<std::mutex>();
    set_item_maker([made, mu](const std::string& spec, const std::string& address) {
        std::shared_ptr<const MadeLine> line;
        {
            std::lock_guard<std::mutex> lock(*mu);
            auto& slot = (*made)[spec];
            if (!slot)
            {
                const size_t sp = spec.find(' ');
                if (sp == std::string::npos) throw std::runtime_error("manifest: a line with no options: " + spec);
                Args b = args_of_options(spec.substr(sp + 1));
                auto made_line = std::make_shared<MadeLine>();
                if (b.get("line") == "ai") made_line->ai = ai_of_options(b);
                else
                {
                    if (!b.has("model")) b.opts["model"] = "none"; // v7 leaves it out: no part of a positional place
                    made_line->line = std::make_shared<const Line>(make_line(b));
                }
                const std::string id = made_line->ai ? made_line->ai->id() : made_line->line->space.id();
                if (id != spec.substr(0, sp))
                    throw std::runtime_error("manifest: its line " + spec.substr(0, sp) + " is made here as " + id +
                                             " (this Sieve makes that line otherwise): its items are refused");
                slot = std::move(made_line);
            }
            line = slot;
        }
        if (!address.empty() && address[0] == 'h')
        {
            // v7: a coded place (digit-histogram-v1), its bytes in hex after the h.
            if (!line->ai) throw std::runtime_error("manifest: a coded place on a line that has no coding: " + spec);
            // (Whole bytes of hex: an odd last digit was dropped here, and a stray character threw a
            // bare "stoul". Review 6, CLI-7.)
            const std::string h = address.substr(1);
            if (h.size() % 2) throw std::runtime_error("manifest: a coded place is not whole bytes: " + address.substr(0, 40));
            std::vector<uint8_t> code;
            for (size_t i = 0; i < h.size(); i += 2)
            {
                const int hi = sieve::hex_digit_value(h[i]), lo = sieve::hex_digit_value(h[i + 1]);
                if (hi < 0 || lo < 0) throw std::runtime_error("manifest: a coded place is not hex: " + address.substr(0, 40));
                code.push_back(uint8_t(hi * 16 + lo));
            }
            const std::string file = line->ai->safetensors_of(ai_digits_of_code(*line->ai, code));
            return std::vector<uint8_t>(file.begin(), file.end());
        }
        if (line->ai)
        {
            const std::string file = line->ai->safetensors_of(line->ai->digits_at(line->ai->parse(address), AddressMode::Positional));
            return std::vector<uint8_t>(file.begin(), file.end());
        }
        return unit_file(*line->line, line->line->space.unit_at(address, AddressMode::Positional), 1);
    });
}

} // namespace sieve::cli
