// Sieve CLI — command-line argument parsing.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "draft.hpp"

namespace sieve::cli {

// A whole number written with decimal digits only (no sign, no spaces), at most `max`.
inline uint64_t parse_whole(const std::string& v, const std::string& what, uint64_t max = 0xFFFFFFFFull)
{
    if (v.empty() || v.size() > 20 || v.find_first_not_of("0123456789") != std::string::npos)
        throw std::invalid_argument(what + " expects a whole number, got '" + v + "'");
    uint64_t n = 0;
    for (char c : v)
    {
        if (n > (max - uint64_t(c - '0')) / 10) throw std::invalid_argument(what + " is too large (at most " + std::to_string(max) + "): '" + v + "'");
        n = n * 10 + uint64_t(c - '0');
    }
    return n;
}

// A number of seconds, 0 or more (0: no limit), the whole of `v` read; `what` names the option
// ("--search-per-file").
inline double parse_seconds(const std::string& v, const std::string& what)
{
    size_t used = 0;
    double s = 0;
    try
    {
        s = std::stod(v, &used);
    }
    catch (const std::exception&)
    {
        used = 0;
    }
    if (v.empty() || used != v.size() || !(s >= 0)) throw std::invalid_argument(what + " is a number of seconds, 0 or more (0: no limit), got '" + v + "'");
    return s;
}

// A finite number from `lo` to `hi` (both included), the whole of `v` read; `what` names the
// option ("--temperature") and `range` says in words which numbers it takes ("0 or more").
inline double parse_number(const std::string& v, const std::string& what, double lo, double hi, const std::string& range)
{
    size_t used = 0;
    double n = 0;
    try
    {
        n = std::stod(v, &used);
    }
    catch (const std::exception&)
    {
        used = 0;
    }
    if (v.empty() || used != v.size() || !std::isfinite(n)) throw std::invalid_argument(what + " expects a number (" + range + "), got '" + v + "'");
    if (!(n >= lo && n <= hi)) throw std::invalid_argument(what + " takes " + range + ", got '" + v + "'");
    return n;
}

// Options that are switches (take no value).
inline bool is_flag(const std::string& key)
{
    return key == "short" || key == "help" || key == "take" || key == "menu" || key == "main-menu" || key == "edge-glow" || key == "real-graphics" || key == "door-portals" || key == "fps-counter" || key == "no-menu" || key == "compact" || key == "compare" || key == "more-formats" || key == "with-addresses" || key == "force" || key == "hex" || key == "thin" || key == "graph" || key == "seal" || key == "parse" || key == "written" || key == "timings" || key == "pdq" || key == "chunks" || key == "plugins" || key == "relations" || key == "designer" || key == "busy" || key == "media-player" || key == "no-music" || key == "canonical" || key == "describe" || key == "weigh" || key == "tailored" || key == "v3" || key == "stats" || key == "tsv" || key == "raw" || key == "quiet" || key == "harness" || key == "checkpoint-addresses" || key == "limits" || key == "write-order" || key == "resume" || key == "training-v1" || key == "training-v2" || key == "exact" || key == "items" || key == "item-hashes" || key == "file-hashes" || key == "v4" || key == "v5" || key == "v6" || key == "v7" || key == "v8" || key == "v9" || key == "v10" || key == "v11" || key == "v12" || key == "optimise-archives" || key == "optimise-compressed" || key == "v13" || key == "v14" || key == "v15" || key == "v16" || key == "v19" || key == "v20" || key == "v21" || key == "v22" || key == "v23" || key == "v24" || key == "v25" || key == "v26" || key == "v27" || key == "v28" || key == "v29" || key == "v30" || key == "v31" || key == "compressed-temporary" || key == "compressed-permanent" || key == "sound-to-flac" || key == "sound-temporary" || key == "sound-permanent" || key == "sound-off" || key == "v2" || key == "v1" || key == "widen-weights" || key == "show-levels" || key == "chat" || key == "print-system-prompt" || key == "chain" || key == "catalogue" || key == "break" || key == "encrypt" || key == "decrypt" || key == "cipher" || key == "sieve-pages" || key == "keep-originals" || key == "search-every-wave" || key == "prioritise-decoding" || key == "locate-log" || key == "v32-draft" || key == "v32" || key == "v33-draft" || key == "v33" || key == "v34-draft" || key == draft_flag() || key == "optimise-search" || key == "progress" || key == "by-use" || key == "manual-example" || key == "gather" || key == "from-menu" || key == "footers" || key == "read-aloud" || key == "text-to-voice" || key == "phones" || key == "as-text" || key == "design-melody" || key == "no-character" || key == "formats" || key == "check" || key == "no-stats" || key == "measured" || key == "no-repair" || key == "creator" || key == "replay-cache" || key == "personal-world" || key == "no-map" || key == "no-compass" || key == "pworld-in-place" || key == "pworld-making" || key == "escaped" || key == "all-depths" || key == "bench-walk" || key == "blocks" || key == "scene" || key == "keep-light" || key == "square-edges" || key == "outlines";
}

struct Args
{
    std::string command;
    std::map<std::string, std::string> opts;
    std::vector<std::string> positional;
    bool help = false;

    bool has(const std::string& k) const { return opts.count(k) != 0; }
    std::string get(const std::string& k, const std::string& def = "") const
    {
        auto it = opts.find(k);
        return it == opts.end() ? def : it->second;
    }
    uint32_t get_u32(const std::string& k, uint32_t def) const
    {
        if (!has(k)) return def;
        return static_cast<uint32_t>(parse_whole(get(k), "--" + k));
    }
    uint32_t get_positive(const std::string& k, uint32_t def) const
    {
        const uint32_t v = get_u32(k, def);
        if (v == 0) throw std::invalid_argument("--" + k + " must be at least 1");
        return v;
    }
    uint32_t require_positive(const std::string& k) const
    {
        if (!has(k)) throw std::invalid_argument("missing --" + k);
        return get_positive(k, 0);
    }
};

inline Args parse_args(int argc, char** argv)
{
    Args a;
    if (argc < 2) throw std::invalid_argument("no command given");
    a.command = argv[1];
    for (int i = 2; i < argc; ++i)
    {
        const std::string s = argv[i];
        if (s == "--help" || s == "-h") { a.help = true; continue; }
        if (s.rfind("--", 0) == 0 && s.size() > 2)
        {
            const std::string key = s.substr(2);
            if (is_flag(key)) { a.opts[key] = "1"; continue; }
            if (i + 1 >= argc) throw std::invalid_argument("option --" + key + " needs a value");
            a.opts[key] = argv[++i];
        }
        else a.positional.push_back(s);
    }
    return a;
}

} // namespace sieve::cli
